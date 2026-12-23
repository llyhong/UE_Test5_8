// Fill out your copyright notice in the Description page of Project Settings.

#include "NPC/GuestCharacter.h"
#include "UI/SeatingLabelComponent.h"
#include "Animation/AnimSequence.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Game/ShopGrowth.h"
#include "Game/TutorialTaskManager.h"
#include "EngineUtils.h"
#include "NPC/ChairSeat.h"
#include "Machine/CashRegister.h"
#include "NPC/GuestManager.h"
#include "ShootCharacter.h"
#include "Item/ItemActor.h"
#include "Item/Dish.h"
#include "Components/SphereComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/WidgetComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/EnumProperty.h"
#include "NPC/GuestAIController.h"
#include "TimerManager.h"
#include "Game/BaseGameInstance.h"
#include "Game/BaseLevelBP.h"
#include "Game/OrderSystem.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/StaticMeshComponent.h"
#include "Sound/SoundBase.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"

AGuestCharacter::AGuestCharacter()
{
	// Tick 只在“钉住座位”期间需要（坐下后校正位置），默认关闭以免空跑
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> HappySystem(TEXT("/Game/_Demo/Effect/Guest/NS_GuestHeartPop.NS_GuestHeartPop"));
	if (HappySystem.Succeeded())
	{
		HappyEffectSystem = HappySystem.Object;
	}

	static ConstructorHelpers::FObjectFinder<USoundBase> Bell(TEXT("/Game/_Demo/GuestReception/S_GuestDoorBell.S_GuestDoorBell"));
	EntranceBell = Bell.Object;
	static ConstructorHelpers::FObjectFinder<UAnimSequence> ReadyPose(TEXT("/Game/_Demo/GuestReception/A_SeatedReadyToOrder.A_SeatedReadyToOrder"));
	ReadyGesture = ReadyPose.Object;
	static ConstructorHelpers::FObjectFinder<UAnimSequence> SeatedMeal(TEXT("/Game/_Demo/GuestReception/A_SeatedEating.A_SeatedEating"));
	EatingAnimation = SeatedMeal.Object;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PageMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MenuPaper(TEXT("/Game/_Demo/GuestReception/M_GuestMenuPaper.M_GuestMenuPaper"));
	for (const TCHAR* Name : {TEXT("MenuLeftPage"), TEXT("MenuRightPage")})
	{
		auto* Page = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Page->SetupAttachment(RootComponent);
		Page->SetStaticMesh(PageMesh.Object);
		Page->SetMaterial(0, MenuPaper.Object);
		Page->SetRelativeScale3D(FVector(0.019, 0.21, 0.30));
		Page->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Page->SetCanEverAffectNavigation(false);
		Page->SetVisibility(false);
		MenuPages.Add(Page);
	}

	// 新手引导高亮光圈（脚下金色薄片，和餐桌脏迹高亮同一套基础材质）
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> TintMaterial(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	TutorialHighlightComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TutorialHighlightComp"));
	TutorialHighlightComp->SetupAttachment(RootComponent);
	TutorialHighlightComp->SetStaticMesh(PageMesh.Object);
	if (TintMaterial.Succeeded()) TutorialHighlightComp->SetMaterial(0, TintMaterial.Object);
	TutorialHighlightComp->SetRelativeLocation(FVector(0.f, 0.f, -86.f));
	TutorialHighlightComp->SetRelativeScale3D(FVector(1.1f, 1.1f, 0.006f));
	TutorialHighlightComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TutorialHighlightComp->SetGenerateOverlapEvents(false);
	TutorialHighlightComp->SetCastShadow(false);
	TutorialHighlightComp->SetCanEverAffectNavigation(false);
	TutorialHighlightComp->SetVisibility(false);

	HappyNiagaraComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("HappyNiagaraComponent"));
	HappyNiagaraComponent->SetupAttachment(RootComponent);
	HappyNiagaraComponent->SetAbsolute(true, true, true);
	HappyNiagaraComponent->SetAutoActivate(false);
	HappyNiagaraComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HappyNiagaraComponent->SetGenerateOverlapEvents(false);
	HappyNiagaraComponent->SetCastShadow(false);

	// 由 AI 控制器自动接管
	AIControllerClass = AGuestAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	// 注意：客人身上不再挂交互球。点单 / 上菜 / 收空碟一律在餐桌上完成（AChairSeat），
	// 客人只负责坐下、等待、进食、离场，避免玩家站在客人与桌子之间时提示抢到客人身上。

	// 客人与客人之间的避让：
	// 1) 开启 RVO 避让，AI 走向同一方向（如同时进场/同时离场）时会互相绕行，而不是顶在一起。
	// 2) 设定避让分组/考虑半径，默认值即可正常工作。
	// 3) 关键：把胶囊对 Pawn（即其他客人）的碰撞响应改为 Overlap，取消相互之间的“硬阻挡”。
	//    否则即使有 RVO，坐着的客人挡在过道时，移动客人会被物理顶住、导航又只算直线，导致走不到目的地。
	//    仍保留对世界的 Block（墙/桌），不会穿墙；RVO 会尽量绕行，仅在拥挤时允许彼此穿插。
	if (UCharacterMovementComponent* Mov = GetCharacterMovement())
	{
		Mov->bUseRVOAvoidance = true;
		Mov->AvoidanceWeight = 1.0f;
		Mov->AvoidanceConsiderationRadius = 250.f;
		Mov->SetAvoidanceGroup(1);
		Mov->SetGroupsToAvoid(1);
		Mov->SetGroupsToIgnore(0);
	}

	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		// 使用自定义“Guest”对象通道区分客人：
		// - 把胶囊对象类型改为 Guest；
		// - 客人之间（Guest 通道）设为 Overlap，互不硬阻挡，避免被其他客人顶住走不到目的地；
		// - 对 Pawn（玩家）仍保持默认 Block，因此客人仍能挡住玩家；
		// - 对世界（墙/桌）仍 Block，不会穿墙。RVO 仍会尽量绕行，拥挤时才允许彼此穿插。
		Capsule->SetCollisionObjectType(ECC_GameTraceChannel3);
		Capsule->SetCollisionResponseToChannel(ECC_GameTraceChannel3, ECR_Overlap);
	}

	// 头顶状态气泡已停用：组件保留（派生蓝图里仍有该组件模板），但不再创建控件、始终隐藏
	StatusWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("StatusWidgetComp"));
	StatusWidgetComp->SetupAttachment(RootComponent);
	StatusWidgetComp->SetRelativeLocation(FVector(0.f, 0.f, 120.f));
	StatusWidgetComp->SetWidgetSpace(EWidgetSpace::Screen);
	StatusWidgetComp->SetDrawAtDesiredSize(true);
	StatusWidgetComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StatusWidgetComp->SetGenerateOverlapEvents(false);
	StatusWidgetComp->SetVisibility(false);
	SeatSpeech = CreateDefaultSubobject<USeatingLabelComponent>(TEXT("SeatSpeech"));
	SeatSpeech->SetupAttachment(RootComponent);
	SeatSpeech->SetRelativeLocation(FVector(0, 0, 158));
	SeatSpeech->ClearLabel();
}

void AGuestCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// 头顶状态气泡已停用：蓝图模板里仍配着旧控件类，而组件 BeginPlay 会自动 InitWidget，
	// 必须在那之前清空，否则运行时仍会建出气泡控件实例（哪怕是隐藏的）
	if (StatusWidgetComp)
	{
		StatusWidgetComp->SetWidgetClass(nullptr);
		StatusWidgetComp->SetVisibility(false);
	}
}

void AGuestCharacter::BeginPlay()
{
	Super::BeginPlay();

	SetGuestState(EGuestState::WalkingIn);

	// 确保胶囊体对 Pawn（其他客人/玩家）通道设为阻挡，避免蓝图默认值把碰撞设成
	// Overlap 导致客人互相穿模、不互相避让。物理阻挡 + RVO 绕行双保险。
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	}
}

void AGuestCharacter::ReleaseSeatIfOccupied()
{
	if (SeatActor)
	{
		// 仅当本客人确实仍占用该座位时才释放，避免误释放他人座位
		if (SeatActor->Occupant == this)
		{
			SeatActor->Release();
		}
		SeatActor = nullptr;
	}
}

void AGuestCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RestorePulledChair();
	// 无论客人因何种原因被销毁（正常离场 / 关卡卸载 / 管理器清空 / 超时销毁等），
	// 都在此兜底释放占用的座位，避免座位残留“占用”状态导致后续客人无法入座。
	ReleaseSeatIfOccupied();

	// 清理本对象相关定时器，避免销毁后回调访问悬垂 this
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(QueueTimerHandle);
		World->GetTimerManager().ClearTimer(GuestTimerHandle);
		World->GetTimerManager().ClearTimer(LeaveTimeoutTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

void AGuestCharacter::SetGuestState(EGuestState NewState)
{
	if (GuestState != NewState)
	{
		if (NewState == EGuestState::Leaving || NewState == EGuestState::Dead
			|| NewState == EGuestState::ReadingMenu)
		{
			HideSeatSpeech();
		}
		if (NewState == EGuestState::WaitingOrder)
		{
			// 客人看完菜单等待点单：独立提示音，和门口门铃/结账提示区分
			if (USoundBase* OrderCue = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/SFX/S_OrderReady.S_OrderReady")))
			{
				UGameplayStatics::PlaySound2D(this, OrderCue, 0.5f);
			}
			if (ReadyGesture)
			{
				GetMesh()->PlayAnimation(ReadyGesture, true);
			}
		}
		else if (NewState == EGuestState::Eating && EatingAnimation)
		{
			GetMesh()->PlayAnimation(EatingAnimation, true);
		}
		else if ((GuestState == EGuestState::WaitingOrder && ReadyGesture)
			|| (GuestState == EGuestState::Eating && EatingAnimation))
		{
			GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		}
	}
	if (GuestState == EGuestState::PullingChair) RestorePulledChair();
	if (GuestState == EGuestState::ReadingMenu && NewState != GuestState)
		for (UStaticMeshComponent* Page : MenuPages) Page->SetVisibility(false);
	if (GuestState == EGuestState::FollowingHost && NewState != GuestState)
	{
		if (GetMesh()) GetMesh()->SetRelativeRotation(GreetingMeshRotation);
		Host.Reset();
	}
	StateTime = 0.f;
	GuestState = NewState;

	// 已经开始销毁的 Actor 不再向蓝图派发事件：此时蓝图侧持有的引用（UI / 特效 / 其它 Actor）
	// 很可能已经一起拆掉，ProcessEvent 进 BlueprintImplementableEvent 就是空指针访问（打烊清场踩到过）。
	if (IsActorBeingDestroyed())
	{
		return;
	}

	OnGuestStateChanged(NewState);

	const bool bSatisfied = (NewState == EGuestState::Leaving && bHasEaten && !bDislikedReheatedDish);
	OnGuestStatusUpdated.Broadcast(NewState, bSatisfied);
}

AChairSeat* AGuestCharacter::FindRandomFreeSeat() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	TArray<AActor*> AllSeats;
	UGameplayStatics::GetAllActorsOfClass(World, AChairSeat::StaticClass(), AllSeats);

	TArray<AChairSeat*> FreeSeats;
	for (AActor* Actor : AllSeats)
	{
		if (AChairSeat* Seat = Cast<AChairSeat>(Actor))
		{
			// 只有既没有客人、也没有未回收碟子的座位才能入座
			if (Seat->CanOccupy())
			{
				FreeSeats.Add(Seat);
			}
		}
	}

	if (FreeSeats.Num() == 0)
	{
		return nullptr;
	}

	// 从空闲座位中随机挑选一个
	return FreeSeats[FMath::RandRange(0, FreeSeats.Num() - 1)];
}

void AGuestCharacter::StartWalkingToSeat()
{
	if (!IsValid(SeatActor) || SeatActor->Occupant != this) return;
	SetGuestState(EGuestState::WalkingIn);

	// 入座超时兜底：若长时间走不到座位（被桌子/碰撞挡住、导航投影达不到），
	// 放弃并离场、释放座位，避免永久卡在 WalkingIn 导致座位被占用却无人就座。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(GuestTimerHandle,
			FTimerDelegate::CreateWeakLambda(this, [this]()
			{
				if (GuestState == EGuestState::WalkingIn)
				{
					// 始终打印（不依赖 bShowDebugInfo）：这是座位被“幽灵占用”的关键诊断信息
					UE_LOG(LogTemp, Warning,
						TEXT("[GuestCharacter] %s 走向座位超时(%.1fs)仍无法入座（被桌子/碰撞阻挡或导航不可达），放弃并离场、释放座位 %s"),
						*GetName(), SeatWalkTimeout,
						SeatActor ? *SeatActor->GetName() : TEXT("无"));
					GiveUpAndLeave();
				}
			}),
			SeatWalkTimeout, false);
	}

	if (AGuestAIController* AIC = Cast<AGuestAIController>(GetController()))
	{
		AIC->MoveToSeatActor(SeatActor, this);
	}
}

void AGuestCharacter::JoinQueue()
{
	// 没有管理器（异常情况）：退化为直接离场
	if (!Manager)
	{
		if (bShowDebugInfo)
		{
			UE_LOG(LogTemp, Warning, TEXT("[GuestCharacter] %s 需要排队但没有 Manager，直接离场"), *GetName());
		}
		StartLeaving();
		return;
	}

	// 切到"等待"状态，供动画蓝图播放等待动画
	SetGuestState(EGuestState::Waiting);

	// 停住当前移动，随后由管理器下令在等候区内徘徊
	if (AGuestAIController* AIC = Cast<AGuestAIController>(GetController()))
	{
		AIC->StopMovement();
	}

	// 入队（管理器内部会让客人开始在等候范围内徘徊）
	QueueIndex = Manager->EnqueueGuest(this);

	if (bShowDebugInfo && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Cyan,
			FString::Printf(TEXT("[Guest] %s 排队等候（序号 %d，超时 %.0fs）"), *GetName(), QueueIndex, QueueWaitTimeout));
	}

	// 排队超时：离场并扣除声誉
	GetWorld()->GetTimerManager().ClearTimer(QueueTimerHandle);
	FTimerDelegate TimeoutDelegate = FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		// 客人已被销毁（打烊清场）时回调不执行
		if (!IsValid(this) || IsActorBeingDestroyed())
		{
			return;
		}
		if (GuestState == EGuestState::Waiting)
		{
			OnQueueTimeout();
		}
	});
	GetWorld()->GetTimerManager().SetTimer(QueueTimerHandle, TimeoutDelegate, QueueWaitTimeout, false);
}

void AGuestCharacter::StartWaitingWander(const FVector& Center, float Radius, float PauseMin, float PauseMax)
{
	if (AGuestAIController* AIC = Cast<AGuestAIController>(GetController()))
	{
		AIC->BeginWander(Center, Radius, PauseMin, PauseMax);
	}
}

void AGuestCharacter::PromoteFromQueue()
{
	GetWorld()->GetTimerManager().ClearTimer(QueueTimerHandle);
	QueueIndex = -1;

	// 停止徘徊，准备前往座位（MoveToSeatActor 内部也会再停一次，这里提前停更直观）
	if (AGuestAIController* AIC = Cast<AGuestAIController>(GetController()))
	{
		AIC->StopWander();
	}

	if (bShowDebugInfo && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Green,
			FString::Printf(TEXT("[Guest] %s 等到空位，前往入座"), *GetName()));
	}

	// 有空位了，重新寻找座位并前往（找不到会再次入队）
	StartWalkingToSeat();
}

void AGuestCharacter::OnQueueTimeout()
{
	if (bShowDebugInfo)
	{
		UE_LOG(LogTemp, Warning, TEXT("[GuestCharacter] %s 排队等待超时，离场并扣除声誉"), *GetName());

		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 5.0f, FColor::Red,
				FString::Printf(TEXT("[Guest] %s 等待超时，离场（扣声誉）"), *GetName()));
		}
	}

	// 由管理器移出队列并扣除声誉
	if (Manager)
	{
		Manager->HandleQueueTimeout(this);
	}
	QueueIndex = -1;

	StartLeaving();
}

void AGuestCharacter::SitDown()
{
	if (!IsValid(SeatActor) || SeatActor->Occupant != this) return;
	if (GuestState == EGuestState::WalkingIn)
	{
		if (IsValid(SeatActor->SeatMesh) && SeatActor->SeatMesh->Mobility == EComponentMobility::Movable)
		{
			PulledChair = SeatActor->SeatMesh;
			ChairRestLocation = PulledChair->GetRelativeLocation();
		}
		SetGuestState(EGuestState::PullingChair);
		SetActorTickEnabled(true);
		GetWorldTimerManager().SetTimer(GuestTimerHandle, this, &AGuestCharacter::SitDown, 0.62f);
		return;
	}
	if (GuestState != EGuestState::PullingChair) return;

	// 空碟玩法：以 GameInstance 的总开关为准（客人落座时读取一次，运行时改开关会同步到在场客人）
	if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
	{
		bUseDirtyPlateFlow = GI->bUseDirtyPlateFlow;
	}

	// 已成功入座：取消“走向座位超时”兜底（避免它随后误触发离场）
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(GuestTimerHandle);
	}
	// 占用座位并吸附到坐下位置
	SeatActor->Occupy(this);
	SetActorTransform(SeatActor->GetSitTransform());

	// 钉住座位：锁死移动 / 关掉避让与物理推挤，并由 Tick 持续校正，
	// 避免玩家靠近、放下物品、其他客人经过时把坐着的客人从椅子上挤开
	SetSeatedPinned(bPinToSeatWhenSitting);

	if (AGuestAIController* AIC = Cast<AGuestAIController>(GetController()))
	{
		AIC->StopMovement();
	}

	// 设置动画状态标记，由 ShootAnimInstance 驱动坐下动画（不再使用 PlayAnimMontage）
	bIsSitting = true;
	bIsEating = false;
	bIsLeaving = false;

	// 接单方式：
	// - 自动接单：坐下即向订单系统点单（订单出现时机 = 客人点餐），状态直接进入 WaitingFood
	// - 需要玩家接单：坐下后进入 WaitingOrder（等待玩家按 E 接单），玩家接单成功后才转入 WaitingFood 并出现订单
	SetGuestState(EGuestState::ReadingMenu);
	SetActorTickEnabled(true);
	ReadingDuration = FMath::FRandRange(5.f, 8.f);
	for (UStaticMeshComponent* Page : MenuPages) Page->SetVisibility(true);
	SetMenuOpening(0.f);
	GetWorldTimerManager().SetTimer(GuestTimerHandle, this, &AGuestCharacter::FinishReadingMenu, ReadingDuration);

}

void AGuestCharacter::SetSeatedPinned(bool bPinned)
{
	if (bSeatedPinned == bPinned)
	{
		// 状态没变，但座位可能刚被换上：刷新一次钉住目标
		if (bPinned && IsValid(SeatActor))
		{
			SeatedTransform = SeatActor->GetSitTransform();
		}
		return;
	}

	bSeatedPinned = bPinned;

	UCharacterMovementComponent* Mov = GetCharacterMovement();

	if (bPinned)
	{
		// 记录座位姿态：之后 Tick 以它为准把客人钉在原地
		SeatedTransform = IsValid(SeatActor) ? SeatActor->GetSitTransform() : GetActorTransform();

		// 先停掉 AI 寻路与当前速度，避免“到位后还残留移动意图”
		if (AGuestAIController* AIC = Cast<AGuestAIController>(GetController()))
		{
			AIC->StopMovement();
		}

		if (Mov)
		{
			Mov->StopMovementImmediately();
			// 退出行走状态：CharacterMovement 不再写 Actor 位置，也不会在重叠时做“穿透修正”把人挤离椅子
			Mov->DisableMovement();
			// 关掉 RVO 避让：坐着的客人若仍参与避让，附近有玩家/客人经过时会被算出避让速度而挪动
			Mov->SetAvoidanceEnabled(false);
			// 不再与掉落的物品（菜品 / 碟子等模拟物理物体）做物理交互
			Mov->bEnablePhysicsInteraction = false;
		}

		SetActorTickEnabled(true);
	}
	else
	{
		// 离座：恢复正常行走与避让（离场寻路依赖 MOVE_Walking）
		if (Mov)
		{
			Mov->SetMovementMode(MOVE_Walking);
			Mov->SetAvoidanceEnabled(true);
			Mov->bEnablePhysicsInteraction = true;
		}

		// 慌乱期间仍需 Tick 抖动；平时关闭避免空跑
		SetActorTickEnabled(PanicRemainingSeconds > 0.f);
	}
}

void AGuestCharacter::SetTutorialHighlight(bool bEnable, float Pulse)
{
	if (!TutorialHighlightComp) return;
	TutorialHighlightComp->SetVisibility(bEnable);
	if (!bEnable) return;
	TutorialHighlightComp->SetRelativeScale3D(FVector(1.1f, 1.1f, 0.006f) * FMath::Max(0.5f, Pulse));
	UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(TutorialHighlightComp->GetMaterial(0));
	if (!MID) MID = TutorialHighlightComp->CreateAndSetMaterialInstanceDynamic(0);
	if (MID)
	{
		MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.78f, 0.22f));
		MID->SetScalarParameterValue(TEXT("Roughness"), 0.3f);
	}
}

void AGuestCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UpdatePanicVisuals(DeltaSeconds);
	if (bFollowingDeparture)
	{
		UpdateDeparture(DeltaSeconds);
		return;
	}
	UpdateReception(DeltaSeconds);

	if (!bSeatedPinned)
	{
		return;
	}

	// 钉住目标：优先取座位当前姿态（椅子被移动时客人跟着走）；
	// 吃完转空碟流程后 SeatActor 会被清空，此时用坐下时的快照继续钉住。
	const FTransform Target = IsValid(SeatActor) ? SeatActor->GetSitTransform() : SeatedTransform;

	const bool bLocationOff = FVector::DistSquared(GetActorLocation(), Target.GetLocation())
		> FMath::Square(FMath::Max(SeatPinTolerance, 0.f));
	const bool bRotationOff = GetActorQuat().AngularDistance(Target.GetRotation())
		> FMath::DegreesToRadians(1.0);

	if (bLocationOff || bRotationOff)
	{
		// TeleportPhysics：跳过扫掠，避免校正过程又被碰撞体挤歪
		SetActorLocationAndRotation(Target.GetLocation(), Target.GetRotation(),
			false, nullptr, ETeleportType::TeleportPhysics);

		// 顺带清掉可能残留的速度，防止下一帧再被带走
		if (UCharacterMovementComponent* Mov = GetCharacterMovement())
		{
			Mov->StopMovementImmediately();
		}
	}
}

void AGuestCharacter::StartWaitFoodTimeout()
{
	for (TActorIterator<ATutorialTaskManager> It(GetWorld()); It; ++It)
	{
		if (It->IsFirstServiceTutorialActive()) return;
	}
	// 兜底：无订单系统时，等待上菜超时则离开
	// CreateWeakLambda：Actor 已销毁时回调不执行（避免在已释放的 this 上读 GuestState）
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (!IsValid(this) || IsActorBeingDestroyed())
			{
				return;
			}
			UWorld* W = GetWorld();
			if (!W)
			{
				return;
			}
			FTimerDelegate TimeoutDelegate = FTimerDelegate::CreateWeakLambda(this, [this]()
			{
				if (!IsValid(this) || IsActorBeingDestroyed())
				{
					return;
				}
				// 等待上菜 / 等待玩家接单 任一阶段超时都离场（客人没等到结果）
				if (GuestState == EGuestState::WaitingFood || GuestState == EGuestState::WaitingOrder)
				{
					StartLeaving();
				}
			});
			W->GetTimerManager().SetTimer(GuestTimerHandle, TimeoutDelegate, WaitFoodTimeout, false);
		}));
	}
}

bool AGuestCharacter::PlaceOrder()
{
	if (!bTakingTableOrder || GuestState != EGuestState::WaitingOrder || CurrentOrder) return false;
	// 失败原因统一打印（屏幕 + Output Log），便于定位点单失败。
	// 注意：这里不受 bShowDebugInfo 控制——失败属于错误信息，默认就要能被看到。
	auto LogFail = [this](const TCHAR* Reason)
	{
		const FString Msg = FString::Printf(TEXT("[Guest] 客人 %s PlaceOrder 失败：%s"), *GetName(), Reason);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 4.0f, FColor::Orange, Msg);
		}
		UE_LOG(LogTemp, Warning, TEXT("%s"), *Msg);
	};

	UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (!GI || !GI->curLevelBP)
	{
		LogFail(TEXT("GameInstance 或 curLevelBP 未就绪"));
		return false;
	}

	AOrderSystem* OS = GI->curLevelBP->orderSystem;
	if (!OS)
	{
		LogFail(TEXT("订单系统未创建（关卡蓝图未调用 InitOrderSystem）"));
		return false;
	}

	if (!OS->IsStarted)
	{
		LogFail(TEXT("订单系统未启动（IsStarted=false，需调用 StartSystem）"));
		return false;
	}

	if (!OS->CanAcceptNewOrder())
	{
		return false;
	}

	CurrentOrder = OS->RequestOrderForGuest(this);
	if (!CurrentOrder)
	{
		LogFail(TEXT("取不到订单（关卡订单配置已按顺序发完，或随机订单池为空：检查 LevelOrderConfigs 里该关卡的 Orders / 菜品表 Probabilitys）"));
		return false;
	}

	// 把订单（菜单）绑定到座位：玩家端菜到餐桌按 E 上菜时，由座位校验菜品是否与客人点的一致
	if (SeatActor)
	{
		SeatActor->BindOrder(CurrentOrder);
	}

	// 调试信息：客人点单成功（订单号 / 套餐 / 菜品 / 价格 / 等待时长 / 接单方式）
	if (bShowDebugInfo)
	{
		const FOrderData OrderData = CurrentOrder->GetOrderData();
		const TCHAR* ModeText = (OrderAcceptMode == EGuestOrderAcceptMode::AutoAccept)
			? TEXT("自动接单") : TEXT("玩家接单");

		FString FoodList;
		for (int32 i = 0; i < OrderData.FoodIDs.Num(); i++)
		{
			if (i > 0)
			{
				FoodList += TEXT(",");
			}
			FoodList += FString::FromInt(OrderData.FoodIDs[i]);
		}

		const FString Msg = FString::Printf(
			TEXT("[Guest] 客人 %s 点单 → 订单#%d 【%s】菜品[%s] 价格%d 等待%.0fs（%s）"),
			*GetName(), CurrentOrder->orderId, *CurrentOrder->GetOrderDisplayName(), *FoodList,
			CurrentOrder->GetOrderPrice(), CurrentOrder->GetOrderMaxWaitTime(), ModeText);

		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 4.0f, FColor::Yellow, Msg);
		}
		UE_LOG(LogTemp, Log, TEXT("%s"), *Msg);
	}

	// 下单成功：轻敲/盖章式确认音，和点餐提醒、上菜提示区分
	if (USoundBase* PlacedCue = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/SFX/S_OrderPlaced.S_OrderPlaced")))
	{
		UGameplayStatics::PlaySound2D(this, PlacedCue, 0.6f);
	}

	return true;
}

bool AGuestCharacter::CanAcceptOrderByPlayer() const
{
	if (OrderAcceptMode != EGuestOrderAcceptMode::NeedPlayerAccept
		|| GuestState != EGuestState::WaitingOrder || CurrentOrder)
	{
		return false;
	}

	const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	const AOrderSystem* OS = GI && GI->curLevelBP ? GI->curLevelBP->orderSystem.Get() : nullptr;
	return OS && OS->CanAcceptNewOrder();
}

bool AGuestCharacter::TakeOrderAtTable(AShootCharacter* Player)
{
	if (!IsValid(Player) || !Player->IsPlayerControlled() || !IsValid(SeatActor)
		|| SeatActor->Occupant != this || !SeatActor->InteractionSphere->IsOverlappingActor(Player)
		|| !CanAcceptOrderByPlayer() || bTakingTableOrder) return false;
	TGuardValue<bool> TakingOrder(bTakingTableOrder, true);
	return AcceptOrderByPlayer();
}

bool AGuestCharacter::AcceptOrderByPlayer()
{
	if (!CanAcceptOrderByPlayer())
	{
		return false;
	}

	// 玩家接单：此时才向订单系统下单（订单出现时机 = 接单）
	if (!PlaceOrder())
	{
		// 没有订单系统：保持兜底超时，避免客人卡死在座位上
		return false;
	}

	// 接单成功：状态从“等待接单”转入“等待上菜”，取消兜底超时，改由订单系统的等待超时驱动（见 OnOrderFailed）
	SetGuestState(EGuestState::WaitingFood);
	GetWorld()->GetTimerManager().ClearTimer(GuestTimerHandle);

	// 点单成功的调试信息已由 PlaceOrder 统一打印（含订单号与“玩家接单”标记）
	return true;
}

void AGuestCharacter::OnOrderServed(int32 OrderPrice, bool bOverReheated)
{
	bDislikedReheatedDish = bOverReheated;
	HideSeatSpeech();
	// 订单被完成（上菜成功）：清掉订单引用并开始进食
	CurrentOrder = nullptr;

	// 按结算价分级庆祝：贵菜的特效更大更久（有上限，避免刷屏）
	PendingHappyEffectScale = (OrderPrice > 0 && HappyEffectPriceRef > 0.f)
		? FMath::Clamp(static_cast<float>(OrderPrice) / HappyEffectPriceRef, 0.85f, HappyEffectMaxPriceScale)
		: 1.f;

	// 特殊客人：在 EconomySystem 完成订单的基础声誉之上，额外提升声誉
	if (!bOverReheated && GuestType == EGuestType::Special && SpecialReputationBonus > 0)
	{
		if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
		{
			if (GI->economySystem)
			{
				GI->economySystem->AddReputation(SpecialReputationBonus);
				if (bShowDebugInfo && GEngine)
				{
					GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Magenta,
						FString::Printf(TEXT("[Guest] 特殊客人 %s 额外声誉 +%d"), *GetName(), SpecialReputationBonus));
				}
			}
		}

		// 通知蓝图做金色特效 / 音效 / 飘字等
		OnSpecialGuestServed();
	}

	StartEating();
	if (bOverReheated)
	{
		SeatSpeech->SetLabel(NSLOCTEXT("GuestDining", "OverReheated", "这道菜热了好几遍，口感真差……"), true);
		GetWorldTimerManager().SetTimer(SeatReplyTimer, this, &AGuestCharacter::HideSeatSpeech, 5.f);
	}
}

void AGuestCharacter::QueueSettlementFeedback(int32 Gain, int32 Tip, int32 Streak, bool bOnTime, int32 WindowBonus)
{
	PendingSettlementGain = Gain;
	PendingSettlementTip = Tip;
	PendingSettlementWindowBonus = WindowBonus;
	PendingSettlementStreak = Streak;
	bPendingSettlementOnTime = bOnTime;
	bHasPendingSettlement = true;
}

void AGuestCharacter::PlayPendingSettlementFeedback()
{
	if (!bHasPendingSettlement)
	{
		return;
	}
	bHasPendingSettlement = false;

	if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
	{
		if (GI->curLevelBP)
		{
			GI->curLevelBP->PlayOrderSettlementFeedback(
				PendingSettlementGain, PendingSettlementTip, PendingSettlementStreak,
				bPendingSettlementOnTime, GetActorLocation() + FVector(0.f, 0.f, 120.f),
				PendingSettlementWindowBonus);
		}
	}
}

void AGuestCharacter::OnOrderFailed()
{
	// 订单超时失败：清掉订单引用并离场
	CurrentOrder = nullptr;

	if (bShowDebugInfo && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 4.0f, FColor::Red,
			FString::Printf(TEXT("[Guest] %s 订单超时，离场"), *GetName()));
	}

	// 仅在仍处于等餐状态时才离场（已开始进食/已在离场则不打断）
	if (GuestState == EGuestState::WaitingFood)
	{
		StartLeaving();
	}
}

void AGuestCharacter::StartEating()
{
	if (GuestState != EGuestState::WaitingFood)
	{
		return;
	}

	SetGuestState(EGuestState::Eating);

	// 标记已用餐：离场台词据此显示“这顿饭真好吃”，而非“等太久了，不吃了”
	bHasEaten = true;

	// 设置动画状态标记，由 ShootAnimInstance 驱动进食动画
	bIsEating = true;
	bIsSitting = true;

	if (!bDislikedReheatedDish) BP_OnGuestHappy();
	if (!bDislikedReheatedDish && HappyEffectSystem && HappyNiagaraComponent && IsValid(SeatActor))
	{
		const float PriceScale = FMath::Clamp(PendingHappyEffectScale, 0.85f, HappyEffectMaxPriceScale);
		const float EffectWidth = FMath::Clamp(HappyEffectWidth * PriceScale, 20.f, 340.f);
		const float TableOffset = FMath::Max(HappyEffectTableOffset, EffectWidth * 0.5f + 20.f);
		HappyNiagaraComponent->SetAsset(HappyEffectSystem);
		HappyNiagaraComponent->SetVariableFloat(TEXT("User.EffectWidth"), EffectWidth);
		HappyNiagaraComponent->SetVariableFloat(TEXT("User.Duration"),
			FMath::Clamp(HappyEffectDuration * FMath::Clamp(PriceScale, 0.85f, 1.4f), 0.5f, 7.f));
		HappyNiagaraComponent->SetWorldLocation(SeatActor->GetPlateSocketTransform().GetLocation()
			+ FVector(0.f, 0.f, TableOffset));
		HappyNiagaraComponent->Activate(true);
	}

	// 进食结束后：方案B 把桌上菜品转为空碟占据座位，再离座
	GetWorldTimerManager().SetTimer(GuestTimerHandle, this, &AGuestCharacter::FinishEating,
		FMath::Max(8.f, EatDuration));
}

bool AGuestCharacter::CanPlayerServeDish() const
{
	return GuestState == EGuestState::WaitingFood;
}

bool AGuestCharacter::TryServeDish(AShootCharacter* Player, AItemActor* Dish)
{
	if (!Player || !Dish || GuestState != EGuestState::WaitingFood)
	{
		return false;
	}

	if (Dish->bNeedsReheating)
	{
		RequestReheating();
		return false;
	}
	// 订单系统未就绪：无法完成订单
	UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	AOrderSystem* OS = (GI && GI->curLevelBP) ? GI->curLevelBP->orderSystem : nullptr;
	if (!OS || !OS->IsStarted)
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Red, TEXT("[上菜] 订单系统未就绪，无法上菜"));
		}
		return false;
	}

	// 组装菜品 ID（优先用碟子里的真实菜品，退回单个 MenuFoodID）
	TArray<int> FoodIDs = Dish->FoodIdArray;
	if (FoodIDs.Num() == 0 && Dish->GetMenuFoodID() >= 0)
	{
		FoodIDs.Add(Dish->GetMenuFoodID());
	}

	// 仅完成“本客人”的订单（针对性上菜，而非最紧急的任意客人）
	if (!Dish->TryPrepareServingPlate()) return false;
	const bool bServed = OS->PushFoodsForGuest(FoodIDs, this, Dish->GetIngredientQuality() == EIngredientQuality::Premium, Dish->IsOverReheated());
	if (!bServed)
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Red,
				TEXT("[上菜] 该客人没有匹配此菜的订单（可能菜不对）"));
		}
		return false;
	}

	// 把手上的菜从手部插槽取下，摆到餐桌的碟子挂点上（挂点位置由 ChairSeat 蓝图里的 PlateSocket 调整）
	Dish->DeAttachMeshToSocket();
	ShopGrowth::RecordHandoff(Player, Dish);
	if (SeatActor && SeatActor->PlacePlateOnSocket(Dish))
	{
		// 已吸附到挂点（内部已停用拾取/腐烂/碰撞）
	}
	else
	{
		Dish->SetActorLocation(GetActorLocation() + FVector(0.f, 0.f, 30.f));
		Dish->ClearPremiumDishFeedback();
	}

	// 桌上成品：不可被普通拾取、不会腐烂消失、停留在桌上
	Dish->bPickable = false;
	Dish->bEnableDecay = false;
	Dish->SetItemState(EItemState::EIS_Idle);
	// 关闭普通拾取球，避免桌上的菜被当作可捡物；回收球(CollectSphere)仅在成为空碟后启用
	if (Dish->Sphere)
	{
		Dish->Sphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Dish->Sphere->SetGenerateOverlapEvents(false);
	}

	// 记录桌上这道菜（进食结束后转为空碟）
	PlateOnTable = Dish;

	// 订单已在上菜时结算：座位上的菜单绑定同步清掉（避免座位残留旧订单）
	if (SeatActor)
	{
		SeatActor->ClearOrder();
	}

	// 玩家清空手持状态（剩余手持复位由调用方在 E 分发里处理）
	Player->SetPickingItem(nullptr);

	if (bShowDebugInfo && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Green,
			FString::Printf(TEXT("[上菜] 已把菜品端给客人 %s，开始进食"), *GetName()));
	}
	return true;
}

void AGuestCharacter::FinishEating()
{
	if (GuestState != EGuestState::Eating) return;
	// 两种玩法在此分叉：
	//   - 留空碟（bUseDirtyPlateFlow）：把桌上的成品变成空碟留在挂点；客人离座但座位不释放，
	//     直到玩家按 E 收走空碟（PickUpByPlayer → ChairSeat::ClearDirtyPlate）才真正释放。
	//   - 不留空碟（关）：桌面直接清空（销毁成品），客人离座并立即释放座位，没有收碟环节。
	const bool bUseDirty = (bUseDirtyPlateFlow || HasUnpaidBill()) && SeatActor && PlateOnTable && PlateOnTable->IsValidLowLevel();
	if (bUseDirty)
	{
		SeatActor->SetDirtyPlate(PlateOnTable);
		SeatActor = nullptr; // 离座时不释放座位（改由玩家收走空碟触发）
	}
	else if (PlateOnTable && PlateOnTable->IsValidLowLevel())
	{
		PlateOnTable->Destroy();
	}

	PlateOnTable = nullptr;

	if (!HasUnpaidBill())
	{
		PlayPendingSettlementFeedback();
		StartLeaving();
		return;
	}

	SetSeatedPinned(false);
	ReleaseSeatIfOccupied();
	bIsEating = false;
	bIsSitting = false;
	CheckoutArrivalTime = GetWorld()->GetTimeSeconds();
	CheckoutMoveTarget = FVector::ZeroVector; // 新一轮收银寻路，强制首次发起 MoveTo
	SetGuestState(EGuestState::WalkingToCashier);
	UpdateCheckoutQueue();
	GetWorldTimerManager().SetTimer(GuestTimerHandle, this, &AGuestCharacter::UpdateCheckoutQueue, 0.4f, true);
}

bool AGuestCharacter::OpenTableBill(const UOrderHandle* Order, int32 Streak)
{
	if (TableBill) return true;
	double BestDistance = TNumericLimits<double>::Max();
	// 首选：场景里实际摆放的收银台 Actor（ACashRegister 或其蓝图子类，如 BP_CashRegister），取离客人最近的。
	for (TActorIterator<ACashRegister> It(GetWorld()); It; ++It)
	{
		const double Distance = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			CashRegister = *It;
		}
	}
	// 兜底：场景没打 Tag 的旧关卡，仍按收银机网格名 SM_CashRegister 匹配。
	if (!CashRegister.IsValid())
	{
		for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
		{
			const UStaticMesh* RegisterMesh = It->GetStaticMeshComponent()->GetStaticMesh();
			if (!RegisterMesh || RegisterMesh->GetFName() != TEXT("SM_CashRegister")) continue;
			const double Distance = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				CashRegister = *It;
			}
		}
	}
	if (!CashRegister.IsValid()) return false;
	TableBill = Order;
	BillStreak = Streak;
	return true;
}

void AGuestCharacter::UpdateCheckoutQueue()
{
	AActor* Register = CashRegister.Get();
	auto* AI = Cast<AGuestAIController>(GetController());
	if (!TableBill || !Register || !AI) return;

	// Ahead 只用于把排队站位错开，不再作为"能否结账"的门槛。
	// 旧版只有 Ahead==0 才能进 WaitingToPay：多个客人同帧到达时会互相把对方挤到队尾，结果谁都结不了账。
	int32 Ahead = 0;
	for (TActorIterator<AGuestCharacter> It(GetWorld()); It; ++It)
	{
		if (It->CashRegister != CashRegister || !It->HasUnpaidBill()
			|| (It->GuestState != EGuestState::WalkingToCashier && It->GuestState != EGuestState::WaitingToPay)) continue;
		if (It->CheckoutArrivalTime < CheckoutArrivalTime ||
			(It->CheckoutArrivalTime == CheckoutArrivalTime && It->GetUniqueID() < GetUniqueID())) ++Ahead;
	}

	const FVector RegisterLoc = Register->GetActorLocation();
	FVector Target = RegisterLoc + Register->GetActorRightVector() * (100.f + Ahead * 130.f);
	UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	FNavLocation Projected;
	if (Nav && Nav->ProjectPointToNavigation(Target, Projected, FVector(200.f, 200.f, 300.f)))
	{
		Target = Projected.Location;
	}

	const float DistToTarget = FVector::Dist2D(GetActorLocation(), Target);
	const float DistToRegister = FVector::Dist2D(GetActorLocation(), RegisterLoc);
	const bool bPathMoving = AI->GetMoveStatus() == EPathFollowingStatus::Moving;
	// 已经在柜台附近等待的客人不再被后续排队位置变化拽着重新寻路
	const bool bSettledAtCounter = GuestState == EGuestState::WaitingToPay && DistToRegister < 240.f;
	// 到达判定放宽：路径结束但人已经在柜台跟前（被柜台或别的客人挡住）也算到
	const bool bArrived = DistToTarget < 90.f || bSettledAtCounter
		|| (!bPathMoving && DistToRegister < 240.f);

	if (bArrived)
	{
		AI->StopMovement();
		SetActorRotation(FRotator(0.f, (RegisterLoc - GetActorLocation()).Rotation().Yaw, 0.f));
	}
	else
	{
		// 只在目标变化或当前没有有效路径时重新寻路。
		// 旧版每 0.4s 无条件 MoveToLocation，会不断重置路径，客人可能永远走不到收银台。
		const bool bTargetChanged = FVector::Dist2D(Target, CheckoutMoveTarget) > 30.f;
		if (bTargetChanged || !bPathMoving)
		{
			EPathFollowingRequestResult::Type Result = AI->MoveToLocation(Target, 40.f, false, true, true);
			if (Result == EPathFollowingRequestResult::Failed)
			{
				// 排队点导航不可达：退回收银台中心（投影到 NavMesh）再试一次
				FNavLocation Fallback;
				FVector FallbackLoc = RegisterLoc;
				if (Nav && Nav->ProjectPointToNavigation(RegisterLoc, Fallback, FVector(250.f, 250.f, 350.f)))
				{
					FallbackLoc = Fallback.Location;
				}
				AI->MoveToLocation(FallbackLoc, 70.f, false, true, true);
				Target = FallbackLoc;
			}
			CheckoutMoveTarget = Target;
		}
	}

	// 兜底：太久没走到也允许玩家收钱，避免账单一直挂着导致打烊卡死。
	// GetCashierForPlayer 判定的是玩家离收银台的距离，并不要求客人精确站在某个点上。
	const bool bTimedOut = GetWorld()->GetTimeSeconds() - CheckoutArrivalTime > 30.f;
	if (bArrived || bTimedOut)
	{
		AI->StopMovement();
		if (GuestState != EGuestState::WaitingToPay)
		{
			SetGuestState(EGuestState::WaitingToPay);
			// 客人到柜台的提醒音：与门口门铃分开，避免混淆
			if (USoundBase* CheckoutCue = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/SFX/S_CheckoutReady.S_CheckoutReady")))
			{
				UGameplayStatics::PlaySound2D(this, CheckoutCue, 0.55f);
			}
		}
	}
}

AActor* AGuestCharacter::GetCashierForPlayer(const AShootCharacter* Player) const
{
	AActor* Register = CashRegister.Get();
	if (GuestState != EGuestState::WaitingToPay || !HasUnpaidBill() || !Register || !Player || !Player->IsPlayerControlled())
		return nullptr;
	return FVector::DistSquared(Player->GetActorLocation(), Register->GetActorLocation()) <= FMath::Square(190.f)
		? Register : nullptr;
}

bool AGuestCharacter::CollectTableBill(AShootCharacter* Player)
{
	auto* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (!GetCashierForPlayer(Player) || !GI || !IsValid(GI->curLevelBP)) return false;
	const UOrderHandle* Bill = TableBill;
	TableBill = nullptr;
	GI->curLevelBP->SettleTableOrder(Bill, Bill->OrderData, BillStreak);
	ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::CollectBill, -1, this);
	PlayPendingSettlementFeedback();
	StartLeaving();
	return true;
}

void AGuestCharacter::GiveUpAndLeave()
{
	// AI 已确认无法寻路到座位：为避免客人卡在原地，直接走离场流程。
	// StartLeaving 内部会先释放已占用的座位；若配置了离场点则走出场后销毁，
	// 未配置离场点则立即销毁。
	if (bShowDebugInfo)
	{
		UE_LOG(LogTemp, Warning, TEXT("[GuestCharacter] %s 因无法寻路到座位，放弃并离场"), *GetName());
	}
	StartLeaving();
}

void AGuestCharacter::ScareAway()
{
	// 突发事件（老鼠等）把客人吓走：与主动离场同样的流程——取消未完成订单、释放座位、通知管理器
	if (GuestState == EGuestState::Leaving)
	{
		return;
	}

	if (bShowDebugInfo)
	{
		UE_LOG(LogTemp, Warning, TEXT("[GuestCharacter] %s 被突发事件吓走，离场并取消未完成订单"), *GetName());
	}
	StartLeaving();
}

void AGuestCharacter::Panic(float Seconds)
{
	if (Seconds <= 0.f || GuestState == EGuestState::Dead)
	{
		return;
	}

	const bool bWasPanicking = PanicRemainingSeconds > 0.f;
	PanicRemainingSeconds = FMath::Max(PanicRemainingSeconds, Seconds);
	SetActorTickEnabled(true);

	if (!bWasPanicking)
	{
		PanicElapsedSeconds = 0.f;
		BP_OnGuestPanicked();
	}
}

void AGuestCharacter::StopPanic()
{
	PanicRemainingSeconds = 0.f;
	PanicElapsedSeconds = 0.f;

	if (bPanicBaseMeshCaptured)
	{
		if (USkeletalMeshComponent* MeshComp = GetMesh())
		{
			MeshComp->SetRelativeRotation(PanicBaseMeshRotation);
		}
	}

	if (!bSeatedPinned)
	{
		SetActorTickEnabled(bFollowingDeparture || GuestState == EGuestState::AwaitingHost || GuestState == EGuestState::FollowingHost || GuestState == EGuestState::ReadingMenu || GuestState == EGuestState::PullingChair);
	}
}

void AGuestCharacter::UpdatePanicVisuals(float DeltaSeconds)
{
	if (PanicRemainingSeconds <= 0.f)
	{
		return;
	}

	PanicRemainingSeconds -= DeltaSeconds;
	PanicElapsedSeconds += DeltaSeconds;

	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		if (!bPanicBaseMeshCaptured)
		{
			PanicBaseMeshRotation = MeshComp->GetRelativeRotation();
			bPanicBaseMeshCaptured = true;
		}
		// 原地小幅抖动：坐着的客人也会“被吓一跳”，走动中的客人不影响寻路
		const float Shake = FMath::Sin(PanicElapsedSeconds * 24.f) * PanicShakeDegrees;
		MeshComp->SetRelativeRotation(PanicBaseMeshRotation + FRotator(Shake * 0.4f, Shake, Shake * 0.3f));
	}

	if (PanicRemainingSeconds <= 0.f)
	{
		StopPanic();
	}
}

void AGuestCharacter::ApplySatisfactionPenalty(float WaitPenaltySeconds)
{
	if (GuestState == EGuestState::Leaving || GuestState == EGuestState::Dead)
	{
		return;
	}

	// 等餐时受卫生影响，既消耗耐心，也会影响这一桌的小费。
	if (CurrentOrder && WaitPenaltySeconds > 0.f)
	{
		CurrentOrder->waitTime += WaitPenaltySeconds;
		if (GuestState == EGuestState::WaitingFood)
		{
			Satisfaction = FMath::Max(0.5f, Satisfaction - 0.1f);
		}
	}

	BP_OnSatisfactionDropped(WaitPenaltySeconds);
}

void AGuestCharacter::ReactToSlip(float FallSeconds)
{
	if (GuestState == EGuestState::Leaving || GuestState == EGuestState::Dead)
	{
		return;
	}

	// 同一客人摔倒后短时间不再判定，避免在垃圾上反复“摔倒”
	SlipImmuneUntilWorldTime = GetWorld() ? GetWorld()->GetTimeSeconds() + 8.f : 8.f;

	BP_OnGuestSlipped();
	Panic(FMath::Max(0.5f, FallSeconds));
}

bool AGuestCharacter::CanSlip() const
{
	// 只让正在走动 / 排队的人摔：坐着吃饭的客人不会“踩到”脚下垃圾
	if (GuestState != EGuestState::WalkingIn && GuestState != EGuestState::Waiting)
	{
		return false;
	}
	if (GetWorld() && GetWorld()->GetTimeSeconds() < SlipImmuneUntilWorldTime)
	{
		return false;
	}
	return true;
}

void AGuestCharacter::StartLeaving()
{
	if (HasUnpaidBill()) return;
	// 被吓走 / 超时等提前离场（没吃完）时，本单的结算反馈不再补播，避免“跑掉的客人还掉金币”
	bHasPendingSettlement = false;

	// 离座：先解除“钉住座位”（恢复行走与避让，否则后面的离场寻路会因为 MOVE_None 走不动）
	SetSeatedPinned(false);

	// 排队 / 等餐 / 离场兜底计时器（若在等待中被触发离场）先清掉
	GetWorld()->GetTimerManager().ClearTimer(QueueTimerHandle);
	GetWorld()->GetTimerManager().ClearTimer(GuestTimerHandle);
	GetWorld()->GetTimerManager().ClearTimer(LeaveTimeoutTimerHandle);

	// 若还挂着未完成的订单，通知订单系统取消，避免遗留“幽灵订单”占用订单位
	if (CurrentOrder)
	{
		if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
		{
			if (GI->curLevelBP && GI->curLevelBP->orderSystem)
			{
				GI->curLevelBP->orderSystem->CancelOrderForGuest(this);
			}
		}
		CurrentOrder = nullptr;
	}

	// 记录是否真的释放了座位：只有释放了才通知管理器去提升排队客人
	const bool bHadSeat = (SeatActor != nullptr);
	if (SeatActor)
	{
		SeatActor->Release();
		SeatActor = nullptr;
	}

	SetGuestState(EGuestState::Leaving);

	// 设置动画状态标记，由 ShootAnimInstance 驱动离开动画
	bIsLeaving = true;
	bIsSitting = false;
	bIsEating = false;

	// 座位空出：通知管理器让队首客人来占座
	if (bHadSeat && Manager)
	{
		Manager->OnSeatFreed();
	}

	if (IsValid(Manager) && Manager->GetDepartureRoute())
	{
		if (auto* AI = Cast<AGuestAIController>(GetController())) AI->StopWander();
		bFollowingDeparture = true;
		RouteDistance = 0.f;
		RouteStalledTime = 0.f;
		BestWaypointDistance = BIG_NUMBER;
		MovementCheck = 0.f;
		SetActorTickEnabled(true);
		return;
	}

	if (LeaveLocation.IsNearlyZero())
	{
		// 未配置离场点，直接销毁
		if (bShowDebugInfo)
		{
			UE_LOG(LogTemp, Warning, TEXT("[GuestCharacter] %s 未配置离场点(LeaveLocation)，直接销毁（GuestManager 的 LeaveLocation 未设置）"), *GetName());
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Yellow,
					FString::Printf(TEXT("[Guest] %s 无离场点，直接销毁"), *GetName()));
			}
		}
		// 先从管理器反注册（否则打烊收尾检测收不到"客人已离场"通知，会一直等下去）
		if (Manager)
		{
			Manager->UnregisterGuest(this);
		}
		SetGuestState(EGuestState::Dead);
		Destroy();
		return;
	}

	if (AGuestAIController* AIC = Cast<AGuestAIController>(GetController()))
	{
		AIC->MoveToSeatLocation(LeaveLocation, this);
	}

	// 离场兜底：若离场点导航不可达导致永远走不到（轮询距离 < 80 不触发），
	// 超时后强制销毁，避免客人永久残留场景。正常到达会先清掉本定时器。
	// 一律用 CreateWeakLambda 绑定：Actor 在计时期间被销毁（打烊清场 / GC）时回调不会执行，
	// 避免在已释放的 this 上执行 OnReachLeavePoint 造成空指针崩溃。
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (!IsValid(this) || IsActorBeingDestroyed())
			{
				return;
			}
			UWorld* W = GetWorld();
			if (!W)
			{
				return;
			}
			FTimerDelegate LeaveDelegate = FTimerDelegate::CreateWeakLambda(this, [this]()
			{
				if (!IsValid(this) || IsActorBeingDestroyed() || GuestState == EGuestState::Dead)
				{
					return;
				}
				OnReachLeavePoint();
			});
			W->GetTimerManager().SetTimer(LeaveTimeoutTimerHandle, LeaveDelegate, 10.0f, false);
		}));
	}
}

void AGuestCharacter::OnReachLeavePoint()
{
	// 走到离场点 / 离场兜底超时都会进这里，两者可能同时到达；
	// 若 Actor 已进入销毁流程，不要再碰状态与蓝图事件（否则 ProcessEvent 访问已释放对象）
	if (!IsValid(this) || IsActorBeingDestroyed() || GuestState == EGuestState::Dead)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 取消离场兜底计时器（正常到达时本函数先被调用，避免重复销毁）
	World->GetTimerManager().ClearTimer(LeaveTimeoutTimerHandle);

	// 销毁前先从管理器反注册，避免列表残留
	if (Manager)
	{
		Manager->UnregisterGuest(this);
	}
	SetGuestState(EGuestState::Dead);
	Destroy();
}
