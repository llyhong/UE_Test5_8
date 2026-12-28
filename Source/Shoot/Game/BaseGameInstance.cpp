// Fill out your copyright notice in the Description page of Project Settings.


#include "Game/BaseGameInstance.h"
#include "Game/TutorialTaskManager.h"
#include "Audio/KitchenBGMusicSubsystem.h"

#include "MySaveGame.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "NPC/GuestCharacter.h"
#include "Machine/StorageWarehouse.h"
#include "Item/Plant.h"
#include "Item/ChoppableTree.h"
#include "Item/ClearableRock.h"
#include "Environment/KitchenGladeRegion.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerStart.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "TimerManager.h"
#include "NavigationSystem.h"
#include "UI/RecipeBookWidget.h"
#include "UI/DiscoveryToastWidget.h"
#include "ShootCharacter.h"

namespace
{
	constexpr TCHAR ProgressSlot[] = TEXT("SaveSlot_01");

	bool IsStartMenu(const FString& MapName)
	{
		return MapName == TEXT("LoginMap") || MapName == TEXT("L_StartMenu");
	}
}

/** 控制台命令：切换空碟玩法开关，方便 A/B 对比两种玩法（运行时输入：Game.ToggleDirtyPlateFlow） */
static FAutoConsoleCommand CmdToggleDirtyPlateFlow(
	TEXT("Game.ToggleDirtyPlateFlow"),
	TEXT("切换空碟玩法：true=客人吃完留空碟（需按E收走）/ false=吃完直接离座桌面清空。用于对比两种玩法。"),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		UBaseGameInstance* GI = nullptr;
		if (GEngine)
		{
			for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
			{
				UWorld* W = Ctx.World();
				if (W && (Ctx.WorldType == EWorldType::PIE || Ctx.WorldType == EWorldType::Game))
				{
					GI = Cast<UBaseGameInstance>(W->GetGameInstance());
					if (GI)
					{
						break;
					}
				}
			}
		}

		if (GI)
		{
			GI->SetDirtyPlateFlow(!GI->bUseDirtyPlateFlow);
			UE_LOG(LogTemp, Log, TEXT("[Plate] 空碟玩法已切换为：%s"),
				GI->bUseDirtyPlateFlow ? TEXT("留空碟（需按E收走）") : TEXT("不留空碟（吃完即清桌）"));
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[Plate] 未找到运行中的 GameInstance，无法切换空碟玩法"));
		}
	}));


/** 控制台命令：开关菜谱图鉴（没有研究炉的地图也能查看；运行时输入：Game.RecipeBook） */
static FAutoConsoleCommand CmdToggleRecipeBook(
	TEXT("Game.RecipeBook"),
	TEXT("打开/关闭菜谱图鉴。用于测试，或在未摆放研究炉的地图里查看已解锁/未解锁菜谱。"),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		if (!GEngine)
		{
			return;
		}
		for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
		{
			UWorld* W = Ctx.World();
			if (W && (Ctx.WorldType == EWorldType::PIE || Ctx.WorldType == EWorldType::Game))
			{
				for (FConstPlayerControllerIterator It = W->GetPlayerControllerIterator(); It; ++It)
				{
					if (APlayerController* PC = It->Get())
					{
						if (PC->IsLocalController())
						{
							URecipeBookWidget::ToggleForPlayer(PC);
						}
					}
				}
				break;
			}
		}
	}));


void UBaseGameInstance::Init()
{
	// 选角表：蓝图未指定时用工程默认表（新增角色只需往表里加行）
	if (!RoleInfoTable)
	{
		RoleInfoTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/DT_CharacterRoles.DT_CharacterRoles"));
	}
	foodSystem = NewObject<UFoodSystem>(this);
	foodSystem->InitMenuData(MenueDataTable);
	foodSystem->InitItemInfoTable(ItemInfoTable);
	economySystem = NewObject<UEconomySystem>(this);
	economySystem->ConfigTable = EconomyConfigTable;
	economySystem->ConfigRowName = EconomyConfigRowName;
	economySystem->DefaultConfig = EconomyDefaultConfig;
	economySystem->ShopItemsTable = ShopItemsTable;
	// 若未配置默认商品，则填充几个示例道具，方便开箱即用（编辑器里可覆盖）
	if (EconomyDefaultShopItems.Num() == 0)
	{
		auto MakeItem = [](int32 ID, const TCHAR* Name, int32 Cost, const TCHAR* Desc) -> FEconomyShopItem
		{
			FEconomyShopItem It;
			It.ItemID = ID;
			It.DisplayName = FText::FromString(Name);
			It.Cost = Cost;
			It.Description = FText::FromString(Desc);
			return It;
		};
		EconomyDefaultShopItems.Add(MakeItem(1001, TEXT("新餐桌"), 50, TEXT("提升店铺可容纳顾客数（示例道具）")));
		EconomyDefaultShopItems.Add(MakeItem(1002, TEXT("高级灶台"), 80, TEXT("加快烹饪速度（示例道具）")));
		EconomyDefaultShopItems.Add(MakeItem(1003, TEXT("霓虹招牌"), 30, TEXT("提升招揽顾客数量（示例道具）")));
	}
	economySystem->DefaultShopItems = EconomyDefaultShopItems;
	economySystem->Init();

	// 经营模拟核心：依赖经济系统，负责 时钟 / 员工 / 日-月-年结算 / 经营星级
	// 直接按配置类创建，避免关卡 BeginPlay 再替换实例、留下旧时钟继续并行推进
	UClass* SimClass = UBusinessSimulation::StaticClass();
	if (!BusinessSimulationClassPath.IsNull())
	{
		if (UClass* LoadedClass = BusinessSimulationClassPath.TryLoadClass<UBusinessSimulation>())
		{
			SimClass = LoadedClass;
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[GameInstance] BusinessSimulationClassPath 无法加载：%s，回退原生 UBusinessSimulation"),
				*BusinessSimulationClassPath.ToString());
		}
	}
	businessSimulation = NewObject<UBusinessSimulation>(this, SimClass);
	businessSimulation->Init(economySystem);

	// The business simulation drives the daily rating and history.
	seasonSystem = NewObject<USeasonSystem>(this);
	seasonSystem->ConfigTable = SeasonConfigTable;
	seasonSystem->ConfigRowName = SeasonConfigRowName;
	seasonSystem->Init(economySystem, businessSimulation);
	businessSimulation->SeasonSystem = seasonSystem;
	// PIE can set its initial world before the game instance has created its systems.
	if (bUseTemporaryKitchenProgress && !curSaveGameData)
	{
		InitializeTemporaryKitchenProgress();
	}
	else
	{
		businessSimulation->RefreshStars();
	}

	playerInfo = CreateDefaultPlayerInfo();
	playerInfo.ModelID = SelectedRoleID;
	Super::Init();
	FWorldDelegates::OnWorldBeginTearDown.AddUObject(this, &UBaseGameInstance::SaveKitchenBeforeWorldTearDown);

	UE_LOG(LogTemp, Warning, TEXT("GameInstance Initialized ok"));

}

void UBaseGameInstance::Shutdown()
{
	FWorldDelegates::OnWorldBeginTearDown.RemoveAll(this);
	Super::Shutdown();
}

void UBaseGameInstance::SaveKitchenBeforeWorldTearDown(UWorld* World)
{
	if (World && World == GetWorld() && World->GetGameInstance() == this && World->HasBegunPlay()
		&& !bUseTemporaryKitchenProgress && UWorld::RemovePIEPrefix(World->GetMapName()) == TEXT("Kitchen_New"))
	{
		SaveGameData();
	}
}

FPlayerInfo UBaseGameInstance::CreateDefaultPlayerInfo()
{
	FPlayerInfo o;
	o.Name = TEXT("LiliHong");
	o.ModelID = 0;
	o.UserID = 0;
	o.Coin = FMath::Max(0, NewGameStartingCoin);
	return o;
}

// ==================== 选角（登录 → 选角色 → 进入主关卡） ====================

void UBaseGameInstance::OnWorldChanged(UWorld* OldWorld, UWorld* NewWorld)
{
	Super::OnWorldChanged(OldWorld, NewWorld);
	if (!NewWorld)
	{
		return;
	}
	// 只处理运行中的世界（PIE / 打包运行），编辑器里切换地图不弹选角
	if ((NewWorld->WorldType != EWorldType::PIE && NewWorld->WorldType != EWorldType::Game)
		|| NewWorld->GetGameInstance() != this)
	{
		return;
	}

	// PIE 复制世界不会触发 PostLoadMapWithWorld，这里补一次 BGM 启动；子系统内部会判重，不会重复播放。
	if (UKitchenBGMusicSubsystem* BGM = GetSubsystem<UKitchenBGMusicSubsystem>())
	{
		BGM->StartBackgroundMusic();
	}

	const FString MapName = UWorld::RemovePIEPrefix(NewWorld->GetMapName());

	if (IsStartMenu(MapName))
	{
		bEnteredFromStartMenu = true;
		curSaveGameData = nullptr;
		bUseTemporaryKitchenProgress = false;
	}
	else if (MapName == TEXT("Kitchen_New") && !bEnteredFromStartMenu)
	{
		// 必须早于关卡 BeginPlay / 蓝图读档，避免旧订单数和教学状态进入新的一天。
		bUseTemporaryKitchenProgress = true;
		if (businessSimulation && seasonSystem) InitializeTemporaryKitchenProgress();
	}
}

void UBaseGameInstance::InitializeTemporaryKitchenProgress()
{
	int32 StartDay = 1;
#if !UE_BUILD_SHIPPING
	// Read the Blueprint defaults before the tutorial actor and order system begin play.
	if (const UClass* TutorialClass = LoadClass<ATutorialTaskManager>(nullptr,
		TEXT("/Game/_Demo/Blueprints/Guest/BP_TutorialTaskManager.BP_TutorialTaskManager_C")))
	{
		StartDay = FMath::Max(1, TutorialClass->GetDefaultObject<ATutorialTaskManager>()->DebugStartDay);
	}
#endif
	InitializeNewGame(StartDay);
	UE_LOG(LogTemp, Log, TEXT("[Progress] Direct Kitchen_New launch: temporary start on day %d"), StartDay);
}

bool UBaseGameInstance::FindRoleInfo(int32 RoleID, FRoleInfo& OutInfo) const
{
	if (!RoleInfoTable || RoleID == 0)
	{
		return false;
	}

	for (const TPair<FName, uint8*>& Pair : RoleInfoTable->GetRowMap())
	{
		const FRoleInfo* Row = reinterpret_cast<const FRoleInfo*>(Pair.Value);
		if (Row && Row->ModelID == RoleID)
		{
			OutInfo = *Row;
			return true;
		}
	}
	return false;
}

TArray<int32> UBaseGameInstance::GetSelectableRoleIDs() const
{
	TArray<int32> IDs;
	if (!RoleInfoTable)
	{
		return IDs;
	}

	for (const TPair<FName, uint8*>& Pair : RoleInfoTable->GetRowMap())
	{
		const FRoleInfo* Row = reinterpret_cast<const FRoleInfo*>(Pair.Value);
		if (Row && Row->bSelectable && Row->ModelID != 0)
		{
			IDs.AddUnique(Row->ModelID);
		}
	}
	IDs.Sort();
	return IDs;
}

int32 UBaseGameInstance::GetNextSelectableRoleID(int32 AfterRoleID) const
{
	const TArray<int32> IDs = GetSelectableRoleIDs();
	if (IDs.Num() == 0)
	{
		return AfterRoleID;
	}

	const int32 Index = IDs.IndexOfByKey(AfterRoleID);
	return IDs.IsValidIndex(Index) ? IDs[(Index + 1) % IDs.Num()] : IDs[0];
}

FText UBaseGameInstance::GetRoleLockedReason(int32 RoleID) const
{
	FRoleInfo Info;
	if (!FindRoleInfo(RoleID, Info) || !Info.bSelectable)
		return NSLOCTEXT("Roles", "Unavailable", "此角色暂不可用");
	if (RoleID == StarterRoleID || (curSaveGameData && curSaveGameData->UnlockedRoleIDs.Contains(RoleID)))
		return FText::GetEmpty();

	switch (RoleID)
	{
	case 2:
		return curSaveGameData && curSaveGameData->FirstDayOrdersServed > 0 ? FText::GetEmpty()
			: NSLOCTEXT("Roles", "FirstGuest", "完成第一天的首次上菜后解锁");
	case 3:
		return curSaveGameData && (curSaveGameData->bServedDiscoveryDish || curSaveGameData->ShopGrowth.FirstResearchSale != INDEX_NONE)
			? FText::GetEmpty() : NSLOCTEXT("Roles", "ResearchDish", "完成「给客人端上一份自研菜」后解锁");
	case 4:
		return curSaveGameData && !curSaveGameData->ShopGrowth.FourStarDays.IsEmpty() ? FText::GetEmpty()
			: NSLOCTEXT("Roles", "FourStarDay", "正式营业后获得一次四星或更高评价");
	default:
		return NSLOCTEXT("Roles", "TaskUnlock", "完成对应任务后解锁");
	}
}

bool UBaseGameInstance::UnlockRole(int32 RoleID)
{
	FRoleInfo Info;
	if (!curSaveGameData || !FindRoleInfo(RoleID, Info) || !Info.bSelectable)
		return false;

	if (!curSaveGameData->UnlockedRoleIDs.Contains(RoleID))
	{
		curSaveGameData->UnlockedRoleIDs.Add(RoleID);
		SaveGameData();
	}
	return true;
}

bool UBaseGameInstance::TrySelectRole(int32 RoleID)
{
	if (!curSaveGameData || !GetRoleLockedReason(RoleID).IsEmpty())
		return false;

	SelectedRoleID = RoleID;
	playerInfo.ModelID = RoleID;
	curSaveGameData->SelectedRoleID = RoleID;
	curSaveGameData->UnlockedRoleIDs.AddUnique(RoleID);
	ApplyRoleToLocalPlayers();
	SaveGameData();
	return true;
}


void UBaseGameInstance::ApplyRoleToLocalPlayers()
{
	UWorld* World = GetWorld();
	if (!World || SelectedRoleID == 0)
	{
		return;
	}

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (PC && PC->IsLocalController())
		{
			if (AShootCharacter* Char = Cast<AShootCharacter>(PC->GetPawn()))
			{
				Char->ApplyRoleAppearance(SelectedRoleID);
			}
		}
	}
}

void UBaseGameInstance::NewGameData()
{
	InitializeNewGame(1);
}

void UBaseGameInstance::InitializeNewGame(int32 StartDay)
{
	{
		TGuardValue<bool> Initializing(bInitializingNewGame, true);
		curSaveGameData = NewObject<UMySaveGame>(this);
		// 玩家第一次新建游戏（不走存档）赠送的起始金币，数值来自 DemoGameInstance 蓝图类默认值。
		// 只在此处写入新存档；LoadGameData 读旧档时不会重复发放，营业收益通过 economySystem 在此基础上累加。
		curSaveGameData->Money = FMath::Max(0, NewGameStartingCoin);
		SelectedRoleID = StarterRoleID;
		playerInfo = CreateDefaultPlayerInfo();
		playerInfo.ModelID = SelectedRoleID;
		curSaveGameData->SelectedRoleID = SelectedRoleID;
		curSaveGameData->SeasonConfigProfile = SeasonConfigRowName;
		if (StartDay > 1 && businessSimulation && businessSimulation->TimeSystem)
		{
			auto* Clock = businessSimulation->TimeSystem.Get();
			Clock->SetPaused(false);
			Clock->Init();
			const int32 DaysPerMonth = FMath::Max(1, Clock->DaysPerMonth);
			const int32 MonthIndex = (StartDay - 1) / DaysPerMonth;
			curSaveGameData->BizYear = MonthIndex / 12 + 1;
			curSaveGameData->BizMonth = MonthIndex % 12 + 1;
			curSaveGameData->BizDay = (StartDay - 1) % DaysPerMonth + 1;
			curSaveGameData->bFirstServiceTutorialComplete = true;
			curSaveGameData->PhotoStory.Next = EPhotoScene::Li;
			curSaveGameData->PhotoStory.LastStoryDay = StartDay - 1;
		}
		curSaveGameData->SeasonDay = StartDay;
		UnlockedIngredientIDs.Reset();
		UnlockedRecipeIDs.Reset();
		DiscoveredItemKeys.Reset();
		WildPlantRegrowRemaining.Reset();
		ForestCapOffsets.Reset();
		FelledTreeKeys.Reset();
		ClearedRockKeys.Reset();
		WildPlantSnapshotTimes.Reset();

		if (economySystem) economySystem->Load();
		if (businessSimulation) businessSimulation->Load();
		if (seasonSystem) seasonSystem->ResetForNewGame(StartDay);
		if (businessSimulation) businessSimulation->RefreshStars();
		RestoreCurrentWorldWildPlants();
		RestoreCurrentWorldTrees();
	}
	SaveGameData();
}
void UBaseGameInstance::SaveGameData()
{
	if (bInitializingNewGame) return;

	if (ActiveWildHarvestTransactions > 0)
	{
		bWildHarvestSavePending = true;
		return;
	}

	if (curSaveGameData != nullptr)
	{
		// 先刷新已卸载区域的剩余时间，再抓取当前世界植株快照；不在每帧写存档。
		RefreshWildPlantRegrowSnapshots();
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<APlant> It(World); It; ++It)
			{
				if (It->UsesWildHarvest())
				{
					It->SaveWildHarvestState();
				}
			}
		}

		curSaveGameData->WildPlantRegrowRemaining = WildPlantRegrowRemaining;
		curSaveGameData->ForestCapOffsets = ForestCapOffsets;
		curSaveGameData->FelledTreeKeys = FelledTreeKeys;
		curSaveGameData->ClearedRockKeys = ClearedRockKeys;
		if (UWorld* World = GetWorld())
			for (TActorIterator<ATutorialTaskManager> It(World); It; ++It) It->CaptureTutorialState();

		// 保存到指定插槽（SlotName为文件名，UserIndex通常为0）
		if (!bUseTemporaryKitchenProgress)
		{
			if (!UGameplayStatics::SaveGameToSlot(curSaveGameData, ProgressSlot, 0))
			{
				UE_LOG(LogTemp, Error, TEXT("[Progress] Failed to write %s"), ProgressSlot);
			}
		}
	}
}

bool UBaseGameInstance::LoadGameData() {
	if (bUseTemporaryKitchenProgress)
	{
		// 兼容关卡及选角蓝图的重复读档请求；直接运行始终使用本次临时进度。
		if (!curSaveGameData) NewGameData();
		return curSaveGameData != nullptr;
	}
	// 从插槽加载存档
	UMySaveGame* LoadedData = Cast<UMySaveGame>(UGameplayStatics::LoadGameFromSlot(ProgressSlot, 0));
	if (!LoadedData)
	{
		if (const UWorld* World = GetWorld(); World && IsStartMenu(UWorld::RemovePIEPrefix(World->GetMapName())))
		{
			UDiscoveryToastWidget::ShowMessage(GetFirstLocalPlayerController(),
				NSLOCTEXT("Progress", "LoadFailed", "未能读档").ToString(),
				NSLOCTEXT("Progress", "LoadFailedBody", "没有可读取的存档。").ToString(),
				FLinearColor(0.82f, 0.48f, 0.13f));
		}
		return false;
	}
	curSaveGameData = LoadedData;
	WildPlantRegrowRemaining = LoadedData->WildPlantRegrowRemaining;
	ForestCapOffsets = LoadedData->ForestCapOffsets;
	FelledTreeKeys = LoadedData->FelledTreeKeys;
	ClearedRockKeys = LoadedData->ClearedRockKeys;
	WildPlantSnapshotTimes.Reset();
	const double Now = FPlatformTime::Seconds();
	for (TPair<FString, float>& Entry : WildPlantRegrowRemaining)
	{
		Entry.Value = FMath::IsFinite(Entry.Value) ? FMath::Max(0.f, Entry.Value) : 0.f;
		WildPlantSnapshotTimes.Add(Entry.Key, Now);
	}
	if (economySystem)
	{
		economySystem->Load();
	}
	if (businessSimulation)
	{
		businessSimulation->Load();
	}
	if (seasonSystem)
	{
		seasonSystem->Load();
	}
	if (businessSimulation)
	{
		businessSimulation->RefreshStars();
	}
	// 同步已解锁食材集合（跨存档持久化）
	UnlockedIngredientIDs.Reset();
	if (curSaveGameData)
	{
		for (int32 ID : curSaveGameData->UnlockedIngredients)
		{
			UnlockedIngredientIDs.Add(ID);
		}

		// 同步已解锁菜谱（研究炉成果跨存档保留）
		UnlockedRecipeIDs.Reset();
		for (int32 ID : curSaveGameData->UnlockedRecipes)
		{
			UnlockedRecipeIDs.Add(ID);
		}

		// 同步已发现物品（首次发现只触发一次，跨存档保留）
		DiscoveredItemKeys.Reset();
		for (const FName& Key : curSaveGameData->DiscoveredItemKeys)
		{
			DiscoveredItemKeys.AddUnique(Key);
		}

		FRoleInfo SavedRole;
		if (FindRoleInfo(curSaveGameData->SelectedRoleID, SavedRole) && SavedRole.bSelectable)
		{
			// Preserve the chosen character when upgrading a save from the old selection screen.
			SelectedRoleID = SavedRole.ModelID;
			curSaveGameData->UnlockedRoleIDs.AddUnique(SelectedRoleID);
		}
		else
		{
			SelectedRoleID = StarterRoleID;
		}
		playerInfo.ModelID = SelectedRoleID;
	}
	RestoreCurrentWorldWildPlants();
	RestoreCurrentWorldTrees();
	return true;
}

float UBaseGameInstance::GetWildPlantRegrowRemaining(const FString& Key) const
{
	const float* Remaining = WildPlantRegrowRemaining.Find(Key);
	if (!Remaining || !FMath::IsFinite(*Remaining) || *Remaining <= 0.f)
	{
		return 0.f;
	}
	const double* SnapshotTime = WildPlantSnapshotTimes.Find(Key);
	const double Elapsed = SnapshotTime ? FMath::Max(0.0, FPlatformTime::Seconds() - *SnapshotTime) : 0.0;
	return static_cast<float>(FMath::Max(0.0, static_cast<double>(*Remaining) - Elapsed));
}

void UBaseGameInstance::SetWildPlantRegrowRemaining(const FString& Key, float Remaining)
{
	WildPlantRegrowRemaining.FindOrAdd(Key) = FMath::IsFinite(Remaining) ? FMath::Max(0.f, Remaining) : 0.f;
	WildPlantSnapshotTimes.FindOrAdd(Key) = FPlatformTime::Seconds();
}

void UBaseGameInstance::BeginWildHarvestTransaction()
{
	++ActiveWildHarvestTransactions;
}

void UBaseGameInstance::EndWildHarvestTransaction()
{
	if (!ensure(ActiveWildHarvestTransactions > 0))
	{
		return;
	}
	--ActiveWildHarvestTransactions;
	if (ActiveWildHarvestTransactions == 0 && bWildHarvestSavePending)
	{
		bWildHarvestSavePending = false;
		SaveGameData(); // 仅兑现事务内已经请求的保存，不新增自动保存触发点。
	}
}

void UBaseGameInstance::RefreshWildPlantRegrowSnapshots()
{
	const double Now = FPlatformTime::Seconds();
	for (TPair<FString, float>& Entry : WildPlantRegrowRemaining)
	{
		Entry.Value = GetWildPlantRegrowRemaining(Entry.Key);
		WildPlantSnapshotTimes.FindOrAdd(Entry.Key) = Now;
	}
}

void UBaseGameInstance::RestoreCurrentWorldWildPlants()
{
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<APlant> It(World); It; ++It)
		{
			if (It->HasActorBegunPlay() && !It->IsActorBeingDestroyed() && It->UsesWildHarvest())
			{
				It->SetIngredientUnlocked(IsIngredientUnlocked(It->IngredientUnlockID));
				It->RestoreWildHarvestState();
			}
		}
	}
}

bool UBaseGameInstance::IsRockCleared(const FString& Key) const
{
	return ClearedRockKeys.Contains(Key);
}

bool UBaseGameInstance::RegisterClearedRock(const FString& Key)
{
	if (Key.IsEmpty() || ClearedRockKeys.Contains(Key)) return false;
	ClearedRockKeys.Add(Key);
	return true;
}

bool UBaseGameInstance::IsTreeFelled(const FString& Key) const
{
	return FelledTreeKeys.Contains(Key);
}

bool UBaseGameInstance::RegisterFelledTree(const FString& Key)
{
	if (Key.IsEmpty() || FelledTreeKeys.Contains(Key)) return false;
	FelledTreeKeys.Add(Key);
	return true;
}

void UBaseGameInstance::RestoreCurrentWorldTrees()
{
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AChoppableTree> It(World); It; ++It)
		{
			if (It->HasActorBegunPlay() && !It->IsActorBeingDestroyed()) It->RestoreTreeState();
		}
		for (TActorIterator<AClearableRock> It(World); It; ++It)
		{
			if (It->HasActorBegunPlay() && !It->IsActorBeingDestroyed()) It->RestoreRockState();
		}
		for (TActorIterator<AKitchenGladeRegion> It(World); It; ++It) It->RefreshDevelopmentProgress();
	}
}

bool UBaseGameInstance::IsItemDiscovered(FName ItemKey) const
{
	return !ItemKey.IsNone() && DiscoveredItemKeys.Contains(ItemKey);
}

bool UBaseGameInstance::MarkItemDiscovered(FName ItemKey, const FItemActorInfo& FallbackInfo, FDiscoveryInfo& OutInfo)
{
	if (ItemKey.IsNone() || DiscoveredItemKeys.Contains(ItemKey))
	{
		return false;
	}

	const FDiscoveryInfo* ConfigRow = DiscoveryTable
		? DiscoveryTable->FindRow<FDiscoveryInfo>(ItemKey, TEXT("Discovery"), false)
		: nullptr;

	OutInfo = FDiscoveryInfo();
	if (ConfigRow)
	{
		OutInfo = *ConfigRow;
		if (OutInfo.DisplayName.IsEmpty())
		{
			OutInfo.DisplayName = FallbackInfo.ItemDes;
		}
		if (!OutInfo.Icon)
		{
			OutInfo.Icon = FallbackInfo.Icon;
		}
	}
	else
	{
		OutInfo.DisplayName = FallbackInfo.ItemDes.IsEmpty() ? ItemKey.ToString() : FallbackInfo.ItemDes;
		OutInfo.Icon = FallbackInfo.Icon;
		OutInfo.RewardMoney = DefaultDiscoveryMoney;
		OutInfo.RewardReputation = DefaultDiscoveryReputation;
	}
	if (OutInfo.DisplayName.IsEmpty())
	{
		OutInfo.DisplayName = ItemKey.ToString();
	}
	if (ItemKey == FName(TEXT("10"))) OutInfo.Description = TEXT("果肉清甜，加热后香味更浓。");
	else if (ItemKey == FName(TEXT("11"))) OutInfo.Description = TEXT("菌盖柔软，掰开时有股浓浓的鲜香。");
	else if (OutInfo.Description.IsEmpty())
	{
		OutInfo.Description = FString::Printf(TEXT("在野外发现了新的食材：%s"), *OutInfo.DisplayName);
	}

	DiscoveredItemKeys.Add(ItemKey);
	if (curSaveGameData)
	{
		curSaveGameData->DiscoveredItemKeys.AddUnique(ItemKey);
		SaveGameData();
	}

	if (economySystem)
	{
		if (OutInfo.RewardMoney > 0)
		{
			economySystem->AddMoney(OutInfo.RewardMoney, EMoneySource::None);
		}
		if (OutInfo.RewardReputation > 0)
		{
			economySystem->AddReputation(OutInfo.RewardReputation);
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[Discovery] 首次发现 %s（%s），奖励 金币+%d 声誉+%d"),
		*ItemKey.ToString(), *OutInfo.DisplayName, OutInfo.RewardMoney, OutInfo.RewardReputation);

	OnItemDiscovered.Broadcast(OutInfo, ItemKey);
	return true;
}

bool UBaseGameInstance::IsIngredientUnlocked(int32 IngredientID) const
{
	if (IngredientID < 0)
	{
		return true; // ID<0 表示无需解锁，默认可交互
	}
	return UnlockedIngredientIDs.Contains(IngredientID);
}

void UBaseGameInstance::SetDirtyPlateFlow(bool bEnable)
{
	if (bUseDirtyPlateFlow == bEnable)
	{
		return;
	}
	bUseDirtyPlateFlow = bEnable;

	// 立即让在场的客人应用新值（已坐下的也即时切换；进行到一半的空碟流程保持不变）
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AGuestCharacter> It(World); It; ++It)
		{
			It->bUseDirtyPlateFlow = bEnable;
		}

		// 切换碟子模式：不收空碟 → 无限碟子；收空碟 → 有限（自动补满到总数）
		if (curLevelBP && curLevelBP->PlateSystem)
		{
			curLevelBP->PlateSystem->SetInfinite(!bEnable);
		}
	}

	OnDirtyPlateFlowChanged.Broadcast(bEnable);
}

int32 UBaseGameInstance::GetWarehouseStock(TSubclassOf<AItemActor> ItemClass) const
{
	int32 Total = 0;
	if (!ItemClass)
	{
		return 0;
	}
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AStorageWarehouse> It(World); It; ++It)
		{
			Total += It->GetStoredQuantity(ItemClass);
		}
	}
	return Total;
}

bool UBaseGameInstance::ConsumeWarehouseItem(TSubclassOf<AItemActor> ItemClass)
{
	if (!ItemClass)
	{
		return false;
	}
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AStorageWarehouse> It(World); It; ++It)
		{
			if (It->ConsumeOne(ItemClass))
			{
				return true;
			}
		}
	}
	return false;
}

void UBaseGameInstance::UnlockIngredients(const TArray<int32>& IngredientIDs)
{
	bool bAnyNew = false;
	for (int32 ID : IngredientIDs)
	{
		if (ID < 0)
		{
			continue;
		}
		if (!UnlockedIngredientIDs.Contains(ID))
		{
			UnlockedIngredientIDs.Add(ID);
			if (curSaveGameData)
			{
				curSaveGameData->UnlockedIngredients.AddUnique(ID);
			}
			bAnyNew = true;
		}
	}
	if (bAnyNew)
	{
		if (curSaveGameData)
		{
			SaveGameData();
		}
		OnIngredientsUnlocked.Broadcast(IngredientIDs);
	}
}

bool UBaseGameInstance::IsRecipeUnlocked(int32 FoodID) const
{
	if (FoodID < 0)
	{
		return true; // ID<0 表示无需解锁，默认可用
	}
	if (UnlockedRecipeIDs.Contains(FoodID))
	{
		return true;
	}
	// 菜品表里没勾“需要研究”的菜，开局就可用（旧数据缺这一列时也是这个行为）
	return foodSystem ? foodSystem->IsRecipeDefaultUnlocked(FoodID) : true;
}

FString UBaseGameInstance::GetRecipeLockReason(int32 FoodID) const
{
	if (!IsRecipeUnlocked(FoodID)) return TEXT("尚未研究出这道菜");
	const FMenuData Recipe = foodSystem ? foodSystem->GetMenuData(FoodID) : FMenuData();
	const UTimeSystem* TS = businessSimulation ? businessSimulation->TimeSystem.Get() : nullptr;
	if (TS && Recipe.UnlockDay > TS->GetBusinessDayNumber())
		return FString::Printf(TEXT("第 %d 天开放"), Recipe.UnlockDay);
	if (Recipe.MachineID == EconomyShopItemIDs::Juicer
		&& (!economySystem || !economySystem->GetOwnedItemCount(EconomyShopItemIDs::Juicer)))
		return TEXT("需要榨汁机");
	return FString();
}

void UBaseGameInstance::UnlockRecipes(const TArray<int32>& FoodIDs)
{
	TArray<int32> NewlyUnlocked;
	for (int32 FoodID : FoodIDs)
	{
		if (FoodID < 0)
		{
			continue;
		}
		if (!UnlockedRecipeIDs.Contains(FoodID))
		{
			UnlockedRecipeIDs.Add(FoodID);
			NewlyUnlocked.Add(FoodID);
			UE_LOG(LogTemp, Log, TEXT("[GameInstance] 解锁新菜谱：FoodID=%d"), FoodID);
		}
	}

	if (NewlyUnlocked.Num() > 0)
	{
		// 研究成果跨存档保留：否则读档后研究过的菜又变成没解锁
		if (curSaveGameData)
		{
			for (const int32 FoodID : NewlyUnlocked)
			{
				curSaveGameData->UnlockedRecipes.AddUnique(FoodID);
			}
			SaveGameData();
		}
		OnRecipesUnlocked.Broadcast(NewlyUnlocked);
	}
}

int32 UBaseGameInstance::GetSpawnerRemaining(const FGuid& SpawnerGuid) const
{
	if (!curSaveGameData)
	{
		return -1;
	}
	if (const int32* Found = curSaveGameData->SpawnerRemaining.Find(SpawnerGuid.ToString()))
	{
		return *Found;
	}
	return -1;
}

void UBaseGameInstance::SetSpawnerRemaining(const FGuid& SpawnerGuid, int32 Value)
{
	if (!curSaveGameData)
	{
		return;
	}
	curSaveGameData->SpawnerRemaining.FindOrAdd(SpawnerGuid.ToString()) = Value;
}
APlayerController* UBaseGameInstance::EnsureLocalPlayers(int32 DesiredCount)
{
	UWorld* World = GetWorld();
	if (!World || DesiredCount <= 0)
	{
		return nullptr;
	}

	APlayerController* LastCreated = nullptr;
	while (GetNumLocalPlayers() < DesiredCount)
	{
		FString Error;
		const int32 NextId = GetNumLocalPlayers();
		if (ULocalPlayer* NewLP = CreateLocalPlayer(NextId, Error, true))
		{
			LastCreated = NewLP->GetPlayerController(World);
			UE_LOG(LogTemp, Log, TEXT("[Coop] 已创建第 %d 个本地玩家"), NextId + 1);
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[Coop] CreateLocalPlayer(%d) 失败：%s"), NextId, *Error);
			break;
		}
	}

	// CreateLocalPlayer 只建控制器不生成 pawn：给无 pawn 的本地玩家按 PlayerStart 顺序轮流分配出生点
	AGameModeBase* GM = World->GetAuthGameMode();
	if (GM)
	{
		TArray<AActor*> Starts;
		UGameplayStatics::GetAllActorsOfClass(World, APlayerStart::StaticClass(), Starts);

		int32 StartIndex = 0;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* PC = It->Get();
			if (!PC || !PC->IsLocalPlayerController() || PC->GetPawn())
			{
				continue;
			}
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
			FTransform SpawnTF = Starts.Num() > 0 ? Starts[StartIndex % Starts.Num()]->GetActorTransform() : FTransform();
			if (Starts.Num() > 0)
			{
				++StartIndex;
			}
			if (APawn* NewPawn = World->SpawnActor<APawn>(GM->GetDefaultPawnClassForController(PC), SpawnTF, Params))
			{
				PC->Possess(NewPawn);
				UE_LOG(LogTemp, Log, TEXT("[Coop] 玩家 %s 已生成 pawn：%s"), *PC->GetName(), *NewPawn->GetName());
			}
		}
	}
	return LastCreated;
}

AShootAIPartnerController* UBaseGameInstance::SpawnAIPartner()
{
	if (AIPartner)
	{
		return AIPartner;
	}
	UWorld* World = GetWorld();
	FTransform SpawnTF = FTransform();
	TArray<AActor*> Starts;
	if (World)
	{
		UGameplayStatics::GetAllActorsOfClass(World, APlayerStart::StaticClass(), Starts);
	}
	if (Starts.Num() > 0)
	{
		SpawnTF = Starts[Starts.Num() - 1]->GetActorTransform();
	}
	return SpawnAIPartnerAt(SpawnTF, SpawnTF.GetLocation(), EAIPartnerMode::Forager);
}

AShootAIPartnerController* UBaseGameInstance::SpawnAIPartnerAt(const FTransform& SpawnTransform, const FVector& IdlePost, EAIPartnerMode InitialMode)
{
	if (AIPartner)
	{
		return AIPartner;
	}
	UWorld* World = GetWorld();
	AGameModeBase* GM = World ? World->GetAuthGameMode() : nullptr;
	if (!World || !GM)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Coop] SpawnAIPartner：世界/GameMode 未就绪"));
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	APawn* Pawn = World->SpawnActor<APawn>(GM->GetDefaultPawnClassForController(nullptr), SpawnTransform, Params);
	if (!Pawn)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Coop] SpawnAIPartner：pawn 生成失败"));
		return nullptr;
	}
	AShootAIPartnerController* Controller = World->SpawnActor<AShootAIPartnerController>();
	if (!Controller)
	{
		Pawn->Destroy();
		UE_LOG(LogTemp, Warning, TEXT("[Coop] SpawnAIPartner：控制器生成失败"));
		return nullptr;
	}

	// huanglily：锚点可能摆在导航网外（例如农田边），那样寻路永远失败、搭档只能钉在原地。
	// 生成时把出生点与驻守点一起投影到最近的导航面；连锚点附近都没有导航数据就退到玩家旁边。
	FVector FinalSpawn = SpawnTransform.GetLocation();
	FVector FinalIdlePost = IdlePost;
	if (UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World))
	{
		const FVector QueryExtent(1500.f, 1500.f, 3000.f);
		FNavLocation NavLoc;
		if (NavSys->ProjectPointToNavigation(FinalSpawn, NavLoc, QueryExtent))
		{
			FinalSpawn = NavLoc.Location + FVector(0.f, 0.f, Pawn->GetSimpleCollisionHalfHeight());
			// 驻守点也贴导航面，避免溜达/回位目标悬在空中取不到随机可达点
			FinalIdlePost = NavSys->ProjectPointToNavigation(IdlePost, NavLoc, QueryExtent)
				? NavLoc.Location : FinalSpawn;
		}
		else
		{
			const APlayerController* PC = World->GetFirstPlayerController();
			const APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;
			if (PlayerPawn
				&& NavSys->ProjectPointToNavigation(PlayerPawn->GetActorLocation() + FVector(150.f, 0.f, 0.f), NavLoc, QueryExtent))
			{
				FinalSpawn = NavLoc.Location + FVector(0.f, 0.f, Pawn->GetSimpleCollisionHalfHeight());
				FinalIdlePost = FinalSpawn;
				UE_LOG(LogTemp, Warning, TEXT("[Coop] AI 搭档锚点周边无导航数据，已改在玩家附近生成：%s"), *FinalSpawn.ToString());
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("[Coop] AI 搭档出生点不在导航网上，且找不到可用的替代点（搭档将无法移动）"));
			}
		}
		Pawn->SetActorLocation(FinalSpawn, false, nullptr, ETeleportType::TeleportPhysics);
	}

	Controller->Possess(Pawn);
	Controller->IdlePostLocation = FinalIdlePost;
	Controller->Mode = InitialMode;
	AIPartner = Controller;

	// huanglily：若配置了分屏，生成搭档后立刻为其创建第二个本地玩家视角
	if (bSplitScreenWithAIPartner)
	{
		EnablePartnerSplitScreen();
	}

	UE_LOG(LogTemp, Log, TEXT("[Coop] AI 搭档已生成：%s（计入双人数值缩放）"), *Pawn->GetName());
	return Controller;
}

void UBaseGameInstance::EnablePartnerSplitScreen()
{
	if (PartnerViewerLocalPlayer || !AIPartner)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 最多只需两个本地玩家；如果已经存在玩家 2（真正的本地双人），直接复用它
	if (GetNumLocalPlayers() < 2)
	{
		FString Error;
		PartnerViewerLocalPlayer = CreateLocalPlayer(1, Error, true);
		if (!PartnerViewerLocalPlayer)
		{
			UE_LOG(LogTemp, Warning, TEXT("[Coop] AI 搭档分屏：创建第二个本地玩家失败：%s"), *Error);
			return;
		}
	}
	else
	{
		PartnerViewerLocalPlayer = GetLocalPlayerByIndex(1);
	}

	PartnerViewerPC = PartnerViewerLocalPlayer ? PartnerViewerLocalPlayer->GetPlayerController(World) : nullptr;
	if (!PartnerViewerPC)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Coop] AI 搭档分屏：拿不到第二个本地玩家的 PlayerController"));
		return;
	}

	// 第二玩家不响应输入，也不自动把 possessed pawn 当镜头目标（避免 GameMode/RestartPlayer 覆盖视角）
	PartnerViewerPC->SetIgnoreMoveInput(true);
	PartnerViewerPC->SetIgnoreLookInput(true);
	PartnerViewerPC->bAutoManageActiveCameraTarget = false;

	// CreateLocalPlayer 可能给玩家 2 也生成了一个 pawn；不需要它，销毁即可
	if (APawn* ViewerPawn = PartnerViewerPC->GetPawn())
	{
		PartnerViewerPC->UnPossess();
		ViewerPawn->Destroy();
	}

	if (UGameViewportClient* GVC = GetGameViewportClient())
	{
		GVC->SetForceDisableSplitscreen(false);
		GVC->UpdateActiveSplitscreenType();
	}

	// huanglily：PC 初始化（BeginPlay/RestartPlayer）可能晚于我们的设置，等一帧再绑定视角，确保不被覆盖
	FTimerHandle Handle;
	FTimerDelegate Delegate;
	Delegate.BindWeakLambda(this, [this]()
	{
		if (PartnerViewerPC && AIPartner)
		{
			if (APawn* PartnerPawn = AIPartner->GetPawn())
			{
				PartnerViewerPC->SetViewTargetWithBlend(PartnerPawn, 0.0f);
				UE_LOG(LogTemp, Log, TEXT("[Coop] AI 搭档分屏：玩家 1 视角已锁定 %s"), *PartnerPawn->GetName());
			}
		}
	});
	World->GetTimerManager().SetTimer(Handle, Delegate, 0.2f, false);

	UE_LOG(LogTemp, Log, TEXT("[Coop] AI 搭档分屏已开启"));
}

void UBaseGameInstance::DisablePartnerSplitScreen()
{
	if (!PartnerViewerLocalPlayer)
	{
		return;
	}
	if (PartnerViewerPC)
	{
		if (APawn* ViewerPawn = PartnerViewerPC->GetPawn())
		{
			PartnerViewerPC->UnPossess();
			ViewerPawn->Destroy();
		}
	}
	RemoveLocalPlayer(PartnerViewerLocalPlayer);
	PartnerViewerLocalPlayer = nullptr;
	PartnerViewerPC = nullptr;
	UE_LOG(LogTemp, Log, TEXT("[Coop] AI 搭档分屏已关闭"));
}

void UBaseGameInstance::SetAIPartnerMode(EAIPartnerMode NewMode)
{
	if (!AIPartner)
	{
		SpawnAIPartner();
	}
	if (AIPartner)
	{
		AIPartner->SetPartnerMode(NewMode);
	}
}

void UBaseGameInstance::RemoveAIPartner()
{
	if (!AIPartner)
	{
		return;
	}
	// huanglily：先关掉分屏再销毁搭档，避免第二个本地玩家盯着空目标
	DisablePartnerSplitScreen();
	if (APawn* Pawn = AIPartner->GetPawn())
	{
		Pawn->Destroy();
	}
	AIPartner->Destroy();
	AIPartner = nullptr;
	UE_LOG(LogTemp, Log, TEXT("[Coop] AI 搭档已移除"));
}

/** 控制台命令：coop.AI [follow|forager|helper|off]，无参数时循环切换三种模式，单人测试时随时换搭档职责 */
static FAutoConsoleCommand CmdCoopAI(
	TEXT("coop.AI"),
	TEXT("AI 搭档：coop.AI follow|forager|helper|off；无参数循环切换"),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		UWorld* World = nullptr;
		if (GEngine)
		{
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				if (Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game)
				{
					World = Context.World();
					break;
				}
			}
		}
		UBaseGameInstance* GI = World ? Cast<UBaseGameInstance>(World->GetGameInstance()) : nullptr;
		if (!GI)
		{
			UE_LOG(LogTemp, Warning, TEXT("[Coop] coop.AI：找不到游戏实例"));
			return;
		}
		auto ModeName = [](EAIPartnerMode M) -> FString
		{
			switch (M)
			{
			case EAIPartnerMode::Follow: return TEXT("跟随");
			case EAIPartnerMode::Forager: return TEXT("外勤采集");
			case EAIPartnerMode::Helper: return TEXT("帮厨上菜");
			}
			return TEXT("?");
		};
		if (Args.Num() > 0)
		{
			const FString Arg = Args[0].ToLower();
			if (Arg == TEXT("off"))
			{
				GI->RemoveAIPartner();
				return;
			}
			EAIPartnerMode Mode = EAIPartnerMode::Forager;
			if (Arg == TEXT("follow")) Mode = EAIPartnerMode::Follow;
			else if (Arg == TEXT("helper")) Mode = EAIPartnerMode::Helper;
			GI->SetAIPartnerMode(Mode);
		}
		else
		{
			// 无参数：跟随 → 外勤 → 帮厨 → 移除 → 跟随
			if (!GI->HasAIPartner())
			{
				GI->SetAIPartnerMode(EAIPartnerMode::Follow);
			}
			else
			{
				const EAIPartnerMode Cur = GI->AIPartner->GetPartnerMode();
				if (Cur == EAIPartnerMode::Follow) GI->SetAIPartnerMode(EAIPartnerMode::Forager);
				else if (Cur == EAIPartnerMode::Forager) GI->SetAIPartnerMode(EAIPartnerMode::Helper);
				else GI->RemoveAIPartner();
			}
		}
		if (GI->HasAIPartner())
		{
			UE_LOG(LogTemp, Log, TEXT("[Coop] AI 搭档模式：%s"), *ModeName(GI->AIPartner->GetPartnerMode()));
		}
	}));
