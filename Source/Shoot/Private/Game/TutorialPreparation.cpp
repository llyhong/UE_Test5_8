#include "Game/TutorialTaskManager.h"
#include "Game/BaseGameInstance.h"
#include "Game/BaseLevelBP.h"
#include "Game/BusinessTime.h"
#include "Game/OrderSystem.h"
#include "Game/FoodSystem.h"
#include "Item/ItemActor.h"
#include "Item/FoodSpawner.h"
#include "Item/OutdoorBasket.h"
#include "Item/HarvestBasketArea.h"
#include "Item/Plant.h"
#include "Machine/StorageWarehouse.h"
#include "Machine/ResearchStove.h"
#include "Machine/CookingMachine.h"
#include "Machine/GateCounter.h"
#include "Environment/PowerCable.h"
#include "Environment/PowerConnectionPoint.h"
#include "Environment/PowerRoutingComponent.h"
#include "MySaveGame.h"
#include "ShootCharacter.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

int32 ATutorialTaskManager::GetServedToday() const
{
	const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	const FTutorialDaySave* Day = GI && GI->curSaveGameData ? GI->curSaveGameData->TutorialDays.Find(AppliedDay) : nullptr;
	return Day ? Day->Served : 0;
}

bool ATutorialTaskManager::IsDayTwoServiceLesson() const
{
	return bEnable && AppliedDay == 2 && GetCurrentDay() == 2 && !ActiveTasks.IsEmpty()
		&& UGameplayStatics::GetCurrentLevelName(this) == TEXT("Kitchen_New");
}

bool ATutorialTaskManager::CanAdmitDayTwoGuest(int32 UnservedGuests) const
{
	if (UsesDiscoveryLesson()) return UnservedGuests < 2;
	const FActiveTask* Service = ActiveTasks.FindByPredicate([](const FActiveTask& Task)
	{
		return Task.Row.TaskType == ETutorialTaskType::ServeGuests;
	});
	const int32 Served = GetServedToday();
	if (!Service || Served >= Service->Row.TargetCount) return true;
	if (UnservedGuests >= 2) return false;
	if (Served > 0 || UnservedGuests == 0) return true;

	return ActiveTasks.ContainsByPredicate([](const FActiveTask& Task)
	{
		return Task.Row.TaskType == ETutorialTaskType::AddToCooker && Task.Row.TargetMachineID == 1002 && Task.bDone;
	});
}

int32 ATutorialTaskManager::GetPhase(const FActiveTask& Task) const
{
	if (AppliedDay == 2)
	{
		if (Task.Row.StepOrder <= 5) return 0;
		if (Task.Row.StepOrder >= 101 && Task.Row.StepOrder <= 105) return 1;
		return 2;
	}
	if (Task.Row.TaskType == ETutorialTaskType::StockSupplies || Task.Row.TaskType == ETutorialTaskType::EquipBasket
		|| Task.Row.TaskType == ETutorialTaskType::HarvestQuest || Task.Row.TaskType == ETutorialTaskType::StoreToWarehouse) return 0;
	if (AppliedDay == 1 && Task.Row.TaskType != ETutorialTaskType::ServeGuests) return 1;
	return 2;
}

int32 ATutorialTaskManager::GetSupplyRequirement(int32 ItemID) const
{
	// Ingredients for the remaining fixed orders, plus research not yet invested.
	if (AppliedDay != 2) return 0;
	const ABaseLevelBP* Level = GetLevelBP();
	const TArray<int32> Sequence = Level && Level->orderSystem
		? Level->orderSystem->GetTeachingOrderFoodIDs(AppliedDay) : TArray<int32>();
	const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	int32 Required = 0;
	if (!GI || !GI->foodSystem) return 0;
	for (int32 Index = FMath::Clamp(GetServedToday(), 0, Sequence.Num()); Index < Sequence.Num(); ++Index)
		Required += GI->foodSystem->GetMenuData(Sequence[Index]).MenuItems.FindRef(ItemID);
	if (!GI->IsRecipeUnlocked(1003))
		Required += FMath::Max(0, 1 - CountItemInResearch(ItemID, NAME_None));
	return Required;
}

int32 ATutorialTaskManager::CountReadyStock(int32 ItemID) const
{
	const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (GI && GI->bLinkSpawnerToWarehouse) return CountItemInStorages(ItemID, NAME_None);
	// Independent boxes spend their own stock. Historical warehouse deposits
	// cannot prove those boxes still contain the same ingredients.
	int32 Total = 0;
	for (TActorIterator<AFoodSpawner> It(GetWorld()); It; ++It)
		if (It->GetStockItemClass() && It->GetStockItemClass()->GetDefaultObject<AItemActor>()->GetItemID() == ItemID)
		{
			const int32 Stock = It->GetStoredIngredientStock();
			if (Stock < 0) return MAX_int32 / 4;
			Total += FMath::Max(0, Stock);
		}
	return Total;
}

int32 ATutorialTaskManager::CountAvailableSupply(int32 ItemID) const
{
	int32 Total = CountReadyStock(ItemID) + CountItemAcrossPlayers(ItemID);
	const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (!GI || !GI->foodSystem) return Total;
	for (TActorIterator<ACookingMachine> It(GetWorld()); It; ++It)
		if (!It->OnFire) Total += It->FoodMaterial.FindRef(ItemID);
	// Cooked dishes already in the scene/hand also cover their ingredients.
	for (TActorIterator<AItemActor> It(GetWorld()); It; ++It)
		if (It->GetMenuFoodID() >= 0 && !It->bIsDirtyPlate && !It->GetAttachParentActor())
			Total += GI->foodSystem->GetMenuData(It->GetMenuFoodID()).MenuItems.FindRef(ItemID);
	for (TActorIterator<AShootCharacter> It(GetWorld()); It; ++It)
		if (const AItemActor* Held = It->GetPickingItem())
			if (Held->GetMenuFoodID() >= 0) Total += GI->foodSystem->GetMenuData(Held->GetMenuFoodID()).MenuItems.FindRef(ItemID);
	return Total;
}

const FName ATutorialTaskManager::CollectedFirstDayEggTag(TEXT("CollectedFirstDayEgg"));

namespace
{
	bool IsKitchenBuildingName(const FString& Name)
	{
		return Name.Contains(TEXT("Restaurant"), ESearchCase::IgnoreCase)
			|| Name.Contains(TEXT("Kitchen"), ESearchCase::IgnoreCase);
	}

	bool IsKitchenPowerInlet(const APowerConnectionPoint* Point)
	{
		if (!IsValid(Point) || Point->bSource) return false;
		if (Point->GetActorNameOrLabel().Contains(TEXT("Restaurant"), ESearchCase::IgnoreCase)
			|| Point->GetActorNameOrLabel().Contains(TEXT("Kitchen"), ESearchCase::IgnoreCase)) return true;
		return IsValid(Point->Building)
			&& (IsKitchenBuildingName(Point->Building->GetActorNameOrLabel())
				|| IsKitchenBuildingName(Point->Building->GetClass()->GetName()));
	}
}

AActor* ATutorialTaskManager::FindKitchenPowerSource() const
{
	UWorld* World = GetWorld();
	if (!World) return nullptr;
	const FVector Ref = GetLocalPlayerReferenceLocation(World);
	APowerConnectionPoint* Best = nullptr;
	for (TActorIterator<APowerConnectionPoint> It(World); It; ++It)
	{
		if (!IsValid(*It) || !It->bSource) continue;
		if (!Best || FVector::DistSquared(It->GetActorLocation(), Ref) < FVector::DistSquared(Best->GetActorLocation(), Ref))
			Best = *It;
	}
	return Best;
}

AActor* ATutorialTaskManager::FindKitchenPowerInlet() const
{
	UWorld* World = GetWorld();
	if (!World) return nullptr;
	const FVector Ref = GetLocalPlayerReferenceLocation(World);
	APowerConnectionPoint* Best = nullptr;
	for (TActorIterator<APowerConnectionPoint> It(World); It; ++It)
	{
		if (!IsKitchenPowerInlet(*It)) continue;
		if (!Best || FVector::DistSquared(It->GetActorLocation(), Ref) < FVector::DistSquared(Best->GetActorLocation(), Ref))
			Best = *It;
	}
	return Best;
}

bool ATutorialTaskManager::HasKitchenPowerSetup() const
{
	return FindKitchenPowerSource() != nullptr && FindKitchenPowerInlet() != nullptr;
}

bool ATutorialTaskManager::IsKitchenPowerConnected() const
{
	const AActor* Source = FindKitchenPowerSource();
	const APowerConnectionPoint* Inlet = Cast<APowerConnectionPoint>(FindKitchenPowerInlet());
	const APowerCable* Cable = Inlet ? Inlet->ConnectedCable.Get() : nullptr;
	return IsValid(Source) && IsValid(Cable) && Cable->bPowered && !Cable->IsActorBeingDestroyed()
		&& Cable->StartActor.Get() == Source && Cable->EndActor.Get() == Inlet;
}

AActor* ATutorialTaskManager::FindKitchenPowerGuideTarget() const
{
	if (const AShootCharacter* Player = Cast<AShootCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0)))
		if (const UPowerRoutingComponent* Routing = Player->FindComponentByClass<UPowerRoutingComponent>())
			if (Routing->ActiveCable && Routing->SourcePoint) return FindKitchenPowerInlet();
	return FindKitchenPowerSource();
}

void ATutorialTaskManager::ReplenishFirstDayEggs() const
{
	constexpr int32 FriedEggFoodID = 1001;
	const ABaseLevelBP* Level = GetLevelBP();
	const AOrderSystem* Orders = Level ? Level->orderSystem.Get() : nullptr;
	const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	const int32 Remaining = Orders ? Orders->GetRemainingFirstDayEggOrders() : 0;
	if (Remaining <= 0 || !GI || GI->bLinkSpawnerToWarehouse) return;

	AFoodSpawner* EggBox = nullptr;
	int32 Available = 0;
	for (TActorIterator<AFoodSpawner> It(GetWorld()); It; ++It)
	{
		if (It->IsDayLocked() || !It->GetStockItemClass()
			|| It->GetStockItemClass()->GetDefaultObject<AItemActor>()->GetItemID() != FirstDayEggItemID) continue;
		const int32 Stock = It->GetStoredIngredientStock();
		if (Stock < 0) return;
		Available += Stock;
		if (!EggBox) EggBox = *It;
	}
	if (!EggBox || Available >= Remaining) return;

	Available += CountItemAcrossPlayers(FirstDayEggItemID) + CountItemInBaskets(FirstDayEggItemID);
	// Count eggs the player has put down. Chickens can scatter uncollected eggs even inside the kitchen.
	for (TActorIterator<AItemActor> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(CollectedFirstDayEggTag) && !It->GetAttachParentActor() && It->bPickable
			&& It->GetItemState() != EItemState::EIS_Cooking)
		{
			++Available;
		}
	}
	TMap<int32, int32> Prepared;
	Orders->CollectPreparedFoodPortions(Prepared);
	Available += Prepared.FindRef(FriedEggFoodID);
	// Orders already accepted are part of Remaining, so their dishes count here too.
	const int32 Missing = Remaining - Available;
	if (Missing <= 0) return;

	EggBox->AddStock(Missing);
	UE_LOG(LogTemp, Log, TEXT("[Tutorial] Restocked %d egg(s) for %d remaining first-day orders"), Missing, Remaining);
	for (TActorIterator<AShootCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsLocallyControlled())
		{
			It->ShowSimpleToast(NSLOCTEXT("Tutorial", "EggRestockTitle", "练习食材已补充").ToString(),
				FText::Format(NSLOCTEXT("Tutorial", "EggRestockBody", "鸡蛋箱补了 {0} 枚鸡蛋，可以继续完成今天的订单。"),
					FText::AsNumber(Missing)).ToString(), FLinearColor(0.45f, 0.75f, 0.35f));
		}
	}
}

bool ATutorialTaskManager::CanOpenForTutorial(FText& OutReason)
{
	OutReason = FText::GetEmpty();
	if (!bEnable) return true;
	if (AppliedDay != GetCurrentDay() || AppliedSave.Get() != (Cast<UBaseGameInstance>(GetGameInstance())
		? Cast<UBaseGameInstance>(GetGameInstance())->curSaveGameData.Get() : nullptr)) ApplyDay(GetCurrentDay());
	if (AppliedDay == 1)
	{
		UpdateProgress();
		const FText PowerReason = FText::FromString(TEXT("厨房还没有通电。先去发电厂出口按 E 拉出电线，再把电线接到厨房配电口，然后回来开门营业。"));
		if (HasKitchenPowerSetup() && !IsKitchenPowerConnected())
		{
			OutReason = PowerReason;
			return false;
		}
		for (const auto& Task : ActiveTasks)
		{
			if (Task.Row.TaskType == ETutorialTaskType::ConnectPower && !Task.bDone)
			{
				OutReason = PowerReason;
				return false;
			}
			if (Task.Row.TaskType == ETutorialTaskType::ViewDailyMenu && !Task.bDone)
			{
				OutReason = FText::FromString(TEXT("开门前，先到门口按 E 打开「今日菜单」 看看今天卖什么。"));
				return false;
			}
		}
	}
	if (AppliedDay != 2 || UsesDiscoveryLesson() || ActiveTasks.IsEmpty()) return true;
	UpdateProgress();
	const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	const FTutorialDaySave* Saved = GI && GI->curSaveGameData ? GI->curSaveGameData->TutorialDays.Find(AppliedDay) : nullptr;
	// Closing and reopening must not re-impose already completed preparation.
	if (!Saved || !Saved->bOpened || (GI && !GI->IsRecipeUnlocked(1003)))
		for (const FActiveTask& Task : ActiveTasks)
			if (Task.Row.TaskType == ETutorialTaskType::OpenBusiness) break;
			else if (!Task.bDone)
			{
				OutReason = FText::Format(NSLOCTEXT("Tutorial", "FinishPreparation", "先完成：{0}。准备完成后再到大门打开菜单并点击「营业」。"), Task.Row.Description);
				return false;
			}
	for (int32 ID : {0, 2})
	{
		const int32 Missing = GetSupplyRequirement(ID) - CountAvailableSupply(ID);
		if (Missing > 0)
		{
			OutReason = FText::FromString(FString::Printf(TEXT("剩余教学订单还缺 %d 个%s。先采集并存入仓库/冰箱，再回来开门。"), Missing, ID == 0 ? TEXT("番茄") : TEXT("鸡蛋")));
			return false;
		}
	}
	return true;
}

AActor* ATutorialTaskManager::FindIngredientSource(int32 ItemID, bool bHarvestOnly) const
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	const FVector Ref = Player ? Player->GetActorLocation() : FVector::ZeroVector;
	AActor* Best = nullptr;
	auto Consider = [&](AActor* Actor)
	{
		if (!Best || FVector::DistSquared(Ref, Actor->GetActorLocation()) < FVector::DistSquared(Ref, Best->GetActorLocation())) Best = Actor;
	};
	if (!bHarvestOnly)
		for (TActorIterator<AFoodSpawner> It(GetWorld()); It; ++It)
			if (It->SpawnItemActorClass && It->SpawnItemActorClass->GetDefaultObject<AItemActor>()->GetItemID() == ItemID && It->CanSpawn()) Consider(*It);
	if (Best) return Best;
	for (TActorIterator<AItemActor> It(GetWorld()); It; ++It)
		if (!Cast<AFoodSpawner>(*It) && It->GetItemID() == ItemID && !It->GetAttachParentActor() && It->GetMenuFoodID() < 0) Consider(*It);
	for (TActorIterator<APlant> It(GetWorld()); It; ++It)
		if (It->GetFruitItemID() == ItemID && It->CanHarvest()) Consider(*It);
	return Best;
}

bool ATutorialTaskManager::ResolveIngredientRoute(int32 ItemID, bool bMustStore, int32 RemainingToStore)
{
	AShootCharacter* Player = Cast<AShootCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	if (!Player) return false;
	const TCHAR* Name = ItemID == 0 ? TEXT("番茄") : TEXT("鸡蛋");
	auto Point = [&](AActor* Actor)
	{
		if (Actor) PointAt(Actor);
		return Actor != nullptr;
	};
	auto Warehouse = [&]() -> AActor*
	{
		AStorageWarehouse* Best = nullptr;
		for (TActorIterator<AStorageWarehouse> It(GetWorld()); It; ++It)
			if (!Best || Player->GetDistanceTo(*It) < Player->GetDistanceTo(Best)) Best = *It;
		return Best;
	};
	const AOutdoorBasket* Equipped = Player->GetEquippedBasket();
	const AHarvestBasketArea* BasketArea = Cast<AHarvestBasketArea>(
		UGameplayStatics::GetActorOfClass(this, AHarvestBasketArea::StaticClass()));
	const int32 InBaskets = CountItemInBaskets(ItemID);
	AActor* Source = nullptr;
	if (Equipped && !Equipped->IsBasketFull() && InBaskets < RemainingToStore
		&& (InBaskets == 0 || CountItemInBaskets(ItemID, Equipped) == InBaskets))
	{
		Source = FindIngredientSource(ItemID, true);
	}
	if (!Source && (InBaskets > 0 || (Equipped && Equipped->IsBasketFull())))
	{
		if (BasketArea && Equipped && Equipped == BasketArea->Basket
			&& !BasketArea->IsInsideKitchen(Player->GetActorLocation()))
		{
			FocusHint = NSLOCTEXT("Tutorial", "AutoUnloadBasket", "带着篮子回厨房，食材会自动存入冰箱。");
			FocusLocation = BasketArea->GetEntranceGuideLocation();
			bHasFocusTarget = true;
			return true;
		}
		if (!Equipped)
			for (TActorIterator<AOutdoorBasket> It(GetWorld()); It; ++It)
				if (CountItemInBaskets(ItemID, *It) > 0) { FocusHint = FText::FromString(TEXT("提篮到冰箱，按 E 存入")); return Point(*It); }
		FocusHint = RemainingToStore > 0 && InBaskets >= RemainingToStore
			? NSLOCTEXT("Tutorial", "StoreCollectedSupplies", "食材已采够，到仓库/冰箱按 E 存入。")
			: NSLOCTEXT("Tutorial", "EmptyBasketBeforeGathering", "先到仓库/冰箱按 E 存入篮里的食材，再继续采集。");
		return Point(Warehouse());
	}
	bool bInBackpack = false;
	for (const FInventorySlot& Slot : Player->GetInventoryItems())
		if (Slot.ItemClass && Slot.ItemClass->GetDefaultObject<AItemActor>()->GetItemID() == ItemID && Slot.Quantity > 0) bInBackpack = true;
	if (bInBackpack)
	{
		FocusHint = FText::FromString(bMustStore
			? FString::Printf(TEXT("%s已在背包中。到仓库/冰箱按 E 打开，再存入食材。"), Name)
			: FString::Printf(TEXT("%s已在背包中，可去现场重新采集一个继续当前操作。"), Name));
		return bMustStore ? Point(Warehouse()) : true;
	}
	if (bMustStore)
		if (const AItemActor* Held = Player->GetPickingItem())
			if (!Cast<AOutdoorBasket>(Held) && Held->GetItemID() == ItemID)
			{
				FocusHint = FText::FromString(TEXT("把手上的食材带到仓库/冰箱，按 E 存入。"));
				return Point(Warehouse());
			}
	if (!Source) Source = FindIngredientSource(ItemID, bMustStore);
	if (!bMustStore && Cast<AFoodSpawner>(Source))
	{
		FocusHint = FText::FromString(FString::Printf(TEXT("在食材箱按 E 取%s"), Name));
		return Point(Source);
	}
	// Restocking requires a basket; never point at a depleted ingredient box.
	if (!Equipped)
	{
		if (BasketArea && BasketArea->IsInsideKitchen(Player->GetActorLocation()) && BasketArea->IsBasketAvailableInKitchen())
		{
			FocusHint = NSLOCTEXT("Tutorial", "AutoTakeBasket", "空手走出厨房，就会自动带上采集篮。");
			FocusLocation = BasketArea->GetEntranceGuideLocation();
			bHasFocusTarget = true;
			return true;
		}
		for (TActorIterator<AOutdoorBasket> It(GetWorld()); It; ++It)
			if (!It->GetAttachParentActor())
			{
				FocusHint = FText::FromString(FString::Printf(TEXT("%s不足：提篮去%s采集"), Name, ItemID == 0 ? TEXT("厨房侧门外的向阳坡") : TEXT("鸡舍")));
				return Point(*It);
			}
	}
	if (Source)
	{
		FocusHint = FText::FromString(FString::Printf(TEXT("拿着篮子去%s按 E %s；采够后到仓库/冰箱存入，再返回完成任务。"), ItemID == 0 ? TEXT("厨房侧门外的向阳坡") : TEXT("鸡舍"), ItemID == 0 ? TEXT("摘番茄") : TEXT("捡鸡蛋")));
		return Point(Source);
	}
	FocusHint = FText::FromString(FString::Printf(TEXT("%s已采完，等%s恢复"), Name, ItemID == 0 ? TEXT("厨房侧门外的向阳坡") : TEXT("鸡舍")));
	return false;
}

FText ATutorialTaskManager::FormatObjectiveProgress(const FActiveTask& Task) const
{
	const int32 Offset = FMath::Max(0, Task.Row.DisplayProgressOffset);
	const int32 Target = FMath::Max(1, Task.Row.TargetCount - Offset);
	const FText Description = Task.Row.Description.IsEmpty()
		? (Task.Row.HintText.IsEmpty() ? NSLOCTEXT("Tutorial", "DefaultObjective", "任务") : Task.Row.HintText)
		: Task.Row.Description;
	const bool bPendingStock = Task.Row.TaskType == ETutorialTaskType::StockSupplies && !Task.bDone;
	const int32 InBaskets = bPendingStock ? CountItemInBaskets(Task.Row.TargetItemID) : 0;
	const int32 Collected = FMath::Clamp(Task.Progress + InBaskets - Offset, 0, Target);
	const FText Progress = FText::Format(NSLOCTEXT("Tutorial", "ObjectiveProgress", "{0}  {1}/{2}"),
		Description, FText::AsNumber(Collected), FText::AsNumber(Target));
	if (InBaskets > 0 && Collected == Target)
	{
		return FText::Format(NSLOCTEXT("Tutorial", "SuppliesPendingStorage", "{0} · 待入库"), Progress);
	}
	return Progress;
}

TArray<FTutorialChecklistEntry> ATutorialTaskManager::GetVisibleChecklistEntries() const
{
	TArray<FTutorialChecklistEntry> Entries;
	if (AppliedDay == 2 && UsesDiscoveryLesson())
	{
		for (const auto& Task : ActiveTasks)
		{
			auto& Entry = Entries.AddDefaulted_GetRef();
			Entry.Text = Task.Row.Description;
			Entry.bCompleted = Task.bDone;
		}
		return Entries;
	}
	int32 CurrentPhase = 2;
	for (const FActiveTask& Task : ActiveTasks) if (!Task.bDone) { CurrentPhase = GetPhase(Task); break; }
	if (AppliedDay == 2)
	{
		const FText Stages[] = {
			NSLOCTEXT("Tutorial", "DayTwoGatherStage", "采集并入库"),
			NSLOCTEXT("Tutorial", "DayTwoResearchStage", "研究新菜"),
			NSLOCTEXT("Tutorial", "DayTwoServiceStage", "开门营业")
		};
		for (int32 PhaseIndex = 0; PhaseIndex < UE_ARRAY_COUNT(Stages); ++PhaseIndex)
		{
			FTutorialChecklistEntry& Stage = Entries.AddDefaulted_GetRef();
			Stage.Text = Stages[PhaseIndex];
			if (PhaseIndex == 2)
				if (const FActiveTask* Revenue = ActiveTasks.FindByPredicate([](const FActiveTask& Task)
					{ return Task.Row.TaskType == ETutorialTaskType::EarnMoney; }))
					Stage.Text = FText::Format(NSLOCTEXT("Tutorial", "ServiceWithSales", "开门营业 · 营业额 {0}/{1}"),
						FText::AsNumber(Revenue->Progress), FText::AsNumber(Revenue->Row.TargetCount));
			Stage.bCompleted = !ActiveTasks.ContainsByPredicate([this, PhaseIndex](const FActiveTask& Task)
			{
				return !Task.bDone && GetPhase(Task) == PhaseIndex;
			});
			Stage.bNote = !Stage.bCompleted && PhaseIndex != CurrentPhase;
		}
		if (const FActiveTask* Current = ActiveTasks.FindByPredicate([](const FActiveTask& Task) { return !Task.bDone; }))
		{
			FTutorialChecklistEntry& Detail = Entries.AddDefaulted_GetRef();
			Detail.bNote = true;
			Detail.Text = FormatObjectiveProgress(*Current);
		}
		return Entries;
	}
	const TCHAR* Names[] = {TEXT("备料"), TEXT("学习新技能"), TEXT("营业")};
	FTutorialChecklistEntry& Phase = Entries.AddDefaulted_GetRef();
	Phase.bNote = true;
	Phase.Text = FText::FromString(FString::Printf(TEXT("备料 → 学习新技能 → 营业\n当前：%s"), Names[CurrentPhase]));
	int32 Completed = 0;
	for (const FActiveTask& Task : ActiveTasks) if (Task.bDone) ++Completed;
	if (Completed > 0)
	{
		FTutorialChecklistEntry& History = Entries.AddDefaulted_GetRef();
		History.bNote = true;
		History.Text = FText::FromString(FString::Printf(TEXT("已完成 %d 项 · 历史步骤已收起"), Completed));
	}
	for (const FActiveTask& Task : ActiveTasks)
	{
		if (Task.bDone) continue;
		FTutorialChecklistEntry& Current = Entries.AddDefaulted_GetRef();
		if (NeedsOpeningGuidance())
		{
			Current.Text = NSLOCTEXT("Tutorial", "ReopenObjective", "准备开门");
			break;
		}
		Current.Text = FormatObjectiveProgress(Task);
		break;
	}
	if (Entries.Num() == (Completed > 0 ? 2 : 1))
	{
		FTutorialChecklistEntry& Done = Entries.AddDefaulted_GetRef();
		Done.bCompleted = true;
		Done.Text = NSLOCTEXT("Tutorial", "DayComplete", "今日引导完成，自由经营吧！");
	}
	return Entries;
}
