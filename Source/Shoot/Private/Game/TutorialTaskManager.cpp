// Fill out your copyright notice in the Description page of Project Settings.

#include "Game/TutorialTaskManager.h"
#include "Game/ShopGrowth.h"

#include "Data/TutorialTaskData.h"
#include "Data/ItemActorInfo.h"
#include "Game/BaseGameInstance.h"
#include "Game/BaseLevelBP.h"
#include "Game/OrderSystem.h"
#include "Game/BusinessSimulation.h"
#include "Game/BusinessTime.h"
#include "NPC/GuestManager.h"
#include "Game/EconomySystem.h"
#include "Dining/DiningHygieneManager.h"
#include "Dining/DiningMessActor.h"
#include "Item/ItemActor.h"
#include "Item/FoodSpawner.h"
#include "Game/FoodSystem.h"
#include "Item/Plant.h"
#include "Item/OutdoorBasket.h"
#include "Item/HarvestBasketArea.h"
#include "Machine/ResearchStove.h"
#include "Machine/StorageWarehouse.h"
#include "Machine/Microwave.h"
#include "Machine/CookingMachine.h"
#include "Machine/GateCounter.h"
#include "Machine/Dishwasher.h"
#include "MySaveGame.h"
#include "NPC/GuestCharacter.h"
#include "NPC/ChairSeat.h"
#include "NPC/NPC.h"
#include "UI/PlayerMenuWidget.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "ShootCharacter.h"
#include "UI/TutorialGuideWidget.h"
#include "UI/HUDWidget.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Engine/DataTable.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Day one used to store the final order target under key 8.
	constexpr int32 FirstDayFinalOrdersKey = 8;

	int32 GetFirstDaySaveKey(const FTutorialTaskRow& Row)
	{
		return Row.StepOrder == 9 ? FirstDayFinalOrdersKey : Row.StepOrder;
	}

	/** 从背包槽位取物品 ID（行名是数字时以行名为准） */
	int32 SlotItemID(const FInventorySlot& Slot)
	{
		const int32 RowID = FItemActorInfo::GetItemIDFromRowName(Slot.ItemInfoRow.RowName);
		if (RowID != INDEX_NONE)
		{
			return RowID;
		}
		if (const AItemActor* CDO = Slot.ItemClass ? Slot.ItemClass->GetDefaultObject<AItemActor>() : nullptr)
		{
			return CDO->GetItemID();
		}
		return -1;
	}

}

FVector ATutorialTaskManager::GetLocalPlayerReferenceLocation(const UWorld* World)
{
	if (World)
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* PC = It->Get();
			if (PC && PC->IsLocalController() && PC->GetPawn())
			{
				return PC->GetPawn()->GetActorLocation();
			}
		}
	}
	return FVector::ZeroVector;
}

bool ATutorialTaskManager::IsDay3KitchenTutorialActive(UWorld* World)
{
	if (!World || !ShopGrowth::IsKitchen(World)) return false;
	const UBaseGameInstance* GI = Cast<UBaseGameInstance>(World->GetGameInstance());
	if (!GI || !GI->businessSimulation || !GI->businessSimulation->TimeSystem
		|| GI->businessSimulation->TimeSystem->GetBusinessDayNumber() != 3) return false;
	for (TActorIterator<ATutorialTaskManager> It(World); It; ++It)
	{
		return It->bEnable && It->AppliedDay == 3;
	}
	return false;
}

int32 ATutorialTaskManager::GetDay3FreePurchaseRemaining(UWorld* World, int32 ItemID)
{
	if (!IsDay3KitchenTutorialActive(World)) return 0;
	const int32 Quota = ItemID == 2 ? 5 : (ItemID == 0 ? 7 : 0);
	if (Quota <= 0) return 0;
	for (TActorIterator<ATutorialTaskManager> It(World); It; ++It)
	{
		for (const FActiveTask& Task : It->ActiveTasks)
		{
			if (Task.Row.TaskType == ETutorialTaskType::BuyIngredient && Task.Row.TargetItemID == ItemID)
			{
				return FMath::Max(0, Quota - Task.Progress);
			}
		}
	}
	return Quota;
}

AItemActor* ATutorialTaskManager::SpawnSupplyBox(UWorld* World, int32 ItemID, int32 Quantity)
{
	if (!World || Quantity <= 0) return nullptr;
	AItemActor* Box = nullptr;
	for (TActorIterator<AItemActor> It(World); It; ++It)
	{
		if (IsValid(*It) && It->bIsSupplyBox)
		{
			Box = *It;
			break;
		}
	}
	if (!Box)
	{
		ANPC* Merchant = nullptr;
		for (TActorIterator<ANPC> It(World); It; ++It)
		{
			if (It->GetNPCProfile().ResolvePage(*It) == EPlayerMenuTab::Shop)
			{
				Merchant = *It;
				break;
			}
			if (!Merchant) Merchant = *It;
		}
		FVector SpawnLoc = GetLocalPlayerReferenceLocation(World) + FVector(120.f, 0.f, 0.f);
		if (Merchant)
		{
			const FVector Base = Merchant->GetActorLocation();
			const FVector TraceStart = Base + FVector(130.f, -130.f, 220.f);
			const FVector TraceEnd = TraceStart - FVector(0.f, 0.f, 600.f);
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(SupplyBoxSpawn), false, Merchant);
			if (World->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, Params))
			{
				SpawnLoc = Hit.ImpactPoint + FVector(0.f, 0.f, 32.f);
			}
			else
			{
				SpawnLoc = FVector(Base.X + 130.f, Base.Y - 130.f, Base.Z - 90.f);
			}
		}
		UClass* BoxClass = LoadClass<AItemActor>(nullptr,
			TEXT("/Game/_Demo/Blueprints/Pickable/ItemBox/BP_ItemBox.BP_ItemBox_C"));
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Box = World->SpawnActor<AItemActor>(BoxClass ? BoxClass : AItemActor::StaticClass(),
			SpawnLoc, FRotator::ZeroRotator, Params);
		if (!Box) return nullptr;
		Box->bIsSupplyBox = true;
		Box->bPickable = true;
		Box->bCanStoreInBasket = false;
		Box->Tags.AddUnique(TEXT("TutorialSupplyBox"));
		if (Box->ItemMesh && !Box->ItemMesh->GetStaticMesh())
		{
			if (UStaticMesh* Crate = LoadObject<UStaticMesh>(nullptr,
				TEXT("/Game/_Other/Model/model/crate_dairy__2203.crate_dairy__2203")))
			{
				Box->ItemMesh->SetStaticMesh(Crate);
			}
		}
		Box->ApplyInteractionScale();
	}
	Box->SupplyBoxContents.FindOrAdd(ItemID) += Quantity;
	return Box;
}

ATutorialTaskManager::ATutorialTaskManager()
{
	PrimaryActorTick.bCanEverTick = true;
	static ConstructorHelpers::FClassFinder<AItemActor> PlateFinder(TEXT("/Game/_Demo/Blueprints/Pickable/Plate/BP_Plate"));
	PracticePlateClass = PlateFinder.Class;
}

void ATutorialTaskManager::BeginPlay()
{
	Super::BeginPlay();
	// Merge old map/Blueprint overrides that still serialize only day one.
	for (int32 Day : {1, 2, 3}) NoMessesDays.AddUnique(Day);

	if (!TaskTable)
	{
		// 用 LoadObject 而不是构造函数里的 FObjectFinder：配置表可能在编辑器启动后才创建
		TaskTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Tutorial/DT_TutorialTasks"));
	}

	if (bEnableStory && !SpotlightTable)
		SpotlightTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Tutorial/DT_TutorialSpotlights"), nullptr, LOAD_NoWarn);
	InitDelay = 0.4f;
	PollAccum = PollInterval;

	// 蓝图 Class Defaults 勾选 Auto Start Day 3 时，第一帧 Tick 自动跳到第 3 天
	// （放在 Tick 而不是 BeginPlay：保证其它 Actor 的 BeginPlay 已跑完，时钟/存档已就绪）
	bDebugJumpPending = bAutoStartDay3;
}

void ATutorialTaskManager::DebugStartFromDay3()
{
	// 1) 只跳过前两天，教程系统本身继续运行（不能调用 SkipTutorial：那会 bEnable=false，
	//    导致 Tick 不再 ApplyDay，第 3 天任务永远加载不出来）。
	bEnable = true;
	// 强制下一帧 Tick 按新的第 3 天重新 ApplyDay，加载第 3 天任务卡
	ResetRuntimeState();
	AppliedDay = INDEX_NONE;

	UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	UMySaveGame* Save = GI ? GI->curSaveGameData.Get() : nullptr;

	// 2) 存档标记为教程已跳过，避免读档后引导又回来
	if (Save)
	{
		Save->bDiscoveryLessonStarted = false;
		Save->bFirstServiceTutorialComplete = true;
		Save->FirstDayOrdersServed = FMath::Max(Save->FirstDayOrdersServed, 2);
		for (int32 Day = 1; Day <= 2; ++Day)
		{
			FTutorialDaySave& DaySave = Save->TutorialDays.FindOrAdd(Day);
			DaySave.bOpened = true;
			DaySave.Served = FMath::Max(DaySave.Served, 2);
		}
	}

	// 3) 经营时钟拨到第 3 天：Init 清掉打烊/暂停等瞬时状态，不触发前两天日结算
	if (GI && GI->businessSimulation)
	{
		if (UTimeSystem* TS = GI->businessSimulation->TimeSystem.Get())
		{
			TS->SetPaused(false);
			TS->Init();
			TS->Day = FMath::Clamp(3, 1, FMath::Max(1, TS->DaysPerMonth));
			TS->DayProgress = 0.f;
			TS->SetGoalDrivenBusiness(false);
			if (Save)
			{
				Save->BizYear = TS->Year;
				Save->BizMonth = TS->Month;
				Save->BizDay = TS->Day;
			}
		}
	}

	// Match the tutorial starting day in the daily report.
	if (GI && GI->seasonSystem)
	{
		GI->seasonSystem->SeasonDay = 3;
		if (Save)
		{
			Save->SeasonDay = 3;
		}
	}

	if (GI)
	{
		// Give the skipped tutorial start a fixed test budget without counting it as sales.
		if (GI->economySystem)
		{
			GI->economySystem->AddMoney(600 - GI->economySystem->GetMoney(), EMoneySource::Debug);
		}
		// Skipping day two also grants its research reward.
		if (!GI->IsRecipeUnlocked(1003)) GI->UnlockRecipes({1003});
		if (GI->businessSimulation) GI->businessSimulation->Save();
		else GI->SaveGameData();
	}
	UE_LOG(LogTemp, Log, TEXT("[Debug] TutorialTaskManager: 已跳过新手教程并从第 3 天开始"));
}

void ATutorialTaskManager::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 蓝图勾选的调试跳天：在所有 Actor BeginPlay 后只执行一次
	if (bDebugJumpPending)
	{
		bDebugJumpPending = false;
		DebugStartFromDay3();
		return;
	}

	if (!bEnable || !TaskTable)
	{
		return;
	}

	// 等所有 Actor 的 BeginPlay 跑完再接管卫生管理器（否则初始撒点会盖掉“只刷 2 个垃圾”）
	if (InitDelay > 0.f)
	{
		InitDelay -= DeltaSeconds;
		if (InitDelay > 0.f)
		{
			return;
		}
		AppliedDay = INDEX_NONE;
	}

	PollAccum += DeltaSeconds;
	if (PollAccum < PollInterval)
	{
		return;
	}
	PollAccum = 0.f;

	const int32 Today = GetCurrentDay();
	const UBaseGameInstance* CurrentGI = Cast<UBaseGameInstance>(GetGameInstance());
	UMySaveGame* CurrentSave = CurrentGI ? CurrentGI->curSaveGameData.Get() : nullptr;
	if (Today != AppliedDay || AppliedSave.Get() != CurrentSave)
	{
		ApplyDay(Today);
	}

	UpdateProgress();
	// 第二天采满 6 个番茄：右下角弹出背包/冰箱提示（只弹一次）
	if (AppliedDay == 2 && ShopGrowth::IsKitchen(this) && CurrentSave && !CurrentSave->bDay2BackpackTipShown)
	{
		const FActiveTask* Harvest = ActiveTasks.FindByPredicate([](const FActiveTask& Task)
		{
			return Task.Row.TaskType == ETutorialTaskType::HarvestQuest && Task.Row.TargetItemID == 0;
		});
		if (Harvest && Harvest->bDone)
		{
			const ABaseLevelBP* Level = GetLevelBP();
			if (UHUDWidget* HUD = Level ? Level->GetHUDWidget() : nullptr)
			{
				CurrentSave->bDay2BackpackTipShown = true;
				bSavePending = true;
				HUD->ShowTutorialTip(FText::FromString(
					TEXT("你收集的所有东西都会放在背包里。记得把物品存到冰箱里妥善保管。需要更多空间？去工坊升级你的背包把！")), 10.f);
			}
		}
	}
	// 第四天：开门营业后刷出 2 处污迹/洒落物，并在首次出现时弹右下角提示
	if (AppliedDay == 4 && ShopGrowth::IsKitchen(this))
	{
		bool bCleanStepReached = false;
		bool bPriorStepsDone = true;
		for (const FActiveTask& Task : ActiveTasks)
		{
			if (Task.Row.TaskType == ETutorialTaskType::CleanTrash) { bCleanStepReached = true; break; }
			if (!Task.bDone) { bPriorStepsDone = false; break; }
		}
		if (bCleanStepReached && bPriorStepsDone && !bDay4MessesSpawned)
		{
			if (const UTimeSystem* TS = GetTimeSystem())
			{
				if (TS->IsBusinessOpen())
				{
					if (ADiningHygieneManager* Hygiene = FindHygieneManager())
					{
						bDay4MessesSpawned = true;
						Hygiene->SpawnMessInArea(EDiningMessType::Trash);
						Hygiene->SpawnMessInArea(EDiningMessType::Puddle);
					}
				}
			}
		}
		if (CurrentSave && !CurrentSave->bDay4MessTipShown)
		{
			const ADiningHygieneManager* Hygiene = FindHygieneManager();
			if (Hygiene && Hygiene->GetActiveMessCount() > 0)
			{
				const ABaseLevelBP* Level = GetLevelBP();
				if (UHUDWidget* HUD = Level ? Level->GetHUDWidget() : nullptr)
				{
					CurrentSave->bDay4MessTipShown = true;
					bSavePending = true;
					HUD->ShowTutorialTip(FText::FromString(
						TEXT("小心地板脏乱！营业时地上可能出现污迹和洒落物。快点清理干净，附近的餐桌才会满意，给你留下好评。")), 10.f);
				}
			}
		}
	}
	// 第一天擦完 3 张桌子后自动开门营业，无需玩家再去门口点「营业」
	if (AppliedDay == 1 && ShopGrowth::IsKitchen(this) && !bFirstDayAutoOpened)
	{
		bool bHasCleanTable = false;
		bool bAllCleaned = true;
		for (const FActiveTask& Task : ActiveTasks)
		{
			if (Task.Row.TaskType != ETutorialTaskType::CleanTable) continue;
			bHasCleanTable = true;
			if (!Task.bDone) bAllCleaned = false;
		}
		if (bHasCleanTable && bAllCleaned)
		{
			bFirstDayAutoOpened = true;
			if (UTimeSystem* TS = GetTimeSystem())
			{
				if (!TS->IsBusinessOpen())
				{
					for (TActorIterator<AGateCounter> It(GetWorld()); It; ++It)
					{
						It->OpenBusiness();
						break;
					}
				}
			}
		}
	}
	if (UTimeSystem* TS = GetTimeSystem())
	{
		if (AppliedDay == 1 && TS->IsBusinessOpen())
		{
			ReplenishFirstDayEggs();
		}
		if (AppliedDay == 1)
		{
			UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
			if (GI && GI->curSaveGameData && !GI->curSaveGameData->bFirstServiceTutorialComplete)
			{
				const FActiveTask* FirstServe = ActiveTasks.FindByPredicate([](const FActiveTask& Task)
				{
					return Task.Row.TaskType == ETutorialTaskType::ServeGuests;
				});
				if (FirstServe && FirstServe->bDone && !IsFirstServiceTutorialActive())
				{
					GI->curSaveGameData->bFirstServiceTutorialComplete = true;
					GI->SaveGameData();
				}
			}
		}
	}

	UpdateFocusTarget();
	ShowContextualKitchenTips();
	RefreshWidgets();
	SnapshotAccum += PollInterval;
	if (bSavePending || (AppliedDay >= 2 && AppliedDay <= 4 && SnapshotAccum >= 2.f))
	{
		SnapshotAccum = 0.f;
		bSavePending = false;
		if (AppliedDay >= 1 && AppliedDay <= 4)
			if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance())) GI->SaveGameData();
	}

}

void ATutorialTaskManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ActiveTasks.Reset();
	Super::EndPlay(EndPlayReason);
}

void ATutorialTaskManager::SkipTutorial()
{
	// 关闭总开关后 Tick 不再装任务/刷新箭头；任务卡自身会在下一帧因 bEnable=false 折叠。
	bEnable = false;
	ResetRuntimeState();
	AppliedDay = INDEX_NONE;
}

bool ATutorialTaskManager::IsFirstServiceTutorialActive() const
{
	if (!bEnable || AppliedDay != 1) return false;
	if (IsFirstDayPlateLessonActive()) return true;
	// 第一天 8 步引导期间不触发等餐超时，全部完成后才算首单教学结束
	for (const FActiveTask& Task : ActiveTasks)
		if (!Task.bDone) return true;
	return false;
}

bool ATutorialTaskManager::IsFirstDayPlateLessonActive() const
{
	if (!bEnable || AppliedDay != 1)
	{
		return false;
	}
	for (const FActiveTask& Task : ActiveTasks)
	{
		if (!Task.bDone)
		{
			return Task.Row.TaskType == ETutorialTaskType::ReturnPlate;
		}
	}
	return false;
}

void ATutorialTaskManager::NotifyAction(UWorld* World, ETutorialTaskType Type, int32 ItemID, AActor* Target, int32 Quantity)
{
	if (!World || Quantity <= 0) return;
	for (TActorIterator<ATutorialTaskManager> It(World); It; ++It)
	{
		if (!It->bEnable || It->bRestoring) continue;
		if (It->AppliedDay != It->GetCurrentDay()) It->ApplyDay(It->GetCurrentDay());
		const UTimeSystem* TS = It->GetTimeSystem();
		if (It->AppliedDay == 1 && Type == ETutorialTaskType::PickupItem && ItemID == FirstDayEggItemID && Target)
		{
			Target->Tags.AddUnique(CollectedFirstDayEggTag);
		}
		if (It->AppliedDay >= 2 && It->AppliedDay <= 3 && Type == ETutorialTaskType::ServeGuests)
			if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(It->GetGameInstance()))
				if (GI->curSaveGameData) GI->curSaveGameData->TutorialDays.FindOrAdd(It->AppliedDay).Served += Quantity;
		for (FActiveTask& Task : It->ActiveTasks)
		{
			if (Task.bDone) continue;
			if (Type == ETutorialTaskType::ReturnPlate && Task.Row.TaskType != Type) break;
			// Preparatory actions may be performed in either order. One event belongs to
			// one matching objective; it never completes a chain of future objectives.
			const bool bPreparation = Type == ETutorialTaskType::PickupItem || Type == ETutorialTaskType::HarvestQuest || Type == ETutorialTaskType::StoreToWarehouse
				|| Type == ETutorialTaskType::ResearchItem || Type == ETutorialTaskType::ViewDailyMenu
				|| Type == ETutorialTaskType::OpenShop || Type == ETutorialTaskType::BuyIngredient
				|| Type == ETutorialTaskType::PickupSupplyBox || Type == ETutorialTaskType::StoreSupplyBox
				|| Type == ETutorialTaskType::AddDishToMenu;
			if (!bPreparation && Type != ETutorialTaskType::ServeGuests && (!TS || !TS->IsBusinessOpen())) continue;
			if (Task.Row.TaskType != Type || (Task.Row.TargetItemID >= 0 && Task.Row.TargetItemID != ItemID)) continue;
			if (Task.Row.TargetMachineID > 0 && (!Cast<ACookingMachine>(Target)
				|| Cast<ACookingMachine>(Target)->MachineID != Task.Row.TargetMachineID)) continue;
			if (!Task.Row.TargetActorTag.IsNone() && (!Target || !Target->ActorHasTag(Task.Row.TargetActorTag))) continue;
			if (Type == ETutorialTaskType::HarvestQuest && Task.Row.bRequireBasket && !Cast<AOutdoorBasket>(Target)) continue;
			Task.Progress = FMath::Min(Task.Row.TargetCount, Task.Progress + Quantity);
			Task.bDone = Task.Progress >= Task.Row.TargetCount;
			It->SaveCompletedTask(Task);
			// Using an ingredient successfully proves that this same ingredient was
			// taken in hand, even if the player acted between two polling frames.
			if (Type == ETutorialTaskType::ResearchItem || Type == ETutorialTaskType::AddToCooker)
				for (FActiveTask& Earlier : It->ActiveTasks)
				{
					if (&Earlier == &Task) break;
					if (Earlier.Row.TaskType == ETutorialTaskType::PickupItem
						&& Earlier.Row.TargetItemID == ItemID && !Earlier.bDone)
					{
						Earlier.Progress = Earlier.Row.TargetCount; Earlier.bDone = true; It->SaveCompletedTask(Earlier);
					}
				}
			break;
		}
		It->bSavePending = true;
	}
}

UTimeSystem* ATutorialTaskManager::GetTimeSystem() const
{
	if (const UWorld* World = GetWorld())
	{
		if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(World->GetGameInstance()))
		{
			if (GI->businessSimulation)
			{
				return GI->businessSimulation->TimeSystem;
			}
		}
	}
	return nullptr;
}

bool ATutorialTaskManager::NeedsOpeningGuidance() const
{
	const UTimeSystem* TS = GetTimeSystem();
	if (!bEnable || ActiveTasks.IsEmpty() || !TS || TS->IsBusinessOpen() || TS->IsEndOfDayReached())
		return false;
	// 开场擦桌子任务优先于“准备开门”，否则未开门时任务清单会被开门提示盖掉
	for (const FActiveTask& Task : ActiveTasks)
		if (!Task.bDone && Task.Row.TaskType == ETutorialTaskType::CleanTable) return false;
	if (AppliedDay == 1)
	{
		// 第一天擦完桌子自动营业，不再显示「准备开门」提示
		return false;
	}
	if ((AppliedDay == 2 || AppliedDay == 3 || AppliedDay == 4) && ShopGrowth::IsKitchen(this))
	{
		// 第二/三/四天用任务清单自身显示引导，不再被「准备开门」覆盖
		return false;
	}
	if (AppliedDay == 2)
	{
		for (const FActiveTask& Task : ActiveTasks)
			if (!Task.bDone) return Task.Row.TaskType == ETutorialTaskType::OpenBusiness || Task.Row.TaskType == ETutorialTaskType::ServeGuests;
		// 先完成篮子采集和入库，轮到接待时才引导开门。
	}
	return false;
}

int32 ATutorialTaskManager::GetCurrentDay() const
{
	const UTimeSystem* TS = GetTimeSystem();
	return TS ? FMath::Max(1, TS->GetBusinessDayNumber()) : 1;
}

ADiningHygieneManager* ATutorialTaskManager::FindHygieneManager() const
{
	return Cast<ADiningHygieneManager>(UGameplayStatics::GetActorOfClass(this, ADiningHygieneManager::StaticClass()));
}

const ABaseLevelBP* ATutorialTaskManager::GetLevelBP() const
{
	if (const UWorld* World = GetWorld())
	{
		if (const UBaseGameInstance* GI = Cast<UBaseGameInstance>(World->GetGameInstance()))
		{
			return GI->curLevelBP;
		}
	}
	return nullptr;
}

void ATutorialTaskManager::ResetRuntimeState()
{
	ActiveTasks.Reset();
	PrevHeldItemID.Reset();
	FocusHint = FText::GetEmpty();
	FocusLocation = FVector::ZeroVector;
	FocusActor.Reset();
	bHasFocusTarget = false;
	ServeBaseline = 0;
	TrashBaseline = 0;
	MoneyBaseline = 0;
	bFirstDayAutoOpened = false;
	bDay4MessesSpawned = false;
}

void ATutorialTaskManager::ApplyDay(int32 Day)
{
	const bool bNewSave = AppliedSave.Get() != (Cast<UBaseGameInstance>(GetGameInstance()) ? Cast<UBaseGameInstance>(GetGameInstance())->curSaveGameData.Get() : nullptr);
	AppliedDay = Day;
	const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	AppliedSave = GI ? GI->curSaveGameData.Get() : nullptr;
	ResetRuntimeState();

	if (!TaskTable)
	{
		return;
	}

	TArray<FTutorialTaskRow*> Rows;
	const bool bDay2Kitchen = Day == 2 && ShopGrowth::IsKitchen(this) && GI && GI->curSaveGameData;
	const bool bDay3Kitchen = Day == 3 && ShopGrowth::IsKitchen(this) && GI && GI->curSaveGameData;
	const bool bDay4Kitchen = Day == 4 && ShopGrowth::IsKitchen(this) && GI && GI->curSaveGameData;
	const bool bKitchenLesson = (Day == 1 || bDay2Kitchen || bDay3Kitchen || bDay4Kitchen) && ShopGrowth::IsKitchen(this);
	const bool bAutoBasket = UGameplayStatics::GetActorOfClass(this, AHarvestBasketArea::StaticClass()) != nullptr;
	TaskTable->GetAllRows<FTutorialTaskRow>(TEXT("TutorialTaskManager"), Rows);
	for (FTutorialTaskRow* Row : Rows)
	{
		// The kitchen lesson replaces the old ingredient-by-ingredient lesson.
		// Kitchen-lesson steps are configured in this table with negative StepOrder,
		// so no title/hint is hardcoded in C++; legacy rows stay for other maps.
		const bool bKitchenLessonRow = bKitchenLesson && Row && Row->StepOrder < 0;
		if (Row && Row->Day == Day && (!bKitchenLesson || bKitchenLessonRow)
			&& Row->TaskType != ETutorialTaskType::ConnectPower)
		{
			if (!bKitchenLessonRow)
			{
				if (Row->TaskType == ETutorialTaskType::CleanTrash
					&& (Day < ADiningHygieneManager::FirstHygieneDay || NoMessesDays.Contains(Day) || !FindHygieneManager()))
				{
					continue;
				}
				if (Row->TaskType == ETutorialTaskType::ReturnPlate
					&& !UGameplayStatics::GetActorOfClass(this, ADishwasher::StaticClass()))
				{
					continue;
				}
			}
			FActiveTask Task;
			Task.Row = *Row;
			if (!bKitchenLessonRow)
			{
				if (Task.Row.TaskType == ETutorialTaskType::ResearchRecipe && Task.Row.TargetItemID == 1003)
					Task.Row.HintText = FText::FromString(TEXT("到研究所试菜台按 E，放入番茄和鸡蛋，选择「煎」开始试菜。"));
				if (Task.Row.TaskType == ETutorialTaskType::AcceptOrder)
				{
					Task.Row.Description = FText::FromString(TEXT("迎客带位，再到桌边接单"));
					Task.Row.HintText = FText::FromString(TEXT("门铃响后，到门口按 E 招呼客人。"));
				}
				if (bAutoBasket && Day == 2)
				{
					if (Row->TaskType == ETutorialTaskType::EquipBasket)
					{
						Task.Row.Description = NSLOCTEXT("Tutorial", "AutoBasketOnExit", "空手走出厨房，自动带上采集篮");
						Task.Row.HintText = Task.Row.Description;
					}
					else if (Row->TaskType == ETutorialTaskType::StoreToWarehouse)
					{
						Task.Row.Description = Row->TargetItemID == 2
							? NSLOCTEXT("Tutorial", "ReturnEggBasket", "带鸡蛋回厨房，自动存入冰箱")
							: NSLOCTEXT("Tutorial", "ReturnTomatoBasket", "带番茄回厨房，自动存入冰箱");
						Task.Row.HintText = Task.Row.Description;
					}
				}
			}
			ActiveTasks.Add(Task);
		}
	}


	if (bNewSave) RestoreTutorialState();
	auto AddStep = [&](int32 Key, ETutorialTaskType Type, const TCHAR* Title)
	{
		auto& Row = ActiveTasks.AddDefaulted_GetRef().Row;
		Row.Day = Day;
		Row.StepOrder = Key;
		Row.TaskType = Type;
		Row.Description = FText::FromString(Title);
	};
	// 第 2~4 天厨房引导不走「发现新菜」课程；所有步骤及文案均来自 DT_TutorialTasks
	if ((bDay2Kitchen || bDay3Kitchen || bDay4Kitchen) && GI && GI->curSaveGameData)
		GI->curSaveGameData->bDiscoveryLessonStarted = false;
	if (!bKitchenLesson && UsesDiscoveryLesson())
	{
		AddStep(301, ETutorialTaskType::DiscoverDish, TEXT("带回食材，在研究所发现一道新菜"));
		AddStep(302, ETutorialTaskType::ListDiscoveredDish, TEXT("把自研菜挂到今日菜单上"));
		AddStep(303, ETutorialTaskType::ServeDiscoveredDish, TEXT("给客人端上一份自研菜"));
	}
	else if (Day == 2 && !ShopGrowth::IsKitchen(this))
	{
		// Use the soup already prepared for the first day-two customer.
		const FActiveTask* Soup = ActiveTasks.FindByPredicate([](const FActiveTask& Task)
		{
			return Task.Row.TaskType == ETutorialTaskType::CollectDish && Task.Row.TargetItemID == 1002;
		});
		if (Soup && UGameplayStatics::GetActorOfClass(this, AStorageWarehouse::StaticClass())
			&& UGameplayStatics::GetActorOfClass(this, AMicrowave::StaticClass()))
		{
			auto AddLesson = [&](int32 Key, ETutorialTaskType Type, const TCHAR* Title, const TCHAR* Hint)
			{
				auto& Row = ActiveTasks.AddDefaulted_GetRef().Row;
				Row.Day = 2;
				Row.StepOrder = Key;
				Row.TaskType = Type;
				Row.TargetItemID = 1002;
				Row.Description = FText::FromString(Title);
				Row.HintText = FText::FromString(Hint);
			};
			AddLesson(201, ETutorialTaskType::RefrigerateMeal, TEXT("把番茄汤连盘冷藏"), TEXT("端着番茄汤走近冰箱，面向冰箱按 E 存入。这盘汤会继续占用一只碟子。"));
			AddLesson(202, ETutorialTaskType::RetrieveMeal, TEXT("从冰箱取出番茄汤"), TEXT("空手面向冰箱按 E 打开面板，选择标有“待加热”的番茄汤。开启快捷取料时请长按 E。"));
			AddLesson(203, ETutorialTaskType::CollectReheatedMeal, TEXT("用微波炉复热并取回番茄汤"), TEXT("端着汤在微波炉旁按 E 就能离开。进度条走完后，汤会自动放到出餐托板上，回来按 E 端走。"));
		}
		for (int32 ID : {0, 2})
		{
			FActiveTask Supply;
			Supply.Row.Day = 2;
			Supply.Row.StepOrder = ID == 0 ? 106 : 107;
			Supply.Row.TaskType = ETutorialTaskType::StockSupplies;
			Supply.Row.TargetItemID = ID;
			Supply.Row.TargetCount = 2;
			Supply.Row.Description = FText::FromString(ID == 0 ? TEXT("确认冰箱有足够番茄") : TEXT("确认冰箱有足够鸡蛋"));
			ActiveTasks.Add(Supply);
		}
	}
	ActiveTasks.Sort([](const FActiveTask& A, const FActiveTask& B)
	{
		// Keep the existing day-two save keys for harvest and service.
		const auto SortKey = [](int32 Step)
		{
			if (Step >= 201 && Step <= 203) return 110 + Step - 200;
			return Step >= 101 && Step <= 107 ? 50 + Step - 100 : Step * 10;
		};
		return SortKey(A.Row.StepOrder) < SortKey(B.Row.StepOrder);
	});
	if (Day == 2 && !ShopGrowth::IsKitchen(this))
		DayExtraNotes.Add(2, NSLOCTEXT("Tutorial", "Day2ResearchAndPots", "鸡蛋和番茄可以研究新菜。番茄炒鸡蛋用煎锅，番茄汤用汤锅。"));
	if (Day == 2)
	{
		// 已研究过的存档不应再要求向研究炉投入同一配方。
		const FActiveTask* Research = ActiveTasks.FindByPredicate([](const FActiveTask& Task)
			{ return Task.Row.TaskType == ETutorialTaskType::ResearchRecipe; });
		if (Research && GI && GI->IsRecipeUnlocked(Research->Row.TargetItemID))
			for (FActiveTask& Task : ActiveTasks)
				if (Task.Row.StepOrder >= 101 && Task.Row.StepOrder <= 105)
				{
					Task.bDone = true;
					Task.Progress = Task.Row.TargetCount;
				}
	}

	if ((Day == 2 || (Day == 3 && bDay3Kitchen) || (Day == 4 && bDay4Kitchen)) && GI && GI->curSaveGameData)
		if (const FTutorialDaySave* Saved = GI->curSaveGameData->TutorialDays.Find(Day))
			for (FActiveTask& Task : ActiveTasks)
			{
				Task.Progress = FMath::Clamp(FMath::Max(Task.Progress, Saved->Steps.FindRef(Task.Row.StepOrder)), 0, Task.Row.TargetCount);
				Task.bDone = Task.Progress >= Task.Row.TargetCount;
			}
	if (Day == 1)
	{
		// 订单数及旧布尔标记都不能证明操作教学做过，必须有逐步完成记录。
		const TArray<int32>* Completed = GI && GI->curSaveGameData
			? &GI->curSaveGameData->FirstDayTutorialCompletedSteps : nullptr;
		if (Completed)
			for (auto& Task : ActiveTasks)
				if (Completed->Contains(GetFirstDaySaveKey(Task.Row)))
				{
					Task.bDone = true;
					Task.Progress = Task.Row.TargetCount;
				}
		// 桌面脏迹与任务完成记录保持一致：未完成的带脏迹，已完成的擦干净
		for (const FActiveTask& Task : ActiveTasks)
		{
			if (Task.Row.TaskType != ETutorialTaskType::CleanTable || Task.Row.TargetActorTag.IsNone()) continue;
			for (TActorIterator<AChairSeat> It(GetWorld()); It; ++It)
			{
				if (IsValid(*It) && !It->IsHidden() && It->ActorHasTag(Task.Row.TargetActorTag))
				{
					It->SetTableMess(!Task.bDone, false);
				}
			}
		}
	}

	// 接待客人的基线：服务计数可能跨天累计，按当天起点做差
	ServeBaseline = GetLevelBP() ? GetLevelBP()->GuestsServedThisLevel : 0;
	MoneyBaseline = GetLevelBP() ? GetLevelBP()->MoneyEarnedThisLevel : 0;

	// 当天有“清理垃圾”任务：接管就餐区卫生，只刷配置数量并暂停自动撒点
	int32 RequiredTrash = 0;
	for (const FActiveTask& Task : ActiveTasks)
	{
		if (Task.Row.TaskType == ETutorialTaskType::CleanTrash)
		{
			RequiredTrash += FMath::Max(1, Task.Row.TargetCount);
		}
	}

	if (ADiningHygieneManager* Hygiene = FindHygieneManager())
	{
		TrashBaseline = Hygiene->GetTotalCleanedCount();
		if (RequiredTrash > 0)
		{
			Hygiene->SetAutoSpawnEnabled(false);
			Hygiene->ClearAllMesses();
			bHygieneAutoSpawnOverridden = true;
			// 第四天要等「开门营业」后地上才出现污迹（Tick 里刷 2 处并弹提示）
			if (!bDay4Kitchen)
			{
				for (int32 Index = 0; Index < RequiredTrash; ++Index)
				{
					Hygiene->SpawnMessInArea(EDiningMessType::Trash);
				}
			}
		}
		else if (NoMessesDays.Contains(Day))
		{
		// 前三天及额外配置的无垃圾日：暂停自动撒点并清空现有散落物
			Hygiene->SetAutoSpawnEnabled(false);
			Hygiene->ClearAllMesses();
			bHygieneAutoSpawnOverridden = true;
		}
		else if (bHygieneAutoSpawnOverridden)
		{
			Hygiene->SetAutoSpawnEnabled(true);
			bHygieneAutoSpawnOverridden = false;
		}
	}

	// 篮子基线：任务开始前篮子里已有的食材不算进度
	for (FActiveTask& Task : ActiveTasks)
	{
		Task.LastBasketTotal = CountItemInBaskets(Task.Row.TargetItemID);
	}
}

int32 ATutorialTaskManager::CountItemAcrossPlayers(int32 ItemID) const
{
	if (ItemID < 0)
	{
		return 0;
	}

	int32 Total = 0;
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}

	for (TActorIterator<AShootCharacter> It(const_cast<UWorld*>(World)); It; ++It)
	{
		AShootCharacter* Char = *It;
		if (!IsValid(Char))
		{
			continue;
		}
		for (const FInventorySlot& Slot : Char->GetInventoryItems())
		{
			if (SlotItemID(Slot) == ItemID)
			{
				Total += Slot.Quantity;
			}
		}
		if (const AItemActor* Held = Char->GetPickingItem())
		{
			if (!Cast<AOutdoorBasket>(Held) && Held->GetItemID() == ItemID)
			{
				Total += 1;
			}
		}
	}
	return Total;
}

int32 ATutorialTaskManager::CountItemInBaskets(int32 ItemID, const AOutdoorBasket* OnlyBasket) const
{
	if (ItemID < 0)
	{
		return 0;
	}

	int32 Total = 0;
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}
	for (TActorIterator<AOutdoorBasket> It(const_cast<UWorld*>(World)); It; ++It)
	{
		if (!IsValid(*It) || (OnlyBasket && *It != OnlyBasket))
		{
			continue;
		}
		for (const FInventorySlot& Slot : It->BasketItems)
		{
			if (SlotItemID(Slot) == ItemID)
			{
				Total += Slot.Quantity;
			}
		}
	}
	return Total;
}

int32 ATutorialTaskManager::CountItemInStorages(int32 ItemID, FName ActorTag) const
{
	int32 Total = 0;
	const UWorld* World = GetWorld();
	if (!World || ItemID < 0)
	{
		return 0;
	}
	for (TActorIterator<AStorageWarehouse> It(const_cast<UWorld*>(World)); It; ++It)
	{
		AStorageWarehouse* Warehouse = *It;
		if (!IsValid(Warehouse) || (!ActorTag.IsNone() && !Warehouse->ActorHasTag(ActorTag)))
		{
			continue;
		}
		for (const FInventorySlot& Slot : Warehouse->StoredItems)
		{
			if (SlotItemID(Slot) == ItemID)
			{
				Total += Slot.Quantity;
			}
		}
	}
	return Total;
}

int32 ATutorialTaskManager::CountItemInResearch(int32 ItemID, FName ActorTag) const
{
	int32 Total = 0;
	const UWorld* World = GetWorld();
	if (!World || ItemID < 0)
	{
		return 0;
	}
	for (TActorIterator<AResearchStove> It(const_cast<UWorld*>(World)); It; ++It)
	{
		AResearchStove* Stove = *It;
		if (!IsValid(Stove) || (!ActorTag.IsNone() && !Stove->ActorHasTag(ActorTag)))
		{
			continue;
		}
		for (int32 StoredID : Stove->StoredItemIDs)
		{
			if (StoredID == ItemID)
			{
				++Total;
			}
		}
	}
	return Total;
}

void ATutorialTaskManager::UpdateProgress()
{
	if (ActiveTasks.Num() == 0)
	{
		return;
	}

	// 每次轮询只统计一次“刚拿到手上”的物品，供“空手采摘”任务使用
	TMap<int32, int32> NewHandPicks;
	const UWorld* World = GetWorld();
	if (World)
	{
		for (TActorIterator<AShootCharacter> It(const_cast<UWorld*>(World)); It; ++It)
		{
			AShootCharacter* Char = *It;
			if (!IsValid(Char))
			{
				continue;
			}
			const AItemActor* Held = Char->GetPickingItem();
			const int32 HeldID = (Held && !Cast<AOutdoorBasket>(Held)) ? Held->GetItemID() : -1;
			const int32 PrevID = PrevHeldItemID.FindRef(TWeakObjectPtr<AShootCharacter>(Char));
			if (HeldID >= 0 && HeldID != PrevID && Char->GetEquippedBasket() == nullptr)
			{
				NewHandPicks.FindOrAdd(HeldID)++;
			}
			PrevHeldItemID.Add(TWeakObjectPtr<AShootCharacter>(Char), HeldID);
		}
	}

	ADiningHygieneManager* Hygiene = FindHygieneManager();
	const ABaseLevelBP* LevelBP = GetLevelBP();

	const FActiveTask* FirstServe = ActiveTasks.FindByPredicate([](const FActiveTask& Task)
		{ return Task.Row.TaskType == ETutorialTaskType::ServeGuests; });
	// Sales accumulate from the first paid table, even while a cooking lesson is the active step.
	if (FActiveTask* Revenue = ActiveTasks.FindByPredicate([](const FActiveTask& Task)
		{ return Task.Row.TaskType == ETutorialTaskType::EarnMoney && !Task.bDone; }))
	{
		const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
		int32 Sales = GI && GI->businessSimulation ? GI->businessSimulation->TodaySales
			: LevelBP ? LevelBP->MoneyEarnedThisLevel - MoneyBaseline : 0;
		if (GI && GI->seasonSystem && GetTimeSystem() && GetTimeSystem()->IsEndOfDayReached()
			&& !GI->seasonSystem->DailyFinancialHistory.IsEmpty())
		{
			const auto& Last = GI->seasonSystem->DailyFinancialHistory.Last();
			if (Last.Day == AppliedDay) Sales = Last.Sales;
		}
		Revenue->Progress = FMath::Clamp(Sales, 0, Revenue->Row.TargetCount);
	}
	// 空手采摘不受当前步骤限制，避免先采满 6 个番茄再打开菜单时漏计
	for (FActiveTask& Task : ActiveTasks)
		if (!Task.bDone && Task.Row.TaskType == ETutorialTaskType::HarvestQuest && !Task.Row.bRequireBasket)
			Task.Progress += NewHandPicks.FindRef(Task.Row.TargetItemID);
	for (FActiveTask& Task : ActiveTasks)
	{
		if (Task.bDone)
		{
			continue;
		}

		switch (Task.Row.TaskType)
		{
		case ETutorialTaskType::EquipBasket:
			for (TActorIterator<AShootCharacter> It(GetWorld()); It; ++It)
				if (It->GetEquippedBasket()) Task.Progress = Task.Row.TargetCount;
			break;
		case ETutorialTaskType::OpenBusiness:
			if (const UTimeSystem* TS = GetTimeSystem())
				if (TS->IsBusinessOpen()) Task.Progress = Task.Row.TargetCount;
			break;
		case ETutorialTaskType::ResearchRecipe:
			if (const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
				if (GI->IsRecipeUnlocked(Task.Row.TargetItemID)) Task.Progress = Task.Row.TargetCount;
			break;
		case ETutorialTaskType::AddDishToMenu:
		{
			// 读档/菜单已在别处上架时，用当日菜单状态兜底推进（与 NotifyAction 双保险）
			const ABaseLevelBP* Level = GetLevelBP();
			const AOrderSystem* Orders = Level ? Level->orderSystem.Get() : nullptr;
			if (Orders && Orders->GetDailyMenu().Contains(Task.Row.TargetItemID))
			{
				Task.Progress = Task.Row.TargetCount;
			}
			break;
		}
		case ETutorialTaskType::CleanTable:
		{
			int32 Cleaned = 0;
			for (TActorIterator<AChairSeat> It(GetWorld()); It; ++It)
			{
				if (!IsValid(*It) || It->IsHidden() || It->HasTableMess()) continue;
				if (!Task.Row.TargetActorTag.IsNone() && !It->ActorHasTag(Task.Row.TargetActorTag)) continue;
				++Cleaned;
			}
			Task.Progress = Cleaned;
			break;
		}
		case ETutorialTaskType::CleanTrash:
			if (Hygiene)
			{
				Task.Progress = FMath::Max(0, Hygiene->GetTotalCleanedCount() - TrashBaseline);
			}
			break;
		case ETutorialTaskType::ServeGuests:
			if (LevelBP)
			{
				if (AppliedDay == 1 && LevelBP->orderSystem && LevelBP->orderSystem->GetFirstDayServiceTarget() > 0)
				{
					// 首单必须在轮到上菜这一步后真正交付；历史总单数不能完成这一步。
					if (&Task != FirstServe) Task.Progress = LevelBP->orderSystem->GetFirstDayOrdersServed();
				}
				else if (AppliedDay == 2 || AppliedDay == 3) Task.Progress = GetServedToday();
				else Task.Progress = FMath::Max(0, LevelBP->GuestsServedThisLevel - ServeBaseline);
			}
			break;
		case ETutorialTaskType::EarnMoney:
			break;
		case ETutorialTaskType::PickupItem:
			for (TActorIterator<AShootCharacter> It(GetWorld()); It; ++It)
				if (const AItemActor* Held = It->GetPickingItem())
					if (!Cast<AOutdoorBasket>(Held) && Held->GetItemID() == Task.Row.TargetItemID) Task.Progress = 1;
			break;
		case ETutorialTaskType::CollectDish:
			for (TActorIterator<AShootCharacter> It(GetWorld()); It; ++It)
			{
				const AItemActor* Held = It->GetPickingItem();
				if (Held && Held->GetMenuFoodID() >= 0
					&& (Task.Row.TargetItemID < 0 || Held->GetMenuFoodID() == Task.Row.TargetItemID))
					Task.Progress = Task.Row.TargetCount;
			}
			break;
		case ETutorialTaskType::HarvestQuest:
			break;
		case ETutorialTaskType::StoreToWarehouse:
			// Successful transfers/harvests report their actual quantities through NotifyAction.
			break;
		case ETutorialTaskType::ReturnPlate:
			EnsureFirstDayPracticePlate();
			break;
		case ETutorialTaskType::ResearchItem:
			Task.Progress = FMath::Max(Task.Progress, CountItemInResearch(Task.Row.TargetItemID, Task.Row.TargetActorTag));
			break;
		case ETutorialTaskType::StockSupplies:
			Task.Progress = FMath::Min(Task.Row.TargetCount, CountReadyStock(Task.Row.TargetItemID)
				+ CountItemAcrossPlayers(Task.Row.TargetItemID));
			break;
		default:
			break;
		}

		Task.Progress = FMath::Clamp(Task.Progress, 0, FMath::Max(1, Task.Row.TargetCount));
		if (Task.Progress >= FMath::Max(1, Task.Row.TargetCount))
		{
			Task.bDone = true;
			SaveCompletedTask(Task);
		}
		// 一次只学习当前一步，后续任务不提前偷计数。
		break;
	}
}

bool ATutorialTaskManager::HasDirtyPlateInHand() const
{
	for (TActorIterator<AShootCharacter> It(GetWorld()); It; ++It)
	{
		const AItemActor* Held = It->GetPickingItem();
		if (IsValid(Held) && Held->bIsDirtyPlate)
		{
			return true;
		}
	}
	return false;
}

void ATutorialTaskManager::EnsureFirstDayPracticePlate()
{
	const UTimeSystem* Time = GetTimeSystem();
	if (!PracticePlateClass || !Time || !Time->IsBusinessOpen() || !IsFirstDayPlateLessonActive()
		|| HasDirtyPlateInHand())
	{
		return;
	}
	UWorld* World = GetWorld();
	for (TActorIterator<AGuestCharacter> It(World); It; ++It)
	{
		if (It->GuestState == EGuestState::Eating && IsValid(It->PlateOnTable))
		{
			return;
		}
	}
	AChairSeat* FreeSeat = nullptr;
	const FVector PlayerLocation = GetLocalPlayerReferenceLocation(World);
	for (TActorIterator<AChairSeat> It(World); It; ++It)
	{
		if (IsValid(It->DirtyPlate))
		{
			return;
		}
		if (!It->bIsOccupied && !It->HasPlateOnSeat()
			&& (!FreeSeat || FVector::DistSquared(It->GetActorLocation(), PlayerLocation)
				< FVector::DistSquared(FreeSeat->GetActorLocation(), PlayerLocation)))
		{
			FreeSeat = *It;
		}
	}
	// The first order is saved, but its guest and plate are not restored on re-entry.
	if (FreeSeat)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AItemActor* Plate = World->SpawnActor<AItemActor>(PracticePlateClass, FreeSeat->GetPlateSocketTransform(), Params))
		{
			Plate->TryPrepareServingPlate();
			FreeSeat->SetDirtyPlate(Plate);
		}
	}
}

void ATutorialTaskManager::SaveCompletedTask(const FActiveTask& Task)
{
	if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
		if (GI->curSaveGameData)
		{
			if (AppliedDay == 1 && Task.bDone)
				GI->curSaveGameData->FirstDayTutorialCompletedSteps.AddUnique(GetFirstDaySaveKey(Task.Row));
			if (AppliedDay >= 2 && AppliedDay <= 4)
				GI->curSaveGameData->TutorialDays.FindOrAdd(AppliedDay).Steps.Add(Task.Row.StepOrder, Task.Progress);
			bSavePending = true;
		}
}

AActor* ATutorialTaskManager::FindTargetActor(const FActiveTask& Task) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	const FVector Ref = GetLocalPlayerReferenceLocation(World);
	const FName Tag = Task.Row.TargetActorTag;

	auto Better = [&Ref](AActor* Best, AActor* Candidate) -> AActor*
	{
		if (!Candidate)
		{
			return Best;
		}
		if (!Best)
		{
			return Candidate;
		}
		return FVector::DistSquared(Candidate->GetActorLocation(), Ref) < FVector::DistSquared(Best->GetActorLocation(), Ref)
			? Candidate : Best;
	};

	AActor* Best = nullptr;
	switch (Task.Row.TaskType)
	{
	case ETutorialTaskType::ReturnPlate:
		if (HasDirtyPlateInHand())
		{
			for (TActorIterator<ADishwasher> It(World); It; ++It) Best = Better(Best, *It);
		}
		else
		{
			for (TActorIterator<AChairSeat> It(World); It; ++It)
				if (IsValid(It->DirtyPlate)) Best = Better(Best, It->DirtyPlate);
		}
		break;
	case ETutorialTaskType::EquipBasket:
		for (TActorIterator<AOutdoorBasket> It(World); It; ++It)
			if (!It->GetAttachParentActor()) Best = Better(Best, *It);
		break;
	case ETutorialTaskType::RefrigerateMeal:
	case ETutorialTaskType::RetrieveMeal:
		for (TActorIterator<AStorageWarehouse> It(World); It; ++It) Best = Better(Best, *It);
		break;
	case ETutorialTaskType::CollectReheatedMeal:
		for (TActorIterator<AMicrowave> It(World); It; ++It) Best = Better(Best, *It);
		break;
	case ETutorialTaskType::ViewDailyMenu:
	case ETutorialTaskType::OpenBusiness:
		for (TActorIterator<AGateCounter> It(World); It; ++It) Best = Better(Best, *It);
		break;
	case ETutorialTaskType::AddToCooker:
	case ETutorialTaskType::CookDish:
	{
		int32 MachineID = Task.Row.TargetMachineID;
		if (MachineID <= 0 && Task.Row.TaskType == ETutorialTaskType::CookDish)
			if (const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
				if (GI->foodSystem) MachineID = GI->foodSystem->GetMenuData(Task.Row.TargetItemID).MachineID;
		if (MachineID <= 0) MachineID = 1001;
		for (TActorIterator<ACookingMachine> It(World); It; ++It)
		{
			if (!Tag.IsNone() && !It->ActorHasTag(Tag)) continue;
			if (It->MachineID == MachineID) Best = Better(Best, *It);
		}
		break;
	}
	case ETutorialTaskType::CollectDish:
	{
		for (TActorIterator<AItemActor> It(World); It; ++It)
			if (It->GetMenuFoodID() >= 0 && !It->GetAttachParentActor()
				&& (Task.Row.TargetItemID < 0 || It->GetMenuFoodID() == Task.Row.TargetItemID))
				Best = Better(Best, *It);
		break;
	}
	case ETutorialTaskType::CleanTable:
		for (TActorIterator<AChairSeat> It(World); It; ++It)
		{
			if (!IsValid(*It) || It->IsHidden() || !It->HasTableMess()) continue;
			if (!Tag.IsNone() && !It->ActorHasTag(Tag)) continue;
			Best = Better(Best, *It);
		}
		break;
	case ETutorialTaskType::CleanTrash:
	{
		if (ADiningHygieneManager* Hygiene = FindHygieneManager())
		{
			for (ADiningMessActor* Mess : Hygiene->ActiveMesses)
			{
				Best = Better(Best, Mess);
			}
		}
		break;
	}
	case ETutorialTaskType::ServeGuests:
	case ETutorialTaskType::AcceptOrder:
	{
		// 箭头指向“有客人坐着的餐桌”（椅子），而不是跟着走动的客人一路跑
		for (TActorIterator<AChairSeat> It(World); It; ++It)
		{
			AChairSeat* Seat = *It;
			if (!IsValid(Seat) || !IsValid(Seat->Occupant))
			{
				continue;
			}

			AGuestCharacter* Guest = Seat->Occupant;
			if (Task.Row.TaskType == ETutorialTaskType::AcceptOrder && !Guest->CanAcceptOrderByPlayer()) continue;
			if (Task.Row.TaskType == ETutorialTaskType::ServeGuests)
			{
				if (!Guest->CanPlayerServeDish() || !Guest->CurrentOrder) continue;
				const AShootCharacter* Player = Cast<AShootCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
				const AItemActor* Held = Player ? Player->GetPickingItem() : nullptr;
				if (Held && Held->GetMenuFoodID() >= 0 && !Guest->CurrentOrder->GetOrderData().FoodIDs.Contains(Held->GetMenuFoodID())) continue;
			}
			Best = Better(Best, Seat);
		}
		// No actionable guest yet: leave the arrow hidden instead of pointing at the spawner.
		break;
	}
	case ETutorialTaskType::SeatGuest:
	{
		AGuestCharacter* Guest = nullptr;
		for (TActorIterator<AGuestCharacter> It(World); It; ++It)
		{
			AGuestCharacter* Candidate = *It;
			if (!IsValid(Candidate)) continue;
			if (Candidate->GuestState == EGuestState::FollowingHost)
			{
				Guest = Candidate;
				break;
			}
			if (Candidate->GuestState == EGuestState::AwaitingHost) Guest = Cast<AGuestCharacter>(Better(Guest, Candidate));
		}
		if (Guest && Guest->GuestState == EGuestState::FollowingHost)
		{
			// 已招呼到客人：箭头指向最近空椅，脚底光圈继续跟着这位高亮客人
			for (TActorIterator<AChairSeat> It(World); It; ++It)
				if (IsValid(*It) && !It->IsHidden() && It->CanOccupy()) Best = Better(Best, *It);
		}
		else Best = Guest;
		break;
	}
	case ETutorialTaskType::CollectBill:
	{
		const AShootCharacter* Player = Cast<AShootCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
		AGuestCharacter* Waiting = nullptr;
		for (TActorIterator<AGuestCharacter> It(World); It; ++It)
			if (IsValid(*It) && It->GuestState == EGuestState::WaitingToPay && It->HasUnpaidBill())
				Waiting = Cast<AGuestCharacter>(Better(Waiting, *It));
		if (Waiting)
		{
			AActor* Register = Player ? Waiting->GetCashierForPlayer(const_cast<AShootCharacter*>(Player)) : nullptr;
			Best = Register ? Register : Waiting;
		}
		break;
	}
	case ETutorialTaskType::OpenShop:
	case ETutorialTaskType::BuyIngredient:
	{
		for (TActorIterator<ANPC> It(World); It; ++It)
		{
			if (!IsValid(*It)) continue;
			if (It->GetNPCProfile().ResolvePage(*It) == EPlayerMenuTab::Shop) Best = Better(Best, *It);
		}
		break;
	}
	case ETutorialTaskType::AddDishToMenu:
		for (TActorIterator<AGateCounter> It(World); It; ++It) Best = Better(Best, *It);
		break;
	case ETutorialTaskType::PickupSupplyBox:
		for (TActorIterator<AItemActor> It(World); It; ++It)
			if (IsValid(*It) && It->bIsSupplyBox && !It->GetAttachParentActor()) Best = Better(Best, *It);
		break;
	case ETutorialTaskType::StoreSupplyBox:
	{
		const AShootCharacter* Player = Cast<AShootCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
		const AItemActor* Held = Player ? Player->GetPickingItem() : nullptr;
		if (Held && Held->bIsSupplyBox)
		{
			for (TActorIterator<AStorageWarehouse> It(World); It; ++It) Best = Better(Best, *It);
		}
		else
		{
			for (TActorIterator<AItemActor> It(World); It; ++It)
				if (IsValid(*It) && It->bIsSupplyBox) Best = Better(Best, *It);
		}
		break;
	}
	case ETutorialTaskType::EarnMoney:
	{
		// 赚钱没有固定目标物：指向最近有客人的餐桌（继续接待客人才能赚钱）
		for (TActorIterator<AChairSeat> It(World); It; ++It)
		{
			AChairSeat* Seat = *It;
			if (!IsValid(Seat) || !IsValid(Seat->Occupant))
			{
				continue;
			}
			Best = Better(Best, Seat);
		}
		break;
	}
	case ETutorialTaskType::PickupItem:
	{
		for (TActorIterator<AItemActor> It(World); It; ++It)
		{
			AItemActor* Item = *It;
			if (!IsValid(Item) || Item->GetAttachParentActor() || (Cast<AFoodSpawner>(Item) && !Cast<AFoodSpawner>(Item)->CanSpawn()))
			{
				continue;
			}
			// 鸡蛋等食材可能没有散落实例，而是由“生成箱”产出：箱子的产出类也算目标
			int32 ItemID = Item->GetItemID();
			if (ItemID != Task.Row.TargetItemID && Item->SpawnItemActorClass)
			{
				const AItemActor* SpawnCDO = Item->SpawnItemActorClass->GetDefaultObject<AItemActor>();
				ItemID = SpawnCDO ? SpawnCDO->GetItemID() : ItemID;
			}
			if (ItemID != Task.Row.TargetItemID)
			{
				continue;
			}
			Best = Better(Best, Item);
		}
		break;
	}
	case ETutorialTaskType::HarvestQuest:
	{
		// 鸡蛋是鸡舍地上的散落实例，不是植物。
		if (Task.Row.TargetItemID == 2)
			for (TActorIterator<AItemActor> It(World); It; ++It)
				if (It->GetItemID() == 2 && !It->GetAttachParentActor()
					&& (Tag.IsNone() || It->ActorHasTag(Tag))) Best = Better(Best, *It);
		// 先找现在就能采的，没熟就退回到任意同种作物（箭头至少把人带到正确的田里）
		for (int32 Pass = 0; Pass < 2 && !Best; ++Pass)
		{
			for (TActorIterator<APlant> It(World); It; ++It)
			{
				APlant* Plant = *It;
				if (!IsValid(Plant) || Plant->GetFruitItemID() != Task.Row.TargetItemID)
				{
					continue;
				}
				if (!Tag.IsNone() && !Plant->ActorHasTag(Tag))
				{
					continue;
				}
				if (Pass == 0 && !Plant->CanHarvest())
				{
					continue;
				}
				Best = Better(Best, Plant);
			}
		}
		break;
	}
	case ETutorialTaskType::ResearchItem:
	case ETutorialTaskType::ResearchRecipe:
	{
		for (TActorIterator<AResearchStove> It(World); It; ++It)
		{
			if (It->IsJournalOnly()) continue;
			if (Tag.IsNone() || It->ActorHasTag(Tag))
			{
				Best = Better(Best, *It);
			}
		}
		break;
	}
	case ETutorialTaskType::StoreToWarehouse:
	{
		for (TActorIterator<AStorageWarehouse> It(World); It; ++It)
		{
			if (Tag.IsNone() || It->ActorHasTag(Tag))
			{
				Best = Better(Best, *It);
			}
		}
		break;
	}
	default:
		break;
	}
	return Best;
}

FName ATutorialTaskManager::GetConversationCue() const
{
	if (!bEnable || GuideName.IsEmpty() || AppliedDay != GetCurrentDay()) return NAME_None;
	const auto* Task = ActiveTasks.FindByPredicate([](const FActiveTask& T) { return !T.bDone; });
	// An action may advance the task between focus polling and dialogue playback.
	if (!Task || Task->Row.StepOrder != FocusStepOrder) return NAME_None;
	switch (Task->Row.TaskType)
	{
	case ETutorialTaskType::ViewDailyMenu: return TEXT("MenuSign");
	case ETutorialTaskType::AcceptOrder:
		if (AppliedDay == 1 && GuideName == TEXT("小杨") && bHasFocusTarget) return TEXT("Welcome");
		break;
	case ETutorialTaskType::PickupItem:
		if (AppliedDay == 1) return TEXT("EggBox");
		break;
	case ETutorialTaskType::DiscoverDish: return TEXT("Discover");
	case ETutorialTaskType::ListDiscoveredDish: return TEXT("ListDish");
	case ETutorialTaskType::EarnMoney:
		if (AppliedDay == 3) return TEXT("Inn");
		break;
	default: break;
	}
	return NAME_None;
}

void ATutorialTaskManager::Say(const TCHAR* Name, const TCHAR* Line)
{
	if (!bEnableStory || !ShopGrowth::IsKitchen(this)) return;
	// PlayGuide pauses the world, including the timer that removes the business sign.
	// Leave the speaker empty until the sign clears; the next poll uses the current task.
	for (TActorIterator<AGuestManager> It(GetWorld()); It; ++It)
		if (It->IsShowingBusinessSign()) return;
	GuideName = Name;
	GuideLine = Line;
}

void ATutorialTaskManager::PointAt(AActor* Target)
{
	FocusActor = Target;
	bHasFocusTarget = IsValid(Target);
}

void ATutorialTaskManager::UpdateFocusTarget()
{
	FocusActor.Reset();
	GuideName.Reset();
	GuideLine.Reset();
	bHasFocusTarget = false;
	FocusHint = FText::GetEmpty();
	const auto* Current = ActiveTasks.FindByPredicate([](const FActiveTask& T){ return !T.bDone; });
	FocusStepOrder = Current ? Current->Row.StepOrder : INDEX_NONE;
	if (!((AppliedDay == 2 || AppliedDay == 3 || AppliedDay == 4) && ShopGrowth::IsKitchen(this))
		&& ((AppliedDay == 2 && UsesDiscoveryLesson())
			|| (Current && Current->Row.TaskType >= ETutorialTaskType::ViewDailyMenu
				&& Current->Row.TaskType != ETutorialTaskType::CleanTable
				&& Current->Row.TaskType != ETutorialTaskType::SeatGuest
				&& Current->Row.TaskType != ETutorialTaskType::CollectBill)))
	{
		UpdateDiscoveryGuidance();
		return;
	}
	// 先清掉上一帧的高亮顾客，再为本帧引导目标点亮光圈
	for (TActorIterator<AGuestCharacter> GuestIt(GetWorld()); GuestIt; ++GuestIt)
		if (IsValid(*GuestIt)) GuestIt->SetTutorialHighlight(false);
	if (NeedsOpeningGuidance())
	{
		if (AppliedDay == 1) Say(TEXT("小青"), TEXT("小杨巡山快回来了，门牌翻过来他就知道啦。"));
		FText Reason;
		if (!CanOpenForTutorial(Reason))
		{
			FocusHint = Reason;
			for (int32 ID : {0, 2})
				if (CountAvailableSupply(ID) < GetSupplyRequirement(ID)) { ResolveIngredientRoute(ID, true); break; }
			return;
		}
		FocusHint = AppliedDay == 1
			? NSLOCTEXT("Tutorial", "FirstDayTimedOpeningHint", "门口按 E，再点击「营业」")
			: NSLOCTEXT("Tutorial", "SecondDayOpeningHint", "门口按 E，再点击「营业」");
		const FVector Ref = GetLocalPlayerReferenceLocation(GetWorld());
		AGateCounter* Gate = nullptr;
		for (TActorIterator<AGateCounter> It(GetWorld()); It; ++It)
			if (!Gate || FVector::DistSquared(It->GetActorLocation(), Ref) < FVector::DistSquared(Gate->GetActorLocation(), Ref))
				Gate = *It;
		if (Gate)
		{
			PointAt(Gate);
		}
		return;
	}

	for (const FActiveTask& Task : ActiveTasks)
	{
		if (Task.bDone)
		{
			continue;
		}

		FocusHint = Task.Row.HintText.IsEmpty() ? Task.Row.Description : Task.Row.HintText;
		if (Task.Row.TaskType == ETutorialTaskType::CleanTable)
		{
			// 只高亮当前引导目标桌，其余脏迹桌保持普通外观
			for (TActorIterator<AChairSeat> MessIt(GetWorld()); MessIt; ++MessIt)
			{
				if (IsValid(*MessIt) && MessIt->bTableMessHighlighted)
				{
					MessIt->SetTableMess(MessIt->HasTableMess(), false);
				}
			}
			if (AActor* Target = FindTargetActor(Task))
			{
				if (AChairSeat* Seat = Cast<AChairSeat>(Target))
				{
					Seat->SetTableMess(true, true);
				}
				if (Task.Row.bShowNavigation) PointAt(Target);
			}
			return;
		}
		if (Task.Row.TaskType == ETutorialTaskType::SeatGuest)
		{
			const float Pulse = 1.f + 0.08f * FMath::Sin(GetWorld()->GetTimeSeconds() * 4.f);
			bool bFollowing = false;
			for (TActorIterator<AGuestCharacter> GuestIt(GetWorld()); GuestIt; ++GuestIt)
			{
				if (IsValid(*GuestIt) && GuestIt->GuestState == EGuestState::FollowingHost)
				{
					GuestIt->SetTutorialHighlight(true, Pulse);
					bFollowing = true;
					break;
				}
			}
			if (!bFollowing)
				for (TActorIterator<AGuestCharacter> GuestIt(GetWorld()); GuestIt; ++GuestIt)
					if (IsValid(*GuestIt) && GuestIt->GuestState == EGuestState::AwaitingHost)
					{
						GuestIt->SetTutorialHighlight(true, Pulse);
						break;
					}
			FocusHint = bFollowing
				? FText::FromString(TEXT("带金色高亮的客人到空椅旁，按 E 入座"))
				: FText::FromString(TEXT("到门口按 E 招呼金色高亮的客人"));
			if (AActor* Target = FindTargetActor(Task)) PointAt(Target);
			return;
		}
		if (Task.Row.TaskType == ETutorialTaskType::CollectBill)
		{
			FocusHint = FText::FromString(TEXT("客人吃完会去收银台，靠近收银台按 E 收钱"));
			if (AActor* Target = FindTargetActor(Task)) PointAt(Target);
			return;
		}
		if (AppliedDay == 4 && ShopGrowth::IsKitchen(this)
			&& Task.Row.TaskType == ETutorialTaskType::StoreToWarehouse)
		{
			FocusHint = FText::FromString(TEXT("带着采到的鸡蛋和番茄回厨房，靠近冰箱按 E 存入"));
			if (AActor* Target = FindTargetActor(Task)) PointAt(Target);
			return;
		}
		if (Task.Row.TaskType == ETutorialTaskType::StoreSupplyBox)
		{
			const AShootCharacter* Player = Cast<AShootCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
			const AItemActor* Held = Player ? Player->GetPickingItem() : nullptr;
			FocusHint = Held && Held->bIsSupplyBox
				? FText::FromString(TEXT("搬着货物箱到冰箱旁按 E，把番茄和鸡蛋存入"))
				: FText::FromString(TEXT("走到商人旁的货物箱按 E 搬起"));
			if (AActor* Target = FindTargetActor(Task)) PointAt(Target);
			return;
		}
		if (AppliedDay == 1)
		{
			switch (Task.Row.TaskType)
			{
			case ETutorialTaskType::SeatGuest: Say(TEXT("小杨"), TEXT("带我找张空桌子吧，我带了狗，一个位子就行。")); break;
			case ETutorialTaskType::AcceptOrder: Say(TEXT("小青"), TEXT("听见门铃，就去门口接一下他。")); break;
			case ETutorialTaskType::PickupItem: Say(TEXT("小杨"), TEXT("老样子，一份煎鸡蛋。蛋就在食材箱里。")); break;
			case ETutorialTaskType::AddToCooker: Say(TEXT("小杨"), TEXT("用那口浅浅的煎锅，边儿才脆。")); break;
			case ETutorialTaskType::CookDish: Say(TEXT("小杨"), TEXT("闻见香味了。等它煎好，别急。")); break;
			case ETutorialTaskType::CollectDish: Say(TEXT("小杨"), TEXT("锅边那盘是我的吧？")); break;
			case ETutorialTaskType::ServeGuests: Say(TEXT("小杨"), IsFirstServiceTutorialActive()
				? TEXT("我在这儿，趁热端过来吧。") : TEXT("又来客人了。你忙，我带它去外面等。")); break;
			default: break;
			}
		}
		else if (AppliedDay == 3 && Task.Row.TaskType == ETutorialTaskType::EarnMoney)
			Say(TEXT("小白"), TEXT("我帮你叫民宿的客人来尝尝。今天卖了多少啦？"));
		if (Task.Row.TaskType == ETutorialTaskType::AcceptOrder)
		{
			const auto* Player = Cast<AShootCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
			AGuestCharacter* AtDoor = nullptr;
			bool bGoingToSeat = false;
			for (TActorIterator<AGuestCharacter> It(GetWorld()); It; ++It)
			{
				if (It->Follows(Player))
				{
					if (AppliedDay == 1) Say(TEXT("小杨"), TEXT("我叫小杨。能看见门口就好，它在外面等我。"));
					FocusHint = FText::FromString(TEXT("带客人到空椅旁，按 E 入座"));
					return;
				}
				if (It->GuestState == EGuestState::AwaitingHost) AtDoor = *It;
				if (It->GuestState == EGuestState::ReadingMenu || It->GuestState == EGuestState::PullingChair || (It->GuestState == EGuestState::WalkingIn && It->SeatActor))
					bGoingToSeat = true;
			}
			if (AActor* ReadySeat = FindTargetActor(Task))
			{
				if (AppliedDay == 1) Say(TEXT("小杨"), TEXT("这边！我想好吃什么了。"));
				FocusHint = FText::FromString(TEXT("有客人举手了，走到那把椅子旁接单。"));
				if (Task.Row.bShowNavigation) PointAt(ReadySeat);
			}
			else if (bGoingToSeat)
			{
				if (AppliedDay == 1) Say(TEXT("小杨"), TEXT("我先看看菜单，挑好了就举手。"));
				FocusHint = FText::FromString(TEXT("等客人举手后接单"));
			}
			else if (AtDoor)
			{
				if (AppliedDay == 1) Say(TEXT("小杨"), TEXT("真开门了？我带着狗，一个位子就行。"));
				if (Task.Row.bShowNavigation) PointAt(AtDoor);
			}
			return;
		}
		if (Task.Row.TaskType == ETutorialTaskType::EquipBasket || Task.Row.TaskType == ETutorialTaskType::StoreToWarehouse)
		{
			const AHarvestBasketArea* Area = Cast<AHarvestBasketArea>(UGameplayStatics::GetActorOfClass(this, AHarvestBasketArea::StaticClass()));
			const AShootCharacter* Player = Cast<AShootCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
			if (Area && Player && ((Task.Row.TaskType == ETutorialTaskType::EquipBasket
					&& Area->IsInsideKitchen(Player->GetActorLocation()) && Area->IsBasketAvailableInKitchen())
				|| (Task.Row.TaskType == ETutorialTaskType::StoreToWarehouse
					&& Player->GetEquippedBasket() == Area->Basket && CountItemInBaskets(Task.Row.TargetItemID, Area->Basket) > 0)))
			{
				FocusLocation = Area->GetEntranceGuideLocation();
				bHasFocusTarget = true;
				return;
			}
		}
		if (Task.Row.TaskType == ETutorialTaskType::ReturnPlate)
		{
			if (AppliedDay == 1) Say(TEXT("小杨"), TEXT("唔，就是这个味儿。还剩最后一口。"));
			if (AActor* Target = FindTargetActor(Task))
			{
				if (AppliedDay == 1) Say(TEXT("小杨"), HasDirtyPlateInHand()
					? TEXT("送回洗碗机，下一份就有盘子用了。") : TEXT("吃完啦，空碟给你搁桌上了。"));
				FocusHint = HasDirtyPlateInHand()
					? NSLOCTEXT("Tutorial", "ReturnFirstPlate", "到洗碗机按 E 放回空碟")
					: NSLOCTEXT("Tutorial", "CollectFirstPlate", "在餐桌旁按 E 收碟");
				PointAt(Target);
			}
			else
			{
				FocusHint = NSLOCTEXT("Tutorial", "WaitForFirstPlate", "等客人吃完，桌上会留下空碟。");
			}
			return;
		}
		if (Task.Row.TaskType == ETutorialTaskType::StoreToWarehouse && CountItemInBaskets(Task.Row.TargetItemID) == 0
			&& CountItemAcrossPlayers(Task.Row.TargetItemID) == 0)
		{
			ResolveIngredientRoute(Task.Row.TargetItemID, true);
			return;
		}
		if (Task.Row.TaskType == ETutorialTaskType::HarvestQuest && Task.Row.bRequireBasket)
		{
			const AShootCharacter* Player = Cast<AShootCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
			if (!Player || !Player->GetEquippedBasket() || Player->GetEquippedBasket()->IsBasketFull())
			{
				ResolveIngredientRoute(Task.Row.TargetItemID, true);
				return;
			}
		}
		if (Task.Row.TaskType == ETutorialTaskType::StockSupplies)
		{
			const int32 Missing = FMath::Max(0, Task.Row.TargetCount - Task.Progress);
			ResolveIngredientRoute(Task.Row.TargetItemID, true, Missing);
			return;
		}
		if (Task.Row.TaskType == ETutorialTaskType::OpenBusiness)
		{
			FText Reason;
			if (!CanOpenForTutorial(Reason))
			{
				FocusHint = Reason;
				for (int32 ID : {0, 2})
					if (CountAvailableSupply(ID) < GetSupplyRequirement(ID)) { ResolveIngredientRoute(ID, true); break; }
				return;
			}
		}
		if (Task.Row.TaskType == ETutorialTaskType::PickupItem || Task.Row.TaskType == ETutorialTaskType::ResearchItem
			|| Task.Row.TaskType == ETutorialTaskType::AddToCooker)
		{
			const AShootCharacter* Player = Cast<AShootCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
			const AItemActor* Held = Player ? Player->GetPickingItem() : nullptr;
			if (!Held || Held->GetItemID() != Task.Row.TargetItemID || Cast<AOutdoorBasket>(Held))
			{
				ResolveIngredientRoute(Task.Row.TargetItemID, false);
				return;
			}
		}
		if (!Task.Row.bShowNavigation)
		{
			FocusHint = Task.Row.HintText.IsEmpty() ? Task.Row.Description : Task.Row.HintText;
			return;
		}
		if (AActor* Target = FindTargetActor(Task))
		{
			PointAt(Target);
			FocusHint = Task.Row.HintText.IsEmpty() ? Task.Row.Description : Task.Row.HintText;
			return;
		}
		// 该任务暂时找不到目标（例如垃圾已清完但计数未到）：也把它的提示作为引导
		if (FocusHint.IsEmpty())
		{
			FocusHint = Task.Row.HintText.IsEmpty() ? Task.Row.Description : Task.Row.HintText;
		}
		return;
	}
}

int32 ATutorialTaskManager::GetDay2KitchenPhase() const
{
	if (AppliedDay != 2 || !ShopGrowth::IsKitchen(this)) return INDEX_NONE;
	const FActiveTask* Current = ActiveTasks.FindByPredicate([](const FActiveTask& Task) { return !Task.bDone; });
	if (!Current) return 2;
	if (Current->Row.StepOrder <= -30) return 0;
	if (Current->Row.StepOrder == -29) return 1;
	return 2;
}

TArray<FTutorialChecklistEntry> ATutorialTaskManager::GetChecklistEntries() const
{
	TArray<FTutorialChecklistEntry> Entries;
	if ((AppliedDay == 3 || AppliedDay == 4) && ShopGrowth::IsKitchen(this))
	{
		for (const FActiveTask& Task : ActiveTasks)
		{
			FTutorialChecklistEntry& Entry = Entries.AddDefaulted_GetRef();
			Entry.Text = FormatObjectiveProgress(Task);
			Entry.bCompleted = Task.bDone;
		}
		return Entries;
	}
	if (AppliedDay == 2 && ShopGrowth::IsKitchen(this))
	{
		const int32 Phase = GetDay2KitchenPhase();
		for (const FActiveTask& Task : ActiveTasks)
		{
			const int32 TaskPhase = Task.Row.StepOrder <= -30 ? 0 : (Task.Row.StepOrder == -29 ? 1 : 2);
			if (TaskPhase != Phase) continue;
			FTutorialChecklistEntry& Entry = Entries.AddDefaulted_GetRef();
			Entry.Text = FormatObjectiveProgress(Task);
			Entry.bCompleted = Task.bDone;
		}
		return Entries;
	}
	if (NeedsOpeningGuidance())
	{
		if (AppliedDay == 2)
			for (const FActiveTask& Task : ActiveTasks)
			{
				if (!Task.bDone) break;
				FTutorialChecklistEntry& Completed = Entries.AddDefaulted_GetRef();
				Completed.Text = FText::Format(NSLOCTEXT("Tutorial", "ObjectiveProgress", "{0}  {1}/{2}"),
					Task.Row.Description, FText::AsNumber(Task.Progress), FText::AsNumber(FMath::Max(1, Task.Row.TargetCount)));
				Completed.bCompleted = true;
			}
		FTutorialChecklistEntry& Entry = Entries.AddDefaulted_GetRef();
		Entry.Text = AppliedDay == 1
			? NSLOCTEXT("Tutorial", "OpeningObjective", "准备开门")
			: NSLOCTEXT("Tutorial", "SecondDayOpeningObjective", "准备开门");
		return Entries;
	}
	for (const FActiveTask& Task : ActiveTasks)
	{
		// 第一天擦完 3 张桌子并自动营业后，收起擦桌任务，只显示 8 步新手引导
		if (AppliedDay == 1 && bFirstDayAutoOpened && Task.Row.TaskType == ETutorialTaskType::CleanTable) continue;
		FTutorialChecklistEntry& Entry = Entries.AddDefaulted_GetRef();
		Entry.Text = FormatObjectiveProgress(Task);
		Entry.bCompleted = Task.bDone;
		if (!Task.bDone) break;
	}

	if (const FText* Note = DayExtraNotes.Find(AppliedDay))
	{
		if (!Note->IsEmpty())
		{
			FTutorialChecklistEntry& Entry = Entries.AddDefaulted_GetRef();
			Entry.Text = *Note;
			Entry.bNote = true;
		}
	}
	return Entries;
}

FText ATutorialTaskManager::GetDayTitle() const
{
	// 厨房引导的面板题目统一由 DT_TutorialTasks 的 DayTitle 字段配置
	if (ShopGrowth::IsKitchen(this) && AppliedDay >= 1 && AppliedDay <= 4)
	{
		const int32 Phase = AppliedDay == 2 ? GetDay2KitchenPhase() : 0;
		for (const FActiveTask& Task : ActiveTasks)
		{
			if (Task.Row.StepOrder >= 0 || Task.Row.DayTitle.IsEmpty()) continue;
			if (AppliedDay == 2)
			{
				const int32 TaskPhase = Task.Row.StepOrder <= -30 ? 0 : (Task.Row.StepOrder == -29 ? 1 : 2);
				if (TaskPhase != Phase) continue;
			}
			return Task.Row.DayTitle;
		}
	}
	if (UsesDiscoveryLesson() && AppliedDay == 2) return FText::FromString(TEXT("第 2 天 · 小店的新菜"));
	if (NeedsOpeningGuidance()) return FText::Format(
		NSLOCTEXT("Tutorial", "PreparingToOpenTitle", "第 {0} 天 · 准备开门"), FText::AsNumber(AppliedDay));
	return FText::FromString(FString::Printf(TEXT("第 %d 天任务"), FMath::Max(1, AppliedDay)));
}

bool ATutorialTaskManager::GetFocusTargetLocation(FVector& OutLocation) const
{
	if (!bHasFocusTarget)
	{
		return false;
	}
	if (FocusActor.IsStale()) return false;
	OutLocation = FocusActor.IsValid() ? FocusActor->GetActorLocation() : FocusLocation;
	return true;
}

void ATutorialTaskManager::RefreshWidgets() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 每日任务面板整合在常驻 WBP_HUD 内：HUD 只有一份，分屏也不会按玩家复制。
	if (const ABaseLevelBP* Level = GetLevelBP())
	{
		if (UHUDWidget* HUD = Level->GetHUDWidget())
		{
			HUD->EnsureTutorialGuide(const_cast<ATutorialTaskManager*>(this));
			return;
		}
	}

	// HUD 尚未创建（例如自动化 UI 夹具）：只为 0 号本地玩家保留一份兜底实例。
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0))
	{
		if (PC->IsLocalController())
		{
			UTutorialGuideWidget::EnsureForPlayer(PC, const_cast<ATutorialTaskManager*>(this));
		}
	}
}
