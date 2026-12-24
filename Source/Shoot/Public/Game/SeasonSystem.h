// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "UObject/NoExportTypes.h"
#include "Game/KitchenShift.h"
#include "SeasonSystem.generated.h"

class UEconomySystem;
class UBusinessSimulation;
struct FBusinessReport;

USTRUCT(BlueprintType)
struct FDailyFinancialRecord
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Finance")
	int32 Day = 1;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Finance")
	int32 Revenue = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Finance")
	int32 OperatingExpense = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Finance")
	int32 Investment = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Finance")
	int32 Cash = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Finance")
	int32 UnpaidBills = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Kitchen Shift")
	FKitchenShiftProgress KitchenShift;

	UPROPERTY() int32 Sales = 0;
	UPROPERTY() int32 SalesTarget = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Finance")
	int32 HygieneReputationLoss = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Finance")
	int32 HygieneCompensation = 0;
};

/** 日评级：由完成率 / 超时 / 平均等待 / 附加项加权得出（见 营业忙乱机制配置.md 18.3） */
UENUM(BlueprintType)
enum class ESeasonGrade : uint8
{
	Poor      UMETA(DisplayName = "D 差"),
	Fair      UMETA(DisplayName = "C 平"),
	Good      UMETA(DisplayName = "B 良"),
	Great     UMETA(DisplayName = "A 优"),
	Excellent UMETA(DisplayName = "S 极"),
};

/**
 * 赛季配置行（数据表 RowStruct = FSeasonConfigRow）。
 * 未配置 ConfigTable 时使用 USeasonSystem 内置默认值，调参不需要改代码。
 */
USTRUCT(BlueprintType)
struct FSeasonConfigRow : public FTableRowBase
{
	GENERATED_BODY()
public:
	/** 每幕天数；幕号 = (赛季日-1) / DaysPerAct + 1 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season", meta = (ClampMin = "1"))
	int32 DaysPerAct = 16;

	/** 新游戏起始声誉（避免开局 0 星） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season", meta = (ClampMin = "0"))
	int32 StartingReputation = 100;

	/** 1~5 星所需的声誉阈值（只由声誉决定，服务品质不再加星） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Stars")
	int32 Star1Rep = 200;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Stars")
	int32 Star2Rep = 600;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Stars")
	int32 Star3Rep = 1100;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Stars")
	int32 Star4Rep = 1600;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Stars")
	int32 Star5Rep = 2100;

	// ---- 日评级 ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Grade")
	int32 WeightCompletion = 40;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Grade")
	int32 WeightTimeout = 30;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Grade")
	int32 WeightWait = 20;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Grade")
	int32 WeightBonus = 10;
	/** 平均等待满分线（秒）；超过后线性扣分 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Grade")
	float AvgWaitTargetSeconds = 25.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Grade")
	int32 GradeS = 90;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Grade")
	int32 GradeA = 75;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Grade")
	int32 GradeB = 60;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season|Grade")
	int32 GradeC = 45;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnSeasonDailyGrade, ESeasonGrade, Grade, int32, Score, int32, Served, int32, Failed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnSeasonDayChanged, int32, SeasonDay, int32, Act);

/** Tracks daily restaurant results and progression. */
UCLASS(Blueprintable)
class SHOOT_API USeasonSystem : public UObject
{
	GENERATED_BODY()

public:
	/** 赛季配置表（RowStruct = FSeasonConfigRow）。为空则用 C++ 默认值 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season")
	UDataTable* ConfigTable = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season")
	FName ConfigRowName = TEXT("Default");

	/** 解析后的配置（Init 时确定） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shoot|Season")
	FSeasonConfigRow Config;

	// ---- 赛季状态（运行时只读） ----
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season") int32 SeasonDay = 1;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season") int32 Act = 1;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season") int32 SeasonMoneyEarned = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season") ESeasonGrade LastGrade = ESeasonGrade::Poor;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season") int32 LastGradeScore = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Finance")
	TArray<FDailyFinancialRecord> DailyFinancialHistory;

	void RecordDailyReport(const FBusinessReport& Report);

	// ---- 最近一次日结快照（日结卡用，当天数据在日结广播时写入） ----
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Last") int32 LastServed = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Last") int32 LastFailed = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Last") int32 LastTimeouts = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Last") int32 LastWildServed = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Last") float LastAvgWait = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Last") int32 LastDailyNet = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Last") int32 LastMoney = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Last") int32 LastReputation = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Last") int32 LastStars = 0;
	/** 一句改进提示（指出最拖分的项），日结卡直接显示 */
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Last") FString LastHint;

	// ---- 昨日快照（日结卡做“比昨日进步 / 持平 / 落后”对比） ----
	/** Previous results are available after two consecutive settlements. */
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Last") bool bHasPreviousDay = false;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Last") ESeasonGrade PreviousGrade = ESeasonGrade::Poor;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Last") int32 PreviousGradeScore = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Last") int32 PreviousDailyNet = 0;

	// ---- 当日统计（日结后清零） ----
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Today") int32 TodayServed = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Today") int32 TodayFailed = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Today") int32 TodayTimeouts = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Today") int32 TodayWildServed = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season|Today") float TodayWaitSum = 0.f;

	// ---- 事件 ----
	UPROPERTY(BlueprintAssignable, Category = "Shoot|Season")
	FOnSeasonDailyGrade OnDailyGrade;
	UPROPERTY(BlueprintAssignable, Category = "Shoot|Season")
	FOnSeasonDayChanged OnSeasonDayChanged;

	/** 初始化：解析配置、可选给新档补起始声誉 */
	UFUNCTION(BlueprintCallable, Category = "Shoot|Season")
	void Init(UEconomySystem* InEconomy, UBusinessSimulation* InBusiness);

	/** Reset daily records and progression for a new game. */
	UFUNCTION(BlueprintCallable, Category = "Shoot|Season")
	void ResetForNewGame(int32 StartDay = 1);

	/** 订单完成上报：等待秒数、是否野味单、结算价（计入赛季收入） */
	UFUNCTION(BlueprintCallable, Category = "Shoot|Season")
	void NotifyOrderServed(float WaitSeconds, bool bWildOrder, int32 OrderPrice);

	/** 订单超时失败上报 */
	UFUNCTION(BlueprintCallable, Category = "Shoot|Season")
	void NotifyOrderFailed();

	/** 排队超时（未接单就离场）上报：计入失败数，不重复扣声誉 */
	UFUNCTION(BlueprintCallable, Category = "Shoot|Season")
	void NotifyGuestQueueTimeout();

	/**
	 * Publish the daily rating and advance to the next business day.
	 * @param DailyNet    当日净收入（收入 - 支出）
	 * @param Cash        当前现金
	 * @param Reputation  当前声誉
	 * @param Stars       当前经营星级
	 */
	UFUNCTION(BlueprintCallable, Category = "Shoot|Season")
	void EvaluateDay(int32 DailyNet, int32 Cash, int32 Reputation, int32 Stars, int32 Investment = 0, bool bBusinessClosed = false);

	UPROPERTY(BlueprintReadOnly, Category = "Shoot|Season")
	int32 LastDailyInvestment = 0;

	/** 声誉对应的星级（只按阈值，不含服务加成） */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Shoot|Season")
	int32 GetStarsForReputation(int32 Reputation) const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Shoot|Season")
	FString GetGradeName(ESeasonGrade Grade) const;

	/** 当前星级（按实时声誉换算） */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Shoot|Season")
	int32 GetCurrentStars() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Shoot|Season")
	int32 GetMoney() const;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Shoot|Season")
	int32 GetReputation() const;

	/** Current business day, reputation and most recent grade. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Shoot|Season")
	FString GetSeasonProgressText() const;

	/** 写入 / 读取存档（由 GameInstance 在日结与读档时调用） */
	void Save();
	void Load();

private:
	/** Last* 快照是否来自一次真实日结（读档 / 重置后为 false，避免拿默认值做昨日对比） */
	bool bLastSnapshotValid = false;
	FName NewGameConfigRowName = NAME_None;
	UPROPERTY(Transient)
	TObjectPtr<UEconomySystem> Economy;

	UPROPERTY(Transient)
	TObjectPtr<UBusinessSimulation> Business;

	void ResetToday();
};
