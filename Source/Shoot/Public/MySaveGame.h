// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Game/StaffSystem.h"
#include "Game/SeasonSystem.h"
#include "Data/TutorialSaveData.h"
#include "Game/ShopGrowth.h"
#include "MySaveGame.generated.h"

/**
 * 
 */
UCLASS()
class SHOOT_API UMySaveGame : public USaveGame
{
	GENERATED_BODY()
	public:
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Basic")
	FString PlayerName;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Basic")
	int Money; // 玩家金钱
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Basic")
	int Reputation = 0; // 玩家声誉
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Basic")
	TMap<int,int> LevelMaxScore; // 关卡最高得分 <关卡,最大分数>
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Basic")
	TArray<int> Achievement;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Basic")
	TMap<int,int> PropMap; // 道具表 , <ID,数量>
	/** Ingredient units already paid for in the shop and not yet consumed by an order. */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Economy")
	TMap<int32, int32> PaidIngredientUnits;
	UPROPERTY(SaveGame)
	int32 JuicerMenuDay = 0;

	// —— 开罗式经营模拟（UBusinessSimulation）持久化字段 ——
	/** 游戏内日期（年 / 月 / 日） */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Business")
	int32 BizYear = 1;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Business")
	int32 BizMonth = 1;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Business")
	int32 BizDay = 1;

	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, SaveGame, Category = "Shoot|Business")
	int32 BizTodayIncome = 0;

	UPROPERTY()
	int32 BizTodaySales = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, SaveGame, Category = "Shoot|Business")
	int32 BizTodayExpense = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, SaveGame, Category = "Shoot|Business")
	int32 BizTodayInvestment = 0;

	UPROPERTY(SaveGame)
	int32 BizTodayHygieneReputationLoss = 0;

	UPROPERTY(SaveGame)
	int32 BizTodayHygieneCompensation = 0;

	UPROPERTY(SaveGame)
	bool bHasSeenDiningHygiene = false;

	/** 员工 / 居民名册（含属性与是否在职），替代"关卡制"后的核心经营资产 */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Business")
	TArray<FStaffMember> BizRoster;

	/** 已解锁的食材 ID 列表（关卡达成目标后解锁场景上预先放置的食材，如玉米田里的玉米）。跨存档持久化。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Ingredient")
	TArray<int32> UnlockedIngredients;

	/** 已解锁的菜谱（菜品 FoodID，由研究炉解锁）。跨存档持久化。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Recipe")
	TArray<int32> UnlockedRecipes;

	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Recipe")
	TArray<int32> DailyMenuFoodIDs;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Recipe")
	TArray<int32> TastedFoodIDs;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial")
	bool bFirstServiceTutorialComplete = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial")
	int32 FirstDayOrdersServed = 0;
	/** 只有实际依序完成的教学步骤才入档，不能从订单总数推断。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Tutorial")
	TArray<int32> FirstDayTutorialCompletedSteps;

	UPROPERTY(SaveGame)
	TMap<int32, FTutorialDaySave> TutorialDays;
	UPROPERTY(SaveGame)
	FTutorialWorldSave TutorialWorld;
	UPROPERTY(SaveGame)
	bool bDiscoveryLessonStarted = false;
	UPROPERTY(SaveGame)
	bool bServedDiscoveryDish = false;
	UPROPERTY(SaveGame)
	bool bSpareMealTipShown = false;
	UPROPERTY(SaveGame)
	bool bEveningOrchardTipShown = false;

	/** 食物箱剩余数量持久化：键 = 箱子 ActorGuid 字符串，值 = 剩余可生成数量。跨存档持久化。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Spawner")
	TMap<FString, int32> SpawnerRemaining;

	/** 野外植物冷却快照（秒）；0 表示可采，不计算游戏关闭期间的时间。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, SaveGame, Category = "Shoot|Plant")
	TMap<FString, float> WildPlantRegrowRemaining;

	/** 已发现过的物品键（DT 行名，如 "7"）：用于首次发现弹窗与奖励只触发一次。跨存档持久化。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Discovery")
	TArray<FName> DiscoveredItemKeys;

	/** 玩家选择的角色（DT_CharacterRoles 的 ModelID）；0 表示尚未选择 */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Role")
	int32 SelectedRoleID = 0;

	// —— 赛季（USeasonSystem）持久化字段：48 天三幕 + 幕检查点 ——
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season")
	int32 SeasonDay = 1;
	/** 空值是升级前的 48 天存档；新游戏记住所选赛季配置。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season")
	FName SeasonConfigProfile = NAME_None;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season")
	int32 SeasonAct = 1;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season")
	int32 SeasonMoneyEarned = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season")
	int32 SeasonLastGrade = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season")
	int32 SeasonPoorDays = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season")
	int32 SeasonLowRepDays = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season")
	int32 SeasonDebtDays = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season")
	bool bSeasonFailed = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season")
	bool bSeasonWon = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season")
	bool bSeasonEnded = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season")
	int32 SeasonEnding = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, SaveGame, Category = "Shoot|Season|Finance")
	TArray<FDailyFinancialRecord> SeasonDailyFinancialHistory;

	UPROPERTY()
	TMap<int32, int32> KitchenShiftBestStars;

	UPROPERTY(SaveGame)
	FShopGrowth ShopGrowth;

	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Checkpoint")
	bool bSeasonCheckpointValid = false;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Checkpoint")
	int32 CheckpointDay = 1;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Checkpoint")
	int32 CheckpointMoney = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Checkpoint")
	int32 CheckpointReputation = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Checkpoint")
	int32 CheckpointSeasonMoneyEarned = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Checkpoint")
	int32 CheckpointYear = 1;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Checkpoint")
	int32 CheckpointMonth = 1;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Checkpoint")
	int32 CheckpointDayOfMonth = 1;

	UMySaveGame();
};
