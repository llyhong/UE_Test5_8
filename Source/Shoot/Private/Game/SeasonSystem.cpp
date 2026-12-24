// Fill out your copyright notice in the Description page of Project Settings.

#include "Game/SeasonSystem.h"
#include "Game/ShopGrowth.h"
#include "Game/EconomySystem.h"
#include "Game/BusinessSimulation.h"
#include "Game/BaseGameInstance.h"
#include "MySaveGame.h"
#include "Kismet/GameplayStatics.h"

void USeasonSystem::Init(UEconomySystem* InEconomy, UBusinessSimulation* InBusiness)
{
	Economy = InEconomy;
	NewGameConfigRowName = ConfigRowName;
	Business = InBusiness;

	Config = FSeasonConfigRow();
	if (ConfigTable)
	{
		if (const FSeasonConfigRow* Row = ConfigTable->FindRow<FSeasonConfigRow>(ConfigRowName, TEXT("SeasonSystem::Init")))
		{
			Config = *Row;
		}
	}

	// Init 时 GameInstance 尚未读档（curSaveGameData 由 BP 稍后 NewGame/Load 赋值），
	// 只有在磁盘上完全没有存档时才补起始声誉；否则读档会被顶回 100，相当于读档回血
	if (Economy && SeasonDay <= 1 && SeasonMoneyEarned <= 0
		&& !UGameplayStatics::DoesSaveGameExist(TEXT("SaveSlot_01"), 0))
	{
		const int32 Rep = Economy->GetReputation();
		if (Rep < Config.StartingReputation)
		{
			Economy->AddReputation(Config.StartingReputation - Rep);
		}
	}
}

void USeasonSystem::ResetForNewGame(int32 StartDay)
{
	ConfigRowName = NewGameConfigRowName.IsNone() ? ConfigRowName : NewGameConfigRowName;
	Config = FSeasonConfigRow();
	if (ConfigTable)
		if (const FSeasonConfigRow* Row = ConfigTable->FindRow<FSeasonConfigRow>(ConfigRowName, TEXT("NewSeason")))
			Config = *Row;
	SeasonDay = FMath::Max(1, StartDay);
	Act = FMath::Clamp((SeasonDay - 1) / FMath::Max(1, Config.DaysPerAct) + 1, 1, 3);
	SeasonMoneyEarned = 0;
	LastGrade = ESeasonGrade::Poor;
	LastGradeScore = 0;
	LastServed = 0;
	LastFailed = 0;
	LastTimeouts = 0;
	LastWildServed = 0;
	LastAvgWait = 0.f;
	LastDailyNet = 0;
	LastDailyInvestment = 0;
	LastMoney = 0;
	LastReputation = 0;
	LastStars = 0;
	LastHint.Reset();
	bHasPreviousDay = false;
	PreviousGrade = ESeasonGrade::Poor;
	PreviousGradeScore = 0;
	PreviousDailyNet = 0;
	bLastSnapshotValid = false;
	DailyFinancialHistory.Reset();
	ResetToday();

	if (Economy)
	{
		const int32 Rep = Economy->GetReputation();
		if (Rep < Config.StartingReputation)
		{
			Economy->AddReputation(Config.StartingReputation - Rep);
		}
		Economy->ClearUnpaidBills();
	}

	OnSeasonDayChanged.Broadcast(SeasonDay, Act);
}

void USeasonSystem::NotifyOrderServed(float WaitSeconds, bool bWildOrder, int32 OrderPrice)
{
	++TodayServed;
	TodayWaitSum += FMath::Max(0.f, WaitSeconds);
	SeasonMoneyEarned += FMath::Max(0, OrderPrice);
	if (bWildOrder)
	{
		++TodayWildServed;
	}
}

void USeasonSystem::NotifyOrderFailed()
{
	++TodayFailed;
	++TodayTimeouts;
}

void USeasonSystem::NotifyGuestQueueTimeout()
{
	++TodayFailed;
}

void USeasonSystem::ResetToday()
{
	TodayServed = 0;
	TodayFailed = 0;
	TodayTimeouts = 0;
	TodayWildServed = 0;
	TodayWaitSum = 0.f;
}

void USeasonSystem::RecordDailyReport(const FBusinessReport& Report)
{
	FDailyFinancialRecord Record;
	Record.Day = SeasonDay;
	Record.KitchenShift = Report.KitchenShift;
	Record.Sales = Report.Sales;
	Record.SalesTarget = Report.SalesTarget;
	Record.Revenue = Report.Income;
	Record.OperatingExpense = Report.Expense - Report.Investment;
	Record.Investment = Report.Investment;
	Record.Cash = Report.Money;
	Record.UnpaidBills = Economy ? Economy->GetUnpaidBills() : 0;
	Record.HygieneReputationLoss = Report.HygieneReputationLoss;
	Record.HygieneCompensation = Report.HygieneCompensation;

	DailyFinancialHistory.RemoveAll([this](const FDailyFinancialRecord& Existing)
	{
		return Existing.Day >= SeasonDay;
	});
	DailyFinancialHistory.Add(Record);
	if (DailyFinancialHistory.Num() > 7)
	{
		DailyFinancialHistory.RemoveAt(0, DailyFinancialHistory.Num() - 7);
	}
}

void USeasonSystem::EvaluateDay(int32 DailyNet, int32 Cash, int32 Reputation, int32 Stars, int32 Investment, bool bBusinessClosed)
{
	// 先把上一份日结存进 Previous*，供日结卡做“比昨日”对比；再覆盖 Last*
	bHasPreviousDay = bLastSnapshotValid;
	PreviousGrade = LastGrade;
	PreviousGradeScore = LastGradeScore;
	PreviousDailyNet = LastDailyNet;

	// ---- 日评级 ----
	const int32 Total = TodayServed + TodayFailed;
	const float Completion = Total > 0 ? static_cast<float>(TodayServed) / static_cast<float>(Total) : 0.f;
	const float AvgWait = TodayServed > 0 ? TodayWaitSum / static_cast<float>(TodayServed) : 0.f;
	const float WaitTarget = FMath::Max(1.f, Config.AvgWaitTargetSeconds);

	const float CompletionScore = Config.WeightCompletion * FMath::Clamp((Completion - 0.5f) / 0.45f, 0.f, 1.f);
	const float TimeoutScore = Config.WeightTimeout * FMath::Clamp(1.f - static_cast<float>(TodayTimeouts) / 3.f, 0.f, 1.f);
	const float WaitScore = Config.WeightWait * FMath::Clamp(2.f - AvgWait / WaitTarget, 0.f, 1.f);
	const float BonusScore = TodayWildServed > 0 ? static_cast<float>(Config.WeightBonus) : 0.f;

	LastGradeScore = Total > 0 ? FMath::RoundToInt(CompletionScore + TimeoutScore + WaitScore + BonusScore) : 0;
	if (LastGradeScore >= Config.GradeS)      LastGrade = ESeasonGrade::Excellent;
	else if (LastGradeScore >= Config.GradeA) LastGrade = ESeasonGrade::Great;
	else if (LastGradeScore >= Config.GradeB) LastGrade = ESeasonGrade::Good;
	else if (LastGradeScore >= Config.GradeC) LastGrade = ESeasonGrade::Fair;
	else                                      LastGrade = ESeasonGrade::Poor;

	// 日结快照：必须在 ResetToday / 广播之前写入，日结卡在 OnDailyGrade 里同步读取
	LastServed = TodayServed;
	LastFailed = TodayFailed;
	LastTimeouts = TodayTimeouts;
	LastWildServed = TodayWildServed;
	LastAvgWait = AvgWait;
	LastDailyNet = DailyNet;
	LastDailyInvestment = Investment;
	LastMoney = Cash;
	LastReputation = Reputation;
	LastStars = Stars;
	bLastSnapshotValid = true;
	LastHint = TEXT("今天没有营业记录");
	if (Total > 0)
	{
		if (LastGrade == ESeasonGrade::Excellent)
		{
			LastHint = TEXT("已是最高评级，保持住");
		}
		else
		{
			int32 NextThreshold = Config.GradeC;
			FString NextName = TEXT("C");
			if (LastGrade == ESeasonGrade::Fair) { NextThreshold = Config.GradeB; NextName = TEXT("B"); }
			else if (LastGrade == ESeasonGrade::Good) { NextThreshold = Config.GradeA; NextName = TEXT("A"); }
			else if (LastGrade == ESeasonGrade::Great) { NextThreshold = Config.GradeS; NextName = TEXT("S"); }

			// 取四项里丢分最多的一项给建议，玩家次日知道先改什么
			FString Tip = TEXT("提高完成率");
			float MaxMiss = Config.WeightCompletion - CompletionScore;
			if (Config.WeightTimeout - TimeoutScore > MaxMiss) { MaxMiss = Config.WeightTimeout - TimeoutScore; Tip = TEXT("减少超时"); }
			if (Config.WeightWait - WaitScore > MaxMiss) { MaxMiss = Config.WeightWait - WaitScore; Tip = TEXT("缩短平均等待"); }
			if (Config.WeightBonus - BonusScore > MaxMiss) { Tip = TEXT("用野味食材拿附加分"); }

			LastHint = FString::Printf(TEXT("再 +%d 分升 %s：%s"),
				FMath::Max(0, NextThreshold - LastGradeScore), *NextName, *Tip);
		}
	}

	if (bBusinessClosed)
	{
		if (UBaseGameInstance* GI = GetTypedOuter<UBaseGameInstance>())
			ShopGrowth::RecordClosing(*GI, ShopGrowth::DailyStars(LastGradeScore), TodayServed);
	}
	OnDailyGrade.Broadcast(LastGrade, LastGradeScore, TodayServed, TodayFailed);
	UE_LOG(LogTemp, Log, TEXT("[Season] 第 %d 天结算：评级 %s（%d 分，完成 %d / 失败 %d，平均等待 %.1fs，净收入 %d）"),
		SeasonDay, *GetGradeName(LastGrade), LastGradeScore, TodayServed, TodayFailed, AvgWait, DailyNet);

	if (Economy)
	{
		Economy->ClearUnpaidBills();
	}
	ResetToday();
	++SeasonDay;
	Act = FMath::Clamp((SeasonDay - 1) / FMath::Max(1, Config.DaysPerAct) + 1, 1, 3);
	OnSeasonDayChanged.Broadcast(SeasonDay, Act);
}

int32 USeasonSystem::GetStarsForReputation(int32 Reputation) const
{
	if (Reputation >= Config.Star5Rep) return 5;
	if (Reputation >= Config.Star4Rep) return 4;
	if (Reputation >= Config.Star3Rep) return 3;
	if (Reputation >= Config.Star2Rep) return 2;
	if (Reputation >= Config.Star1Rep) return 1;
	return 0;
}

FString USeasonSystem::GetGradeName(ESeasonGrade Grade) const
{
	switch (Grade)
	{
	case ESeasonGrade::Excellent: return TEXT("S");
	case ESeasonGrade::Great:     return TEXT("A");
	case ESeasonGrade::Good:      return TEXT("B");
	case ESeasonGrade::Fair:      return TEXT("C");
	default:                      return TEXT("D");
	}
}

int32 USeasonSystem::GetCurrentStars() const
{
	return GetStarsForReputation(GetReputation());
}

int32 USeasonSystem::GetMoney() const
{
	return Economy ? Economy->GetMoney() : 0;
}

int32 USeasonSystem::GetReputation() const
{
	return Economy ? Economy->GetReputation() : 0;
}

FString USeasonSystem::GetSeasonProgressText() const
{
	const int32 Rep = Economy ? Economy->GetReputation() : 0;
	return FString::Printf(TEXT("第 %d 天 · 声誉 %d · 昨日 %s"), SeasonDay, Rep, *GetGradeName(LastGrade));
}

void USeasonSystem::Save()
{
	UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetOuter());
	if (!GI || !GI->curSaveGameData)
	{
		return;
	}

	UMySaveGame* Data = GI->curSaveGameData;
	Data->SeasonConfigProfile = ConfigRowName;
	Data->SeasonDay = SeasonDay;
	Data->SeasonMoneyEarned = SeasonMoneyEarned;
	Data->SeasonLastGrade = static_cast<int32>(LastGrade);
	Data->SeasonDailyFinancialHistory = DailyFinancialHistory;
}

void USeasonSystem::Load()
{
	UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetOuter());
	if (!GI || !GI->curSaveGameData)
	{
		return;
	}

	const UMySaveGame* Data = GI->curSaveGameData;
	ConfigRowName = Data->SeasonConfigProfile.IsNone() ? FName(TEXT("Default")) : Data->SeasonConfigProfile;
	Config = FSeasonConfigRow();
	if (ConfigTable)
		if (const FSeasonConfigRow* Row = ConfigTable->FindRow<FSeasonConfigRow>(ConfigRowName, TEXT("LoadSeason")))
			Config = *Row;
	SeasonDay = FMath::Max(1, Data->SeasonDay);
	// Older saves can leave the day counter on the day already recorded at closing.
	if (!Data->SeasonDailyFinancialHistory.IsEmpty() && Data->SeasonDailyFinancialHistory.Last().Day == SeasonDay)
	{
		++SeasonDay;
		if (Business && Business->TimeSystem)
		{
			UTimeSystem* Clock = Business->TimeSystem;
			SeasonDay = FMath::Max(SeasonDay, Clock->GetBusinessDayNumber());
			const int32 DaysPerMonth = FMath::Max(1, Clock->DaysPerMonth);
			const int32 MonthIndex = (SeasonDay - 1) / DaysPerMonth;
			Clock->Year = MonthIndex / 12 + 1;
			Clock->Month = MonthIndex % 12 + 1;
			Clock->Day = (SeasonDay - 1) % DaysPerMonth + 1;
		}
	}
	Act = FMath::Clamp((SeasonDay - 1) / FMath::Max(1, Config.DaysPerAct) + 1, 1, 3);
	SeasonMoneyEarned = Data->SeasonMoneyEarned;
	LastGrade = static_cast<ESeasonGrade>(FMath::Clamp(Data->SeasonLastGrade, 0, 4));
	DailyFinancialHistory = Data->SeasonDailyFinancialHistory;
	if (DailyFinancialHistory.Num() > 7)
	{
		DailyFinancialHistory.RemoveAt(0, DailyFinancialHistory.Num() - 7);
	}
	bHasPreviousDay = false;
	PreviousGrade = ESeasonGrade::Poor;
	PreviousGradeScore = 0;
	PreviousDailyNet = 0;
	bLastSnapshotValid = false;
	ResetToday();
}
