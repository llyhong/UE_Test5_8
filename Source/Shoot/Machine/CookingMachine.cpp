// Fill out your copyright notice in the Description page of Project Settings.


#include "Machine/CookingMachine.h"
#include "Machine/SharedCookingBar.h"
#include "EngineUtils.h"
#include "ShootCharacter.h"
#include "Game/TutorialTaskManager.h"
#include "Game/BusinessSimulation.h"
#include "Game/BusinessTime.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Interfaces/PickupInterface.h"
#include "Game/BaseGameInstance.h"
#include "Game/BaseLevelBP.h"
#include "Game/EconomySystem.h"
#include "Game/FoodSystem.h"
#include "Game/ShopGrowth.h"
#include "Game/PlateSystem.h"
#include "Item/ItemActor.h"
#include "Kismet/GameplayStatics.h"
#include "Interaction/InteractionConfig.h"
#include "UI/CookingProgressWidget.h"
#include "UI/PanEdgeHintWidget.h"
#include "DrawDebugHelpers.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

// Sets default values
ACookingMachine::ACookingMachine()
{
	static ConstructorHelpers::FObjectFinder<USoundBase> AttentionSoundFinder(
		TEXT("/Game/Audio/SFX/MS_UI_Select.MS_UI_Select"));
	AttentionCue = AttentionSoundFinder.Object;
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;
	ItemMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CookingMeshComponent"));
	ItemMesh->SetupAttachment(GetRootComponent());
	RootComponent = ItemMesh;
	
	BoxCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("Box Collision"));
	BoxCollision->SetupAttachment(GetRootComponent());
	BoxCollision->SetGenerateOverlapEvents(true);
	BoxCollision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	BoxCollision->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Overlap);
	//BoxCollision->SetCollisionResponseToChannel(ECollisionChannel::ECC_Pawn, ECollisionResponse::ECR_Ignore);
	// 视口里未选中也画出判定盒（青色=台面设备），方便摆放时目测交互范围
	BoxCollision->ShapeColor = FColor(40, 190, 200);
	BoxCollision->bDrawOnlyIfSelected = false;

	TipsWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("TipsWidget"));
	TipsWidget->SetupAttachment(GetRootComponent());
	TipsWidget->SetVisibility(false);

	ProgressWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("ProgressWidget"));
	ProgressWidgetComp->SetupAttachment(GetRootComponent());
	ProgressWidgetComp->SetDrawSize(FVector2D(48.f, 48.f));
	ProgressWidgetComp->SetVisibility(false);

	// —— 生成位置标记 ——
	SpawnPoint = CreateDefaultSubobject<USceneComponent>(TEXT("SpawnPoint"));
	SpawnPoint->SetupAttachment(GetRootComponent());
}


void ACookingMachine::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// 编辑器视口预览：改 InteractionBoxExtent 立刻反映到盒体上
	ApplyInteractionScale();
}

void ACookingMachine::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (UCookingProgressWidget* Widget : ProgressWidgets) Widget->RemoveFromParent();
	ProgressWidgets.Reset();
	for (UPanEdgeHintWidget* Widget : EdgeHints) Widget->RemoveFromParent();
	EdgeHints.Reset();
	Super::EndPlay(EndPlayReason);
}

void ACookingMachine::ApplyInteractionScale()
{
	// ============ 统一交互判定尺度 ============
	// 强制按统一标准重设：引擎默认盒体只有 32 立方（贴在 pivot 高度），
	// 玩家站在长条灶台的端头就会“够不到”，这是灶台交互范围最典型的错位来源。
	if (BoxCollision)
	{
		BoxCollision->SetBoxExtent(InteractionBoxExtent * InteractionScale::Get(), false);
		BoxCollision->SetRelativeLocation(FVector(0.f, 0.f, InteractionCenterHeight));
		BoxCollision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		BoxCollision->SetCollisionResponseToAllChannels(ECR_Overlap);
		BoxCollision->SetGenerateOverlapEvents(true);
	}
}

// Called when the game starts or when spawned
void ACookingMachine::BeginPlay()
{
	ResetFoodData();
	Tags.Add("Machine");
	Super::BeginPlay();

	ApplyInteractionScale();
	RefreshShopLock();

	BoxCollision->OnComponentBeginOverlap.AddDynamic(this, &ACookingMachine::OnBoxOverlap);
	BoxCollision->OnComponentEndOverlap.AddDynamic(this, &ACookingMachine::OnBoxEndOverlap);

	// 蓝图可能保留旧卡片组件设置；计时现在由各玩家自己的屏幕控件投影。
	if (ProgressWidgetComp)
	{
		ProgressWidgetComp->SetVisibility(false);
		ProgressWidgetComp->SetWidget(nullptr);
	}
	// The old Blueprint bars are world-space quads: even when invisible they can
	// block the visibility traces for ingredient tosses and a neighbouring pot.
	TInlineComponentArray<UWidgetComponent*> Labels(this);
	for (UWidgetComponent* Label : Labels)
	{
		const bool bOldBar = Label->GetFName() == TEXT("Silder") || Label->GetFName() == TEXT("SilderBlue");
		if (bOldBar || Label == TipsWidget || Label == ProgressWidgetComp)
			Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (bOldBar && IsStewPot()) Label->SetHiddenInGame(true);
	}
}

void ACookingMachine::ResetFoodData()
{
	TargetMenuData.FoodID = -2;
	TargetMateiralCount = 0;
	CurFoodCount = 0;
	CurCookingTime = 0;
	CurRepairTime = 0;
	Repairing = false;
	IsFull = false;
	OnFire = false;
	IsCooking = false;
	IsFinish = false;
	OverCookTime = 0;
	PotentialMenuIDs.Empty(4);
	FoodMaterial.Empty(6);
	// 新的一锅：复位"没碟子"提示，允许再次提示
	bNoPlateNotified = false;
	bWaitingForPlate = false;
	bWaitingForOutputSpace = false;
	bAttentionPerformed = false;
	AttentionPlayer.Reset();
	bAttentionCuePlayed = false;
	for (UCookingProgressWidget* Widget : ProgressWidgets) Widget->RemoveFromParent();
	ProgressWidgets.Reset();
	for (UPanEdgeHintWidget* Widget : EdgeHints) Widget->RemoveFromParent();
	EdgeHints.Reset();
	if (ProgressWidgetComp) ProgressWidgetComp->SetVisibility(false);
}

void ACookingMachine::UpdateProgressWidget()
{
	if (ProgressWidgetComp)
	{
		ProgressWidgetComp->SetWorldLocation(GetTossMouth() + FVector(0, 0, CookingTimerHeight));
	}
	const bool bShow = !IsHidden() && (bWaitingForOutputSpace || bWaitingForPlate
		|| (IsCooking && !IsFinish && !OnFire && GetRequiredCookTime() > KINDA_SMALL_NUMBER));
	const bool bIdle = !IsHidden() && !IsCooking && !IsFinish && !OnFire && !Repairing
		&& !bWaitingForPlate && !bWaitingForOutputSpace && FoodMaterial.IsEmpty() && IsShopUnlocked();
	auto WantsSlots = [this, bShow, bIdle](const APlayerController* PC)
	{
		if (bShow) return true;
		const auto* Cook = bIdle && PC ? Cast<AShootCharacter>(PC->GetPawn()) : nullptr;
		return Cook && Cook->GetCookMachineItem() == this;
	};
	const bool bAlert = bShow && IsAttentionAvailable();
	const UGameInstance* Instance = GetGameInstance();
	auto RemoveInactive = [Instance](auto& Widgets, auto IsVisibleFor)
	{
		Widgets.RemoveAll([&](const auto& Widget)
		{
			const APlayerController* PC = Widget ? Widget->GetOwningPlayer() : nullptr;
			if (!IsValid(PC) || !Instance || !Instance->GetLocalPlayers().Contains(PC->GetLocalPlayer()) || !IsVisibleFor(PC))
			{
				if (Widget) Widget->RemoveFromParent();
				return true;
			}
			return false;
		});
	};
	RemoveInactive(ProgressWidgets, WantsSlots);
	RemoveInactive(EdgeHints, [bAlert](const APlayerController*) { return bAlert; });
	if (!bShow && !bIdle) return;

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC || !PC->IsLocalController() || !PC->GetLocalPlayer() || !WantsSlots(PC)) continue;
		if (!ProgressWidgets.ContainsByPredicate([PC](const auto& Widget) { return Widget->GetOwningPlayer() == PC; }))
		{
			if (UCookingProgressWidget* Widget = CreateWidget<UCookingProgressWidget>(PC))
			{
				Widget->Machine = this;
				Widget->AddToPlayerScreen(static_cast<int32>(EWidgetZOrder::Order) + 1);
				ProgressWidgets.Add(Widget);
			}
		}
		if (bAlert && !EdgeHints.ContainsByPredicate([PC](const auto& Widget) { return Widget->GetOwningPlayer() == PC; }))
		{
			if (UPanEdgeHintWidget* Widget = CreateWidget<UPanEdgeHintWidget>(PC))
			{
				Widget->Machine = this;
				Widget->SetVisibility(ESlateVisibility::HitTestInvisible);
				Widget->ForceVolatile(true);
				Widget->AddToPlayerScreen(static_cast<int32>(EWidgetZOrder::Order) + 1);
				EdgeHints.Add(Widget);
			}
		}
	}
}

APlateSystem* ACookingMachine::FindPlateSystem() const
{
	// 优先关卡蓝图上的实例
	if (const UWorld* W = GetWorld())
	{
		if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(W->GetGameInstance()))
		{
			if (GI->curLevelBP && GI->curLevelBP->PlateSystem)
			{
				return GI->curLevelBP->PlateSystem;
			}
		}
	}

	// 回退：场景中第一个盘子系统
	if (UWorld* W = GetWorld())
	{
		return Cast<APlateSystem>(UGameplayStatics::GetActorOfClass(W, APlateSystem::StaticClass()));
	}
	return nullptr;
}
void ACookingMachine::CollectCandidateMenus(TArray<FMenuData>& OutMenus, bool bLockedOnly) const
{
	OutMenus.Reset();

	UBaseGameInstance* GI = nullptr;
	if (const UWorld* W = GetWorld())
	{
		GI = Cast<UBaseGameInstance>(W->GetGameInstance());
	}

	// 首选：按 MachineID 从菜品表取本机可做的菜（菜品的 MachineID=0 视为通用，见 GetFoodIDsByMachine）
	const UTimeSystem* Time = GI && GI->businessSimulation ? GI->businessSimulation->TimeSystem.Get() : nullptr;
	const int32 Today = Time ? Time->GetBusinessDayNumber() : 0;
	const auto IsAvailableToday = [Today](const FMenuData& Menu)
	{
		return Today <= 0 || Menu.UnlockDay <= Today;
	};
	const auto IsEligible = [this, GI, bLockedOnly, &IsAvailableToday](const FMenuData& Menu)
	{
		if (Menu.FoodID < 0 || !IsAvailableToday(Menu)) return false;
		const bool bUnlocked = !GI || GI->IsRecipeUnlocked(Menu.FoodID);
		if (bLockedOnly) return !bUnlocked;
		return bUnlocked || (Menu.UsesMachineResearch() && Menu.MachineID == MachineID);
	};

	if (MachineID > 0 && GI && GI->foodSystem)
	{
		for (int32 FoodID : GI->foodSystem->GetFoodIDsByMachine(MachineID))
		{
			FMenuData Data = GI->foodSystem->GetMenuData(FoodID);
			if (IsEligible(Data))
			{
				OutMenus.Add(MoveTemp(Data));
			}
		}
	}

	if (OutMenus.Num() > 0)
	{
		return;
	}

	// 兜底：MachineID 未配置（0）或菜品表还没初始化时，沿用蓝图上手填的 MenuIDsArray（兼容旧配置）
	for (const FDataTableRowHandle& Handle : MenuIDsArray)
	{
		const FMenuData* Row = Handle.GetRow<FMenuData>(TEXT("CookingMachine::CollectCandidateMenus"));
		if (!Row)
		{
			const FString DTName = Handle.DataTable ? Handle.DataTable->GetName() : TEXT("NULL");
			GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red,
				FString::Printf(TEXT("[CheckMenu] 菜品行无效 -> DataTable:%s, RowName:%s (DataTable为空或RowName不存在)"),
					*DTName, *Handle.RowName.ToString()));
			continue;
		}

		FMenuData Data = *Row;
		// 行名约定为 FoodID：以行名为准，行名不是数字时退回行内字段
		Data.FoodID = Row->ResolveFoodID(Handle.RowName);
		if (!IsEligible(Data))
		{
			continue;
		}
		OutMenus.Add(MoveTemp(Data));
	}
}

int32 ACookingMachine::GetIngredientSlotCapacity() const
{
	TArray<FMenuData> Recipes;
	CollectCandidateMenus(Recipes);
	int32 Capacity = TargetMateiralCount;
	for (const auto& Recipe : Recipes)
	{
		bool bFits = true;
		for (const auto& Entry : FoodMaterial)
			if (Recipe.MenuItems.FindRef(Entry.Key) < Entry.Value) { bFits = false; break; }
		if (bFits) Capacity = FMath::Max(Capacity, Recipe.GetNumOfItems());
	}
	return Capacity;
}

bool ACookingMachine::FindMatchMenu(int32 FoodMaterialID,FMenuData& matchMenuData)
{
	TArray<FMenuData> CandidateMenus;
	CollectCandidateMenus(CandidateMenus);

	float minCookingTime = MAX_FLT;
	int minCookingMateiralCount = 10000;
	bool canFind = false;
	for (const FMenuData& menuData : CandidateMenus)
	{
		//最少食材
		if (menuData.FoodID != -1 && menuData.MenuItems.Contains(FoodMaterialID) && menuData.MenuItems.Num() <= minCookingMateiralCount  )
		{
			//最短时间
			if (menuData.CookingTime < minCookingTime)
			{
				matchMenuData = menuData;
				if (!canFind)
					canFind = true;
			}
		}
	}
	return canFind;
}

bool ACookingMachine::CheckMenu(int32 FoodMaterialID,FMenuData& matchMenuData, bool bLockedOnly)
{
	bool canFind = false;
	auto curFoodMaterialID = FoodMaterial;
	if (!curFoodMaterialID.Contains(FoodMaterialID))
		curFoodMaterialID.Add(FoodMaterialID,1);
	else
		curFoodMaterialID[FoodMaterialID] += 1;
	float minCookingTime = MAX_FLT;
	int minCookingMateiralCount = 10000;

	TArray<FMenuData> CandidateMenus;
	CollectCandidateMenus(CandidateMenus, bLockedOnly);

	for (const FMenuData& menuData : CandidateMenus) //遍历可制作菜单
	{
		if (menuData.FoodID >=0 && menuData.MenuItems.Num() >= curFoodMaterialID.Num() )
		{
			bool match = true;
			//找包含当前食材都包括的菜单
			for (const TPair<int, int>& foodMat : curFoodMaterialID) //遍历当前容器食材
			{
				int foodMatID = foodMat.Key;
				int foodMatNum = foodMat.Value;
				if (!menuData.MenuItems.Contains(foodMatID) || menuData.MenuItems[foodMatID] < foodMatNum) 
				{
					match = false;
					break;
				}
			}
			if (match)
			{
				//记录食材最少和最短时间的作为当前菜单
				int numOfItems = menuData.GetNumOfItems();
				if (numOfItems < minCookingMateiralCount)
				{
					//if (menuData.CookingTime < minCookingTime)
					{
						minCookingMateiralCount = numOfItems;
						minCookingTime = menuData.CookingTime;
						matchMenuData = menuData;
						if (!canFind)
							canFind = true;
					}
				}
			}
		}
	}
	return canFind;
}
FSphere ACookingMachine::GetTossHighlightSphere() const
{
	// Keep the pot mouth inside the highlight even on machines with an offset socket.
	FBoxSphereBounds BodyBounds(FSphere(GetTossMouth(), 1.0));
	TInlineComponentArray<UStaticMeshComponent*> BodyParts(this);
	for (const UStaticMeshComponent* Part : BodyParts)
	{
		if (Part->GetStaticMesh() && Part->IsVisible() && !Part->bHiddenInGame)
		{
			BodyBounds = BodyBounds + Part->Bounds;
		}
	}
	return FSphere(BodyBounds.Origin, BodyBounds.SphereRadius + 3.0);
}

FVector ACookingMachine::GetTossMouth() const
{
	return ItemMesh->DoesSocketExist(TEXT("PointSocket"))
		? ItemMesh->GetSocketLocation(TEXT("PointSocket"))
		: ItemMesh->Bounds.Origin + FVector::UpVector * ItemMesh->Bounds.BoxExtent.Z;
}

bool ACookingMachine::CanReceiveToss(int32 IngredientID)
{
	return IsTossPot() && !IsFinish && !bWaitingForPlate && !IsHidden()
		&& IngredientID >= 0 && CanAddFoodMateral(IngredientID);
}

FString ACookingMachine::GetIngredientRejectionHint(int32 IngredientID)
{
	if (!IsShopUnlocked()) return TEXT("这台设备尚未解锁");
	if (OnFire || Repairing) return TEXT("请先修好这口锅");
	if (IsFinish || bWaitingForPlate) return TEXT("请先取出锅里的成品");
	if (IsFull) return TEXT("锅里的食材已经齐了");
	FMenuData LockedRecipe;
	if (IngredientID >= 0 && CheckMenu(IngredientID, LockedRecipe, true) && !LockedRecipe.UsesMachineResearch())
		return FString::Printf(TEXT("「%s」菜谱尚未解锁，请先到研究炉解锁"), *LockedRecipe.FoodName);
	return TEXT("这口锅当前没有能加入该食材的配方");
}

bool ACookingMachine::CanAddFoodMateral(int32 FoodMaterialID)
{
	if (!IsShopUnlocked())
		return false;
	if (OnFire || Repairing || IsFinish || bWaitingForPlate || bWaitingForOutputSpace)
		return false;

	FMenuData menuData;
	if (CheckMenu(FoodMaterialID,menuData))
	{
	//	FoodMaterial.Add(FoodMaterialID, 0);
		return true;
	}
	return false;
	// if (TargetMenuData.FoodID == -2) //当前没有烹饪任何菜单，先找匹配的菜单
	// {
	// 	
	// 	return false;
	// }
	// else //当前已经有烹饪菜单，找菜单里面匹配的
	// {
	// 	auto menueNeed = TargetMenuData.MenuItems.Find(FoodMaterialID);
	// 	if (menueNeed != nullptr) //是否菜单的食材
	// 	{
	// 		const int needCount = *menueNeed;
	// 		const auto fooldMat = FoodMaterial.Find(FoodMaterialID);
	// 		if (fooldMat == nullptr) //没持有该食材
	// 		{
	// 			FoodMaterial.Add(FoodMaterialID, 0);
	// 			return true;
	// 		}
	// 		else if (FoodMaterial[FoodMaterialID] < needCount) //食材未满
	// 		{
	// 			return true;
	// 		}
	// 	}
	// 	return false;
	// }
}

int ACookingMachine::GetMenuFood()
{
	if (IsFinish && !bWaitingForPlate && !bWaitingForOutputSpace)
	{
		int foodID = TargetMenuData.FoodID;
		OnGetFood();
		ResetFoodData();
		return  foodID;
	}
	return  -1;
}

void ACookingMachine::ClearCookedStack()
{
	CookedActorStack.Empty();
}

float ACookingMachine::GetCookSpeedMultiplier() const
{
	float Bonus = 0.f;
	if (const UWorld* W = GetWorld())
	{
		if (const UBaseGameInstance* GI = Cast<UBaseGameInstance>(W->GetGameInstance()))
		{
			if (GI->economySystem)
			{
				Bonus = GI->economySystem->GetOwnedItemCount(EconomyShopItemIDs::AdvancedStove) * CookSpeedBonusPerStove;
				const int32 PanLevel = FMath::Clamp(
					GI->economySystem->GetOwnedItemCount(EconomyShopItemIDs::PanUpgrade), 0, MaxPanUpgradeLevel);
				Bonus += PanLevel * CookSpeedBonusPerPanLevel;
			}
		}
	}
	return FMath::Clamp(1.f - Bonus, MinCookSpeedMultiplier, 1.f);
}

bool ACookingMachine::IsShopUnlocked() const
{
	if (RequiredShopItemID <= 0)
	{
		return true;
	}
	const UBaseGameInstance* GI = GetWorld() ? Cast<UBaseGameInstance>(GetWorld()->GetGameInstance()) : nullptr;
	if (!GI || !GI->economySystem)
	{
		// 经济系统还没就绪时不拦人，避免关卡加载早期把机器锁死
		return true;
	}
	return GI->economySystem->GetOwnedItemCount(RequiredShopItemID) > 0;
}

void ACookingMachine::RefreshShopLock()
{
	if (RequiredShopItemID <= 0)
	{
		return;
	}
	const bool bUnlocked = IsShopUnlocked();
	if (bHideUntilUnlocked)
	{
		SetActorHiddenInGame(!bUnlocked);
		SetActorEnableCollision(bUnlocked);
	}
}

float ACookingMachine::GetRequiredCookTime() const
{
	return TargetMenuData.CookingTime * GetCookSpeedMultiplier();
}

bool ACookingMachine::UsesAttention() const
{
	const UBaseGameInstance* GI = GetWorld() ? Cast<UBaseGameInstance>(GetWorld()->GetGameInstance()) : nullptr;
	const UTimeSystem* TS = GI && GI->businessSimulation ? GI->businessSimulation->TimeSystem.Get() : nullptr;
	return TargetMenuData.bRequiresAttention && TS && TS->Day >= TargetMenuData.AttentionUnlockDay;
}

bool ACookingMachine::IsAttentionAvailable() const
{
	float Fraction;
	return GetAttentionTimeLeft(Fraction);
}

bool ACookingMachine::GetAttentionTimeLeft(float& Fraction) const
{
	Fraction = 0.f;
	if (!IsCooking || !IsFull || IsFinish || OnFire || bAttentionPerformed || !UsesAttention()) return false;
	const float CookTime = GetRequiredCookTime();
	const float Start = CookTime * FMath::Clamp(TargetMenuData.AttentionProgress, 0.1f, 0.8f);
	const float End = FMath::Min(CookTime, Start + FMath::Max(1.f, TargetMenuData.AttentionWindowSeconds));
	const float Elapsed = CurCookingTime + OverCookTime;
	if (Elapsed < Start || Elapsed > End || End <= Start) return false;
	Fraction = (End - Elapsed) / (End - Start);
	return true;
}

bool ACookingMachine::PerformAttention()
{
	return PerformAttentionFor(nullptr);
}

bool ACookingMachine::PerformAttentionFor(APlayerController* Player)
{
	if (!IsAttentionAvailable()) return false;
	bAttentionPerformed = true;
	AttentionPlayer = Player;
	UpdateProgressWidget();
	return true;
}

/** 取 Actor 的世界包围盒高度（Extent 为半高，乘 2 得到实际高度） */
static float GetActorHeight(AActor* InActor)
{
	FVector Origin, Extent;
	InActor->GetActorBounds(false, Origin, Extent);
	return Extent.Z * 2.0f;
}

ASharedCookingBar* ACookingMachine::FindSharedOutputBar() const
{
	if (!bUseSharedOutputBar) return nullptr;
	if (IsValid(SharedOutputBar) && SharedOutputBar->GetWorld() == GetWorld() && SharedOutputBar->bEnabled) return SharedOutputBar;
	ASharedCookingBar* Selected = nullptr;
	for (TActorIterator<ASharedCookingBar> It(GetWorld()); It; ++It)
	{
		if (It->bEnabled && (!Selected || It->GetPathName() < Selected->GetPathName())) Selected = *It;
	}
	return Selected;
}

void ACookingMachine::SpawnCookedActor()
{
	// A shared bar enables automatic output for every participating machine.
	ASharedCookingBar* OutputBar = FindSharedOutputBar();
	if (!bSpawnOnCookingFinish && !OutputBar)
	{
		bWaitingForOutputSpace = false;
		return;
	}
	if (OutputBar && !OutputBar->HasSpace())
	{
		if (!bWaitingForOutputSpace) OnOutputBarFull();
		bWaitingForOutputSpace = true;
		return;
	}
	bWaitingForOutputSpace = false;
	bWaitingForPlate = false;


	// Missing plates pause the completed batch without consuming ingredients.
	const bool bUseServingPlate = bConsumePlateOnFinish
		|| UGameplayStatics::GetCurrentLevelName(this) == TEXT("Kitchen_New");
	APlateSystem* PlateSys = bUseServingPlate ? FindPlateSystem() : nullptr;
	if (bUseServingPlate)
	{
		if (!PlateSys)
		{
			// 场景/关卡里根本没有盘子系统：视为"没有碟子限制"，正常出成品（不消耗碟子），
			// 否则会因为缺少配置而永远无法出菜。只在每锅第一次打印警告便于排查。
			if (!bNoPlateNotified)
			{
				bNoPlateNotified = true;
				UE_LOG(LogTemp, Warning,
					TEXT("[CookingMachine] 找不到盘子系统(APlateSystem) → 本次按[无碟子限制]出成品，不消耗碟子"));
			}
		}
		else if (PlateSys->GetAvailablePlates() <= 0)
		{
			bWaitingForPlate = true;
			if (!bNoPlateNotified)
			{
				bNoPlateNotified = true;
				UE_LOG(LogTemp, Warning,
					TEXT("[CookingMachine] 没有空闲碟子（可用 %d/%d），本次不出成品 → 走回原始逻辑（继续加热会煮糊）"),
					PlateSys->GetAvailablePlates(), PlateSys->TotalCount);
				if (GEngine)
				{
					GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Red,
						TEXT("[烹饪] 没有干净碟子了！菜会煮糊，请把桌上的碟子送进洗碗机"));
				}
				OnNoPlateAvailable();
			}
			return;
		}
	}

	// 清理已被销毁/拾取走的成品记录
	for (int32 i = CookedActorStack.Num() - 1; i >= 0; --i)
	{
		if (!CookedActorStack[i].Get())
		{
			CookedActorStack.RemoveAt(i);
		}
	}

	// 成品类以菜单数据（FMenuData，DT_Foods）为准：
	// 如番茄+鸡蛋 → 匹配到"番茄炒鸡蛋"菜品，取其 CookedActorClass 生成 1 个成品
	// 菜品行未配置成品类时，用机器上的默认类兜底
	TSubclassOf<AActor> ClassToSpawn = TargetMenuData.CookedActorClass ? TargetMenuData.CookedActorClass : CookedActorClass;

	// 没有可生成的成品类，走原始逻辑（保持完成状态，等待玩家取餐）
	if (!ClassToSpawn) return;

	// 累计当前已叠放成品的总高度
	float StackHeight = 0.f;
	for (const TObjectPtr<AActor>& Stacked : CookedActorStack)
	{
		StackHeight += GetActorHeight(Stacked);
	}

	// 在指定位置向上偏移叠高（未摆放 SpawnPoint 时使用机器自身位置）
	const FVector BaseLocation = SpawnPoint ? SpawnPoint->GetComponentLocation() : GetActorLocation();
	const FRotator SpawnRotation = SpawnPoint ? SpawnPoint->GetComponentRotation() : GetActorRotation();

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	SpawnParams.Owner = this;

	// 达到叠高上限：不再走自动生成成品逻辑，直接走原始逻辑
	// （机器保持"完成"状态，等待玩家通过取餐 GetMenuFood 拿菜）
	if (!OutputBar && MaxStackCount > 0 && CookedActorStack.Num() >= MaxStackCount)
	{
		UE_LOG(LogTemp, Log, TEXT("[CookingMachine] 成品已叠满 %d 层，本次不生成，等待玩家取餐"), CookedActorStack.Num());
		return;
	}

	// 能走到这里说明确实有空闲碟子（前面已校验）：生成成品消耗 1 个
	const FVector SpawnLocation = OutputBar ? OutputBar->GetSlotLocation(OutputBar->WaitingDishes.Num())
		: BaseLocation + FVector(0.f, 0.f, StackHeight + StackSpacing * CookedActorStack.Num());
	AActor* CookedActor = GetWorld()->SpawnActor<AActor>(ClassToSpawn, SpawnLocation, SpawnRotation, SpawnParams);
	if (!CookedActor) return; // 生成失败，走原始逻辑

	if (OutputBar && !OutputBar->TryPlaceDish(CookedActor))
	{
		CookedActor->Destroy();
		bWaitingForOutputSpace = true;
		return;
	}
	if (!OutputBar) CookedActorStack.Add(CookedActor); // 记入堆栈，下一个成品会叠在它上面
	UE_LOG(LogTemp, Log, TEXT("[CookingMachine] 烹饪完成，已生成成品: %s，当前叠放层数: %d"), *CookedActor->GetName(), CookedActorStack.Num());

	// 把成品对应的菜单菜品 ID 写到物品上，供上菜台校验“是否在菜单中”
	if (AItemActor* Item = Cast<AItemActor>(CookedActor))
	{
		if (PlateSys)
		{
			if (!Item->ReserveServingPlate(*PlateSys))
			{
				CookedActorStack.Remove(CookedActor);
				CookedActor->Destroy();
				bWaitingForPlate = true;
				return;
			}
		}
		Item->SetMenuFoodID(TargetMenuData.FoodID);
		Item->ShopGrowthFlipper = AttentionPlayer;

		// 成品品质 = 所有入锅食材中的最差品质（任一食材为次品则成品为次品；全为佳品才为佳品）
		EIngredientQuality DishQuality = EIngredientQuality::Premium;
		for (AItemActor* FoodActor : FoodActors)
		{
			if (FoodActor)
			{
				DishQuality = MinQuality(DishQuality, FoodActor->GetIngredientQuality());
			}
		}
		if (UsesAttention() && DishQuality != EIngredientQuality::Inferior)
			DishQuality = bAttentionPerformed ? EIngredientQuality::Premium : EIngredientQuality::Normal;
		Item->SetIngredientQuality(DishQuality);
		Item->ShowPremiumDishFeedback();
		// 成品刚落地：冒热气 + ding + 描边几秒，替你确认"这锅好了"
		Item->PlayCookedReadyFeedback();

		// 启用成品腐烂：未被玩家拾取的成品会自动销毁（放下后重新计时）
		if (bProductsDecay)
		{
			Item->EnableDecay(ProductDecayTime);
		}
	}

	// 已生成成品：删除锅里的食材，并将锅的状态恢复成初始状态
	for (AItemActor* FoodActor : FoodActors)
	{
		if (FoodActor)
		{
			FoodActor->Destroy();
		}
	}
	FoodActors.Empty();
	ResetFoodData();
}

bool ACookingMachine::AddFoodMateral(int32 FoodMaterialID)
{
	bool canAdd = CanAddFoodMateral(FoodMaterialID);
	if (canAdd)
	{
		FMenuData tmpMenu;
		CheckMenu(FoodMaterialID, tmpMenu);
		if (tmpMenu.FoodID != TargetMenuData.FoodID) //转换目标菜单
		{
			TargetMenuData = tmpMenu;
			TargetMateiralCount = TargetMenuData.GetNumOfItems();
		}
		if (!FoodMaterial.Contains(FoodMaterialID))
			FoodMaterial.Add(FoodMaterialID,1);
		else
			FoodMaterial[FoodMaterialID] += 1;

		CurFoodCount = 0;
		for (auto fmat : FoodMaterial)
		{
			CurFoodCount += fmat.Value;
		}
		GreenCookTime = (CurFoodCount * GetRequiredCookTime() / TargetMateiralCount) ; //更新煮糊时间（含灶台加速）
		OverCookTime = 0;
		if (CurFoodCount == TargetMateiralCount)
		{
			IsFull = true;
		}
		OnAddFoodMateiral();//添加食材回调
		ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::AddToCooker, FoodMaterialID, this);
		const bool bMachineResearch = TargetMenuData.UsesMachineResearch() && TargetMenuData.MachineID == MachineID;
		if (!IsCooking && (bMachineResearch ? IsFull : tmpMenu.CookingTime > 0.f))
		{
			IsCooking = true;
			CurCookingTime = 0;
			OnStartCookingEvent();//开始烹饪
			UpdateProgressWidget();
		}
		//这里新添加的食材可能会让烹饪时间变为0，直接完成烹饪，用于测试直接上屎菜
		if (tmpMenu.CookingTime == 0.f && !bMachineResearch)
		{
			IsCooking = false;
			IsFinish = true;
			OnCookingFinishEvent();//完成烹饪
			SpawnCookedActor();//尝试自动生成成品（叠满或开关关闭时走原始逻辑：保持完成状态，等待玩家取餐）
		}
	}
	return canAdd;
}

void ACookingMachine::UpdateKnifeAnim()
{
	// 约定：骨骼刀 Tag 为 CookingKnife，待机静态刀为 CookingKnifeIdle，
	// 切菜动画配在骨骼刀组件自带的 AnimationData 上；这里只按 IsCooking 切换状态。
	static const FName KnifeTag(TEXT("CookingKnife"));
	static const FName IdleKnifeTag(TEXT("CookingKnifeIdle"));

	USkeletalMeshComponent* Knife = FindComponentByTag<USkeletalMeshComponent>(KnifeTag);
	if (!Knife || !Knife->AnimationData.AnimToPlay)
	{
		return;
	}

	const bool bWantPlay = IsCooking;
	if (Knife->IsVisible() == bWantPlay)
	{
		return;
	}

	if (UStaticMeshComponent* IdleKnife = FindComponentByTag<UStaticMeshComponent>(IdleKnifeTag))
	{
		IdleKnife->SetVisibility(!bWantPlay, true);
	}
	Knife->SetVisibility(bWantPlay, true);

	if (bWantPlay)
	{
		Knife->PlayAnimation(Knife->AnimationData.AnimToPlay, true);
	}
	else
	{
		Knife->Stop();
	}
}

// Called every frame
void ACookingMachine::Tick(float DeltaTime)
{
	// ============ 交互范围调试可视化（控制台 Shoot.DebugInteract 1） ============
	// 白=有玩家在盒内，灰=无人靠近。用来核对灶台的实际判定范围是否覆盖台面。
	if (InteractionDebug::IsEnabled() && BoxCollision)
	{
		const FColor C = LocalPlayer ? InteractionDebug::ColorInRange() : InteractionDebug::ColorIdle();
		DrawDebugBox(GetWorld(), BoxCollision->GetComponentLocation(),
			BoxCollision->GetScaledBoxExtent(), BoxCollision->GetComponentQuat(),
			C, false, 0.f, 0, 1.5f);
	}

	if (bWaitingForPlate || bWaitingForOutputSpace)
	{
		// Finished food waits safely; neither a full counter nor missing plates burns it.
		SpawnCookedActor();
	}
	else if (OnFire && Repairing)//维修中
	{
		CurRepairTime += DeltaTime;
		if (CurRepairTime >= TargetRepairTime)//完成维修
		{
			ResetFoodData();
			OnRepairFinish();
		}
	}
	else
	{
		if (IsCooking)
		{
			const bool bMachineResearch = TargetMenuData.UsesMachineResearch() && TargetMenuData.MachineID == MachineID;
			float NewCookingTime = CurCookingTime + DeltaTime;
			if (NewCookingTime > GetRequiredCookTime() )
			{
				OverCookTime += DeltaTime;
			}
			else
			{
				CurCookingTime = NewCookingTime;
			}
			if ((!bMachineResearch || IsFinish) && OverCookTime >= MaxOverCookTime && TargetMenuData.CanOverCook && !OnFire) //超时
			{
				OnFire = true;
				IsCooking = false;
				IsFinish = false;
				CurRepairTime = 0;
				CurCookingTime = 0;
				OverCookTime = 0;
				OnOverCookEvent();
			}
			if ((CurCookingTime + OverCookTime) >= GetRequiredCookTime() && !IsFinish && IsFull) //熟了（含灶台加速）
			{
				IsFinish = true;
				if (bMachineResearch && IsShopUnlocked())
				{
					if (auto* GI = GetGameInstance<UBaseGameInstance>(); GI && !GI->IsRecipeUnlocked(TargetMenuData.FoodID))
					{
						ShopGrowth::RecordResearch(*GI, TargetMenuData.FoodID);
						GI->UnlockRecipes({TargetMenuData.FoodID});
					}
				}
				ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::CookDish, TargetMenuData.FoodID, this);
				if (!TargetMenuData.CanOverCook)
				{
					IsCooking =  false;
				}
				OnCookingFinishEvent();
				SpawnCookedActor();//尝试自动生成成品（叠满或开关关闭时走原始逻辑：保持完成状态，等待玩家取餐）
			}
		}
	}
	const bool bAttentionAvailableNow = IsAttentionAvailable();
	if (bAttentionAvailableNow && !bAttentionCuePlayed && AttentionCue)
	{
		UGameplayStatics::PlaySound2D(this, AttentionCue, 0.8f);
		bAttentionCuePlayed = true;
	}

	UpdateKnifeAnim();
	UpdateProgressWidget();
	Super::Tick(DeltaTime);

}

void ACookingMachine::OnBoxOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	//FString ActorNamel = OtherActor->GetName();
	//GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, FString::Printf(TEXT("Actor名称: %s"), *ActorNamel) );
	IPickupInterface* PickupInterface = Cast<IPickupInterface>(OtherActor);
	if (PickupInterface)
	{
		// 注册进角色的灶台候选集：由角色按距离选最近的一台，取代“后进入者胜”
		PickupInterface->AddOverlappingCookMachine(this);
		
		//当tips没有被其他玩家占用的时候。
		//E 提示默认统一由角色显示（每个本地玩家一份），这里的 TipsWidget 只做位置锚点，不再自己显示。
		if(LocalPlayer == nullptr && TipsWidget && InteractionPromptTuning::UseDeviceOwnPromptTips())
		{
			TipsWidget->SetVisibility(true);
			if (APawn* AP = Cast<APawn>(OtherActor))
			{
				if (APlayerController* APC = Cast<APlayerController>(AP->GetController()))
				{
					// 从玩家控制器中拿到本地玩家对象
					if (ULocalPlayer* Player = APC->GetLocalPlayer())
					{
						// 为这个组件设置OwnerPlayer，这样引擎就知道它属于谁了
						TipsWidget->SetOwnerPlayer(Player);
						LocalPlayer = Player;
					}
				}
			}
		}
	}
	
}

void ACookingMachine::OnBoxEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	IPickupInterface* PickupInterface = Cast<IPickupInterface>(OtherActor);
	if (PickupInterface)
	{
		// 只注销自己：角色会从剩余候选里重选最近的灶台，
		// 不会像以前那样把另一台（仍在范围内）的目标一起清掉
		PickupInterface->RemoveOverlappingCookMachine(this);
		if(LocalPlayer)
		{
			if (APawn* AP = Cast<APawn>(OtherActor))
			{
				if (APlayerController* APC = Cast<APlayerController>(AP->GetController()))
				{
					// 从玩家控制器中拿到本地玩家对象
					if (ULocalPlayer* Player = APC->GetLocalPlayer())
					{
						// 为这个组件设置OwnerPlayer，这样引擎就知道它属于谁了
						if(LocalPlayer == Player) 
						{
							TipsWidget->SetVisibility(false);
							LocalPlayer = nullptr;
						}
					}
				}
			}
		}
		
	}
	
}


