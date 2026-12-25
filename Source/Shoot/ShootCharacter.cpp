 // Copyright Epic Games, Inc. All Rights Reserved.

#include "ShootCharacter.h"
#include "Game/TutorialTaskManager.h"
#include "Engine/LocalPlayer.h"
#include "UI/CheckoutHintWidget.h"
#include "UI/CharacterActionHint.h"
#include "CommonInputSubsystem.h"
#include "UI/PlayerMenuWidget.h"
#include "UI/ShopScreenWidget.h"
#include "UI/ShopWidget.h"
#include "Machine/CookingMachine.h"
#include "Machine/ServingCounter.h"
#include "Machine/AttractCounter.h"
#include "Machine/Dishwasher.h"
#include "Machine/ResearchStove.h"
#include "NPC/ChairSeat.h"
#include "Game/OrderSystem.h"
#include "NPC/GuestCharacter.h"   // IsValid(Seat->Occupant) 需要完整类型
#include "Dialogue/DialogueComponent.h"
#include "Item/Plant.h"
#include "Item/ChoppableTree.h"
#include "Item/ClearableRock.h"
#include "Environment/KitchenGladeRegion.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/OverlapResult.h"
#include "Item/ItemActor.h"
#include "Item/Weapon.h"
#include "Item/FoodSpawner.h"
#include "Item/Dish.h"
#include "Item/Desk.h"
#include "Item/FoodSpawnOther.h"
#include "Item/OutdoorBasket.h"
#include "Item/PlateCollectionTray.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/Controller.h"
#include "Camera/CameraAreaVolume.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "UObject/ConstructorHelpers.h"
#include "Shoot.h"
#include "Animation/AnimMontage.h"
#include "Animation/ShootAnimInstance.h"
#include "Components/PostProcessComponent.h"
#include "UnrealClient.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Game/BaseGameInstance.h"
#include "Game/BaseLevelBP.h"
#include "Machine/StorageWarehouse.h"
#include "Machine/Microwave.h"
#include "Game/ShopGrowth.h"
#include "Game/BusinessSimulation.h"
#include "Game/BusinessTime.h"
#include "UI/KitchenFridgeWidget.h"
#include "UI/SpawnerIngredientWidget.h"
#include "Event/PestActor.h"
#include "Dining/DiningMessActor.h"
#include "Environment/FireflyAreaVolume.h"
#include "Environment/PowerConnectionPoint.h"
#include "Environment/PowerRoutingComponent.h"
#include "UI/HUDWidget.h"
#include "UI/InteractionPromptWidget.h"
#include "UI/DiscoveryToastWidget.h"
#include "UI/RecipeBookWidget.h"
#include "UI/ShopGrowthWidget.h"
#include "Blueprint/UserWidget.h"
#include "Components/WidgetComponent.h"
#include "Components/MeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/PlayerController.h"
#include "Machine/GateCounter.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/GameplayStaticsTypes.h"
#include "Blueprint/AIBlueprintHelperLibrary.h"
#include "Data/ItemActorInfo.h"
#include "Interaction/InteractionConfig.h"
#include "Game/FoodSystem.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SLeafWidget.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "DrawDebugHelpers.h"
#include "EngineUtils.h"


void AShootCharacter::PlayPickMontage(FName SelectionName)
{
	// 手持物品（EAS_Picking）时也允许播放：DoPick 先置 EAS_Picking 再播动画，
	// 旧逻辑只放行 EAS_Unoccupied 会导致拾取动画永远不播
	if (CharacterActionState == ECharacterActionState::EAS_Unoccupied
		|| CharacterActionState == ECharacterActionState::EAS_Picking)
	{
		UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
		if (AnimInstance && PickMontage)
		{
			AnimInstance->Montage_Play(PickMontage);
			AnimInstance->Montage_JumpToSection(SelectionName,PickMontage);
			AnimInstance->Montage_SetNextSection(SelectionName, NAME_None, PickMontage);
		}
	}
}

bool AShootCharacter::PlayGatheringMontage()
{
	// 手持物品时也允许采集动画（旧逻辑导致拿着东西采瞬间完成、无动画）
	if (CharacterActionState == ECharacterActionState::EAS_Unoccupied
		|| CharacterActionState == ECharacterActionState::EAS_Picking)
	{
		UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
		if (AnimInstance && GatheringMontage)
		{
			AnimInstance->Montage_Play(GatheringMontage);
			AnimInstance->OnPlayMontageNotifyBegin.AddUniqueDynamic(this, &AShootCharacter::OnInteractMontageNotify);
			bInteractCancelArmed = true;
			return true;
		}
	}
	return false;
}

bool AShootCharacter::PlayWateringMontage()
{
	// 手持物品时也允许浇水动画（旧逻辑导致拿着东西浇水瞬间完成、无动画）
	if (CharacterActionState == ECharacterActionState::EAS_Unoccupied
		|| CharacterActionState == ECharacterActionState::EAS_Picking)
	{
		UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
		if (AnimInstance && WateringMontage)
		{
			AnimInstance->Montage_Play(WateringMontage);
			AnimInstance->OnPlayMontageNotifyBegin.AddUniqueDynamic(this, &AShootCharacter::OnInteractMontageNotify);
			bInteractCancelArmed = true;
			return true;
		}
	}
	return false;
}

void AShootCharacter::GatheringMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	// 旧实例混出结束时新一轮采集可能已开始，不能清掉新一轮的待结算目标
	if (Montage && AnimInstance && AnimInstance->Montage_IsPlaying(GatheringMontage))
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(GatheringDoneTimerHandle);

	// 正常路径已在 InteractCommit 结算；这里只兜底没配 Notify 的蒙太奇，被打断则作废
	if (!bInterrupted && PendingGatherPlant && IsValid(PendingGatherPlant))
	{
		PendingGatherPlant->HarvestForCharacter(this);
	}
	PendingGatherPlant = nullptr;
	bHasInteractFaceRotation = false;

	// 蒙太奇若被误配为“循环”，此处强制停止，避免角色一直停留在采集动画
	if (AnimInstance)
	{
		AnimInstance->Montage_Stop(0.25f, GatheringMontage);
	}
}

void AShootCharacter::WateringMontageEnded(UAnimMontage* Montage, bool bInterrupted)
{
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (Montage && AnimInstance && AnimInstance->Montage_IsPlaying(WateringMontage))
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(WateringDoneTimerHandle);

	if (!bInterrupted && PendingWaterPlant && IsValid(PendingWaterPlant))
	{
		PendingWaterPlant->Water();
		PendingWaterPlant->SetWaterHintSuppressed(true); // 浇完后取消高亮（植株变干或离开范围后恢复）
	}
	PendingWaterPlant = nullptr;
	bHasInteractFaceRotation = false;

	if (AnimInstance)
	{
		AnimInstance->Montage_Stop(0.25f, WateringMontage);
	}
}

void AShootCharacter::OnInteractMontageNotify(FName NotifyName, const FBranchingPointNotifyPayload& Payload)
{
	if (NotifyName != InteractCommitNotifyName)
	{
		return;
	}

	if (Payload.SequenceAsset == GatheringMontage && PendingGatherPlant)
	{
		APlant* Plant = PendingGatherPlant;
		PendingGatherPlant = nullptr;
		if (IsValid(Plant))
		{
			Plant->HarvestForCharacter(this);
		}
	}
	else if (Payload.SequenceAsset == WateringMontage && PendingWaterPlant)
	{
		APlant* Plant = PendingWaterPlant;
		PendingWaterPlant = nullptr;
		if (IsValid(Plant))
		{
			Plant->Water();
			Plant->SetWaterHintSuppressed(true);
		}
	}
}

bool AShootCharacter::IsMoveLockedByInteraction()
{
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	return AnimInstance
		&& ((PickMontage && AnimInstance->Montage_IsPlaying(PickMontage))
			|| (PutDownMontage && AnimInstance->Montage_IsPlaying(PutDownMontage)));
}

bool AShootCharacter::IsCancelableInteractionPlaying()
{
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	return AnimInstance
		&& ((GatheringMontage && AnimInstance->Montage_IsPlaying(GatheringMontage))
			|| (WateringMontage && AnimInstance->Montage_IsPlaying(WateringMontage)));
}

void AShootCharacter::CancelInteractionByMovement()
{
	// 生效帧之前打断：先清掉待结算目标，结束回调就不会收获/补水；生效帧之后这里只是砍掉后摇
	PendingGatherPlant = nullptr;
	PendingWaterPlant = nullptr;
	GetWorldTimerManager().ClearTimer(GatheringDoneTimerHandle);
	GetWorldTimerManager().ClearTimer(WateringDoneTimerHandle);
	bHasInteractFaceRotation = false;

	if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
	{
		if (GatheringMontage && AnimInstance->Montage_IsPlaying(GatheringMontage))
		{
			AnimInstance->Montage_Stop(InteractCancelBlendOutTime, GatheringMontage);
		}
		if (WateringMontage && AnimInstance->Montage_IsPlaying(WateringMontage))
		{
			AnimInstance->Montage_Stop(InteractCancelBlendOutTime, WateringMontage);
		}
	}
}

void AShootCharacter::BeginPlantInteraction()
{
	bInteractCancelArmed = GFrameCounter > LastMoveInputFrame + 1;
	GetCharacterMovement()->StopMovementImmediately();
}

 bool AShootCharacter::CanAttack()
{
	return CharacterActionState == ECharacterActionState::EAS_Unoccupied &&
			CharacterState != ECharacterState::ECS_Holding &&
			CharacterState != ECharacterState::ECS_Repairing ;
}

bool AShootCharacter::IsHolding()
{
	return CharacterState == ECharacterState::ECS_Holding;
}

 bool AShootCharacter::CanPick()
 {
 	if(OverlappingItem == nullptr)
 	{
 		return false;
 	}
	if (Cast<ADesk>(OverlappingItem) || Cast<AFoodSpawner>(OverlappingItem))
	{
		return false;
	}
	return true;
 }

bool AShootCharacter::IsSpawner()
{
	// 生成箱现已抽取为独立的 AFoodSpawner 类：直接按类型判断（取代原 EIT_Spawn 枚举分支）
	return Cast<AFoodSpawner>(OverlappingItem) != nullptr;
}

 bool AShootCharacter::IsSpawnOther()
 {
 	//GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::White, FString::Printf(TEXT("切好菜了，生成一个对应切换的item %d"),CookingMachine->FoodActors.Num()));
 	for (int32 i = 0; i < CookingMachine->FoodActors.Num(); i++)
 	{
		AItemActor* CurrentActor = CookingMachine->FoodActors[i];
		if (Cast<AFoodSpawnOther>(CurrentActor))//切菜生成物（原 EIT_SpawnOther）
		{
			return true;
		}
 	}
 	return false;
 }

 bool AShootCharacter::NeedDropDown()
 {
	return PickingItem != nullptr && !Cast<APlateCollectionTray>(PickingItem);
 }

 bool AShootCharacter::CanThrowToMachine()
 {
	if ((PickingItem && PickingItem->bNeedsReheating) || Cast<APlateCollectionTray>(PickingItem))
	{
		return false;
	}
	return CharacterState == ECharacterState::ECS_Holding && CookingMachine!= nullptr &&
			CharacterState != ECharacterState::ECS_Repairing &&
				Cast<ADish>(PickingItem) == nullptr;//碟子不能丢进机器
}

bool AShootCharacter::NeedRepairMachine()
 {
	return CharacterState == ECharacterState::ECS_Idle && CookingMachine!= nullptr && CookingMachine->OnFire;
 }

 bool AShootCharacter::IsRepairing()
 {
	return CharacterState == ECharacterState::ECS_Repairing;
 }

 bool AShootCharacter::MachineCookFinished()
 {
 // 	if (PickingItem == nullptr || PickingItem->ItemType != EItemType::EIT_Dish)
 // 	{
 // 		return false;	
 // 	}
	// return CharacterState == ECharacterState::ECS_Holding && CookingMachine!= nullptr && CookingMachine->IsFinish;

 	//快速验证
	return CookingMachine != nullptr && CookingMachine->IsFinish && !CookingMachine->IsWaitingForPlate();
 }

 bool AShootCharacter::CanGiveDishToGuest()
 {
 	if (PickingItem == nullptr || OverlappingItem == nullptr || CharacterState != ECharacterState::ECS_Holding)
 	{
 		return false;	
 	}
 	if (PickingItem->FoodIdArray.Num()==0)
 	{
 		return false;	 	}
	if (Cast<ADesk>(OverlappingItem) == nullptr)//上菜目标必须是 Desk（上菜台）
	{
		return false;	
	}
	return true;
}

 AShootCharacter::AShootCharacter()
{
	CreateDefaultSubobject<UPowerRoutingComponent>(TEXT("PowerRouting"));
	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.0f);
		
	// Don't rotate when the controller rotates. Let that just affect the camera.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	// Configure character movement
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, WalkRotationRate, 0.0f);

	// Note: For faster iteration times these variables, and many more, can be tweaked in the Character Blueprint
	// instead of recompiling to adjust them
	// 手感调参：快起快落（马里奥式跳跃），更高加速让起步跟手，冲刺提速见 RushStart/RushEnd
	GetCharacterMovement()->JumpZVelocity = 700.f;
	GetCharacterMovement()->AirControl = 0.5f;
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->MaxAcceleration = WalkAcceleration;
	GetCharacterMovement()->GravityScale = 2.0f;
	GetCharacterMovement()->MinAnalogWalkSpeed = 20.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2000.f;
	GetCharacterMovement()->BrakingDecelerationFalling = 1500.0f;

	// Create a camera boom (pulls in towards the player if there is a collision)
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = bUseTopDownCamera ? TopDownArmLength : ThirdPersonArmLength;
	// 俯视模式下相机朝向由 Tick 里的世界旋转驱动，不跟随 Pawn 旋转
	CameraBoom->bUsePawnControlRotation = !bUseTopDownCamera;
	CameraBoom->SetUsingAbsoluteRotation(bUseTopDownCamera);
	CameraBoom->ProbeChannel = ECC_GameTraceChannel4;
	CameraBoom->bDoCollisionTest = true;
	// 相机延迟跟随：保留一点缓冲吸收台阶/落地的上下颠簸，
	// 但 LagSpeed 固定不变、并限制最大滞后距离，避免加速/急停时镜头前后抽动
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = CameraLagSpeed;
	CameraBoom->CameraLagMaxDistance = CameraLagMaxDistance;
	// 旋转不做滞后：鼠标转视角必须即时响应
	CameraBoom->bEnableCameraRotationLag = false;

	// Create a follow camera
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;
	TargetFOV = FollowCamera->FieldOfView; // 冲刺 FOV 插值的基准

	// 冲刺 Input Action 直接在 C++ 里加载，免去每个角色蓝图手动赋值
	static ConstructorHelpers::FObjectFinder<UInputAction> RushActionFinder(TEXT("/Game/Input/Actions/IA_Rush"));
	if (RushActionFinder.Succeeded())
	{
		RushAction = RushActionFinder.Object;
	}

	// 统一界面(Tab) Input Action：默认复用 IA_OpenInventory（原背包入口已废弃，键位在 IMC_Default 里改成 Tab 即可）
	// 与 Pick 一样走 Enhanced Input，蓝图里也可以覆盖这个属性
	static ConstructorHelpers::FObjectFinder<UInputAction> ToggleMenuActionFinder(TEXT("/Game/Input/Actions/IA_OpenInventory"));
	if (ToggleMenuActionFinder.Succeeded())
	{
		ToggleMenuAction = ToggleMenuActionFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> HarvestEffectFinder(TEXT("/Game/VFX/Pick/NS_Harvest"));
	HarvestEffect = HarvestEffectFinder.Object;

	TossHint = CreateDefaultSubobject<UWidgetComponent>(TEXT("PotTossHint"));
	TossHint->SetupAttachment(RootComponent);
	TossHint->SetWidgetSpace(EWidgetSpace::Screen);
	TossHint->SetWidgetClass(UInteractionPromptWidget::StaticClass());
	TossHint->SetDrawAtDesiredSize(true);
	TossHint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TossHint->SetGenerateOverlapEvents(false);
	TossHint->SetVisibility(false);

	TossPreview = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("PotTossPreview"));
	TossPreview->SetupAttachment(RootComponent);
	TossPreview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TossPreview->SetGenerateOverlapEvents(false);
	TossPreview->SetCanEverAffectNavigation(false);
	TossPreview->SetCastShadow(false);
	TossPreview->SetOnlyOwnerSee(true);
	TossPreview->SetVisibility(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PreviewSphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> PreviewGlow(TEXT("/Game/_Demo/Material/M_PotTossFresnel.M_PotTossFresnel"));
	TossPreview->SetStaticMesh(PreviewSphere.Object);
	TossPreview->SetMaterial(0, PreviewGlow.Object);



 	RetargetMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("RetargetMesh"));
 	RetargetMesh->SetupAttachment(GetMesh());

	ChoppingAxeClass = TSoftClassPtr<AWeapon>(FSoftObjectPath(TEXT("/Game/_Demo/PCG/Chopping/BP_ChoppingAxe.BP_ChoppingAxe_C")));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> HelmetMesh(TEXT("/Game/CropCharacters/Meshes/Hats/SKM_Woodcutter.SKM_Woodcutter"));
	ChoppingHelmetMesh = HelmetMesh.Object;
	ChoppingHelmet = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ChoppingHelmet"));
	ChoppingHelmet->SetupAttachment(RetargetMesh, ChoppingHelmetSocket);
	ChoppingHelmet->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ChoppingHelmet->SetGenerateOverlapEvents(false);
	ChoppingHelmet->SetCanEverAffectNavigation(false);
	ChoppingHelmet->SetVisibility(false);
}

// ======================= 植被名牌（靠近植被时显示名称 + 引线） =======================
// 名牌只是“跟着世界坐标走的文字 + 一条虚线”，不需要蓝图扩展，所以直接用原生 Slate 实现，
// 不新增 UMG 控件类：少一个 UCLASS 就少一次反射注册，也省掉 WBP 资源维护。
namespace PlantNameTag
{
	/** 物品表兜底：GameInstance 上没配 ItemInfoTable 时直接用工程里的 DT_FoodID */
	const UDataTable* GetFallbackItemTable()
	{
		static bool bLoaded = false;
		static TWeakObjectPtr<const UDataTable> Cached;
		if (!bLoaded)
		{
			bLoaded = true;
			Cached = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/DT_FoodID.DT_FoodID"));
		}
		return Cached.Get();
	}

	/** 在物品表里按 ItemID 找显示名（行名为纯数字即 ItemID）；没配 DisplayName 时退回 ItemDes */
	FString FindNameInTable(const UDataTable* Table, int32 ItemID)
	{
		if (!Table || ItemID < 0)
		{
			return FString();
		}
		for (const FName& RowName : Table->GetRowNames())
		{
			const FItemActorInfo* Row = Table->FindRow<FItemActorInfo>(RowName, TEXT("PlantNameTag"), false);
			if (!Row || Row->ResolveItemID(RowName) != ItemID)
			{
				continue;
			}
			if (!Row->DisplayName.IsEmpty())
			{
				return Row->DisplayName;
			}
			if (!Row->ItemDes.IsEmpty())
			{
				return Row->ItemDes;
			}
		}
		return FString();
	}

	/** 物品显示名：UFoodSystem 索引优先，其次直接扫表（含兜底表） */
	FString LookupItemName(UBaseGameInstance* GI, int32 ItemID)
	{
		if (!GI || ItemID < 0)
		{
			return FString();
		}
		if (GI->foodSystem)
		{
			const FString Name = GI->foodSystem->GetItemDisplayName(ItemID);
			// 没配显示名时 GetItemDisplayName 会退回“食材#ID”这种占位名，不适合出现在名牌上
			if (!Name.IsEmpty() && !Name.StartsWith(TEXT("食材")))
			{
				return Name;
			}
		}
		FString Name = FindNameInTable(GI->ItemInfoTable, ItemID);
		if (Name.IsEmpty())
		{
			Name = FindNameInTable(GetFallbackItemTable(), ItemID);
		}
		return Name;
	}

	/** 名牌文字：果实物品的显示名（中文）优先，取不到退回植株蓝图类名；OutBaseName 只含名称本身 */
	FString MakeTagText(const APlant* Plant, FString& OutBaseName)
	{
		OutBaseName.Reset();
		if (!IsValid(Plant))
		{
			return FString();
		}

		const int32 FruitItemID = Plant->GetFruitItemID();
		UBaseGameInstance* GI = Cast<UBaseGameInstance>(Plant->GetGameInstance());
		FString Name = LookupItemName(GI, FruitItemID);
		if (Name.IsEmpty())
		{
			Name = Plant->GetClass()->GetName();
			Name.RemoveFromStart(TEXT("BP_"));
			Name.RemoveFromEnd(TEXT("_C"));
		}
		OutBaseName = Name;

		const FName StageName = Plant->GetCurrentStageName();
		if (!StageName.IsNone())
		{
			Name += FString::Printf(TEXT(" · %s"), *StageName.ToString());
		}

		UE_LOG(LogTemp, Verbose, TEXT("[PlantNameTag] %s FruitItemID=%d -> %s"), *Plant->GetName(), FruitItemID, *Name);
		return Name;
	}

	/** 剩余时间文案：按最大的时间单位取整（2天 / 5小时 / 12分钟 / 30秒） */
	FString FormatRemaining(int32 Seconds)
	{
		if (Seconds >= 86400)
		{
			return FString::Printf(TEXT("%d天"), FMath::DivideAndRoundUp(Seconds, 86400));
		}
		if (Seconds >= 3600)
		{
			return FString::Printf(TEXT("%d小时"), FMath::DivideAndRoundUp(Seconds, 3600));
		}
		if (Seconds >= 60)
		{
			return FString::Printf(TEXT("%d分钟"), FMath::DivideAndRoundUp(Seconds, 60));
		}
		return FString::Printf(TEXT("%d秒"), FMath::Max(Seconds, 1));
	}

	/** 植株顶点（引线落点）：只看网格，避开交互球 / 土壤贴花那种撑大的包围盒 */
	FVector GetAnchorLocation(const APlant* Plant)
	{
		FBox Box(ForceInit);
		TInlineComponentArray<UStaticMeshComponent*> Meshes(Plant);
		for (const UStaticMeshComponent* Mesh : Meshes)
		{
			if (IsValid(Mesh) && Mesh->IsVisible())
			{
				Box += Mesh->Bounds.GetBox();
			}
		}
		if (!Box.IsValid)
		{
			return Plant->GetActorLocation() + FVector(0.f, 0.f, 60.f);
		}
		const FVector Center = Box.GetCenter();
		return FVector(Center.X, Center.Y, Box.Max.Z - Box.GetExtent().Z * 0.12f);
	}

	/**
	 * 植被名牌：把植株顶点投影到屏幕，在它旁边写名字，并用虚线把文字与植株连起来
	 * （参考“黄向日葵花苞”这类样式）。玩家靠近时淡入，走开后淡出，同一时刻只显示最近一株。
	 */
	class SPlantNameTag : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPlantNameTag) {}
			SLATE_ARGUMENT(TWeakObjectPtr<AShootCharacter>, Owner)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			OwnerCharacter = InArgs._Owner;
			// 只负责画，不能吃鼠标事件
			SetVisibility(EVisibility::HitTestInvisible);
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

		virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
		{
			SLeafWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
			APlant* Plant = OwnerCharacter.IsValid() ? OwnerCharacter->GetOverlappingPlant() : nullptr;
			// 名字只在换目标时解析一次（要查物品表），不用每帧做
			if (CachedPlant.Get() != Plant)
			{
				CachedPlant = Plant;
				CachedText = IsValid(Plant) ? MakeTagText(Plant, CachedBaseName) : FString();
				CachedSeconds = -1;
				if (IsValid(Plant))
				{
					UE_LOG(LogTemp, Log, TEXT("[PlantNameTag] %s FruitItemID=%d -> %s"),
						*Plant->GetName(), Plant->GetFruitItemID(), *CachedText);
				}
			}

			// 被采过、正在重新长成：显示剩余时间（秒级刷新，跨秒才重排文字）
			const int32 Remaining = IsValid(Plant) ? FMath::CeilToInt(Plant->GetWildRegrowRemaining()) : 0;
			if (Remaining != CachedSeconds)
			{
				CachedSeconds = Remaining;
				Invalidate(EInvalidateWidgetReason::Paint);
			}

			// 已成熟（可采摘）时不显示名牌：此时植株上的 E 提示已经说明一切
			const bool bHarvestable = IsValid(Plant) && Plant->CanHarvest();
			const bool bHasTarget = IsValid(Plant) && !CachedText.IsEmpty() && !bHarvestable;
			const float TargetAlpha = bHasTarget ? 1.f : 0.f;
			Alpha = FMath::FInterpTo(Alpha, TargetAlpha, InDeltaTime, 12.f);
			// 有目标时每帧重画（位置随相机变化）；淡出结束后停笔，避免空转
			if (bHasTarget || Alpha > 0.01f)
			{
				Invalidate(EInvalidateWidgetReason::Paint);
			}
		}

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
			FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
			bool bParentEnabled) const override
		{
			if (Alpha <= 0.01f || !OwnerCharacter.IsValid())
			{
				return LayerId;
			}

			APlant* Plant = OwnerCharacter->GetOverlappingPlant();
			APlayerController* PC = Cast<APlayerController>(OwnerCharacter->GetController());
			if (!IsValid(Plant) || !IsValid(PC) || !PC->IsLocalController() || Plant->CanHarvest())
			{
				return LayerId;
			}
			ULocalPlayer* LP = PC->GetLocalPlayer();
			if (!LP || !LP->ViewportClient || !LP->ViewportClient->Viewport)
			{
				return LayerId;
			}

			// 采过、正在重新长成时：第一行“时钟 + 剩余时间”，第二行才是名字
			const bool bShowTimer = CachedSeconds > 0;
			const FString NameText = bShowTimer ? CachedBaseName : CachedText;
			if (NameText.IsEmpty())
			{
				return LayerId;
			}

			// 世界坐标 -> 屏幕像素 -> Slate 本地坐标（分屏/DPI 缩放靠这两个比例换算）
			FVector2D ScreenPos = FVector2D::ZeroVector;
			if (!UGameplayStatics::ProjectWorldToScreen(PC, GetAnchorLocation(Plant), ScreenPos, false))
			{
				return LayerId;
			}
			const FIntPoint ViewportPx = LP->ViewportClient->Viewport->GetSizeXY();
			const FVector2D LocalSize = AllottedGeometry.GetLocalSize();
			if (ViewportPx.X <= 1 || ViewportPx.Y <= 1)
			{
				return LayerId;
			}
			const FVector2D ViewScale(LocalSize.X / ViewportPx.X, LocalSize.Y / ViewportPx.Y);
			const FVector2D Anchor = ScreenPos * ViewScale;
			if (Anchor.X < 0.f || Anchor.Y < 0.f || Anchor.X > LocalSize.X || Anchor.Y > LocalSize.Y)
			{
				return LayerId;   // 植株出屏就不画
			}

			static const FSlateFontInfo NameFont = FCoreStyle::GetDefaultFontStyle("Bold", 21);
			static const FSlateFontInfo TimeFont = FCoreStyle::GetDefaultFontStyle("Bold", 17);
			const TSharedRef<FSlateFontMeasure> FontMeasure =
				FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			const FVector2D NameSize = FontMeasure->Measure(NameText, NameFont);
			const FString TimeText = bShowTimer ? FormatRemaining(CachedSeconds) : FString();
			const FVector2D TimeSize = bShowTimer ? FontMeasure->Measure(TimeText, TimeFont) : FVector2D::ZeroVector;

			// 时钟图标占位
			const float ClockSize = 15.f;
			const float TimeLineHeight = bShowTimer ? FMath::Max(TimeSize.Y, ClockSize) : 0.f;
			const float LineGap = bShowTimer ? 4.f : 0.f;
			const float BlockWidth = FMath::Max(NameSize.X, bShowTimer ? ClockSize + 6.f + TimeSize.X : 0.f);
			const float BlockHeight = TimeLineHeight + LineGap + NameSize.Y;

			// 整块放在植株右上方（抬高一点，避开植株上的 E 交互提示）；右边放不下时翻到左侧
			FVector2D BlockPos = Anchor + FVector2D(38.f, -BlockHeight - 40.f);
			if (BlockPos.X + BlockWidth > LocalSize.X - 16.f)
			{
				BlockPos.X = Anchor.X - 38.f - BlockWidth;
			}
			BlockPos.X = FMath::Max(BlockPos.X, 12.f);
			BlockPos.Y = FMath::Max(BlockPos.Y, 12.f);

			const FVector2D NamePos(BlockPos.X, BlockPos.Y + TimeLineHeight + LineGap);
			const FVector2D TimePos(BlockPos.X + ClockSize + 6.f, BlockPos.Y + (TimeLineHeight - TimeSize.Y) * 0.5f);

			// 引线：从植株顶端连到名字那一行最近的下角，不会穿过文字
			const bool bTextOnRight = NamePos.X >= Anchor.X;
			const FVector2D LineEnd(NamePos.X + (bTextOnRight ? 0.f : NameSize.X), NamePos.Y + NameSize.Y);

			const float A = FMath::Clamp(Alpha, 0.f, 1.f);
			const ESlateDrawEffect DrawEffects = ESlateDrawEffect::None;
			auto ToVector2f = [](const FVector2D& V) { return FVector2f(static_cast<float>(V.X), static_cast<float>(V.Y)); };
			const FLinearColor GoldTint(1.f, 0.87f, 0.36f, A);
			const FLinearColor Shadow(0.12f, 0.09f, 0.05f, 0.55f * A);

			// 虚线
			TArray<FVector2f> Points;
			Points.Add(ToVector2f(Anchor));
			Points.Add(ToVector2f(LineEnd));
			FSlateDrawElement::MakeDashedLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(),
				MoveTemp(Points), DrawEffects, FLinearColor(1.f, 1.f, 1.f, 0.92f * A), 2.f, 7.f, 0.f);

			// 植株端点的小圆点（圆角画刷 + 正方形 = 圆）
			static const FSlateRoundedBoxBrush DotBrush(FLinearColor::White, 4.5f);
			const FVector2D DotSize(9.f, 9.f);
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2,
				AllottedGeometry.ToPaintGeometry(DotSize, FSlateLayoutTransform(ToVector2f(Anchor - DotSize * 0.5f))),
				&DotBrush, DrawEffects, FLinearColor(1.f, 1.f, 1.f, A));

			if (bShowTimer)
			{
				// 时钟：金色圆盘 + 两根深色指针
				static const FSlateRoundedBoxBrush ClockBrush(FLinearColor::White, 7.5f);
				const FVector2D ClockPos(BlockPos.X, BlockPos.Y + (TimeLineHeight - ClockSize) * 0.5f);
				FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2,
					AllottedGeometry.ToPaintGeometry(FVector2D(ClockSize, ClockSize), FSlateLayoutTransform(ToVector2f(ClockPos))),
					&ClockBrush, DrawEffects, GoldTint);

				const FVector2D ClockCenter = ClockPos + FVector2D(ClockSize * 0.5f, ClockSize * 0.5f);
				TArray<FVector2f> Hands;
				Hands.Add(ToVector2f(ClockCenter));
				Hands.Add(ToVector2f(ClockCenter + FVector2D(0.f, -4.4f)));
				Hands.Add(ToVector2f(ClockCenter));
				Hands.Add(ToVector2f(ClockCenter + FVector2D(3.2f, 1.2f)));
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 3, AllottedGeometry.ToPaintGeometry(),
					Hands, DrawEffects, Shadow, true, 1.6f);

				// 剩余时间
				FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2,
					AllottedGeometry.ToPaintGeometry(TimeSize, FSlateLayoutTransform(ToVector2f(TimePos + FVector2D(1.2f, 2.f)))),
					TimeText, TimeFont, DrawEffects, Shadow);
				FSlateDrawElement::MakeText(OutDrawElements, LayerId + 3,
					AllottedGeometry.ToPaintGeometry(TimeSize, FSlateLayoutTransform(ToVector2f(TimePos))),
					TimeText, TimeFont, DrawEffects, GoldTint);
			}

			// 名字：先画一层深色投影，草地/田地上也能看清
			FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2,
				AllottedGeometry.ToPaintGeometry(NameSize, FSlateLayoutTransform(ToVector2f(NamePos + FVector2D(1.5f, 2.5f)))),
				NameText, NameFont, DrawEffects, Shadow);
			FSlateDrawElement::MakeText(OutDrawElements, LayerId + 3,
				AllottedGeometry.ToPaintGeometry(NameSize, FSlateLayoutTransform(ToVector2f(NamePos))),
				NameText, NameFont, DrawEffects, FLinearColor(1.f, 1.f, 1.f, A));

			return LayerId + 3;
		}

	private:
		TWeakObjectPtr<AShootCharacter> OwnerCharacter;
		TWeakObjectPtr<APlant> CachedPlant;
		/** 带阶段后缀的整行文字（如“番茄 · 成熟”） */
		FString CachedText;
		/** 纯名称（如“番茄”），显示倒计时时用它，避免和“恢复中”重复 */
		FString CachedBaseName;
		/** 恢复剩余秒数，<=0 表示没有倒计时 */
		int32 CachedSeconds = -1;
		float Alpha = 0.f;
	};

	/** 每个本地角色一份名牌（沿用关卡生命周期，角色 EndPlay 时摘掉） */
	TMap<TWeakObjectPtr<AShootCharacter>, TSharedPtr<SPlantNameTag>> GPlantNameTags;
}

void AShootCharacter::BeginPlay()
{
	Super::BeginPlay();

	// 下一帧再应用角色外观：此时 PossessedBy 已完成，能区分玩家（用所选角色）与 AI 搭档（避开同款）
	GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
		if (!GI)
		{
			return;
		}
		const int32 RoleID = IsPlayerControlled()
			? GI->SelectedRoleID
			: GI->GetNextSelectableRoleID(GI->SelectedRoleID);
		ApplyRoleAppearance(RoleID);
	}));

	// 靠近植被时显示名牌（只给本地玩家建一份，AI 搭档不需要）
	if (IsLocallyControlled() && GEngine && GEngine->GameViewport)
	{
		TSharedRef<PlantNameTag::SPlantNameTag> Tag = SNew(PlantNameTag::SPlantNameTag).Owner(this);
		// 15：压在 HUD(0) 之上，又在商城/成长簿页(20)之下，打开菜单时会被页面背景自然盖住
		GEngine->GameViewport->AddViewportWidgetContent(Tag, 15);
		PlantNameTag::GPlantNameTags.Add(this, Tag);
	}

	// 调试截图（-AutoUIShot）已统一放到 ABaseLevelBP，不依赖具体 Pawn
}

void AShootCharacter::ApplyRoleAppearance(int32 RoleID)
{
	UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (!GI || !RetargetMesh || RoleID == 0)
	{
		return;
	}

	FRoleInfo Info;
	if (!GI->FindRoleInfo(RoleID, Info))
	{
		return;
	}

	if (Info.SkeletalMesh)
	{
		RetargetMesh->SetSkeletalMesh(Info.SkeletalMesh);
	}
	if (Info.AnimClass)
	{
		RetargetMesh->SetAnimInstanceClass(Info.AnimClass);
	}
}

void AShootCharacter::UpdateChoppingMode()
{
	AKitchenGladeRegion* Region = nullptr;
	if (CharacterState != ECharacterState::ECS_Dead)
	{
		if (ChoppingRegion.IsValid() && ChoppingRegion->ContainsLocation(GetActorLocation(), 40.f))
			Region = ChoppingRegion.Get();
		else
		{
			for (TActorIterator<AKitchenGladeRegion> It(GetWorld()); It; ++It)
			{
				if (It->ContainsLocation(GetActorLocation()) && (!Region || It->GetRegionSaveKey() < Region->GetRegionSaveKey()))
					Region = *It;
			}
		}
	}
	if (!Region)
	{
		LeaveChoppingMode();
		return;
	}
	if (bChoppingMode)
	{
		ChoppingRegion = Region;
		return;
	}
	if (!CanAttack() || IsPicking || IsInteractionAnimPlaying() || GetPickingItem()) return;

	AWeapon* Axe = GetEqiuppedWeapon();
	if (!IsValid(Axe) || !Axe->CanChopTrees())
	{
		if (!IsValid(ChoppingAxe) || ChoppingAxe->GetOwner() != this)
		{
			UClass* AxeClass = ChoppingAxeClass.LoadSynchronous();
			if (!AxeClass) return;
			FActorSpawnParameters Params;
			Params.Owner = this;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ChoppingAxe = GetWorld()->SpawnActor<AWeapon>(AxeClass, GetActorTransform(), Params);
		}
		if (!IsValid(ChoppingAxe)) return;
		WeaponBeforeChopping = Axe;
		if (IsValid(Axe))
		{
			bPreviousWeaponHidden = Axe->IsHidden();
			bPreviousWeaponCollision = Axe->GetActorEnableCollision();
			Axe->AttachMeshToSocket(RetargetMesh, TEXT("spine_02Socket"));
			Axe->SetActorHiddenInGame(true);
			Axe->SetActorEnableCollision(false);
		}
		Axe = ChoppingAxe;
		Axe->SetActorHiddenInGame(false);
		Axe->SetActorEnableCollision(true);
		SetEqiuppedWeapon(Axe);
	}
	Axe->AttachMeshToSocket(RetargetMesh, TEXT("hand_rSocket"));
	ChoppingHelmet->SetSkeletalMesh(ChoppingHelmetMesh);
	ChoppingHelmet->AttachToComponent(RetargetMesh, FAttachmentTransformRules::SnapToTargetIncludingScale, ChoppingHelmetSocket);
	ChoppingHelmet->SetRelativeTransform(ChoppingHelmetTransform);
	ChoppingHelmet->SetVisibility(true);
	ChoppingRegion = Region;
	bChoppingMode = true;
}

void AShootCharacter::LeaveChoppingMode()
{
	if (!bChoppingMode) return;
	bChoppingMode = false;
	ChoppingRegion.Reset();
	ChoppingHelmet->SetVisibility(false);
	if (IsValid(ChoppingAxe) && ChoppingAxe->GetOwner() == this)
	{
		ChoppingAxe->CancelResourceAttack();
		if (GetEqiuppedWeapon() == ChoppingAxe)
			SetEqiuppedWeapon(IsValid(WeaponBeforeChopping) ? WeaponBeforeChopping.Get() : nullptr);
		ChoppingAxe->SetActorHiddenInGame(true);
		ChoppingAxe->SetActorEnableCollision(false);
		ChoppingAxe->AttachMeshToSocket(RetargetMesh, TEXT("spine_02Socket"));
	}
	if (IsValid(WeaponBeforeChopping))
	{
		WeaponBeforeChopping->SetActorHiddenInGame(bPreviousWeaponHidden);
		WeaponBeforeChopping->SetActorEnableCollision(bPreviousWeaponCollision);
		if (GetEqiuppedWeapon() == WeaponBeforeChopping)
			WeaponBeforeChopping->AttachMeshToSocket(RetargetMesh, TEXT("hand_rSocket"));
		else
		{
			WeaponBeforeChopping->DeAttachMeshToSocket();
			WeaponBeforeChopping->SetOwner(nullptr);
			WeaponBeforeChopping->SetItemState(EItemState::EIS_Idle);
			WeaponBeforeChopping->SetActorLocation(GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 25.f));
		}
	}
	WeaponBeforeChopping = nullptr;
}

void AShootCharacter::SetOverlappingItem(AItemActor* Item)
{
 	if (IsPicking)
 	{
 		return ;
 	}

 	if (OverlappingItem != nullptr && Item != nullptr && OverlappingItem != Item
 		&& OverlappingItem->GetItemState() != EItemState::EIS_Equipped
 		&& OverlappingItem->GetItemState() != EItemState::EIS_Cooking)
 	{
 		OverlappingItem->SetItemState(EItemState::EIS_Idle);
 	}
	OverlappingItem = Item;

	// 新目标若处于 Idle（曾是候选但被切走），恢复 Hovering 让描边重新点亮
	if (Item && Item->GetItemState() == EItemState::EIS_Idle
		&& Item->GetItemState() != EItemState::EIS_Equipped)
	{
		Item->SetItemState(EItemState::EIS_Hovering);
	}

	// 驱动 HUD：对准食物箱时显示其剩余数量，否则隐藏（带缓存，避免每帧重复推送）
	if (UHUDWidget* HUD = GetHUDWidget())
	{
		if (AFoodSpawner* Spawner = Cast<AFoodSpawner>(Item))
		{
			const int32 Cnt = Spawner->GetEffectiveStock();
			if (Spawner != LastSpawnerForHUD || Cnt != LastSpawnerCount)
			{
				HUD->SetSpawnerRemaining(Cnt);
				LastSpawnerForHUD = Spawner;
				LastSpawnerCount = Cnt;
			}
		}
		else if (LastSpawnerForHUD != nullptr)
		{
			HUD->HideSpawnerRemaining();
			LastSpawnerForHUD = nullptr;
			LastSpawnerCount = -2;
		}
	}
}

void AShootCharacter::AddOverlappingItem(AItemActor* Item)
{
	if (IsPicking || !Item || !IsValid(Item))
	{
		return;
	}
	// 已被拿在手上/正在锅里烹饪的不进入候选集
	if (Item->GetItemState() == EItemState::EIS_Equipped || Item->GetItemState() == EItemState::EIS_Cooking)
	{
		return;
	}
	if (!OverlappingItems.Contains(Item))
	{
		OverlappingItems.Add(Item);
	}
	RefreshBestOverlappingItem();
}

void AShootCharacter::RemoveOverlappingItem(AItemActor* Item)
{
	if (!Item)
	{
		return;
	}
	OverlappingItems.RemoveSingle(Item);
	// 该物品刚被移除（自身已置 Idle 或即将置 Idle），直接重选即可
	RefreshBestOverlappingItem();
}

void AShootCharacter::RefreshBestOverlappingItem()
{
	// 清理失效引用（物品被销毁/入包等）
	for (int32 i = OverlappingItems.Num() - 1; i >= 0; --i)
	{
		AItemActor* It = OverlappingItems[i];
		if (!It || !IsValid(It)
			|| It->GetItemState() == EItemState::EIS_Equipped
			|| It->GetItemState() == EItemState::EIS_Cooking)
		{
			OverlappingItems.RemoveAtSwap(i);
		}
	}

	// 选"朝向加权距离"最小者作为当前目标：同等距离下正前方的优先，
	// 背后的食材再近也排在后面（否则会出现"按 E 却转身去捡背后那颗"）
	AItemActor* Best = nullptr;
	float BestScore = FLT_MAX;
	for (AItemActor* It : OverlappingItems)
	{
		// 视线被墙/台面挡住的不算候选（范围够但看不见 → 不该按 E 生效）
		if (!HasInteractionLineOfSight(It))
		{
			continue;
		}
		const float Score = GetFacingWeightedDistance(It);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = It;
		}
	}

	SetOverlappingItem(Best);
}

static FBox GetInteractionTargetBounds(const AActor& Target)
{
	if (const AItemActor* Item = Cast<AItemActor>(&Target);
		Item && Item->UsesSurfacePickup() && Item->ItemMesh && Item->ItemMesh->GetStaticMesh())
	{
		return Item->ItemMesh->Bounds.GetBox();
	}
	return Target.GetComponentsBoundingBox(true);
}

bool AShootCharacter::HasInteractionLineOfSight(const AActor* Target) const
{
	if (!Target || !GetWorld())
	{
		return false;
	}

	// 眼睛位置取胶囊中心偏上：贴地目标不会因为地面本身被误判成遮挡
	const FVector EyeLoc = GetActorLocation() + FVector(0.f, 0.f, 60.f);

	// 终点取目标包围盒上离眼睛最近的点 —— 用 Actor 中心的话，
	// 大件物体（灶台）会先撞到它自己的网格，导致永远“被遮挡”
	FVector TargetPoint = Target->GetActorLocation();
	const FBox Bounds = GetInteractionTargetBounds(*Target);
	if (Bounds.IsValid)
	{
		TargetPoint = Bounds.GetClosestPointTo(EyeLoc);
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(InteractionLOS), false, this);
	Params.AddIgnoredActor(Target);

	FHitResult Hit;
	const bool bBlocked = GetWorld()->LineTraceSingleByChannel(Hit, EyeLoc, TargetPoint, ECC_Visibility, Params);
	if (!bBlocked)
	{
		return true;
	}

	// 命中点贴着目标时不算遮挡：薄物件擦边、或者视线正好掠过桌面/椅背边缘，
	// 这类"擦到一点点"的命中不该判成"看不见"，否则玩家会觉得贴着桌子也交互不了
	if (Bounds.IsValid && Bounds.ExpandBy(30.f).IsInside(Hit.ImpactPoint))
	{
		return true;
	}
	return FVector::Dist(Hit.ImpactPoint, TargetPoint) < 25.f;
}

// ============ 灶台候选集 ============
void AShootCharacter::AddOverlappingCookMachine(ACookingMachine* Machine)
{
	if (!IsValid(Machine))
	{
		return;
	}
	OverlappingCookMachines.AddUnique(Machine);
	RefreshBestCookMachine();
}

void AShootCharacter::RemoveOverlappingCookMachine(ACookingMachine* Machine)
{
	if (!Machine)
	{
		return;
	}
	OverlappingCookMachines.Remove(Machine);
	RefreshBestCookMachine();
}

void AShootCharacter::RefreshBestCookMachine()
{
	// 清理失效引用（灶台被销毁/换关卡残留）
	for (int32 i = OverlappingCookMachines.Num() - 1; i >= 0; --i)
	{
		if (!IsValid(OverlappingCookMachines[i]))
		{
			OverlappingCookMachines.RemoveAtSwap(i);
		}
	}

	// 选“视线可达 + 距离最近”的一台
	ACookingMachine* Best = nullptr;
	float BestDistSq = FLT_MAX;
	const FVector MyLoc = GetActorLocation();
	for (ACookingMachine* M : OverlappingCookMachines)
	{
		if (!HasInteractionLineOfSight(M))
		{
			continue;
		}
		const float DistSq = FVector::DistSquared(MyLoc, M->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = M;
		}
	}

	if (CookingMachine != Best)
	{
		CookingMachine = Best;
	}
}

// ============ 植物候选集 ============
void AShootCharacter::AddOverlappingPlant(APlant* Plant)
{
	if (!IsValid(Plant))
	{
		return;
	}
	OverlappingPlants.AddUnique(Plant);
	RefreshBestPlant();
}

void AShootCharacter::RemoveOverlappingPlant(APlant* Plant)
{
	if (!Plant)
	{
		return;
	}
	OverlappingPlants.Remove(Plant);
	RefreshBestPlant();
}

void AShootCharacter::RefreshBestPlant()
{
	for (int32 i = OverlappingPlants.Num() - 1; i >= 0; --i)
	{
		if (!IsValid(OverlappingPlants[i]))
		{
			OverlappingPlants.RemoveAtSwap(i);
		}
	}

	APlant* Best = nullptr;
	float BestScore = FLT_MAX;
	for (APlant* P : OverlappingPlants)
	{
		if (!HasInteractionLineOfSight(P))
		{
			continue;
		}
		// 朝向加权：正前方的植株优先，背后的再近也不抢
		const float Score = GetFacingWeightedDistance(P);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = P;
		}
	}

	// 交给 SetOverlappingPlant 统一处理描边刷新（新旧目标的 Outline 都会重估）
	SetOverlappingPlant(Best);
}

namespace
{
	/** 交互候选排序：Tier 优先 → 朝向加权距离 → 真实距离。
	 *  Pick() 与 RefreshInteractionPromptTarget() 共用同一份规则，
	 *  保证"亮着的那个"就是"按 E 会生效的那个"。 */
	inline bool InteractionOptionLess(const AShootCharacter::FInteractOption& A, const AShootCharacter::FInteractOption& B)
	{
		if (A.Tier != B.Tier)
		{
			return A.Tier < B.Tier;
		}
		if (!FMath::IsNearlyEqual(A.Score, B.Score, 0.5f))
		{
			return A.Score < B.Score;
		}
		return A.Dist < B.Dist;
	}

	/** 通用候选目标重选：先剔除失效项，再返回"视线可达 + 朝向加权距离最小"的一个。
	 *  ScoreOf 由调用方传入（需要角色朝向），HasLos 同理由调用方传入——
	 *  两者都依赖角色实例（眼睛位置/脸朝向/世界），无法做成静态工具。 */
	template <typename T, typename FScorePredicate, typename FLosPredicate>
	T* PickBestInteractionCandidate(TArray<TObjectPtr<T>>& Candidates, FScorePredicate&& ScoreOf, FLosPredicate&& HasLos)
	{
		for (int32 i = Candidates.Num() - 1; i >= 0; --i)
		{
			if (!IsValid(Candidates[i]))
			{
				Candidates.RemoveAtSwap(i);
			}
		}

		T* Best = nullptr;
		float BestScore = FLT_MAX;
		for (int32 i = 0; i < Candidates.Num(); ++i)
		{
			T* Candidate = Candidates[i];
			if (!Candidate || !HasLos(Candidate))
			{
				continue;
			}
			const float Score = ScoreOf(Candidate);
			if (Score < BestScore)
			{
				BestScore = Score;
				Best = Candidate;
			}
		}
		return Best;
	}
}

// ============ 上菜台候选集 ============
void AShootCharacter::AddOverlappingCounter(AServingCounter* Counter)
{
	if (!IsValid(Counter))
	{
		return;
	}
	OverlappingServingCounters.AddUnique(Counter);
	RefreshBestCounter();
}

void AShootCharacter::RemoveOverlappingCounter(AServingCounter* Counter)
{
	if (!Counter)
	{
		return;
	}
	OverlappingServingCounters.Remove(Counter);
	RefreshBestCounter();
}

void AShootCharacter::RefreshBestCounter()
{
	OverlappingCounter = PickBestInteractionCandidate(OverlappingServingCounters,
		[this](const AActor* A) { return GetFacingWeightedDistance(A); },
		[this](const AActor* A) { return HasInteractionLineOfSight(A); });
}

// ============ 洗碗机候选集 ============
void AShootCharacter::AddOverlappingDishwasher(ADishwasher* Dishwasher)
{
	if (!IsValid(Dishwasher))
	{
		return;
	}
	OverlappingDishwashers.AddUnique(Dishwasher);
	RefreshBestDishwasher();
}

void AShootCharacter::RemoveOverlappingDishwasher(ADishwasher* Dishwasher)
{
	if (!Dishwasher)
	{
		return;
	}
	OverlappingDishwashers.Remove(Dishwasher);
	RefreshBestDishwasher();
}

void AShootCharacter::RefreshBestDishwasher()
{
	OverlappingDishwasher = PickBestInteractionCandidate(OverlappingDishwashers,
		[this](const AActor* A) { return GetFacingWeightedDistance(A); },
		[this](const AActor* A) { return HasInteractionLineOfSight(A); });
}

// ============ 招揽台候选集 ============
void AShootCharacter::AddOverlappingAttractCounter(AAttractCounter* Counter)
{
	if (!IsValid(Counter))
	{
		return;
	}
	OverlappingAttractCounters.AddUnique(Counter);
	RefreshBestAttractCounter();
}

void AShootCharacter::RemoveOverlappingAttractCounter(AAttractCounter* Counter)
{
	if (!Counter)
	{
		return;
	}
	OverlappingAttractCounters.Remove(Counter);
	RefreshBestAttractCounter();
}

void AShootCharacter::RefreshBestAttractCounter()
{
	OverlappingAttractCounter = PickBestInteractionCandidate(OverlappingAttractCounters,
		[this](const AActor* A) { return GetFacingWeightedDistance(A); },
		[this](const AActor* A) { return HasInteractionLineOfSight(A); });
}

// ============ 大门交互台候选集 ============
void AShootCharacter::AddOverlappingGate(AGateCounter* Gate)
{
	if (!IsValid(Gate))
	{
		return;
	}
	OverlappingGates.AddUnique(Gate);
	RefreshBestGate();
}

void AShootCharacter::RemoveOverlappingGate(AGateCounter* Gate)
{
	if (!Gate)
	{
		return;
	}
	OverlappingGates.Remove(Gate);
	RefreshBestGate();
}

void AShootCharacter::RefreshBestGate()
{
	OverlappingGate = PickBestInteractionCandidate(OverlappingGates,
		[this](const AActor* A) { return GetFacingWeightedDistance(A); },
		[this](const AActor* A) { return HasInteractionLineOfSight(A); });
}

// ============ 餐桌候选集 ============
void AShootCharacter::AddOverlappingChairSeat(AChairSeat* Seat)
{
	if (!IsValid(Seat))
	{
		return;
	}
	OverlappingChairSeats.AddUnique(Seat);
	RefreshBestChairSeat();
}

void AShootCharacter::RemoveOverlappingChairSeat(AChairSeat* Seat)
{
	if (!Seat)
	{
		return;
	}
	OverlappingChairSeats.Remove(Seat);
	RefreshBestChairSeat();
}

TArray<int32> AShootCharacter::GetHeldServingFoodIDs() const
{
	return IsValid(PickingItem) && !PickingItem->bIsDirtyPlate && !PickingItem->bIsEmptyPlate
		? AChairSeat::GetDishFoodIDs(PickingItem) : TArray<int32>();
}

AChairSeat* AShootCharacter::GetPromptedServingSeat()
{
	AChairSeat* Seat = Cast<AChairSeat>(InteractionPromptTarget);
	return Seat && !IsInteractionAnimPlaying() && Seat->MatchesServingDish(this, GetHeldServingFoodIDs()) ? Seat : nullptr;
}

void AShootCharacter::RefreshBestChairSeat()
{
	// 客人身上的交互已并入餐桌，玩家现在唯一的下单 / 上菜入口就是椅子。
	// 一张桌子通常有两把椅子（各自一个 AChairSeat 实例），站在桌边时两把都在范围里：
	// 若只按距离选，可能选中旁边那把空椅子，按 E 只得到"暂时没有客人入座"。
	// 因此优先在"此刻真能交互"的椅子里选（能点单 / 能上菜 / 能收空碟），都没有才退回最近的一把。
	for (int32 i = OverlappingChairSeats.Num() - 1; i >= 0; --i)
	{
		if (!IsValid(OverlappingChairSeats[i]))
		{
			OverlappingChairSeats.RemoveAtSwap(i);
		}
	}

	const TArray<int32> DishIDs = GetHeldServingFoodIDs();
	AChairSeat* Urgent = nullptr;
	AChairSeat* Aimed = nullptr;
	float BestAim = -1.f;
	float SecondAim = -1.f;
	AChairSeat* BestActive = nullptr;
	float BestActiveScore = FLT_MAX;
	AChairSeat* BestAny = nullptr;
	float BestAnyScore = FLT_MAX;

	for (AChairSeat* Seat : OverlappingChairSeats)
	{
		if (!Seat || !HasInteractionLineOfSight(Seat))
		{
			continue;
		}

		if (Seat->MatchesServingDish(this, DishIDs))
		{
			if (!Urgent || Seat->BoundOrder->LeavesBefore(Urgent->BoundOrder))
			{
				Urgent = Seat;
			}
			const FVector Offset = Seat->GetSitTransform().GetLocation() - GetActorLocation();
			if (Offset.SizeSquared2D() <= FMath::Square(190.f))
			{
				const float Aim = FVector::DotProduct(GetActorForwardVector().GetSafeNormal2D(), Offset.GetSafeNormal2D());
				if (Aim > BestAim)
				{
					SecondAim = BestAim;
					BestAim = Aim;
					Aimed = Seat;
				}
				else
				{
					SecondAim = FMath::Max(SecondAim, Aim);
				}
			}
		}
		const float Score = GetFacingWeightedDistance(Seat);
		if (Score < BestAnyScore)
		{
			BestAnyScore = Score;
			BestAny = Seat;
		}

		// 此刻按 E 真能办成事（点单 / 上菜 / 收空碟）的椅子优先：
		// 同桌一把在用餐、一把在等点单时，不会因为用餐那把更近就把点单入口挡掉
		const bool bActionable = Seat->CanPlayerTakeOrder(this)
			|| Seat->CanPlayerCollectPlate(this)
			|| (PickingItem && !PickingItem->bIsDirtyPlate && Seat->CanPlayerServeDish(this));
		if (bActionable && Score < BestActiveScore)
		{
			BestActiveScore = Score;
			BestActive = Seat;
		}
	}

	OverlappingChairSeat = BestActive ? BestActive : BestAny;
	if (Urgent)
	{
		const bool bClearAim = BestAim >= 0.90f && BestAim - SecondAim >= 0.12f;
		OverlappingChairSeat = bClearAim ? Aimed : Urgent;
	}
}

// ============ 研究炉候选集 ============
void AShootCharacter::AddOverlappingResearchStove(AResearchStove* Stove)
{
	if (!IsValid(Stove))
	{
		return;
	}
	OverlappingResearchStoves.AddUnique(Stove);
	RefreshBestResearchStove();
}

void AShootCharacter::RemoveOverlappingResearchStove(AResearchStove* Stove)
{
	if (!Stove)
	{
		return;
	}
	OverlappingResearchStoves.Remove(Stove);
	RefreshBestResearchStove();
}

void AShootCharacter::RefreshBestResearchStove()
{
	OverlappingResearchStove = PickBestInteractionCandidate(OverlappingResearchStoves,
		[this](const AActor* A) { return GetFacingWeightedDistance(A); },
		[this](const AActor* A) { return HasInteractionLineOfSight(A); });
}

// ============ 空碟候选集 ============
void AShootCharacter::AddOverlappingEmptyPlate(AItemActor* Plate)
{
	if (!IsValid(Plate))
	{
		return;
	}
	OverlappingEmptyPlates.AddUnique(Plate);
	RefreshBestEmptyPlate();
}

void AShootCharacter::RemoveOverlappingEmptyPlate(AItemActor* Plate)
{
	if (!Plate)
	{
		return;
	}
	OverlappingEmptyPlates.Remove(Plate);
	RefreshBestEmptyPlate();
}

void AShootCharacter::RefreshBestEmptyPlate()
{
	OverlappingEmptyPlate = PickBestInteractionCandidate(OverlappingEmptyPlates,
		[this](const AActor* A) { return GetFacingWeightedDistance(A); },
		[this](const AActor* A) { return HasInteractionLineOfSight(A); });
}

// ============ 仓库候选集 ============
void AShootCharacter::AddOverlappingWarehouse(AStorageWarehouse* Warehouse)
{
	if (!IsValid(Warehouse))
	{
		return;
	}
	OverlappingWarehouses.AddUnique(Warehouse);
	RefreshBestWarehouse();
}

void AShootCharacter::RemoveOverlappingWarehouse(AStorageWarehouse* Warehouse)
{
	if (!Warehouse)
	{
		return;
	}
	OverlappingWarehouses.Remove(Warehouse);
	RefreshBestWarehouse();
}

void AShootCharacter::RefreshBestWarehouse()
{
	OverlappingWarehouse = PickBestInteractionCandidate(OverlappingWarehouses,
		[this](const AActor* A) { return GetFacingWeightedDistance(A); },
		[this](const AActor* A) { return HasInteractionLineOfSight(A); });
}

// ============ 对话目标候选集 ============
// 对话是组件而不是 Actor，距离/视线都以它宿主 Actor 为基准
void AShootCharacter::AddOverlappingDialogue(UInteractionDialogueComponent* Comp)
{
	if (!IsValid(Comp))
	{
		return;
	}
	OverlappingDialogues.AddUnique(Comp);
	RefreshBestDialogue();
}

void AShootCharacter::RemoveOverlappingDialogue(UInteractionDialogueComponent* Comp)
{
	if (!Comp)
	{
		return;
	}
	OverlappingDialogues.Remove(Comp);
	RefreshBestDialogue();
}

void AShootCharacter::RefreshBestDialogue()
{
	for (int32 i = OverlappingDialogues.Num() - 1; i >= 0; --i)
	{
		if (!IsValid(OverlappingDialogues[i]))
		{
			OverlappingDialogues.RemoveAtSwap(i);
		}
	}

	UInteractionDialogueComponent* Best = nullptr;
	float BestScore = FLT_MAX;
	for (int32 i = 0; i < OverlappingDialogues.Num(); ++i)
	{
		UInteractionDialogueComponent* Comp = OverlappingDialogues[i];
		AActor* CompOwner = Comp ? Comp->GetOwner() : nullptr;
		if (!CompOwner || !HasInteractionLineOfSight(CompOwner))
		{
			continue;
		}
		const float Score = GetFacingWeightedDistance(CompOwner);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = Comp;
		}
	}
	OverlappingDialogue = Best;
}

void AShootCharacter::RefreshAllInteractionTargets()
{
	// 运行时倍率（Shoot.InteractScale）变了 → 立刻把所有交互球按新倍率重设一遍。
	// 放在最前面：球体尺寸变化触发的重叠事件会被下面这轮重选一并消化。
	const float Scale = InteractionScale::Get();
	if (!FMath::IsNearlyEqual(Scale, LastAppliedInteractionScale))
	{
		LastAppliedInteractionScale = Scale;
		InteractionScale::RefreshAllInteractionScales(GetWorld());
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Cyan,
				FString::Printf(TEXT("[交互] 半径倍率 %.2f"), Scale));
		}
	}

	RefreshBestOverlappingItem();
	RefreshBestCookMachine();
	RefreshBestPlant();

	// 其余交互目标同样定期重估：绕到墙后、走到两台设备中间、目标被搬走都能及时反映
	RefreshBestCounter();
	RefreshBestDishwasher();
	RefreshBestAttractCounter();
	RefreshBestGate();
	RefreshBestChairSeat();
	RefreshBestResearchStove();
	RefreshBestEmptyPlate();
	RefreshBestWarehouse();
	RefreshBestDialogue();

	// 所有候选都重估完，再统一决定"只亮哪一个"
	RefreshInteractionPromptTarget();
}

bool AShootCharacter::IsDropLockActive(AItemActor* Item) const
{
	return Item && Item == LastDroppedItem
		&& GetWorld()
		&& (GetWorld()->GetTimeSeconds() - LastDropTime) < DropRePickLockTime;
}

UHUDWidget* AShootCharacter::GetHUDWidget()
{
	if (CachedHUD && IsValid(CachedHUD))
	{
		return CachedHUD;
	}
	CachedHUD = nullptr;
	// 通过 GameInstance 上的关卡管理器指针获取常驻 HUD（更可靠，且自动随关卡切换刷新）
	if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetWorld()->GetGameInstance()))
	{
		if (GI->curLevelBP)
		{
			CachedHUD = GI->curLevelBP->HUDWidget;
		}
	}
	return CachedHUD;
}

 void AShootCharacter::SetCookMachineItem(ACookingMachine* Item)
{
	CookingMachine = Item;
}

void AShootCharacter::SetOverlappingPlant(APlant* Plant)
{
	// 若切换了目标植被，先让旧植被重新评估描边（会因其不再是当前目标而关闭描边）
	if (OverlappingPlant && OverlappingPlant != Plant && IsValid(OverlappingPlant))
	{
		OverlappingPlant->UpdateHarvestHintOutline();
	}

	OverlappingPlant = Plant;

	// 新目标植被立即评估描边（若满足条件则点亮，否则保持关闭）
	if (Plant && IsValid(Plant))
	{
		Plant->UpdateHarvestHintOutline();
	}
}

void AShootCharacter::SetOverlappingCounter(AServingCounter* Counter)
{
	OverlappingCounter = Counter;
}

void AShootCharacter::SetOverlappingAttractCounter(AAttractCounter* Counter)
{
	OverlappingAttractCounter = Counter;
}

void AShootCharacter::SetOverlappingGate(AGateCounter* Gate)
{
	OverlappingGate = Gate;
}

void AShootCharacter::SetOverlappingChairSeat(AChairSeat* Seat)
{
	OverlappingChairSeat = Seat;
}

void AShootCharacter::ClearHeldItemState()
{
	// 物品已经交给别人（上菜 / 交还等）：清空手持主物体并复位动作与手部 IK
	SetPickingItem(nullptr);
	CharacterActionState = ECharacterActionState::EAS_Unoccupied;
	CharacterState = ECharacterState::ECS_Idle;
	FBIK_Alpha = 0;
	HandIK_LPoint = nullptr;
	HandIK_RPoint = nullptr;
}

void AShootCharacter::SetOverlappingDishwasher(ADishwasher* Dishwasher)
{
	OverlappingDishwasher = Dishwasher;
}

void AShootCharacter::SetOverlappingEmptyPlate(AItemActor* Plate)
{
	OverlappingEmptyPlate = Plate;
}

void AShootCharacter::SetOverlappingResearchStove(AResearchStove* Stove)
{
	OverlappingResearchStove = Stove;
}

void AShootCharacter::SetOverlappingWarehouse(AStorageWarehouse* Warehouse)
{
	OverlappingWarehouse = Warehouse;
}

void AShootCharacter::SetOverlappingDialogue(UInteractionDialogueComponent* Comp)
{
	OverlappingDialogue = Comp;
}

void AShootCharacter::SetOverlappingPest(APestActor* Pest)
{
	OverlappingPest = Pest;
}

void AShootCharacter::SetOverlappingMess(ADiningMessActor* Mess)
{
	OverlappingMess = Mess;
}

void AShootCharacter::InteractWithPlant()
{
	if (!OverlappingPlant)
	{
		return;
	}

	if (OverlappingPlant->ShakeForCharacter(this))
	{
		return;
	}

	// 上下文动作：优先处理害虫，其次收获，最后浇水
	if (OverlappingPlant->HasPest())
	{
		OverlappingPlant->RemovePest();
	}
	else if (OverlappingPlant->CanHarvest())
	{
		// 触发摘取植被：播放 A_Gathering，到 InteractCommit 帧才收获；生效前移动会取消
		if (PendingGatherPlant == nullptr)
		{
			PendingGatherPlant = OverlappingPlant;

			// 采集时朝向植被（开关控制）：仅水平转向，由 Tick 里的 RInterpTo 平滑逼近（不再瞬时转身）
			if (bFacePlantWhenGathering && PendingGatherPlant)
			{
				FVector ToPlant = PendingGatherPlant->GetActorLocation() - GetActorLocation();
				ToPlant.Z = 0.f;
				if (!ToPlant.IsNearlyZero())
				{
					InteractFaceRotation = ToPlant.Rotation();
					bHasInteractFaceRotation = true;
				}
			}

			if (PlayGatheringMontage())
			{
				BeginPlantInteraction();
				if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
				{
					OnGatheringMontageEnded.BindUObject(this, &AShootCharacter::GatheringMontageEnded);
					AnimInstance->Montage_SetEndDelegate(OnGatheringMontageEnded, GatheringMontage);
				}
				else
				{
					// 没有动画实例：直接收获
					PendingGatherPlant->HarvestForCharacter(this);
					PendingGatherPlant = nullptr;
				}

				// 兜底定时器：蒙太奇误配为循环时按一轮时长收尾；没配 InteractCommit 时在此结算
				const float GatherDuration = (GatheringMontage && GatheringMontage->GetPlayLength() > 0.f)
					? GatheringMontage->GetPlayLength() / FMath::Max(GatheringMontage->RateScale, KINDA_SMALL_NUMBER)
					: 1.f;
				FTimerDelegate GatherDoneDel;
				GatherDoneDel.BindUObject(this, &AShootCharacter::GatheringMontageEnded, (UAnimMontage*)nullptr, false);
				GetWorldTimerManager().SetTimer(GatheringDoneTimerHandle, GatherDoneDel, GatherDuration, false);
			}
			else
			{
				// 蒙太奇未播放（未配置）：直接收获
				PendingGatherPlant->HarvestForCharacter(this);
				PendingGatherPlant = nullptr;
			}
		}
	}
	else if (OverlappingPlant->NeedsWater())
	{
		// 浇水时朝向植被（复用采集时的开关控制）：仅水平转向，由 Tick 平滑逼近
		if (bFacePlantWhenGathering && OverlappingPlant)
		{
			FVector ToPlant = OverlappingPlant->GetActorLocation() - GetActorLocation();
			ToPlant.Z = 0.f;
			if (!ToPlant.IsNearlyZero())
			{
				InteractFaceRotation = ToPlant.Rotation();
				bHasInteractFaceRotation = true;
			}
		}

		// 同一株植物正在等待浇水动画时不再重复触发
		if (PendingWaterPlant == nullptr)
		{
			// 注：植被高亮改由 APlant::UpdateHarvestHintOutline 在“玩家靠近且需要浇水”时处理（浇水前置指示），
			// 此处不再手动描边，避免与植物自身描边缓存冲突。

			// 触发浇水：到 InteractCommit 帧才补水；生效前移动会取消
			if (PlayWateringMontage())
			{
				BeginPlantInteraction();
				PendingWaterPlant = OverlappingPlant;
				if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
				{
					OnWateringMontageEnded.BindUObject(this, &AShootCharacter::WateringMontageEnded);
					AnimInstance->Montage_SetEndDelegate(OnWateringMontageEnded, WateringMontage);
				}

				// 兜底定时器：蒙太奇误配为循环时按一轮时长收尾；没配 InteractCommit 时在此结算
				const float Duration = (WateringMontage && WateringMontage->GetPlayLength() > 0.f)
					? WateringMontage->GetPlayLength() / FMath::Max(WateringMontage->RateScale, KINDA_SMALL_NUMBER)
					: 1.f;
				FTimerDelegate WateringDoneDel;
				WateringDoneDel.BindUObject(this, &AShootCharacter::WateringMontageEnded, (UAnimMontage*)nullptr, false);
				GetWorldTimerManager().SetTimer(WateringDoneTimerHandle, WateringDoneDel, Duration, false);
			}
			else
			{
				// 蒙太奇未播放（未配置或角色忙碌）：直接补水（描边由植物自身逻辑管理）
				OverlappingPlant->Water();
				OverlappingPlant->SetWaterHintSuppressed(true);
			}
		}
	}
}

void AShootCharacter::ToggleShopGrowth()
{
	// 统一界面里的小店成长簿页签
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		UPlayerMenuWidget::ToggleForPlayer(PC, this, static_cast<int32>(EPlayerMenuTab::Growth));
	}
}

void AShootCharacter::TogglePlayerMenu()
{
	// Tab：打开统一界面（保留上次停留的页签），再按一次关闭
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		UPlayerMenuWidget::ToggleForPlayer(PC, this);
	}
}

void AShootCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	// Set up action bindings
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent)) {
		
		// Jumping
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &AShootCharacter::DoJumpStart);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &AShootCharacter::DoJumpEnd);

		// Moving
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AShootCharacter::Move);

		// 保留左右旋转（Yaw），禁止上下旋转（Pitch）
		EnhancedInputComponent->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &AShootCharacter::Look);
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &AShootCharacter::Look);

		// Attack
		EnhancedInputComponent->BindAction(AttackAction, ETriggerEvent::Started, this, &AShootCharacter::ResourceAttack);
		EnhancedInputComponent->BindAction(AttackAction, ETriggerEvent::Triggered, this, &AShootCharacter::Attack);

		// Pick：拾取；靠近植物时 Pick 内部会转为浇水/驱虫/收获（见 AShootCharacter::Pick）
		// 注意：使用 Started（按下瞬间触发一次），不要用 Triggered（按住期间每帧都触发），
		// 否则按住 E 时浇水/采集动画播完会立刻被重新触发，表现为“一直循环”，对话也会反复开关。
		EnhancedInputComponent->BindAction(PickAction, ETriggerEvent::Started, this, &AShootCharacter::Pick);

		// E 键松开：仅用于结束"按住范围拾取"（长按吸 2m 内的散落物）。
		// 拾取本身仍然只在 Started 触发一次，避免 Triggered 每帧重放导致动画循环。
		EnhancedInputComponent->BindAction(PickAction, ETriggerEvent::Completed, this, &AShootCharacter::PickReleased);
		EnhancedInputComponent->BindAction(PickAction, ETriggerEvent::Canceled, this, &AShootCharacter::CancelFridgePress);

		//PushFood
		EnhancedInputComponent->BindAction(PushFoodAction, ETriggerEvent::Started, this, &AShootCharacter::PushFoodStart);
		EnhancedInputComponent->BindAction(PushFoodAction, ETriggerEvent::Canceled, this, &AShootCharacter::CancelPotAim);
		EnhancedInputComponent->BindAction(PushFoodAction, ETriggerEvent::Completed, this, &AShootCharacter::PushFoodComplete);


		EnhancedInputComponent->BindAction(WheelAction, ETriggerEvent::Triggered, this, &AShootCharacter::OnMouseWheelAxis);

		// 打开/关闭统一界面 (Tab)：商城 / 小店成长簿 等页签都在里面。
		// 与 Pick 一样走 Enhanced Input；用 Started（按下瞬间一次），避免按住期间反复开合。
		if (ToggleMenuAction)
		{
			EnhancedInputComponent->BindAction(ToggleMenuAction, ETriggerEvent::Started, this, &AShootCharacter::TogglePlayerMenu);
		}

		// 冲刺 (LeftShift)：按住提速 + 相机 FOV 拉大做速度感，松开恢复
		if (RushAction)
		{
			EnhancedInputComponent->BindAction(RushAction, ETriggerEvent::Started, this, &AShootCharacter::RushStart);
			EnhancedInputComponent->BindAction(RushAction, ETriggerEvent::Completed, this, &AShootCharacter::RushEnd);
		}

	}

	else
	{
		UE_LOG(LogShoot, Error, TEXT("'%s' Failed to find an Enhanced Input component! This template is built to use the Enhanced Input system. If you intend to use the legacy system, then you will need to update this C++ file."), *GetNameSafe(this));
	}
}

void AShootCharacter::Move(const FInputActionValue& Value)
{
	FVector2D MovementVector = Value.Get<FVector2D>();
	DoMove(MovementVector.X, MovementVector.Y);
}

void AShootCharacter::Look(const FInputActionValue& Value)
{
	FVector2D LookAxisVector = Value.Get<FVector2D>();
	DoLook(LookAxisVector.X, LookAxisVector.Y);
}

void AShootCharacter::ResourceAttack(const FInputActionValue& Value)
{
	if (SpawnerSelectionWidget || TryOpenSpawnerSelection() || IsInKitchenInteractionArea()) return;
	if (AWeapon* Weapon = GetEqiuppedWeapon(); Weapon && Weapon->IsResourceTool()) DoAttack();
}

void AShootCharacter::Attack(const FInputActionValue& Value)
{
	if (SpawnerSelectionWidget || IsInKitchenInteractionArea()) return;
	if (AWeapon* Weapon = GetEqiuppedWeapon(); Weapon && Weapon->IsResourceTool()) return;
	if (CanAttack())
	{
		DoAttack();
	}
}

void AShootCharacter::RushStart(const FInputActionValue& Value)
{
	if (bIsSprinting)
	{
		return;
	}
	// 死亡 / 修理 / 攻击中不允许冲刺（这些状态下移动本身受限，强行提速会打架）
	if (CharacterState == ECharacterState::ECS_Dead
		|| CharacterState == ECharacterState::ECS_Repairing
		|| CharacterActionState == ECharacterActionState::EAS_Attacking)
	{
		return;
	}

	bIsSprinting = true;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = SprintSpeed;
	Move->MaxAcceleration = SprintAcceleration;
	Move->RotationRate = FRotator(0.f, SprintRotationRate, 0.f);

	// 起步脉冲默认关闭：速度阶跃（600→900 一帧完成）会让弹簧臂相机先被甩开再追上，
	// 视觉上就是镜头猛地往前一突。现在靠 SprintAcceleration 在 ~0.06s 内平滑到速。
	if (bSprintInstantBurst && Move->IsMovingOnGround())
	{
		const FVector Dir = FVector(Move->Velocity.X, Move->Velocity.Y, 0.f).GetSafeNormal();
		if (!Dir.IsNearlyZero())
		{
			Move->Velocity = Dir * SprintSpeed;
		}
	}

	TargetFOV = SprintFOV; // FOV 与相机跟随在 Tick 中平滑逼近
}

void AShootCharacter::RushEnd(const FInputActionValue& Value)
{
	if (!bIsSprinting)
	{
		return;
	}
	bIsSprinting = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = WalkSpeed;
	Move->MaxAcceleration = WalkAcceleration;
	Move->RotationRate = FRotator(0.f, WalkRotationRate, 0.f);

	TargetFOV = NormalFOV; // 松开后靠 BrakingDeceleration 自然回落，不硬切速度
}

void AShootCharacter::Pick(const FInputActionValue& Value)
{
	if (FridgeWidget) return;
	if (const auto* Routing = FindComponentByClass<UPowerRoutingComponent>(); Routing && Routing->bPlayingConnectionShot) return;
	// 记录"E 正被按住"：长按由 TickRangePick 转为范围拾取（短按仍然只做一次普通交互）。
	// 缓冲补执行的那次不算按住，否则松手事件已经过去，会永远停留在"按住"状态。
	if (!bConsumingBufferedPick)
	{
		bPickHeld = true;
		PickHeldTime = 0.f;
		RangePickCooldown = 0.f;
	}

	// ============================================================================
	// 交互分发：从"19 层写死的 if-else 优先级链"改为"分层 + 同层按距离决胜"。
	//
	// 旧逻辑的痛点：优先级是硬编码的，只要站在大门/招揽台/餐桌的判定球内，
	// 按 E 永远只做那件事，脚边的食物根本捡不起来；锅煮好时同理（取菜永远压过拾取）。
	//
	// 新逻辑：把所有"此刻可执行"的交互都收集成候选，分四层：
	//   Tier 0  必须响应      —— 手上脏碟（只能交还洗碗机，禁止放下）、已打开的对话
	//   Tier 1  交付手持物品   —— 上菜台 / 端给客人 / 投入研究炉
	//   Tier 2  环境交互       —— 门 / 招揽 / 餐桌 / 仓库 / 植物 / 出锅 / 修理 / 生成箱 / 拾取
	//                            同层内按"角色到目标包围盒最近点"的距离决胜，谁近谁生效
	//   Tier 3  兜底          —— 放下手上的东西
	// 排序后依次尝试，第一个"消费了这次按键"的动作生效；返回 false 表示这次没做成，
	// 让下一个候选接手（例如研究炉拒绝了无效食材，就继续尝试拾取脚下的东西）。
	// ============================================================================
	// ---- 交互动画播放中：记一次缓冲，动画结束后补执行 ----
	// 旧行为：动画期间按 E 完全被吞（Pick 只在 Started 触发，动画中的按键没人处理）；
	// 若直接放行，又会在动画中途触发"放下→再拾取"，表现为抖动。
	// 缓冲把这次按键延后到动画结束，既不吃键也不打断当前动作。
	if (IsInteractionAnimPlaying())
	{
		BufferPickInput();
		return;
	}

	// 突发事件：靠近老鼠等害虫时按 E 抓取（优先级高，避免被植物/拾取分支截走）
	if (OverlappingPest && IsValid(OverlappingPest))
	{
		if (OverlappingPest->TryCatch(this))
		{
			OverlappingPest = nullptr;
			RefreshAllInteractionTargets();
			UpdateInteractionPrompt();
			return;
		}
	}

	TArray<FInteractOption, TInlineAllocator<12>> Options;
	BuildInteractionOptions(Options);

	// 分层排序：Tier 小的先；同层按距离近的先；完全同分时保持加入顺序（StableSort）
	Options.StableSort(InteractionOptionLess);

	for (const FInteractOption& Option : Options)
	{
		if (Option.Run())
		{
			RefreshAllInteractionTargets();
			UpdateInteractionPrompt();
			if (InteractionDebug::IsEnabled() && GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 1.5f, FColor::Cyan,
					FString::Printf(TEXT("[交互] %s  (Tier %d / %.0fcm / 朝向分 %.0f)"),
						*Option.Name, Option.Tier, Option.Dist, Option.Score));
			}
			return;
		}
	}
}

// ============================================================================
// 交互朝向：谁近不算数，还要看脸朝哪
// ============================================================================
FVector AShootCharacter::GetInteractionFacing() const
{
	// 角色是 bOrientRotationToMovement：脸永远朝着移动方向，停下来也保持最后朝向。
	// 这正是玩家心里的"正前方"。控制器/相机朝向只在极端情况下兜底。
	FVector Facing = GetActorForwardVector();
	Facing.Z = 0.f;
	if (!Facing.Normalize())
	{
		if (const AController* C = GetController())
		{
			Facing = C->GetControlRotation().Vector();
			Facing.Z = 0.f;
			Facing.Normalize();
		}
	}
	return Facing.IsNearlyZero() ? FVector::ForwardVector : Facing;
}

float AShootCharacter::GetInteractionDistanceTo(const AActor* Target) const
{
	if (!Target)
	{
		return FLT_MAX;
	}
	const FVector MyLoc = GetActorLocation();
	const FBox B = GetInteractionTargetBounds(*Target);
	return B.IsValid
		? FVector::Dist(MyLoc, B.GetClosestPointTo(MyLoc))
		: FVector::Dist(MyLoc, Target->GetActorLocation());
}

float AShootCharacter::GetFacingWeightedDistance(const AActor* Target) const
{
	const float Dist = GetInteractionDistanceTo(Target);
	if (!Target || Dist >= FLT_MAX)
	{
		return FLT_MAX;
	}

	const float Weight = InteractionFacing::GetPenaltyScale();
	if (Weight <= 0.f || Dist <= KINDA_SMALL_NUMBER)
	{
		return Dist;
	}

	const FVector MyLoc = GetActorLocation();
	const FBox B = GetInteractionTargetBounds(*Target);
	const FVector Closest = B.IsValid ? B.GetClosestPointTo(MyLoc) : Target->GetActorLocation();

	FVector ToTarget = Closest - MyLoc;
	ToTarget.Z = 0.f;
	const float Horiz = ToTarget.Size();
	if (Horiz < 30.f)
	{
		// 头顶/脚下：水平方向退化成噪声，硬算角度会随机偏向，直接不做惩罚
		return Dist;
	}

	const float Cos = FVector::DotProduct(ToTarget / Horiz, GetInteractionFacing());
	// 偏离度：正前方 cos=1 → 0；正侧面 cos=0 → 0.5；正后方 cos=-1 → 1
	const float OffFront = FMath::Clamp((1.f - Cos) * 0.5f, 0.f, 1.f);
	return Dist * (1.f + Weight * OffFront);
}

void AShootCharacter::BuildInteractionOptions(TArray<FInteractOption, TInlineAllocator<12>>& OutOptions, AGuestCharacter** WaitingCustomer)
{
	if (const auto* Routing = FindComponentByClass<UPowerRoutingComponent>(); Routing && Routing->bPlayingConnectionShot) return;
	constexpr int32 TierForce = 0;
	constexpr int32 TierHandover = 1;
	constexpr int32 TierWorld = 2;
	constexpr int32 TierAmbient = 3;
	constexpr int32 TierFallback = 4;

	// 到目标的交互距离：用包围盒最近点（大件设备不会因为 pivot 远而被算得比小物件远）
	auto DistTo = [this](const AActor* Target) -> float
	{
		return GetInteractionDistanceTo(Target);
	};

	// Dist 只用于显示；真正排序用 Score —— 背后的目标会被按偏离度放大，
	// 于是"背后 40cm 的蔬菜"不会再抢走"正前方 90cm 的蔬菜"。权重来自 Shoot.InteractFacing。
	auto AddOption = [this, &OutOptions](int32 Tier, float Dist, const TCHAR* Name, AActor* Target, TFunction<bool()>&& Run)
	{
		FInteractOption Option;
		Option.Tier = Tier;
		Option.Dist = Dist;
		// 没有具体目标（Tier 0 / 放下）时 Dist 是 0，恒排在同层最前，不需要惩罚
		Option.Score = (Target && Dist > 0.f) ? GetFacingWeightedDistance(Target) : Dist;
		Option.Name = Name;
		Option.Target = Target;
		Option.Run = MoveTemp(Run);
		OutOptions.Add(MoveTemp(Option));
	};

	bool bCanCollectPayment = false;
	AGuestCharacter* Following = nullptr;
	TArray<AGuestCharacter*, TInlineAllocator<4>> Arrivals;
	for (TActorIterator<AGuestCharacter> It(GetWorld()); It; ++It)
	{
		if (WaitingCustomer && It->GuestState == EGuestState::WaitingToPay && It->HasUnpaidBill())
			*WaitingCustomer = *It;
		if (AActor* Register = It->GetCashierForPlayer(this))
		{
			bCanCollectPayment = true;
			AGuestCharacter* Customer = *It;
			AddOption(TierForce, DistTo(Register), TEXT("收钱"), Register,
				[this, Customer]() { return Customer->CollectTableBill(this); });
		}
		if (It->Follows(this)) Following = *It;
		if (It->CanGreet(this)) Arrivals.Add(*It);
	}
	if (Following)
	{
		for (AChairSeat* Seat : OverlappingChairSeats)
		{
			if (!IsValid(Seat) || !Seat->CanOccupy()) continue;
			const TCHAR* SeatLabel = Following->bWantsWindowSeat && Seat->IsWindowSeat() ? TEXT("请客人坐窗边") : TEXT("请客人入座");
			AddOption(TierForce, DistTo(Seat), SeatLabel, Seat,
				[this, Following, Seat]() { return Following->OfferSeat(this, Seat); });
			// Two chairs can share the same table bounds. Rank their actual sit sockets instead.
			OutOptions.Last().Score = FVector::Dist2D(GetActorLocation(), Seat->GetSitTransform().GetLocation());
		}
	}
	else for (AGuestCharacter* Arrival : Arrivals)
	{
		AddOption(TierForce, DistTo(Arrival), TEXT("这边请"), Arrival,
			[this, Arrival]() { return Arrival->Greet(this); });
	}

	if (APlateCollectionTray* Tray = Cast<APlateCollectionTray>(PickingItem))
	{
		const int32 Count = Tray->GetPlateCount();
		if (OverlappingDishwasher && Count > 0)
		{
			ADishwasher* Washer = OverlappingDishwasher;
			const FString Action = FString::Printf(TEXT("清洗 %d 只盘子"), Count);
			AddOption(TierHandover, DistTo(Washer), *Action, Washer, [Tray, Washer]()
			{
				return Tray->WashPlates(*Washer) > 0;
			});
		}
		else if (OverlappingDishwasher && Tray->GetOwner() == OverlappingDishwasher)
		{
			ADishwasher* Washer = OverlappingDishwasher;
			AddOption(TierWorld, DistTo(Washer), TEXT("放回收碟托盘"), Washer, [this, Washer]()
			{
				return Washer->ReturnCollectionTray(*this);
			});
		}

		const FString Action = Tray->HasRoom()
			? FString::Printf(TEXT("收碟到托盘  %d/%d"), Count, Tray->Capacity)
			: FString::Printf(TEXT("托盘已满  %d/%d · 去洗碗机"), Count, Tray->Capacity);
		if (AItemActor* Plate = OverlappingEmptyPlate)
		{
			AddOption(TierWorld, DistTo(Plate), *Action, Plate, [this, Tray, Plate]()
			{
				if (!Tray->HasRoom())
				{
					return true;
				}
				if (Plate->PickUpByPlayer(this))
				{
					RemoveOverlappingEmptyPlate(Plate);
					return true;
				}
				return false;
			});
		}
		else if (AChairSeat* Seat = OverlappingChairSeat; Seat && IsValid(Seat->DirtyPlate))
		{
			AddOption(TierWorld, DistTo(Seat), *Action, Seat, [this, Tray, Seat]()
			{
				return !Tray->HasRoom() || Seat->TryCollectPlateByPlayer(this);
			});
		}
		return;
	}

	if (!PickingItem && OverlappingDishwasher && OverlappingDishwasher->HasDockedTray())
	{
		ADishwasher* Washer = OverlappingDishwasher;
		AddOption(TierWorld, DistTo(Washer), TEXT("拿收碟托盘"), Washer, [this, Washer]()
		{
			return Washer->TakeCollectionTray(*this);
		});
	}

	// ---------------- Tier 0：必须响应 ----------------
	// 手上拿着脏碟：唯一出路是走到洗碗机按 E 交还（可用碟子数 +1）。
	// 禁止放下/丢弃/拿去做菜，否则碟子会丢失导致可用碟子数永远无法恢复，
	// 所以这一层无论距离多远都优先，且一定消费按键。
	if (PickingItem && PickingItem->bIsDirtyPlate && (!bCanCollectPayment || OverlappingDishwasher))
	{
		AddOption(TierForce, 0.f, TEXT("交还脏碟"), OverlappingDishwasher, [this]()
		{
			if (OverlappingDishwasher && OverlappingDishwasher->SubmitPlate(PickingItem))
			{
				ClearHeldItemState();
				ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::ReturnPlate, INDEX_NONE, OverlappingDishwasher);
				return true;
			}
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Yellow, TEXT("[脏碟] 请走到洗碗机旁按 E 交还清洗"));
			}
			return true;
		});
	}

	// 对话已打开：再按 E 关闭（未打开则在 Tier 2 参与距离竞争）
	if (OverlappingDialogue && OverlappingDialogue->IsDialogueOpen())
	{
		AddOption(TierForce, 0.f, TEXT("关闭对话"), OverlappingDialogue->GetOwner(), [this]()
		{
			OverlappingDialogue->CloseDialogue();
			return true;
		});
	}

	// ---------------- Tier 1：交付手持物品 ----------------
	// 手上拿着东西时，"把手上的东西交出去"比脚边任何东西都更符合意图。
	if (PickingItem && !PickingItem->bIsDirtyPlate)
	{
		// 食谱册已并入厨房研究炉（同一 Actor 挂 RecipeJournal Tag）：Journal 身份不再屏蔽投料。
		if (OverlappingResearchStove && PickingItem->IsLooseIngredient() && !PickingItem->bNeedsReheating)
		{
			AddOption(TierHandover, DistTo(OverlappingResearchStove), TEXT("投入研究炉"), OverlappingResearchStove, [this]()
			{
				if (OverlappingResearchStove->AddFood(PickingItem))
				{
					ClearHeldItemState();
					return true;
				}
				return false; // 研究中/无效食材：不消费按键，交给下一个候选
			});
		}

		// 上菜改到餐桌上完成：端着菜站在餐桌旁 → 直接给这桌客人上菜。
		// 留在 Tier 1 是为了保住原来的手感：端着菜时"上菜"永远压过脚边的植物/垃圾。
		if (OverlappingChairSeat && OverlappingChairSeat->CanPlayerServeDish(this))
		{
			AChairSeat* Seat = OverlappingChairSeat;
			AddOption(TierHandover, DistTo(Seat), TEXT("上菜"), Seat, [this, Seat]()
			{
				return Seat->TryInteractByPlayer(this);
			});
		}

		// 出餐台逻辑已移除：上菜统一走"餐桌旁按 E 直接给客人"路径（OverlappingChairSeat），
		// 收钱走收银台（CashRegister Tag / GetCashierForPlayer）。
	}

	// 手上拿着外出背包：与仓库交互 = 背包入库 + 背包脱手放在仓库旁边
	if (OverlappingWarehouse && Cast<AOutdoorBasket>(PickingItem))
	{
		AddOption(TierHandover, DistTo(OverlappingWarehouse), TEXT("存入仓库（背包）"), OverlappingWarehouse, [this]()
		{
			return DepositBasketToWarehouse(OverlappingWarehouse);
		});
	}

	// 第三天备货引导：搬着货物箱到冰箱按 E，把箱内购买的番茄 / 鸡蛋存入冰箱
	if (OverlappingWarehouse && PickingItem && PickingItem->bIsSupplyBox)
	{
		AddOption(TierHandover, DistTo(OverlappingWarehouse), TEXT("把货物存进冰箱"), OverlappingWarehouse, [this]()
		{
			AStorageWarehouse* Fridge = OverlappingWarehouse;
			AItemActor* Box = PickingItem;
			if (!Fridge || !IsValid(Box)) return false;
			const int32 Stored = Fridge->DepositSupplyBox(Box);
			if (Stored > 0)
			{
				ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::StoreSupplyBox, INDEX_NONE, Fridge);
				ClearHeldItemState();
				Box->SupplyBoxContents.Empty();
				Box->Destroy();
			}
			else
			{
				ShowSimpleToast(TEXT("货物箱"), TEXT("冰箱没有空位，先腾出空间再存"), FLinearColor(0.82f, 0.48f, 0.13f));
			}
			return true;
		});
	}

	// ---------------- Tier 2：环境交互（同层按距离决胜） ----------------
	if (!PickingItem && IsPlayerControlled())
	{
		for (TActorIterator<APowerConnectionPoint> It(GetWorld()); It; ++It)
		{
			APowerConnectionPoint* Point = *It;
			if (!Point->CanInteract(this) || !HasInteractionLineOfSight(Point)) continue;
			const FString Action = Point->GetInteractionLabel(this);
			const float Distance = FVector::Dist2D(GetActorLocation(), Point->GetActorLocation());
			AddOption(TierWorld, Distance, *Action, Point, [this, Point]() { return Point->Interact(this); });
			const FVector Direction = (Point->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
			const float OffFront = FMath::Clamp((1.f - FVector::DotProduct(Direction, GetInteractionFacing())) * 0.5f, 0.f, 1.f);
			OutOptions.Last().Score = Distance * (1.f + InteractionFacing::GetPenaltyScale() * OffFront);
		}
	}
	if (!PickingItem)
	{
		TArray<FOverlapResult> NearbyTrunks;
		FCollisionObjectQueryParams Objects;
		Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
		FCollisionQueryParams Query(SCENE_QUERY_STAT(TreeInteraction), false, this);
		if (EquippedWeapon) Query.AddIgnoredActor(EquippedWeapon);
		const FVector StrikeStart = GetActorLocation() - FVector(0.f, 0.f, 20.f);
		GetWorld()->OverlapMultiByObjectType(NearbyTrunks, StrikeStart, FQuat::Identity, Objects, FCollisionShape::MakeSphere(200.f), Query);
		TSet<AChoppableTree*> SeenTrees;
		for (const FOverlapResult& Overlap : NearbyTrunks)
		{
			AChoppableTree* Tree = Cast<AChoppableTree>(Overlap.GetActor());
			if (!IsValid(Tree) || Tree->bFelled || SeenTrees.Contains(Tree)) continue;
			SeenTrees.Add(Tree);
			const FVector Offset = Tree->GetActorLocation() - GetActorLocation();
			const float Distance = Offset.Size2D();
			if (Distance > 190.f || FMath::Abs(Offset.Z) > 200.f) continue;
			FCollisionQueryParams SightQuery = Query;
			SightQuery.AddIgnoredActor(Tree);
			FHitResult Obstacle;
			const FVector StrikeEnd(Tree->GetActorLocation().X, Tree->GetActorLocation().Y, StrikeStart.Z);
			if (GetWorld()->LineTraceSingleByChannel(Obstacle, StrikeStart, StrikeEnd, ECC_Visibility, SightQuery)) continue;
			const bool bHasAxe = EquippedWeapon && EquippedWeapon->CanChopTrees();
			const bool bAttacking = CharacterActionState == ECharacterActionState::EAS_Attacking;
			const FString Label = !bHasAxe ? TEXT("需要装备斧头") : bAttacking ? TEXT("砍伐中")
				: FString::Printf(TEXT("砍伐（%d/%d）"), Tree->HitsReceived, Tree->GetRequiredHits());
			AddOption(TierWorld, Distance, *Label, Tree, [this, Tree]()
			{
				if (IsValid(Tree) && !Tree->bFelled && EquippedWeapon && EquippedWeapon->CanChopTrees() && CanAttack())
				{
					const FVector Direction = Tree->GetActorLocation() - GetActorLocation();
					SetActorRotation(FRotator(0.f, Direction.Rotation().Yaw, 0.f));
					DoAttack();
				}
				return true;
			});
			const float OffFront = FMath::Clamp((1.f - FVector::DotProduct(Offset.GetSafeNormal2D(), GetInteractionFacing())) * 0.5f, 0.f, 1.f);
			OutOptions.Last().Score = Distance * (1.f + InteractionFacing::GetPenaltyScale() * OffFront);
			if (!bHasAxe || bAttacking) OutOptions.Last().HintKey = FInteractOption::EHintKey::None;
		}
		TArray<FOverlapResult> NearbyRocks;
		const FVector MiningStart = GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 35.f);
		GetWorld()->OverlapMultiByObjectType(NearbyRocks, MiningStart, FQuat::Identity, Objects, FCollisionShape::MakeSphere(200.f), Query);
		TSet<AClearableRock*> SeenRocks;
		for (const FOverlapResult& Overlap : NearbyRocks)
		{
			AClearableRock* Rock = Cast<AClearableRock>(Overlap.GetActor());
			if (!IsValid(Rock) || Rock->bCleared || SeenRocks.Contains(Rock)) continue;
			SeenRocks.Add(Rock);
			FVector SurfacePoint;
			if (!Overlap.GetComponent() || Overlap.GetComponent()->GetClosestPointOnCollision(MiningStart, SurfacePoint) < 0.f) continue;
			const FVector Offset = SurfacePoint - MiningStart;
			const float Distance = Offset.Size2D();
			if (Distance > 190.f) continue;
			FCollisionQueryParams SightQuery = Query;
			SightQuery.AddIgnoredActor(Rock);
			FHitResult Obstacle;
			const FVector MiningEnd(SurfacePoint.X, SurfacePoint.Y, MiningStart.Z);
			if (GetWorld()->LineTraceSingleByChannel(Obstacle, MiningStart, MiningEnd, ECC_Visibility, SightQuery)) continue;
			const bool bHasPickaxe = EquippedWeapon && EquippedWeapon->CanMineRocks();
			const bool bAttacking = CharacterActionState == ECharacterActionState::EAS_Attacking;
			const FString Label = !bHasPickaxe ? TEXT("需要装备镐头") : bAttacking ? TEXT("敲击中")
				: FString::Printf(TEXT("敲石（剩余 %.0f）"), Rock->RemainingHealth);
			AddOption(TierWorld, Distance, *Label, Rock, [this, Rock, MiningEnd]()
			{
				if (IsValid(Rock) && !Rock->bCleared && EquippedWeapon && EquippedWeapon->CanMineRocks() && CanAttack())
				{
					const FVector Direction = MiningEnd - GetActorLocation();
					SetActorRotation(FRotator(0.f, Direction.Rotation().Yaw, 0.f));
					DoAttack();
				}
				return true;
			});
			const float OffFront = FMath::Clamp((1.f - FVector::DotProduct(Offset.GetSafeNormal2D(), GetInteractionFacing())) * 0.5f, 0.f, 1.f);
			OutOptions.Last().Score = Distance * (1.f + InteractionFacing::GetPenaltyScale() * OffFront);
			if (!bHasPickaxe || bAttacking) OutOptions.Last().HintKey = FInteractOption::EHintKey::None;
		}
	}
	if (!PickingItem && CookingMachine && CookingMachine->IsAttentionAvailable())
	{
		ACookingMachine* Pan = CookingMachine;
		AddOption(TierWorld, DistTo(Pan), TEXT("翻面"), Pan,
			[this, Pan]() { return Pan->PerformAttentionFor(Cast<APlayerController>(GetController())); });
	}

	// （出餐台"取菜"交互已随出餐台逻辑移除）

	// 植物：浇水 / 驱虫 / 收获
	if (IsValid(OverlappingPlant) && (OverlappingPlant->CanHarvest()
		|| (!OverlappingPlant->UsesWildHarvest() && (OverlappingPlant->HasPest() || OverlappingPlant->NeedsWater()))))
	{
		// 背着篮子且该果实不能入篮（如生菜）：提示文字提前说明只能手持采摘
		const bool bHarvestNeedsFreeHand = GetEquippedBasket() != nullptr
			&& OverlappingPlant->UsesWildHarvest() && OverlappingPlant->CanHarvest()
			&& !OverlappingPlant->CanHarvestFruitStoreInBasket();
		AddOption(TierWorld, DistTo(OverlappingPlant),
			bHarvestNeedsFreeHand && !OverlappingPlant->IsShakeTree() ? TEXT("放下篮子后采摘") : OverlappingPlant->GetInteractionVerb(), OverlappingPlant, [this]()
		{
			InteractWithPlant();
			return true;
		});
		if (bHarvestNeedsFreeHand && !OverlappingPlant->IsShakeTree()) OutOptions.Last().HintKey = FInteractOption::EHintKey::Toss;
	}

	// 就餐区散落物：按 E 清理垃圾 / 积水（同层与其他环境交互按距离决胜）
	if (IsValid(OverlappingMess))
	{
		AddOption(TierWorld, DistTo(OverlappingMess), *OverlappingMess->GetCleanActionText().ToString(), OverlappingMess, [this]()
		{
			if (IsValid(OverlappingMess))
			{
				OverlappingMess->TryClean(this);
			}
			return true;
		});
	}

	for (AChairSeat* Seat : OverlappingChairSeats)
	{
		if (!IsValid(Seat) || !Seat->CanPlayerCleanTableMess(this)) continue;
		AActor* Mess = Seat->GetTableMessActor();
		AActor* Target = IsValid(Mess) ? Mess : Seat;
		if (!HasInteractionLineOfSight(Target)) continue;
		AddOption(TierWorld, DistTo(Target), TEXT("擦拭"), Target, [this, Seat]()
		{
			return Seat->TryCleanTableMess(this);
		});
	}

	// 通用对话（未打开时）
	if (OverlappingDialogue && !OverlappingDialogue->IsDialogueOpen())
	{
		AddOption(TierWorld, DistTo(OverlappingDialogue->GetOwner()), *OverlappingDialogue->GetInteractionLabel(), OverlappingDialogue->GetOwner(), [this]()
		{
			OverlappingDialogue->StartDialogue(this);
			return true;
		});
	}

	// 大门：开门营业
	if (OverlappingGate)
	{
		const auto* Kitchen = GetGameInstance<UBaseGameInstance>();
		auto* Clock = Kitchen && Kitchen->businessSimulation ? Kitchen->businessSimulation->TimeSystem.Get() : nullptr;
		const bool bRest = Clock && Clock->GetBusinessDayNumber() == 1 && Clock->IsEndOfDayReached()
			&& UGameplayStatics::GetCurrentLevelName(this) == TEXT("Kitchen_New");
		AddOption(TierWorld, DistTo(OverlappingGate), bRest ? TEXT("休息，进入第二天") : (Clock && Clock->IsBusinessOpen() ? TEXT("今日菜单 / 打烊") : TEXT("营业")), OverlappingGate, [this, bRest, Clock]()
		{
			if (bRest) Clock->BeginNextBusinessDay();
			else return OverlappingGate->OpenMenu(Cast<APlayerController>(GetController()));
			return true;
		});
	}

	// 招揽台：招揽顾客
	if (OverlappingAttractCounter)
	{
		AddOption(TierWorld, DistTo(OverlappingAttractCounter), TEXT("招揽顾客"), OverlappingAttractCounter, [this]()
		{
			OverlappingAttractCounter->AttractCustomers();
			return true;
		});
	}

	// 餐桌：点单 / 收空碟（上菜见 Tier 1 的"上菜"候选；客人身上的交互已全部并入餐桌）
	// 只有此刻按 E 真能办成事才加入候选：空桌、客人入座中、已上菜用餐中、空手等上菜时
	// 按 E 都没有实际结果，不显示 E 交互提示与高亮
	const bool bSeatCanClean = OverlappingChairSeat && OverlappingChairSeat->CanPlayerCleanTableMess(this);
	const bool bSeatCanTakeOrder = !bSeatCanClean && OverlappingChairSeat && OverlappingChairSeat->CanPlayerTakeOrder(this);
	const bool bSeatCanCollectPlate = !bSeatCanClean && OverlappingChairSeat && OverlappingChairSeat->CanPlayerCollectPlate(this);
	if (bSeatCanTakeOrder || bSeatCanCollectPlate)
	{
		// 提示文字按此刻能做的事实时变化：空手站过去看到的就是"点单"，而不是笼统的"餐桌"
		const TCHAR* SeatAction = bSeatCanTakeOrder ? TEXT("接单") : TEXT("收走空碟");

		AddOption(TierWorld, DistTo(OverlappingChairSeat), SeatAction, OverlappingChairSeat, [this]()
		{
			return OverlappingChairSeat->TryInteractByPlayer(this);
		});
	}
	else if (!bSeatCanClean && !PickingItem && OverlappingChairSeat && OverlappingChairSeat->CanPlayerServeDish(this))
	{
		AChairSeat* Seat = OverlappingChairSeat;
		AddOption(TierAmbient, DistTo(Seat), TEXT("查看订单"), Seat, [this, Seat]()
		{
			return Seat->TryInteractByPlayer(this);
		});
	}

	// 收走空碟 → 变成手上脏碟
	if (OverlappingEmptyPlate && !PickingItem)
	{
		AItemActor* Plate = OverlappingEmptyPlate;
		AddOption(TierWorld, DistTo(Plate), TEXT("收走空碟"), Plate, [this, Plate]()
		{
			if (Plate->PickUpByPlayer(this))
			{
				// 收走后从候选集注销（物体会转为手持脏碟），立即重选下一个空碟
				RemoveOverlappingEmptyPlate(Plate);
				return true;
			}
			return false;
		});
	}

	if (OverlappingResearchStove && (!PickingItem || GetEquippedBasket()))
	{
		AResearchStove* Station = OverlappingResearchStove;
		if (!Station->bResearching)
			AddOption(TierWorld, DistTo(Station), TEXT("翻开菜谱册"), Station,
				[this, Station]() { return Station->OpenStation(this); });
	}

	// 灶台/锅：煮好了 → 出锅（切菜生成物需要先放下手上的东西）
	if (MachineCookFinished() && CookingMachine)
	{
		const float MDist = DistTo(CookingMachine);
		if (IsSpawnOther())
		{
			if (GetEquippedBasket())
			{
				AddOption(TierWorld, MDist, TEXT("放下采集篮"), CookingMachine, []() { return true; });
				OutOptions.Last().HintKey = FInteractOption::EHintKey::Toss;
			}
			else if (NeedDropDown())
			{
				AddOption(TierWorld, MDist, TEXT("放下手持物"), CookingMachine, [this]()
				{
					DoDropDown();
					return true;
				});
			}
			else
			{
				AddOption(TierWorld, MDist, TEXT("取出切好的菜"), CookingMachine, [this]()
				{
					DoSpwanOther();
					return true;
				});
			}
		}
		else
		{
			AddOption(TierWorld, MDist, TEXT("取出成品"), CookingMachine, [this]()
			{
				DoPushDishTest();
				return true;
			});
		}
	}

	// 灶台着火：修理
	if (NeedRepairMachine())
	{
		AddOption(TierWorld, DistTo(CookingMachine), TEXT("修理灶台"), CookingMachine, [this]()
		{
			DoRepair();
			return true;
		});
	}

	// 手上拿着食材：扔进锅
	if (CanThrowToMachine())
	{
		AddOption(TierWorld, DistTo(CookingMachine), TEXT("扔进锅"), CookingMachine, [this]()
		{
			DoThrow();
			return true;
		});
	}

	// 仓库：把背包物品存入（手上物品不受影响；背包为空时无副作用）
	for (TActorIterator<AMicrowave> It(GetWorld()); It; ++It)
	{
		auto* Oven = *It;
		const float Distance = DistTo(Oven);
		if (Distance > 105.f * InteractionScale::Get()) continue;
		const FString Hint = Oven->GetHint(*this);
		if (!Hint.IsEmpty() && HasInteractionLineOfSight(Oven))
		{
			const bool bCanUseNow = !IsValid(Oven->Meal)
				&& (Oven->GetReadyMeal() ? !PickingItem : PickingItem != nullptr);
			AddOption(bCanUseNow ? TierHandover : TierWorld, Distance, *Hint, Oven, [this, Oven]()
			{
				Oven->Interact(*this);
				return true;
			});
			if (!bCanUseNow) OutOptions.Last().HintKey = FInteractOption::EHintKey::None;
		}
	}
	const bool bHoldingKitchenMeal = PickingItem && PickingItem->IsFinishedMeal() && ShopGrowth::IsKitchen(this);
	if (bHoldingKitchenMeal && !bConsumingBufferedPick && IsFacingFridgeForStorage())
	{
		AddOption(TierHandover, DistTo(OverlappingWarehouse), TEXT("将成品连盘冷藏"), OverlappingWarehouse, [this]()
		{
			bPickHeld = false;
			if (!OverlappingWarehouse->StoreMeal(*this))
				ShowSimpleToast(TEXT("冷藏"), TEXT("没有可用的碟子，无法存入成品"), FLinearColor(0.82f, 0.48f, 0.13f));
			return true;
		});
		// The fridge trigger extends to the next appliance. Compare its actual cabinet to the oven.
		if (OverlappingWarehouse->WarehouseMesh->GetStaticMesh())
		{
			const FBox Cabinet = OverlappingWarehouse->WarehouseMesh->Bounds.GetBox();
			const FVector Offset = Cabinet.GetClosestPointTo(GetActorLocation()) - GetActorLocation();
			const float Facing = FVector::DotProduct(Offset.GetSafeNormal2D(), GetInteractionFacing());
			OutOptions.Last().Score = Offset.Size() * (1.f + .5f * InteractionFacing::GetPenaltyScale() * (1.f - Facing));
		}
	}
	else if (OverlappingWarehouse && !PickingItem && IsLocallyControlled() && ShopGrowth::IsKitchen(this))
	{
		const FString Hint = OverlappingWarehouse->bRememberLastFridgeIngredient && LastFridgeIngredient
			? FString::Printf(TEXT("取%s ×1  |  长按换食材"), *LastFridgeIngredientName)
			: TEXT("开冰箱");
		AddOption(TierWorld, DistTo(OverlappingWarehouse), *Hint, OverlappingWarehouse, [this]()
		{
			BeginFridgePress();
			return true;
		});
	}
	else if (OverlappingWarehouse && !bHoldingKitchenMeal)
	{
		AddOption(TierWorld, DistTo(OverlappingWarehouse), TEXT("存入仓库"), OverlappingWarehouse, [this]()
		{
			OverlappingWarehouse->DepositFromInventory(this);
			return true;
		});
	}

	// 生成箱：取料（手上有东西时按 E 应该是"放下"，不参与取料）
	AFoodSpawner* FoodSpawner = Cast<AFoodSpawner>(OverlappingItem);
	if (!PickingItem && IsSpawner() && FoodSpawner && FoodSpawner->SpawnItemActorClass && FoodSpawner->CanSpawn())
	{
		AddOption(TierWorld, DistTo(OverlappingItem), TEXT("取料"), OverlappingItem, [this]()
		{
			DoSpwan();
			return true;
		});
	}

	// 地面/桌面物品：拾取（手上有东西时同理不参与，让位给 Tier 3 的放下）
	// 刚放下的物品有锁定时间，防连按 E "拾取↔放下"抖动
	if (!PickingItem && CanPick() && !IsDropLockActive(OverlappingItem))
	{
		AddOption(TierWorld, DistTo(OverlappingItem), TEXT("拾取"), OverlappingItem, [this]()
		{
			DoPick();
			return true;
		});
	}

	// 手上拿着外出背包：脚边散落的食材（如鸡窝旁的鸡蛋）按 E 直接装进篮子，篮子不脱手。
	// 原先拿着篮子时只有"放下"可选，按 E 会把篮子扔掉，捡不起野外的散落食材
	if (AOutdoorBasket* Basket = GetEquippedBasket())
	{
		AItemActor* Loose = OverlappingItem;
		const bool bLooseIngredient = IsValid(Loose) && Loose != Basket && CanPick()
			&& !Cast<AOutdoorBasket>(Loose) && !Cast<ADish>(Loose)
			&& Loose->bPickable && !Loose->bIsEmptyPlate && !Loose->bIsDirtyPlate
			&& Loose->GetMenuFoodID() < 0 // 做好的成品菜不进篮子
			&& Loose->GetItemState() != EItemState::EIS_Equipped
			&& Loose->GetItemState() != EItemState::EIS_Cooking
			&& !IsDropLockActive(Loose);
		if (bLooseIngredient)
		{
			const bool bStorable = Loose->bCanStoreInBasket;
			AddOption(TierWorld, DistTo(Loose), bStorable ? TEXT("装进篮子") : TEXT("放下篮子后拾取"), Loose, [this, Loose]()
			{
				if (!IsValid(Loose))
				{
					return false;
				}
				if (!Loose->bCanStoreInBasket)
				{
					// 不能入篮的食材：只提示，按键已消费，避免误把篮子扔在地上
					if (GEngine)
					{
						GEngine->AddOnScreenDebugMessage(-1, 2.5f, FColor::Yellow,
							FString::Printf(TEXT("[背包] %s 只能手持携带，请先放下篮子再捡"), *Loose->GetItemDisplayName()));
					}
					return true;
				}

				const FString ItemName = Loose->GetItemDisplayName();
				UTexture2D* ItemIcon = Loose->GetItemIcon(); // 物体会在入篮时销毁，图标先缓存
				// 篮子满时 StoreHarvestInBasket 内部会给提示；同样消费按键，不把篮子放下
				if (StoreHarvestInBasket(Loose, 1)) // 成功后世界上的物体已被销毁，之后不能再访问 Loose
				{
					ShowHarvestHint(ItemName, ItemIcon);
					RefreshBestOverlappingItem(); // 已销毁的引用会在重选时清理，并切到下一个目标
					PlayGatheringMontage();
					if (GEngine)
					{
						GEngine->AddOnScreenDebugMessage(-1, 1.5f, FColor::Green,
							FString::Printf(TEXT("[背包] %s 已装进篮子"), *ItemName));
					}
				}
				return true;
			});
			if (!bStorable) OutOptions.Last().HintKey = FInteractOption::EHintKey::Toss;
		}
	}

	for (TActorIterator<AFireflyAreaVolume> It(GetWorld()); It; ++It)
	{
		AFireflyAreaVolume* Area = *It;
		if (Area->CanInteract(this))
		{
			const float Distance = Area->GetNearestFireflyDistance(GetActorLocation());
			AddOption(TierAmbient, Distance, TEXT("惊扰萤火虫"), Area, [this, Area]()
			{
				return Area->Interact(this);
			});
			OutOptions.Last().Score = Distance;
		}
	}

	// ---------------- Tier 4：兜底 —— 放下手上的东西 ----------------
	// 缓冲消费时不执行：玩家在动画期间按的那一下本意是"继续交互"，
	// 补执行时若变成"把刚捡的东西放下"，手感会更差。
	if (NeedDropDown() && !GetEquippedBasket() && !bConsumingBufferedPick)
	{
		AddOption(TierFallback, FLT_MAX, TEXT("放下"), nullptr, [this]()
		{
			DoDropDown();
			return true;
		});
	}
}

void AShootCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 摘掉植被名牌（Slate 控件由视口持有，必须显式移除）
	if (TSharedPtr<PlantNameTag::SPlantNameTag>* Tag = PlantNameTag::GPlantNameTags.Find(this))
	{
		if (GEngine && GEngine->GameViewport && Tag->IsValid())
		{
			GEngine->GameViewport->RemoveViewportWidgetContent(Tag->ToSharedRef());
		}
		PlantNameTag::GPlantNameTags.Remove(this);
	}

	CloseSpawnerSelection();
	CloseFridge();
	if (AItemActor* Item = HighlightedInteractionItem.Get())
	{
		Item->SetInteractionHighlightForPlayer(this, false);
	}
	HighlightedInteractionItem.Reset();
	if (CheckoutHint) CheckoutHint->RemoveFromParent();
	if (CharacterActionHint) CharacterActionHint->RemoveFromParent();
	LeaveChoppingMode();
	if (IsValid(ChoppingAxe) && ChoppingAxe->GetOwner() == this) ChoppingAxe->Destroy();
	Super::EndPlay(EndPlayReason);
}

void AShootCharacter::UpdateItemInteractionHighlight()
{
	AItemActor* NewItem = IsLocallyControlled() && CharacterState != ECharacterState::ECS_Dead
		&& !IsInteractionAnimPlaying() ? Cast<AItemActor>(InteractionPromptTarget) : nullptr;
	// huanglily：描边只给食物 / 菜盘 / 取料箱；桌台与武器仍只用 E 提示，避免整块台面发亮。
	if (NewItem && (NewItem->IsA<ADesk>() || NewItem->IsA<AWeapon>()))
	{
		NewItem = nullptr;
	}
	if (HighlightedInteractionItem.Get() != NewItem)
	{
		if (AItemActor* OldItem = HighlightedInteractionItem.Get())
		{
			OldItem->SetInteractionHighlightForPlayer(this, false);
		}
		HighlightedInteractionItem = NewItem;
	}
	if (IsValid(NewItem))
	{
		NewItem->SetInteractionHighlightForPlayer(this, true);
	}
}

void AShootCharacter::RefreshInteractionPromptTarget()
{
	InteractionPromptTarget = nullptr;
	InteractionActionLabel.Reset();
	InteractionKeyLabel.Reset();
	AGuestCharacter* WaitingCustomer = nullptr;
	auto* PC = Cast<APlayerController>(GetController());
	if (bEnableInteractionPrompt && PC && PC->GetLocalPlayer() && CharacterState != ECharacterState::ECS_Dead)
	{
		TArray<FInteractOption, TInlineAllocator<12>> Options;
		BuildInteractionOptions(Options, &WaitingCustomer);
		auto HintKey = FInteractOption::EHintKey::Interact;
		if (IsValid(OverlappingPest))
		{
			InteractionPromptTarget = OverlappingPest;
			InteractionActionLabel = TEXT("捉虫");
		}
		else if (!Options.IsEmpty())
		{
			Options.StableSort(InteractionOptionLess);
			InteractionPromptTarget = Options[0].Target;
			InteractionActionLabel = Options[0].Name;
			HintKey = Options[0].HintKey;
		}
		if (InteractionPromptTarget && HintKey != FInteractOption::EHintKey::None)
		{
			auto* Input = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer());
			const auto* Device = UCommonInputSubsystem::Get(PC->GetLocalPlayer());
			const bool bPad = Device && Device->GetCurrentInputType() == ECommonInputType::Gamepad;
			const UInputAction* Action = HintKey == FInteractOption::EHintKey::Toss ? PushFoodAction : PickAction;
			if (Input && Action)
			{
				const TArray<FKey> Keys = Input->QueryKeysMappedToAction(Action);
				const FKey* Key = Keys.FindByPredicate([bPad](const FKey& K) { return K.IsGamepadKey() == bPad; });
				if (!Key && !Keys.IsEmpty()) Key = &Keys[0];
				if (Key)
				{
					InteractionKeyLabel = Key->GetDisplayName(false).ToString();
					const FString Pad = Device ? Device->GetCurrentGamepadName().ToString() : FString();
					const bool bPS = Pad.StartsWith(TEXT("PS")) || Pad.Contains(TEXT("Dual")) || Pad.Contains(TEXT("PlayStation"));
					if (*Key == EKeys::Gamepad_FaceButton_Right) InteractionKeyLabel = bPS ? TEXT("○") : TEXT("B");
					else if (*Key == EKeys::Gamepad_FaceButton_Left) InteractionKeyLabel = bPS ? TEXT("□") : TEXT("X");
					else if (*Key == EKeys::Gamepad_FaceButton_Top) InteractionKeyLabel = bPS ? TEXT("△") : TEXT("Y");
					else if (*Key == EKeys::Gamepad_FaceButton_Bottom) InteractionKeyLabel = bPS ? TEXT("×") : TEXT("A");
				}
			}
		}
	}
	if (WaitingCustomer && !CheckoutHint && PC && PC->GetLocalPlayer())
	{
		CheckoutHint = CreateWidget<UCheckoutHintWidget>(PC);
		if (CheckoutHint) CheckoutHint->AddToPlayerScreen(14);
	}
	if (CheckoutHint)
	{
		CheckoutHint->ShowCustomer(InteractionActionLabel == TEXT("收钱") ? nullptr : WaitingCustomer);
	}
	UpdateItemInteractionHighlight();
}

void AShootCharacter::UpdateInteractionPrompt()
{
	auto* PC = Cast<APlayerController>(GetController());
	const bool bShow = PC && PC->GetLocalPlayer() && !PC->bShowMouseCursor && !FridgeWidget
		&& bEnableInteractionPrompt && IsValid(InteractionPromptTarget) && !InteractionActionLabel.IsEmpty()
		&& CharacterState != ECharacterState::ECS_Dead && !IsInteractionAnimPlaying();
	if (CharacterActionHint && CharacterActionHint->GetOwningPlayer() != PC)
	{
		CharacterActionHint->RemoveFromParent();
		CharacterActionHint = nullptr;
	}
	if (!bShow)
	{
		if (CharacterActionHint) CharacterActionHint->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	if (!CharacterActionHint)
	{
		CharacterActionHint = CreateWidget<UCharacterActionHint>(PC);
		if (!CharacterActionHint) return;
		CharacterActionHint->AddToPlayerScreen(12);
	}
	CharacterActionHint->SetVisibility(ESlateVisibility::HitTestInvisible);
	CharacterActionHint->SetAction(InteractionKeyLabel, InteractionActionLabel);
}

// ============================================================================
// 交互动画期间的输入缓冲
// ============================================================================
bool AShootCharacter::IsInteractionAnimPlaying()
{
	if (!GetMesh())
	{
		return false;
	}
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (!AnimInstance)
	{
		return false;
	}

	// 采集/浇水不改 CharacterActionState（角色一直处于 EAS_Unoccupied 或 EAS_Picking），
	// 所以"动画是否在播"只能看蒙太奇本身
	return (PickMontage && AnimInstance->Montage_IsPlaying(PickMontage))
		|| (PutDownMontage && AnimInstance->Montage_IsPlaying(PutDownMontage))
		|| (GatheringMontage && AnimInstance->Montage_IsPlaying(GatheringMontage))
		|| (WateringMontage && AnimInstance->Montage_IsPlaying(WateringMontage));
}

void AShootCharacter::BufferPickInput()
{
	bHasBufferedPick = true;
	if (GetWorld())
	{
		BufferedPickTime = GetWorld()->GetTimeSeconds();
	}
}

void AShootCharacter::TickBufferedPick(float DeltaTime)
{
	if (!bHasBufferedPick)
	{
		return;
	}

	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (IsInteractionAnimPlaying())
	{
		// 动画过长或被误配成循环：超过窗口就丢弃，不补执行一个"过期的按键"
		if (Now - BufferedPickTime > PickBufferWindow)
		{
			bHasBufferedPick = false;
		}
		return;
	}

	bHasBufferedPick = false;
	bConsumingBufferedPick = true;
	Pick(FInputActionValue());
	bConsumingBufferedPick = false;
}

void AShootCharacter::PickReleased(const FInputActionValue& Value)
{
	if (GetWorldTimerManager().IsTimerActive(FridgeHoldTimer))
	{
		GetWorldTimerManager().ClearTimer(FridgeHoldTimer);
		if (CanUseFridge() && (!ActiveFridge->bRememberLastFridgeIngredient || !TakeFridgeIngredient(LastFridgeIngredient)))
			OpenFridge();
		if (!FridgeWidget) ActiveFridge.Reset();
	}
	bPickHeld = false;
	PickHeldTime = 0.f;
	RangePickCooldown = 0.f;
}

// ============================================================================
// 按住 E 范围拾取（野外收割）：长按超过 RangePickHoldTime 后，
// 每隔 RangePickInterval 把半径内最近的散落物品直接收进背包（不占手）
// ============================================================================
void AShootCharacter::TickRangePick(float DeltaTime)
{
	// 手上拿着脏碟时不收割：脏碟状态不允许做别的动作（原逻辑就这么约束的）
	if (!bRangePickEnabled || !bPickHeld || IsInteractionAnimPlaying()
		|| (PickingItem && PickingItem->bIsDirtyPlate))
	{
		PickHeldTime = 0.f;
		return;
	}

	PickHeldTime += DeltaTime;
	if (PickHeldTime < RangePickHoldTime)
	{
		return; // 还没到长按判定：短按仍然只做一次普通交互
	}

	RangePickCooldown -= DeltaTime;
	if (RangePickCooldown > 0.f)
	{
		return;
	}

	// 贴着设备时不吸：否则站在灶台/上菜台旁长按 E 会把待加工食材吸进背包
	if (HasBlockingInteractionTarget())
	{
		return;
	}

	if (AItemActor* Item = FindNearestRangePickItem())
	{
		RangePickCooldown = RangePickInterval;
		const FString ItemName = Item->GetItemDisplayName();
		UTexture2D* ItemIcon = Item->GetItemIcon(); // 入篮/入包可能销毁物体，图标先缓存
		// 手上拿着外出背包：能入篮的食材优先装进篮子（"带篮子捡鸡蛋"等任务按篮内数量计），
		// 不能入篮 / 篮子已满时才退回原逻辑收进背包
		if (GetEquippedBasket() && Item->bCanStoreInBasket && StoreHarvestInBasket(Item, 1)) // 成功后 Item 已销毁
		{
			ShowHarvestHint(ItemName, ItemIcon);
			RemoveOverlappingItem(Item);
			RefreshBestOverlappingItem();
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 1.f, FColor::Green,
					FString::Printf(TEXT("[范围拾取] %s 已装进篮子"), *ItemName));
			}
		}
		else if (AddItemToInventory(Item)) // 内部销毁世界物体，之后不能再访问 Item
		{
			ShowHarvestHint(ItemName, ItemIcon);
			RemoveOverlappingItem(Item);
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 1.f, FColor::Green,
					FString::Printf(TEXT("[范围拾取] %s 已入背包"), *ItemName));
			}
		}
	}
}

AItemActor* AShootCharacter::FindNearestRangePickItem() const
{
	if (!GetWorld())
	{
		return nullptr;
	}

	AItemActor* Best = nullptr;
	float BestDistSq = FMath::Square(RangePickRadius);
	const FVector MyLoc = GetActorLocation();

	for (TActorIterator<AItemActor> It(GetWorld()); It; ++It)
	{
		AItemActor* Item = *It;
		if (!Item || !IsValid(Item) || Item == PickingItem)
		{
			continue;
		}
		// 空碟/脏碟走各自的交互流程，不能当散落物吸走；外出背包是容器，只能按 E 拿到手上
		if (!Item->bPickable || Item->IsFinishedMeal() || Item->bIsEmptyPlate || Item->bIsDirtyPlate || Cast<AFoodSpawner>(Item) || Cast<AOutdoorBasket>(Item))
		{
			continue;
		}

		const EItemState State = Item->GetItemState();
		if (State == EItemState::EIS_Equipped || State == EItemState::EIS_Cooking)
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(MyLoc, Item->GetActorLocation());
		if (DistSq > BestDistSq)
		{
			continue;
		}
		// 隔着墙/台面的不吸
		if (!HasInteractionLineOfSight(Item))
		{
			continue;
		}

		BestDistSq = DistSq;
		Best = Item;
	}

	return Best;
}

bool AShootCharacter::HasBlockingInteractionTarget() const
{
	// 只列"设备/服务类"：这些位置长按 E 的意图一定是操作设备，不是收割地面散落物
	return CookingMachine != nullptr
		|| OverlappingCounter != nullptr
		|| OverlappingAttractCounter != nullptr
		|| OverlappingGate != nullptr
		|| OverlappingChairSeat != nullptr
		|| OverlappingDishwasher != nullptr
		|| OverlappingResearchStove != nullptr
		|| OverlappingWarehouse != nullptr;
}

 void AShootCharacter::PushFoodStart(const FInputActionValue& Value)
{
	if (GetEquippedBasket())
	{
		if (CanSwitchHarvestBasket())
		{
			DoDropDown();
			RefreshAllInteractionTargets();
		}
		return;
	}
	bIsPKeyHeld = CharacterState == ECharacterState::ECS_Holding && IsValid(PickingItem) && PickingItem->IsLooseIngredient();
	if (bIsPKeyHeld)
	{
		TossHeight = 60.f;
		UpdateTossHint();
	}
}

void AShootCharacter::PushFoodComplete(const FInputActionValue& Value)
{
	if (bIsPKeyHeld) OnPushFoodComplete();
	CancelPotAim();
}

void AShootCharacter::CancelPotAim()
{
	bIsPKeyHeld = false;
	TossHint->SetVisibility(false);
	TossPreview->SetVisibility(false);
}

void AShootCharacter::OnMouseWheelAxis(const FInputActionValue& Value)
{
	if (bIsPKeyHeld) TossHeight = FMath::Clamp(TossHeight + Value.Get<float>() * 12.f, 36.f, 108.f);
}

void AShootCharacter::SetWeaponCollisionEnabled(ECollisionEnabled::Type CollisionEnabled)
{
	//GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, TEXT("SetWeaponCollisionEnabled"));
 	//if (EquippedWeapon == nullptr)
 	//{
 	//	GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, TEXT("SetWeaponCollisionEnabled nil"));
 	//}
	if (EquippedWeapon && EquippedWeapon->GetWeaponBox())
	{
		//GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, FString::Printf(TEXT("SetWeaponCollisionEnabled: %d"),CollisionEnabled));
		//GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, TEXT("SetWeaponCollisionEnabled Come"));
		EquippedWeapon->GetWeaponBox()->SetCollisionEnabled(CollisionEnabled);
		EquippedWeapon->IgnoreActors.Empty();
	}
}

void AShootCharacter::DoMove(float Right, float Forward)
{
	if (GetController() != nullptr)
	{
		// 移动输入断开过至少一帧才允许取消，避免按住方向键时按 E 被立即打断
		const uint64 Frame = GFrameCounter;
		if (Frame > LastMoveInputFrame + 1)
		{
			bInteractCancelArmed = true;
		}
		LastMoveInputFrame = Frame;

		if (IsMoveLockedByInteraction())
		{
			return;
		}
		if (IsCancelableInteractionPlaying())
		{
			if (!bInteractCancelArmed || FVector2D(Right, Forward).Size() < InteractCancelInputThreshold)
			{
				return;
			}
			CancelInteractionByMovement();
		}

		const FRotator Rotation = GetController()->GetControlRotation();
		const FRotator YawRotation(0, Rotation.Yaw, 0);

		const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);

		const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

		AddMovementInput(ForwardDirection, Forward);
		AddMovementInput(RightDirection, Right);
	}
}

void AShootCharacter::DoLook(float Yaw, float Pitch)
{
	if (GetController() != nullptr)
	{
		// 仅保留左右旋转，禁止上下俯仰；俯视模式固定俯仰角，鼠标纵向不再改变视角
		AddControllerYawInput(Yaw);
		// 俯视 / 进入过渡期间禁用俯仰；已不在区域内（含退出过渡）立刻响应，
		// 否则退出时俯仰会被丢掉两三秒，手感发木
		if (bRotationPicth && !bTopDownCameraActive)
		{
			AddControllerPitchInput(Pitch);
		}
		
	}
}

void AShootCharacter::UpdateCameraAreaState()
{
	// 总开关关闭时彻底禁用俯视，区域 Volume 不再覆盖 bUseTopDownCamera
	if (!bUseTopDownCamera)
	{
		bInsideCameraArea = false;
		bTopDownCameraActive = false;
		return;
	}
	if (!bAutoSwitchCameraByAreaVolume || GetWorld() == nullptr)
	{
		bInsideCameraArea = false;
		bTopDownCameraActive = bUseTopDownCamera;
		return;
	}

	const FVector Location = GetActorLocation();
	// 已在区域内时查询半径向外扩张，形成回差，避免站在边界上视角反复切换
	const float ExtraRadius = bInsideCameraArea ? CameraAreaHysteresis : 0.0f;

	bool bInside = false;
	for (TActorIterator<ACameraAreaVolume> It(GetWorld()); It; ++It)
	{
		const ACameraAreaVolume* Area = *It;
		if (Area != nullptr && Area->bCameraAreaActive && Area->IsLocationInside(Location, ExtraRadius))
		{
			bInside = true;
			break;
		}
	}

	bInsideCameraArea = bInside;
	bTopDownCameraActive = bInside;
}

void AShootCharacter::UpdateCameraView()
{
	if (CameraBoom == nullptr)
	{
		return;
	}

	const bool bWasTopDown = bTopDownCameraActive;
	UpdateCameraAreaState();

	if (!bTopDownCameraActive && (bWasTopDown || !bCameraViewInitialized))
	{
		if (AController* CameraController = GetController())
		{
			FRotator EntryRotation = CameraController->GetControlRotation();
			EntryRotation.Pitch = ThirdPersonEntryPitch;
			CameraController->SetControlRotation(EntryRotation);
		}
	}

	const float DeltaTime = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.016f;
	const float TargetAlpha = bTopDownCameraActive ? 1.0f : 0.0f;

	if (!bCameraViewInitialized)
	{
		CameraViewAlpha = TargetAlpha;
		bCameraViewInitialized = true;
	}
	else if (CameraModeBlendSpeed > 0.0f)
	{
		// 退出比进入快：第三人称的纵向视角要尽快回到鼠标方向
		const float BlendSpeed = TargetAlpha < CameraViewAlpha
			? FMath::Max(CameraModeExitBlendSpeed, 0.1f)
			: CameraModeBlendSpeed;
		CameraViewAlpha = FMath::FInterpTo(CameraViewAlpha, TargetAlpha, DeltaTime, BlendSpeed);
		if (FMath::IsNearlyEqual(CameraViewAlpha, TargetAlpha, 0.001f))
		{
			CameraViewAlpha = TargetAlpha;
		}
	}
	else
	{
		CameraViewAlpha = TargetAlpha;
	}
	CameraBoom->ProbeChannel = ECC_GameTraceChannel4;
	CameraBoom->bDoCollisionTest = true;

	// 两种视角统一由世界旋转驱动：切换 bUsePawnControlRotation / 绝对旋转的瞬间会硬跳
	CameraBoom->bUsePawnControlRotation = false;
	if (!CameraBoom->IsUsingAbsoluteRotation())
	{
		CameraBoom->SetUsingAbsoluteRotation(true);
	}

	const FRotator ControlRotation = GetControlRotation();
	const FRotator ThirdPersonRotation(ControlRotation.Pitch, ControlRotation.Yaw, 0.0f);

	FRotator TopDownRotation(TopDownPitch, 0.0f, 0.0f);
	if (bTopDownYawFollowsControl)
	{
		TopDownRotation.Yaw = ControlRotation.Yaw;
	}

	// 两个目标朝向之间按混合权重球面插值，过渡时俯仰、朝向连续变化
	const FRotator DesiredRotation = FQuat::Slerp(
		ThirdPersonRotation.Quaternion(),
		TopDownRotation.Quaternion(),
		CameraViewAlpha).Rotator();
	CameraBoom->SetWorldRotation(DesiredRotation);

	// 臂长随同一权重过渡，保证距离和俯仰同步到位
	const float TargetArm = FMath::Lerp(ThirdPersonArmLength, TopDownArmLength, CameraViewAlpha);
	CameraBoom->TargetArmLength = ArmLengthInterpSpeed > 0.0f
		? FMath::FInterpTo(CameraBoom->TargetArmLength, TargetArm, DeltaTime, ArmLengthInterpSpeed)
		: TargetArm;
}

void AShootCharacter::DoJumpStart()
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		Jump();
		return;
	}

	if (CanJump())
	{
		Jump();
		JumpBufferExpireTime = 0.0;
		return;
	}

	// huanglily：空中按下时先记缓冲，落地那一帧自动补跳，减少“明明按了却没跳”的挫败感
	if (JumpBufferTime > 0.f)
	{
		JumpBufferExpireTime = World->GetTimeSeconds() + JumpBufferTime;
	}
}

bool AShootCharacter::CanJumpInternal_Implementation() const
{
	return Super::CanJumpInternal_Implementation() || CanCoyoteJump();
}

void AShootCharacter::OnJumped_Implementation()
{
	Super::OnJumped_Implementation();

	bUsedAirJump = true;
}

bool AShootCharacter::CanCoyoteJump() const
{
	const UWorld* World = GetWorld();
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!World || !Move || CoyoteTime <= 0.f || bUsedAirJump || Move->IsMovingOnGround())
	{
		return false;
	}
	return static_cast<float>(World->GetTimeSeconds() - LastGroundedTime) <= CoyoteTime;
}

void AShootCharacter::UpdateJumpAssist()
{
	const UWorld* World = GetWorld();
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!World || !Move)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	if (Move->IsMovingOnGround())
	{
		LastGroundedTime = Now;
		bUsedAirJump = false;

		if (JumpBufferExpireTime > 0.0 && Now <= JumpBufferExpireTime && CanJump())
		{
			Jump();
			JumpBufferExpireTime = 0.0;
		}
		return;
	}

	if (JumpBufferExpireTime <= 0.0)
	{
		return;
	}
	if (Now > JumpBufferExpireTime)
	{
		JumpBufferExpireTime = 0.0;
		return;
	}
	if (CanJump())
	{
		Jump();
		JumpBufferExpireTime = 0.0;
	}
}

void AShootCharacter::DoJumpEnd()
{
	StopJumping();
}



void AShootCharacter::DoAttack()
{
	if (!CanAttack()) return;
 	AWeapon* Weapon = GetEqiuppedWeapon();
 	if (Weapon != nullptr)
 	{
 		Weapon->AttachMeshToSocket(RetargetMesh, FName("hand_rSocket"));
 	}
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	UAnimMontage* Montage = Weapon && Weapon->IsResourceTool() && Weapon->ToolAttackMontage
		? Weapon->ToolAttackMontage.Get() : AttackMontage;
	CharacterActionState = ECharacterActionState::EAS_Attacking;
	const float Duration = AnimInstance && Montage ? AnimInstance->Montage_Play(Montage) : 0.f;
	if (Weapon && Weapon->IsResourceTool())
	{
		if (Duration > 0.f)
		{
			for (int32 Section = 0; Section < Montage->GetNumSections(); ++Section)
			{
				AnimInstance->Montage_SetNextSection(Montage->GetSectionName(Section),
					Section + 1 < Montage->GetNumSections() ? Montage->GetSectionName(Section + 1) : NAME_None, Montage);
			}
		}
		Weapon->StartResourceAttack(Duration > 0.f ? Duration : 1.2f, Duration > 0.f ? Montage : nullptr);
	}

}

void AShootCharacter::DoPick()
{
 	if (OverlappingItem == nullptr)
 	{
 		return;
 	}

	if (Cast<AFoodSpawner>(OverlappingItem))
	{
		DoSpwan();
		return;
	}

	if (AWeapon* Weapon = Cast<AWeapon>(OverlappingItem); Weapon && Weapon->IsResourceTool())
	{
		if (AWeapon* Previous = GetEqiuppedWeapon(); Previous && Previous != Weapon)
		{
			Previous->DeAttachMeshToSocket();
			Previous->SetOwner(nullptr);
			Previous->SetItemState(EItemState::EIS_Idle);
			Previous->SetActorLocation(GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 25.f));
		}
		SetEqiuppedWeapon(Weapon);
		Weapon->AttachMeshToSocket(RetargetMesh, FName("hand_rSocket"));
		return;
	}

	// 打烊（未营业）期间：按全局开关把“拾取”重定向为“直接收进背包”，玩家手上不残留物品；
	// 营业时仍走原逻辑（拿在手上）。取不到时钟时按“营业中”处理，不特判。
	if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
	{
		const bool bBusinessOpen = (GI->businessSimulation && GI->businessSimulation->TimeSystem)
			? GI->businessSimulation->TimeSystem->IsBusinessOpen()
			: true;
		if (!bBusinessOpen && GI->bAutoStoreToBackpackWhileClosed && !OverlappingItem->IsFinishedMeal()
			&& !Cast<AOutdoorBasket>(OverlappingItem) && !OverlappingItem->bIsSupplyBox)
		{
		const FString PickedItemName = OverlappingItem->GetItemDisplayName();
		UTexture2D* PickedItemIcon = OverlappingItem->GetItemIcon(); // 入包会销毁物体，图标先缓存
		AddItemToInventory(OverlappingItem); // 内部销毁世界物体并记入背包
		ShowHarvestHint(PickedItemName, PickedItemIcon);
		PlayGatheringMontage(); // 收进背包时播放采集动画（此时动作状态为空闲，可正常播放）
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Green,
					TEXT("[拾取] 打烊期间已自动收进背包"));
			}
			SetOverlappingItem(nullptr);
			return;
		}
	}

 	IsPicking = true;
	AItemActor* PickedItem = OverlappingItem;
	//GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, TEXT("DoPick"));
 	if(OverlappingItem->GetItemState() != EItemState::EIS_Cooking && OverlappingItem->GetItemState() != EItemState::EIS_Equipped) //手上没有食物
	{
		// if (OverlappingItem->ItemType == EItemType::EIT_Spawn && OverlappingItem->SpawnItemActorClass)//如果是需要生成食物的类型，如番茄树，要从番茄树生成一个番茄到手上
		// {
		// 	//这一个放在他的蓝图里处理
		// 	OverlappingItem->OnSpawnActorEvent();
		// 	PlayPickMontage( FName("Pick0")); //pick1 是摘，摘完后应该切到抬
		// 	//原本在c++处理
		// 	//UWorld* World = GetWorld();
		// 	//AItemActor* Spawned = World->SpawnActor<AItemActor>(OverlappingItem->SpawnItemActorClass, GetActorLocation(), GetActorRotation());
		// 	//SetOverlappingItem(Spawned);
		// 	//SetPickingItemStatus();
		// }
		// else
		{
			//如果不是番茄树的情况
			// 拾取会把物品挂到手上，无需再弹“打开背包”的采摘提示
			SetPickingItemStatus();//这一个放在他的蓝图里处理
			if (Cast<AOutdoorBasket>(OverlappingItem))
			{
				// 外出背包是“挂”在手上的，拾取时播放采集动画（AM_Gathering）而不是普通拾取动作
				PlayGatheringMontage();
			}
			else
			{
				PlayPickMontage( FName("Pick0"));
			}
		}
	}

 	IsPicking = false;
	// 第三天备货引导：搬起货物箱即完成「拿起货物」
	if (IsValid(PickedItem) && PickedItem->bIsSupplyBox)
	{
		ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::PickupSupplyBox, INDEX_NONE, PickedItem);
	}
 	//拿到手上后，把Hovering item设置为空，并从候选集移除（物品已 Equipped 挂到手上）
	RemoveOverlappingItem(OverlappingItem);
 	//SetWeaponCollisionEnabled(ECollisionEnabled::NoCollision);

}

 void AShootCharacter::DoSpwan()
 {
 	if (OverlappingItem == nullptr)
 	{
 		return;
 	}
 	//IsPicking = true;
 	//GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, TEXT("DoPick"));
 	if(OverlappingItem->GetItemState() != EItemState::EIS_Cooking && OverlappingItem->GetItemState() != EItemState::EIS_Equipped) //手上没有食物
 	{
 		if (AFoodSpawner* FoodSpawner = Cast<AFoodSpawner>(OverlappingItem))//如果是需要生成食物的类型，如番茄树，要从箱子生成一个番茄到手上
		{
			//箱内还有食材才生成；为空(RemainingCount==0)则不再生成
			if (FoodSpawner->CanSpawn() && FoodSpawner->SpawnItemActorClass)
			{
				//原本在c++处理
				AItemActor* Spawned = FoodSpawner->SpawnIngredientFor(*this);
				if (!IsValid(Spawned)) return;
				SetOverlappingItem(Spawned);
				// 取料直接拿到手上，不再弹“打开背包”的采摘提示
				SetPickingItemStatus();
				FoodSpawner->OnSpawnActorEvent();//广播给蓝图（特效/音效等）
			}
		}
 	}

 	//IsPicking = false;
 	//生成物已拿在手上：从候选集重选目标（食物箱仍在脚下时保持为当前目标，HUD 数量同步刷新）
 	RefreshBestOverlappingItem();
 	//SetWeaponCollisionEnabled(ECollisionEnabled::NoCollision);
 }

 void AShootCharacter::DoSpwanOther()
 {
 	CookingMachine->GetMenuFood();
 	for (int32 i = 0; i < CookingMachine->FoodActors.Num(); i++)
 	{
		AItemActor* CurrentActor = CookingMachine->FoodActors[i];
		if (AFoodSpawnOther* SpawnOther = Cast<AFoodSpawnOther>(CurrentActor))//如果是需要生成食物的类型，如牛排，要从牛排变成切好的牛排
		{
			if (SpawnOther->SpawnItemActorClass)
			{
				UWorld* World = GetWorld();
				AItemActor* Spawned = World->SpawnActor<AItemActor>(SpawnOther->SpawnItemActorClass, GetActorLocation(), GetActorRotation());
				SetOverlappingItem(Spawned);
				SetPickingItemStatus();
			}
		}
		CurrentActor->Destroy();
	}
 	CookingMachine->FoodActors.Empty();
 	GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, TEXT("切好菜"));
 	RefreshBestOverlappingItem();
 }

 void AShootCharacter::DoDropDown() // 如果已经手上有食物了，要先将食物扔下
 {
	if (!IsValid(PickingItem)) return;
 	PickingItem->DeAttachMeshToSocket();
 	//PickingItem->SetItemState(EItemState::EIS_Idle);//临时简单处理，为了可以放下食物可以马上拾取

 	OnReleasePickEvent();
 	PickingItem->SetItemState(EItemState::EIS_Hovering);//临时简单处理，为了可以放下食物可以马上拾取
 	// huanglily：篮子网格没有物理碰撞，OnReleasePickEvent 开的物理会让它穿地无限下坠，放下时改为贴地摆放
 	if (AOutdoorBasket* DroppedBasket = Cast<AOutdoorBasket>(PickingItem))
 	{
 		DroppedBasket->SettleOnGround(this);
 	}
 	//放下的物品重新进入候选集（其交互球仍与角色重叠，不会再触发 BeginOverlap，需手动注册）
 	LastDroppedItem = PickingItem; // 记录重拾锁定（DropRePickLockTime 秒内不可再拾）
 	LastDropTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
 	AddOverlappingItem(PickingItem);
 	SetPickingItem(nullptr);
 	CharacterActionState = ECharacterActionState::EAS_Unoccupied;
 	CharacterState = ECharacterState::ECS_Idle;

 	//设置ik
 	
 	FBIK_Alpha = 0;
 	HandIK_LPoint = nullptr;
 	HandIK_RPoint = nullptr;
 }

 void AShootCharacter::OnPushFoodComplete()
{
	if (CharacterState != ECharacterState::ECS_Holding || !IsValid(PickingItem) || !PickingItem->IsLooseIngredient()) return;
	FString Hint;
	ACookingMachine* Pot = nullptr;
	if (!ResolvePotToss(Pot, Hint))
	{
		ShowSimpleToast(TEXT("投料"), Hint, FLinearColor(0.82f, 0.48f, 0.13f));
		return;
	}
	PickingItem->StartPotToss(Pot, TossHeight);
	ClearHeldItemState();
	if (ThrowMontage && GetMesh()->GetAnimInstance())
		GetMesh()->GetAnimInstance()->Montage_Play(ThrowMontage, 1.35f);
}

bool AShootCharacter::ResolvePotToss(ACookingMachine*& Pot, FString& Hint) const
{
	Pot = nullptr;
	if (!IsValid(PickingItem) || PickingItem->bNeedsReheating) return false;
	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	float Best = MAX_flt;
	for (TActorIterator<ACookingMachine> It(GetWorld()); It; ++It)
	{
		if (!It->IsTossPot() || It->IsHidden()) continue;
		const FVector Offset = It->GetTossMouth() - GetActorLocation();
		const float Distance = Offset.Size();
		const float Aim = FVector::DotProduct(Forward, Offset.GetSafeNormal2D());
		if (Distance > PotTossRange || Aim < 0.70f) continue;
		const float Score = Distance + (1.f - Aim) * 650.f;
		if (Score < Best)
		{
			Best = Score;
			Pot = *It;
		}
	}
	if (!Pot)
	{
		Hint = TEXT("靠近并面向煎锅或汤锅");
		return false;
	}
	if (!Pot->CanReceiveToss(PickingItem->GetItemID()))
	{
		Hint = Pot->GetIngredientRejectionHint(PickingItem->GetItemID());
		return false;
	}
	const FVector Start = PickingItem->GetActorLocation();
	const FVector End = Pot->GetTossMouth();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PotToss), false, this);
	Query.AddIgnoredActor(Pot);
	Query.AddIgnoredActor(PickingItem);
	FVector Prev = Start;
	for (int32 Step = 1; Step <= 8; ++Step)
	{
		const FVector Next = AItemActor::PotTossPoint(Start, End, TossHeight, Step / 8.f);
		if (GetWorld()->LineTraceTestByChannel(Prev, Next, ECC_Visibility, Query))
		{
			Hint = TEXT("投料路线被挡住了");
			return false;
		}
		Prev = Next;
	}
	Hint = Pot->MachineID == 1001 ? TEXT("松开投入煎锅") : TEXT("松开投入汤锅");
	return true;
}

void AShootCharacter::UpdateTossPreview(const FVector& Start, const ACookingMachine& Pot)
{
	const FVector End = Pot.GetTossMouth();
	constexpr int32 DashCount = 16;
	TossPreviewTransforms.Reset(DashCount + 1);
	for (int32 Index = 0; Index < DashCount; ++Index)
	{
		const FVector A = AItemActor::PotTossPoint(Start, End, TossHeight, (Index + 0.16f) / DashCount);
		const FVector B = AItemActor::PotTossPoint(Start, End, TossHeight, (Index + 0.84f) / DashCount);
		const FVector Segment = B - A;
		// The engine sphere is 100 cm wide. Stretch it into a short rounded dash.
		const FVector Scale(Segment.Size() / 100.f, 0.04f, 0.04f);
		TossPreviewTransforms.Emplace(Segment.Rotation().Quaternion(), (A + B) * 0.5f, Scale);
	}
	const FSphere Highlight = Pot.GetTossHighlightSphere();
	constexpr double PreviewMeshRadius = 50.0;
	TossPreviewTransforms.Emplace(FQuat::Identity, Highlight.Center, FVector(Highlight.W / PreviewMeshRadius));
	if (TossPreview->GetInstanceCount() == 0)
	{
		TossPreview->AddInstances(TossPreviewTransforms, false, true, false);
	}
	else
	{
		TossPreview->BatchUpdateInstancesTransforms(0, TossPreviewTransforms, true, true, true);
	}
	TossPreview->SetVisibility(true);
}

void AShootCharacter::UpdateTossHint()
{
	ACookingMachine* Pot = nullptr;
	FString Hint;
	const bool bReady = ResolvePotToss(Pot, Hint);
	if (bReady && IsLocallyControlled())
	{
		UpdateTossPreview(PickingItem->GetActorLocation(), *Pot);
	}
	else
	{
		TossPreview->SetVisibility(false);
	}
	if (auto* PC = Cast<APlayerController>(GetController()))
		TossHint->SetOwnerPlayer(PC->GetLocalPlayer());
	TossHint->SetWorldLocation(Pot ? Pot->GetTossMouth() + FVector::UpVector * 65.f : GetActorLocation() + FVector::UpVector * 120.f);
	TossHint->SetVisibility(true);
	if (auto* Widget = Cast<UInteractionPromptWidget>(TossHint->GetUserWidgetObject()))
		Widget->SetTossHint(Hint, bReady);
}

void AShootCharacter::SetPickingItemStatus()
{
	// Attaching disables overlap and may clear OverlappingItem synchronously.
	// Keep the selected item stable throughout the pickup operation.
	AItemActor* Item = OverlappingItem;
	if (!IsValid(Item)) return;
	AActor* PreAttachActor = Item->GetAttachParentActor();
 	if (PreAttachActor != nullptr)
 	{
		Item->PreAttachActor = PreAttachActor; //FChangeAttachActorEvent
			Item->OnChangeAttachActorEvent.Broadcast();//广播出去，切换了
 	}
	//OverlappingItem->AttachMeshToSocket(GetMesh(), ItemSocketName);
	if (!IsValid(Item)) return;
	Item->AttachMeshToSocket(RetargetMesh, ItemSocketName);

	if (!IsValid(Item)) return;
	Item->SetItemState(EItemState::EIS_Equipped);
	SetPickingItem(Item);
	OnPickEvent();
	CharacterActionState = ECharacterActionState::EAS_Picking;
	CharacterState = ECharacterState::ECS_Holding;

	//设置ik
	if (Item->HandIK_LPoint != nullptr)
	{
		FBIK_Alpha = 1;
		HandIK_LPoint = Item->HandIK_LPoint;
		HandIK_RPoint = Item->HandIK_RPoint;
	}
}

void AShootCharacter::SetPickingItem(AItemActor* Item)
{
	if (bIsPKeyHeld && PickingItem != Item) CancelPotAim();
	const bool bNewItem = Item && PickingItem != Item;
	PickingItem = Item;
	if (bNewItem && !Cast<AOutdoorBasket>(Item) && !Cast<APlateCollectionTray>(Item))
	{
		if (Item->bAwaitingReheatPickup)
		{
			Item->bAwaitingReheatPickup = false;
			ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::CollectReheatedMeal, Item->GetMenuFoodID(), Item);
		}
		ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::PickupItem, Item->GetItemID(), Item);
		if (Item->GetMenuFoodID() >= 0)
			ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::CollectDish, Item->GetMenuFoodID(), Item);
	}
}

void AShootCharacter::HoldItemInHand(AItemActor* Item, bool bSetAsPickingItem)
{
	if (!Item)
	{
		return;
	}

	// 从树/插槽上摘下，直接挂到角色手部插槽上
	Item->DeAttachMeshToSocket();
	Item->AttachMeshToSocket(RetargetMesh, ItemSocketName);
	Item->SetItemState(EItemState::EIS_Equipped);

	// 设为手持主物体并切换到"手持"状态（仅主物体需要，多个果实时其它只挂手上）
	if (bSetAsPickingItem)
	{
		SetPickingItem(Item);
		OnPickEvent();
		CharacterActionState = ECharacterActionState::EAS_Picking;
		CharacterState = ECharacterState::ECS_Holding;

		if (Item->HandIK_LPoint != nullptr)
		{
			FBIK_Alpha = 1;
			HandIK_LPoint = Item->HandIK_LPoint;
			HandIK_RPoint = Item->HandIK_RPoint;
		}
	}
}

void AShootCharacter::PlayHarvestEffect(FVector SourceLocation)
{
	if (!HarvestEffect || !RetargetMesh)
	{
		return;
	}
	if (!RetargetMesh->DoesSocketExist(HarvestEffectSocket))
	{
		UE_LOG(LogShoot, Warning, TEXT("Harvest effect socket '%s' does not exist"), *HarvestEffectSocket.ToString());
		return;
	}

	UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		this, HarvestEffect, SourceLocation, FRotator::ZeroRotator, FVector::OneVector, true, false);
	if (Effect)
	{
		Effect->SetVariableInt(TEXT("User.ParticleCount"), FMath::RandRange(1, 3));
		Effect->SetVariablePosition(TEXT("User.TargetPosition"), RetargetMesh->GetSocketLocation(HarvestEffectSocket));
		Effect->AddTickPrerequisiteComponent(RetargetMesh);
		Effect->AddTickPrerequisiteActor(this);
		Effect->Activate(true);
		ActiveHarvestEffects.Add(Effect);
	}
}

void AShootCharacter::UpdateHarvestEffects()
{
	for (int32 Index = ActiveHarvestEffects.Num() - 1; Index >= 0; --Index)
	{
		UNiagaraComponent* Effect = ActiveHarvestEffects[Index].Get();
		if (!Effect || Effect->IsComplete())
		{
			ActiveHarvestEffects.RemoveAtSwap(Index);
			continue;
		}
		Effect->SetVariablePosition(TEXT("User.TargetPosition"), RetargetMesh->GetSocketLocation(HarvestEffectSocket));
	}
}

// ============ 背包系统 ============
void AShootCharacter::ShowSimpleToast(const FString& Title, const FString& Body, FLinearColor Accent)
{
	if (!IsLocallyControlled())
	{
		return;
	}
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		UDiscoveryToastWidget::ShowMessage(PC, Title, Body, Accent);
	}
}

void AShootCharacter::ShowHarvestHint(const FString& ItemName, UTexture2D* ItemIcon)
{
	if (!IsLocallyControlled())
	{
		return;
	}
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		UDiscoveryToastWidget::ShowHarvestHint(PC, ItemName, ItemIcon);
	}
}

void AShootCharacter::TryDiscoverItem(AItemActor* Item)
{
	if (!Item)
	{
		return;
	}
	UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (!GI)
	{
		return;
	}

	// 物品键优先用数据表行名（与 DT_ItemInfo 一致，如 "7"），没有配置时退回蓝图类名
	FName ItemKey = Item->ItemInfoRow.RowName;
	if (ItemKey.IsNone())
	{
		ItemKey = Item->GetClass()->GetFName();
	}

	const FItemActorInfo* InfoRow = Item->ItemInfoRow.GetRow<FItemActorInfo>(TEXT("Discovery"));
	FDiscoveryInfo OutInfo;
	if (GI->MarkItemDiscovered(ItemKey, InfoRow ? *InfoRow : FItemActorInfo(), OutInfo))
	{
		if (IsLocallyControlled())
		{
			if (APlayerController* PC = Cast<APlayerController>(GetController()))
			{
				if (Item->GetItemID() == 10 || Item->GetItemID() == 11)
					ShowSimpleToast(OutInfo.DisplayName, OutInfo.Description, FLinearColor(.85f,.75f,.48f));
				else UDiscoveryToastWidget::ShowForPlayer(PC, OutInfo);
			}
		}
	}
}

bool AShootCharacter::AddItemToInventory(AItemActor* Item)
{
	return AddItemsToInventory(Item, 1);
}

bool AShootCharacter::AddItemsToInventory(AItemActor* Item, int32 Quantity)
{
	if (!IsValid(Item) || Item->bNeedsReheating || Item->ReheatCount > 0 || Cast<AFoodSpawner>(Item) || Quantity <= 0)
	{
		return false;
	}
	UClass* InClass = Item->GetClass();
	const int32 ExistingIndex = InventoryItems.IndexOfByPredicate([InClass](const FInventorySlot& Slot)
	{
		return Slot.ItemClass == InClass;
	});
	if ((ExistingIndex == INDEX_NONE && IsInventoryFull())
		|| (ExistingIndex != INDEX_NONE && InventoryItems[ExistingIndex].Quantity > MAX_int32 - Quantity))
	{
		UE_LOG(LogShoot, Warning, TEXT("[%s] 背包无法容纳 %s x%d"), *GetName(), *Item->GetName(), Quantity);
		return false;
	}

	// huanglily：先确认整批可容纳，同类堆叠不占新槽；成功后才触发发现与销毁。
	if (ExistingIndex != INDEX_NONE)
	{
		InventoryItems[ExistingIndex].Quantity += Quantity;
	}
	else
	{
		FInventorySlot Slot;
		Slot.ItemClass = InClass;
		Slot.ItemInfoRow = Item->ItemInfoRow;
		Slot.FoodIdArray = Item->FoodIdArray;
		if (const FItemActorInfo* InfoRow = Item->ItemInfoRow.GetRow<FItemActorInfo>(TEXT("ItemInfo")))
		{
			Slot.DisplayName = InfoRow->ItemDes;
		}
		Slot.Quantity = Quantity;
		InventoryItems.Add(Slot);
	}
	if (Item->IsLooseIngredient())
	{
		ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::HarvestQuest, Item->GetItemID(), Item, Quantity);
	}
	TryDiscoverItem(Item);
	Item->Destroy();
	OnInventoryChanged.Broadcast();
	return true;
}

bool AShootCharacter::AddSlotToInventory(const FInventorySlot& Slot)
{
	if (IsInventoryFull())
	{
		UE_LOG(LogShoot, Warning, TEXT("[%s] 背包已满，无法放入 %s"),
			*GetName(), *Slot.DisplayName);
		return false;
	}

	// 同类物品堆叠：已存在相同 ItemClass 的槽位则数量+1，不再新增槽位
	for (FInventorySlot& Existing : InventoryItems)
	{
		if (Existing.ItemClass == Slot.ItemClass)
		{
			Existing.Quantity += Slot.Quantity;
			OnInventoryChanged.Broadcast();
			UE_LOG(LogShoot, Log, TEXT("[%s] 物品 %s 已堆叠回背包，当前数量 %d(槽位数 %d)"),
				*GetName(), *Slot.DisplayName, Existing.Quantity, InventoryItems.Num());
			return true;
		}
	}

	InventoryItems.Add(Slot);
	OnInventoryChanged.Broadcast();
	UE_LOG(LogShoot, Log, TEXT("[%s] 物品 %s 已放回背包，当前槽位数 %d"),
		*GetName(), *Slot.DisplayName, InventoryItems.Num());
	return true;
}

// ============ 外出背包（菜篮子） ============
AOutdoorBasket* AShootCharacter::GetEquippedBasket() const
{
	return Cast<AOutdoorBasket>(PickingItem);
}

bool AShootCharacter::CanSwitchHarvestBasket()
{
	return CharacterState != ECharacterState::ECS_Dead && !IsInteractionAnimPlaying() && !bIsPKeyHeld;
}

void AShootCharacter::ReturnHarvestBasket(const FTransform& DockTransform)
{
	if (AOutdoorBasket* Basket = GetEquippedBasket())
	{
		Basket->DeAttachMeshToSocket();
		OnReleasePickEvent();
		Basket->PlaceAtDock(DockTransform);
		ClearHeldItemState();
		RefreshAllInteractionTargets();
	}
}

bool AShootCharacter::StoreHarvestInBasket(AItemActor* Fruit, int32 Quantity)
{
	AOutdoorBasket* Basket = GetEquippedBasket();
	if (!Basket || !IsValid(Fruit))
	{
		return false;
	}

	auto ShowCapacityHint = [this, Basket](bool bJustFilled)
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (!bJustFilled && Now - LastBasketCapacityHintTime < 4.0) return;
		LastBasketCapacityHintTime = Now;
		ShowSimpleToast(
			FString::Printf(TEXT("采集篮 %d/%d%s"), Basket->GetUsedCount(), Basket->BasketCapacity,
				Basket->GetRemainingSpace() == 0 ? TEXT(" · 已满") : TEXT(" · 空间不足")),
			TEXT("带篮子回厨房，把食材存进冰箱。"), FLinearColor(0.82f, 0.48f, 0.13f));
	};
	if (Quantity > 0 && Basket->GetRemainingSpace() < Quantity)
	{
		ShowCapacityHint(false);
		return false;
	}
	const int32 HarvestedID = Fruit->GetItemID();
	const FName HarvestKey = Fruit->ItemInfoRow.RowName;
	const auto* HarvestInfo = Fruit->ItemInfoRow.GetRow<FItemActorInfo>(TEXT("Harvest"));
	if (!Basket->TryAddItem(Fruit, Quantity))
	{
		return false;
	}
	if (Basket->GetRemainingSpace() == 0) ShowCapacityHint(true);
	if (auto* GI = GetGameInstance<UBaseGameInstance>(); GI && HarvestInfo)
	{
		FDiscoveryInfo Found;
		if (GI->MarkItemDiscovered(HarvestKey, *HarvestInfo, Found) && (HarvestedID == 10 || HarvestedID == 11))
			ShowSimpleToast(Found.DisplayName, Found.Description, FLinearColor(.85f,.75f,.48f));
	}
	ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::HarvestQuest, HarvestedID, Basket, Quantity);
	return true;
}

bool AShootCharacter::DepositBasketToWarehouse(AStorageWarehouse* Warehouse)
{
	AOutdoorBasket* Basket = GetEquippedBasket();
	if (!Basket || !Warehouse)
	{
		return false;
	}

	// huanglily：篮子补给在营业中也放行，存入逻辑统一走 DepositBasket（其内部不再做营业锁定）
	Warehouse->DepositBasket(Basket);
	if (Basket->BasketItems.Num() > 0)
	{
		// 仓库槽位满/锁定：背包留在手上，玩家可以先去清库存
		return true;
	}

	// 背包腾空：脱手放在仓库旁边，玩家可以立刻再拿起来
	Basket->DeAttachMeshToSocket();
	OnReleasePickEvent();
	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	const FVector FeetLocation = GetActorLocation() - FVector(0.f, 0.f, Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 0.f);
	Basket->PlaceBesideWarehouse(Warehouse, FeetLocation);

	SetPickingItem(nullptr);
	CharacterActionState = ECharacterActionState::EAS_Unoccupied;
	CharacterState = ECharacterState::ECS_Idle;
	FBIK_Alpha = 0;
	HandIK_LPoint = nullptr;
	HandIK_RPoint = nullptr;
	return true;
}

bool AShootCharacter::RemoveItemFromInventory(int32 SlotIndex)
{
	if (!InventoryItems.IsValidIndex(SlotIndex))
	{
		return false;
	}
	InventoryItems.RemoveAt(SlotIndex);
	OnInventoryChanged.Broadcast();
	return true;
}

bool AShootCharacter::HasItemInInventory(int32 SlotIndex) const
{
	return InventoryItems.IsValidIndex(SlotIndex);
}

bool AShootCharacter::IsInventoryFull() const
{
	return InventoryCapacity > 0 && InventoryItems.Num() >= InventoryCapacity;
}

void AShootCharacter::ToggleShop()
{
	// 统一界面里的“商城”页签（由 PlayerMenuWidget 承载）
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		UPlayerMenuWidget::ToggleForPlayer(PC, this, static_cast<int32>(EPlayerMenuTab::Shop));
	}
}

void AShootCharacter::DoThrow()
{
	if (PickingItem && !PickingItem->bNeedsReheating)
	{
		//1.播放扔的动画
		UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
		if (AnimInstance && ThrowMontage)
		{
			AnimInstance->Montage_Play(ThrowMontage);
		}
		
		
		if (CookingMachine)
		{
			// 食材 ID 以数据表行名为准（与 AItemActor::GetItemID 同一套解析）：行名为纯数字即 ItemID，
			// 行内 ItemID 字段只做兜底。直接读字段时，行内未填（默认 -1）会永远匹配不到菜品
			const int32 FoodMaterialID = PickingItem->GetItemID();
			if (CookingMachine->AddFoodMateral(FoodMaterialID))
			{
				PickingItem->DeAttachMeshToSocket();
				CookingMachine->FoodActors.Add(PickingItem);
				//设置到锅上的Socket,
				PickingItem->AttachMeshToSocket(CookingMachine->ItemMesh, FName("PointSocket"));
				
			//	FVector SocketWorldLocation = CookingMachine->ItemMesh->GetSocketLocation( FName("PointSocket"));
		//		PickingItem->SetActorLocation(SocketWorldLocation);
				
				PickingItem->SetItemState(EItemState::EIS_Cooking);
				OnThrowSucessEvent();	
				//设置状态在Montage蓝图设置
				CharacterActionState = ECharacterActionState::EAS_Unoccupied;
				CharacterState = ECharacterState::ECS_Idle;
				SetPickingItem(nullptr);
				//设置ik
				FBIK_Alpha = 0;
				HandIK_LPoint = nullptr;
				HandIK_RPoint = nullptr;
				//GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, TEXT("CookingMachine？？？"));
			}
			else
			{
				// 失败诊断：区分"物品 ID 无效"与"菜品/机器配置不匹配"，只进 Output Log，不刷屏幕
				const UDataTable* ItemTable = PickingItem->ItemInfoRow.DataTable;
				ShowSimpleToast(TEXT("无法投料"), CookingMachine->GetIngredientRejectionHint(FoodMaterialID), FLinearColor(0.82f, 0.48f, 0.13f));
				UE_LOG(LogTemp, Warning,
					TEXT("[CookingMachine] 食材 ItemID=%d 无法下锅（%s，本机 MachineID=%d）；物品数据表=%s，行名=%s：请检查 DT_FoodID 行名/ItemID、菜品 MenuItems 是否含该食材、菜品 MachineID 是否与本机匹配（0=通用），以及锅是否着火/维修中"),
					FoodMaterialID, *CookingMachine->GetName(), CookingMachine->MachineID,
					ItemTable ? *ItemTable->GetName() : TEXT("NULL"),
					*PickingItem->ItemInfoRow.RowName.ToString());
				return;
			}

		}

		//当机器完成后，进行推菜测试，就是cookingTime =0的时候，直接上菜
		if (MachineCookFinished())
		{
			DoPushDishTest();
		}
	}
}

 void AShootCharacter::DoRepair()
 {
	CharacterState = ECharacterState::ECS_Repairing;
	CookingMachine->Repairing = true;
	//修理的时候，人不可以动
	GetCharacterMovement()->SetMovementMode(EMovementMode::MOVE_None);
 	AWeapon* Weapon = GetEqiuppedWeapon();
 	if (Weapon != nullptr)
 	{
 		Weapon->AttachMeshToSocket(RetargetMesh, FName("hand_rSocket"));
 	}

 	//让人物朝向锅
 	// 计算看向目标的旋转
 	FVector CharacterLocation = GetActorLocation();
 	FVector TargetLocation = CookingMachine->GetActorLocation();
 	FRotator TargetRotation = (TargetLocation - CharacterLocation).Rotation();
    
 	// 设置角色旋转（只设置Yaw，保持角色直立）
 	FRotator NewRotation = FRotator(0, TargetRotation.Yaw, 0);
 	SetActorRotation(NewRotation);
 }

void AShootCharacter::DoRepairEnd()
{
	CharacterState = ECharacterState::ECS_Idle;
	CookingMachine->Repairing = false;
 	//修理完把食物删除掉
 	for (int32 i = 0; i < CookingMachine->FoodActors.Num(); i++)
 	{
 		AItemActor* CurrentActor = CookingMachine->FoodActors[i];
 		CurrentActor->Destroy();
 	}
 	CookingMachine->FoodActors.Empty();
 	AWeapon* Weapon = GetEqiuppedWeapon();
 	if (Weapon != nullptr)
 	{
 		//Weapon->AttachMeshToSocket(GetMesh(), FName("spine_02Socket"));
 		Weapon->AttachMeshToSocket(RetargetMesh, FName("spine_02Socket"));
 		
 	}
	GetCharacterMovement()->SetMovementMode(EMovementMode::MOVE_Walking);
}

 void AShootCharacter::DoPutDish()
 {
	//GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, TEXT("菜煮好了，放碟子上"));
	if (!PickingItem || !CookingMachine || !PickingItem->TryPrepareServingPlate())
	{
		return;
	}
	const auto Flipper = CookingMachine->AttentionPlayer;
	const int32 FoodId = CookingMachine->GetMenuFood();
	if (FoodId < 0)
	{
		return;
	}
	// 生成位置给盘子的世界位置：挂点（PointSocket）在资产里没配时，
	// 成品也会落在盘子上，而不是停在世界原点掉到地板下面。
	const FVector SpawnLocation = PickingItem->ItemMesh
		? PickingItem->ItemMesh->GetComponentLocation()
		: PickingItem->GetActorLocation();
	auto FoodActor = Cast<UBaseGameInstance>(GetGameInstance())->foodSystem->CreateFoodActor(FoodId, SpawnLocation);
 	{
 		FoodActor->AttachMeshToSocket(PickingItem->ItemMesh, FName("PointSocket"));
 		PickingItem->FoodIdArray.Add(FoodId) ;
		PickingItem->ShopGrowthFlipper = Flipper;
 		PickingItem->FoodArray.Add(FoodActor);
 		for (int32 i = 0; i < CookingMachine->FoodActors.Num(); i++)
 		{
 			AItemActor* CurrentActor = CookingMachine->FoodActors[i];
 			CurrentActor->Destroy();
 		}
 		CookingMachine->FoodActors.Empty();
 	}
 }

 void AShootCharacter::DoGiveDishToGuest()
 {
 	bool success = Cast<UBaseGameInstance>(GetGameInstance())->curLevelBP->orderSystem->PushFoods(PickingItem->FoodIdArray);
 	if (success)
 	{
 		GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, TEXT("成功上菜给客人"));
		OverlappingItem->OnGiveEffectEvent();//上菜的时候显示特效
		if (ADish* Dish = Cast<ADish>(PickingItem))//移除一个碟子（碟子类持有 OnRemoveActorEvent）
		{
			Dish->OnRemoveActorEvent();
		}
		PickingItem->OnClear();
 		PickingItem->Destroy();
 		PickingItem = nullptr;
 		CharacterState = ECharacterState::ECS_Idle;
 		//移除一个碟子
 		//Cast<UBaseGameInstance>(GetGameInstance())->curLevelBP->PlateSystem->RemovePlate();
 	}
 	else
 	{
 	//	GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, FString::Printf(TEXT("失败: %d"),PickingItem->FoodIdArray[0]));
 	}
 }

 void AShootCharacter::DoPushDishTest() //直接原地上菜快速测试
 {
 	GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, TEXT("直接原地上菜快速测试---1"));
 	int FoodId = CookingMachine->TargetMenuData.FoodID;
 	//PickingItem->FoodIdArray.Add(FoodId) ;
 	TArray<int> FoodIdArray ;
 	FoodIdArray.Add(FoodId);

 	bool success = FoodId != -1 && Cast<UBaseGameInstance>(GetGameInstance())->curLevelBP->orderSystem->PushFoods(FoodIdArray);
 	if (success)
 	{
 		CookingMachine->GetMenuFood();
 		for (int32 i = 0; i < CookingMachine->FoodActors.Num(); i++)
 		{
		    AItemActor* CurrentActor = CookingMachine->FoodActors[i];
		    CurrentActor->Destroy();
 		}
 		CookingMachine->FoodActors.Empty();
 		GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, TEXT("成功上菜给客人"));
 	//	OverlappingItem->OnGiveEffectEvent();//上菜的时候显示特效
 	//	PickingItem->OnRemoveActorEvent();//移除一个碟子,放在蓝图
 	//	PickingItem->OnClear();
 	//	PickingItem->Destroy();
 	//	PickingItem = nullptr;
 		CharacterState = ECharacterState::ECS_Idle;
 		//移除一个碟子
 		//Cast<UBaseGameInstance>(GetGameInstance())->curLevelBP->PlateSystem->RemovePlate();
 	}
    else
    {
    	
    	GEngine->AddOnScreenDebugMessage(-1, 5.0f, FColor::Red
			, FString::Printf(TEXT("上菜失败%i"), FoodId));
    }
 }

 void AShootCharacter::TriggerDeadFunc(int32 RebirthTime)
 {
 	CharacterState = ECharacterState::ECS_Dead;
	if (auto* Routing = FindComponentByClass<UPowerRoutingComponent>())
	{
		Routing->CancelRouting();
		Routing->FinishConnectionShot();
	}
 	CountdownTime  = RebirthTime;
 	if (FreezeInput)
 	{
 		if (APlayerController* APC = Cast<APlayerController>(GetController()))
 		{
 			APC->SetIgnoreMoveInput(true);
 		}
 		
 	}
 	

 	// 若未通过文件夹加载，尝试直接加载路径
 	if (!BaseGrayscaleMaterial)
 	{
 		BaseGrayscaleMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/_Demo/Material/PP_Grey/M_PP_Grey"));
 	}
 	if (BaseGrayscaleMaterial&& !GrayscaleMID)
 	{
 		GrayscaleMID = UMaterialInstanceDynamic::Create(BaseGrayscaleMaterial, this);
 	}
 	if (GrayscaleMID)
 	{
 		GetFollowCamera()->PostProcessSettings.AddBlendable(GrayscaleMID, 1.0f);
 	}

 	
 	// 开始倒计时
 	// 设置计时器：每1秒执行一次UpdateCountdown，共执行3次
 	GetWorldTimerManager().SetTimer(
		 CountdownTimerHandle,
		 this,
		 &AShootCharacter::UpdateCountdown,
		 1.0f,      // 间隔1秒
		 true,      // 循环
		 0.0f       // 初始延迟0秒
	 );
 }


 void AShootCharacter::Tick(float DeltaTime)
 {
	Super::Tick(DeltaTime);

	UpdateJumpAssist();
	UpdateCameraView();
	UpdateHarvestEffects();
	ChoppingRegionCheckTime -= DeltaTime;
	if (HasAuthority() && IsPlayerControlled() && ChoppingRegionCheckTime <= 0.f)
	{
		ChoppingRegionCheckTime = 0.25f;
		UpdateChoppingMode();
	}

	if (CharacterState == ECharacterState::ECS_Dead)
	{
		
	}
 	
	if (IsRepairing())
	{
		if (CookingMachine->OnFire == false)
		{
			DoRepairEnd();
		}
	}

 	if (CacheAnimInstance == nullptr)
 	{
 		UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
 		UShootAnimInstance* ani = Cast<UShootAnimInstance>(AnimInstance);
 		CacheAnimInstance = ani;
 	}
	if (CacheAnimInstance != nullptr)
	{
		CacheAnimInstance->FBIK_Alpha = FBIK_Alpha;
		if (FBIK_Alpha == 1)
		{
			if (HandIK_LPoint)
			{
				auto tf = HandIK_LPoint->GetComponentTransform();
				//转坐标
				CacheAnimInstance->HandIK_L = HandIK_LPoint->GetComponentTransform();
			}
			if (HandIK_RPoint)
			{
				CacheAnimInstance->HandIK_R = HandIK_RPoint->GetComponentTransform();
			}
		}
	}

 	if (bIsPKeyHeld)
	{
		if (CharacterState == ECharacterState::ECS_Holding) UpdateTossHint();
		else CancelPotAim();
	}

	// 采集/浇水时的平滑转身：插值逼近目标朝向，到位后停止（取代原来的瞬时 SetActorRotation）
	if (bHasInteractFaceRotation)
	{
		const FRotator CurrentRot = GetActorRotation();
		if (CurrentRot.Equals(InteractFaceRotation, 1.f))
		{
			bHasInteractFaceRotation = false;
		}
		else
		{
			SetActorRotation(FMath::RInterpTo(CurrentRot, InteractFaceRotation, DeltaTime, 12.f));
		}
	}

	// 冲刺 FOV 过渡（默认关闭）：FOV 变化会放大画面边缘的位移，配合加速更容易产生前冲感。
	// 需要速度感时在蓝图打开 bUseSprintFOV，幅度保持 ≤2 度。
	if (bUseSprintFOV && FollowCamera && !FMath::IsNearlyEqual(FollowCamera->FieldOfView, TargetFOV, 0.05f))
	{
		FollowCamera->SetFieldOfView(FMath::FInterpTo(FollowCamera->FieldOfView, TargetFOV, DeltaTime, FOVInterpSpeed));
	}

	// 注意：这里刻意不再按冲刺状态改 CameraLagSpeed。
	// LagSpeed 一变，相机滞后的距离就跟着跳变，画面会“突”一下往前冲。
	// 现在全程固定 CameraLagSpeed，并靠 CameraLagMaxDistance 封顶滞后幅度。

	// ============ 交互目标定期重估 ============
	// 只靠 Overlap 事件的话，玩家绕到墙后 / 物体被搬走 / 两个范围交叠时目标会残留或选错。
	// 每 InteractionRefreshInterval 秒统一重算一次，代价可以忽略。
	InteractionRefreshTimer -= DeltaTime;
	if (InteractionRefreshTimer <= 0.f)
	{
		InteractionRefreshTimer = InteractionRefreshInterval;
		RefreshAllInteractionTargets();
	}

	// ============ 输入缓冲 / 按住 E 范围拾取 ============
	// 缓冲：交互动画期间按下的 E 在动画结束后补执行一次
	// 范围拾取：按住 E 超过阈值后，持续把身边散落物收进背包
	TickBufferedPick(DeltaTime);
	TickRangePick(DeltaTime);
	if (FridgeWidget)
		FridgeWidget->AdvancePresentation(DeltaTime);
	else if (GetWorldTimerManager().IsTimerActive(FridgeHoldTimer) && !CanUseFridge())
		CloseFridge();
	UpdateInteractionPrompt();
	// 每帧重算交互描边：拣取/收获等动画播放期间 UpdateItemInteractionHighlight 会因动画守卫临时清空高亮，
	// 动画结束后若无重叠事件就不会再刷新，导致"旁边那几颗要离开再靠近才亮"。这里每帧补刷一次，
	// 使下一颗可拾取物（如成堆鸡蛋）在原地连续按 E 时也能立刻点亮描边。函数内部按缓存去重，开销可忽略。
	UpdateItemInteractionHighlight();

	// ============ 交互视线调试（控制台 Shoot.DebugInteract 1） ============
	if (InteractionDebug::IsEnabled() && GetWorld())
	{
		// 把所有"当前选中的交互目标"连成绿线（视线通）/ 红线（被遮挡），
		// 一眼就能看出按 E 会作用到哪个东西、以及是不是被墙挡住
		TArray<AActor*, TInlineAllocator<10>> DebugTargets;
		auto AddDebugTarget = [&DebugTargets](AActor* Target)
		{
			if (IsValid(Target))
			{
				DebugTargets.AddUnique(Target);
			}
		};
		AddDebugTarget(OverlappingItem);
		AddDebugTarget(OverlappingPlant);
		AddDebugTarget(CookingMachine);
		AddDebugTarget(OverlappingCounter);
		AddDebugTarget(OverlappingDishwasher);
		AddDebugTarget(OverlappingAttractCounter);
		AddDebugTarget(OverlappingGate);
		AddDebugTarget(OverlappingChairSeat);
		AddDebugTarget(OverlappingResearchStove);

		const FVector EyeLoc = GetActorLocation() + FVector(0.f, 0.f, 60.f);
		for (AActor* DebugTarget : DebugTargets)
		{
			const FBox B = DebugTarget->GetComponentsBoundingBox(true);
			const FVector TP = B.IsValid ? B.GetClosestPointTo(EyeLoc) : DebugTarget->GetActorLocation();
			const bool bClear = HasInteractionLineOfSight(DebugTarget);
			DrawDebugLine(GetWorld(), EyeLoc, TP, bClear ? FColor::Green : FColor::Red, false, 0.f, 0, 2.f);
			DrawDebugBox(GetWorld(), B.GetCenter(), B.GetExtent(), FColor::Yellow, false, 0.f, 0, 1.f);
		}
	}

 }

 

void AShootCharacter::UpdateCountdown()
 {
 	OnUpdateCountdownEvent();
 	// 倒计时减少
 	CountdownTime--;
 	// 检查是否结束
 	if (CountdownTime < 0)
 	{
 		// 清除计时器
 		GetWorldTimerManager().ClearTimer(CountdownTimerHandle);
        
 		// 执行倒计时结束逻辑
 		OnCountdownFinished();
 	}
 	
 }

 void AShootCharacter::OnCountdownFinished()
 {
 	OnCountdownFinishedEvent();
 	if (FreezeInput)
 	{
 		if (APlayerController* APC = Cast<APlayerController>(GetController()))
 		{
 			APC->ResetIgnoreMoveInput();
 		}
 		
 	}
 	if (GrayscaleMID)
 	{
 		GetFollowCamera()->PostProcessSettings.AddBlendable(GrayscaleMID, 0.0f);
 	}
 	// 在这里添加倒计时结束后的代码
 	// 例如：开始游戏、释放技能、播放特效等
 }

void AShootCharacter::AIPartnerDoInteract()
{
	// Pick 内部不使用 Value，传默认值即可：AI 借玩家的完整交互分发
	// （拾取/上菜/取餐/收碟共用一套优先级链），不需要自己重写交互判断
	Pick(FInputActionValue());
}
