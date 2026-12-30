#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Game/OrderSystem.h"
#include "Game/BusinessSimulation.h"
#include "Game/BusinessTime.h"
#include "Game/EconomySystem.h"
#include "Game/SeasonSystem.h"
#include "MySaveGame.h"
#include "Game/BaseGameInstance.h"
#include "Environment/PowerConnectionPoint.h"
#include "Dining/DiningHygieneManager.h"
#include "Dining/DiningMessActor.h"
#include "Game/TutorialTaskManager.h"
#include "Kismet/GameplayStatics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPrepDeadlineTest, "Shoot.Gameplay.PrepDeadlineNeverShrinks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPrepDeadlineTest::RunTest(const FString&)
{
	UOrderHandle* Order = NewObject<UOrderHandle>();
	Order->NormalWaitTime = 48.f;
	Order->LateServeGraceSeconds = 8.f;
	Order->SetPrepWindowGraceSeconds(8.f);
	const float Before = Order->GetOrderTimeout();
	TestEqual(TEXT("Prep adds eight seconds to a 56 second deadline"), Before, 64.f);
	Order->SetPrepWindowGraceSeconds(0.f);
	TestEqual(TEXT("Closing a prep window retains the granted deadline"), Order->GetOrderTimeout(), Before);
	Order->SetPrepWindowGraceSeconds(16.f);
	TestEqual(TEXT("A larger grace extends the deadline"), Order->GetOrderTimeout(), 72.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInvestmentLedgerTest, "Shoot.Gameplay.InvestmentIsNotOperatingLoss",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FInvestmentLedgerTest::RunTest(const FString&)
{
	UEconomySystem* Economy = NewObject<UEconomySystem>();
	UBusinessSimulation* Business = NewObject<UBusinessSimulation>();
	Business->Init(Economy);
	Economy->AddMoney(1000, EMoneySource::Debug);
	Economy->AddMoney(500, EMoneySource::OrderComplete);
	TestTrue(TEXT("Can buy equipment"), Economy->SpendMoney(700, EMoneySource::ShopPurchase));
	TestTrue(TEXT("Can pay maintenance"), Economy->SpendMoney(20, EMoneySource::Maintenance));
	const FBusinessReport Report = Business->GetTodayReport();
	TestEqual(TEXT("Cash flow includes equipment"), Report.Net, -220);
	TestEqual(TEXT("Operating profit excludes equipment"), Report.OperatingNet, 480);
	TestEqual(TEXT("Investment is visible"), Report.Investment, 700);
	USeasonSystem* Season = NewObject<USeasonSystem>();
	Season->SeasonDay = 8;
	Season->RecordDailyReport(Report);
	TestEqual(TEXT("First actual report creates one record"), Season->DailyFinancialHistory.Num(), 1);
	if (Season->DailyFinancialHistory.Num() == 1)
	{
		const FDailyFinancialRecord& Record = Season->DailyFinancialHistory[0];
		TestEqual(TEXT("History uses season day rather than report date"), Record.Day, 8);
		TestEqual(TEXT("History keeps actual revenue, not profit or cash"), Record.Revenue, 500);
		TestEqual(TEXT("History excludes equipment from operating expense"), Record.OperatingExpense, 20);
		TestEqual(TEXT("History keeps equipment investment separately"), Record.Investment, 700);
		TestEqual(TEXT("History keeps actual wallet balance"), Record.Cash, 780);
		TestEqual(TEXT("History without an economy has no unpaid bills"), Record.UnpaidBills, 0);
		TestEqual(TEXT("History reconstructs actual cash flow"),
			Record.Revenue - Record.OperatingExpense - Record.Investment, Report.Net);
	}
	Season->EvaluateDay(Report.OperatingNet, Report.Money, 600, 2, Report.Investment);
	TestEqual(TEXT("Rating uses operating profit"), Season->LastDailyNet, 480);
	Business->Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FManualPrepClockTest, "Shoot.Gameplay.PreparationDoesNotSpendBusinessTime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FManualPrepClockTest::RunTest(const FString&)
{
	UTimeSystem* Time = NewObject<UTimeSystem>();
	Time->bAutoOpenBusiness = false;
	Time->bPauseBeforeOpening = true;
	Time->DayStartHour = 8.f;
	Time->DayEndHour = 22.f;
	Time->OpenHour = 14.f;
	Time->CloseHour = 21.f;
	Time->RealSecondsPerDay = 140.f;
	Time->Init();
	Time->Tick(60.f);
	TestEqual(TEXT("Planning a menu does not advance time"), Time->DayProgress, 0.f);
	TestTrue(TEXT("Player can open the restaurant before the opening hour"), Time->OpenBusiness());
	TestEqual(TEXT("Opening sets the clock to OpenHour"), Time->GetCurrentHour(), 14.f);
	Time->Tick(10.f);
	TestEqual(TEXT("The clock advances from the opening hour"), Time->GetCurrentHour(), 15.f);
	TestTrue(TEXT("Opening an already-open restaurant succeeds"), Time->OpenBusiness());
	TestEqual(TEXT("A repeated request during service keeps the clock"), Time->GetCurrentHour(), 15.f);
	Time->CloseBusiness();
	TestTrue(TEXT("Player can reopen the restaurant"), Time->OpenBusiness());
	TestEqual(TEXT("Reopening resets the clock to OpenHour"), Time->GetCurrentHour(), 14.f);
	Time->Tick(10.f);
	TestEqual(TEXT("The clock advances from OpenHour again"), Time->GetCurrentHour(), 15.f);
	Time->Init();
	Time->bAutoOpenBusiness = true;
	Time->Tick(59.f);
	TestFalse(TEXT("Scheduled opening waits for OpenHour"), Time->IsBusinessOpen());
	Time->Tick(1.f);
	TestTrue(TEXT("Scheduled opening starts at OpenHour"), Time->IsBusinessOpen());
	Time->SetTickableTickType(ETickableTickType::Never);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShortCampaignTest, "Shoot.Gameplay.ShortCampaignAndLegacySave",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FShortCampaignTest::RunTest(const FString&)
{
	UDataTable* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/DT_SeasonConfig.DT_SeasonConfig"));
	if (!TestNotNull(TEXT("Season settings asset exists"), Table)) return false;
	UBaseGameInstance* GI = NewObject<UBaseGameInstance>();
	USeasonSystem* Season = NewObject<USeasonSystem>(GI);
	Season->ConfigTable = Table;
	Season->ConfigRowName = TEXT("ShortCampaign");
	Season->Init(nullptr, nullptr);
	TestEqual(TEXT("New game uses selected profile"), Season->ConfigRowName, FName(TEXT("ShortCampaign")));
	UMySaveGame* Legacy = NewObject<UMySaveGame>();
	GI->curSaveGameData = Legacy;
	Season->Load();
	TestEqual(TEXT("Legacy saves retain their grading profile"), Season->ConfigRowName, FName(TEXT("Default")));
	Season->ResetForNewGame();
	TestEqual(TEXT("New game restores the selected profile"), Season->ConfigRowName, FName(TEXT("ShortCampaign")));
	for (int32 Day = 1; Day <= 55; ++Day)
	{
		// Start with successful service, then run at a loss past both former campaign limits.
		const bool bProfitable = Day <= 5;
		if (bProfitable)
		{
			for (int32 Order = 0; Order < 8; ++Order) Season->NotifyOrderServed(20.f, false, 45);
		}
		Season->RecordDailyReport(FBusinessReport());
		Season->EvaluateDay(bProfitable ? 340 : -20, 0, bProfitable ? 5000 : 0, bProfitable ? 5 : 0);
		TestEqual(TEXT("Closing records the day just played"), Season->DailyFinancialHistory.Last().Day, Day);
		TestEqual(TEXT("Every settlement advances once"), Season->SeasonDay, Day + 1);
	}
	UMySaveGame* ShortSave = NewObject<UMySaveGame>();
	GI->curSaveGameData = ShortSave;
	Season->Save();
	TestEqual(TEXT("Save records the selected profile"), ShortSave->SeasonConfigProfile, FName(TEXT("ShortCampaign")));
	Season->Load();
	TestEqual(TEXT("Loading does not cap business days"), Season->SeasonDay, 56);
	ShortSave->SeasonDay = 55;
	Season->Load();
	TestEqual(TEXT("An old save on its last settled day resumes on the next day"), Season->SeasonDay, 56);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFirstDayGoalClockTest, "Shoot.Gameplay.FirstDayGoalEndsOnceAndResumesNormalDay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FFirstDayGoalClockTest::RunTest(const FString&)
{
	UBaseGameInstance* GI = NewObject<UBaseGameInstance>();
	UEconomySystem* Economy = NewObject<UEconomySystem>();
	UBusinessSimulation* Business = NewObject<UBusinessSimulation>(GI);
	GI->businessSimulation = Business;
	Business->DailyRentIncome = 100;
	Business->DailyMaintenance = 0;
	Business->Init(Economy);
	UTimeSystem* Time = Business->TimeSystem;
	Time->bAutoOpenBusiness = false;
	Time->bPauseBeforeOpening = true;
	Time->DayStartHour = Time->OpenHour = 8.f;
	Time->CloseHour = 21.f;
	Time->SetGoalDrivenBusiness(true);
	TestTrue(TEXT("Trial opens normally"), Time->OpenBusiness());
	Time->Tick(3600.f);
	TestEqual(TEXT("No time limit on the trial day"), Time->DayProgress, 0.f);
	TestEqual(TEXT("Trial remains day one"), Time->Day, 1);
	TestTrue(TEXT("Order goal can end the morning session"), Time->FinishBusinessDayEarly());
	TestTrue(TEXT("Trial enters settlement"), Time->IsEndOfDayReached());
	TestFalse(TEXT("Trial closes admissions"), Time->IsBusinessOpen());
	const int32 SettledMoney = Economy->GetMoney();
	TestEqual(TEXT("Daily income applied once"), SettledMoney, 100);
	TestFalse(TEXT("Repeated completion does not settle again"), Time->FinishBusinessDayEarly());
	TestFalse(TEXT("Cannot reopen a settled trial"), Time->OpenBusiness());
	Time->Tick(3600.f);
	TestEqual(TEXT("Settlement waits for confirmation"), Time->Day, 1);
	Time->BeginNextBusinessDay();
	Time->BeginNextBusinessDay();
	TestEqual(TEXT("Confirmation advances exactly once"), Time->Day, 2);
	TestFalse(TEXT("Normal day clears the trial clock flag"), Time->IsGoalDrivenBusiness());
	TestEqual(TEXT("Next day does not charge daily costs again"), Economy->GetMoney(), SettledMoney);
	TestTrue(TEXT("Normal day can open"), Time->OpenBusiness());
	Time->Tick(1.f);
	TestTrue(TEXT("Normal day clock advances"), Time->DayProgress > 0.f);
	Time->CloseBusiness();
	TestFalse(TEXT("Ordinary manual closing keeps the usual settlement time"), Time->IsEndOfDayReached());
	Business->Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDailyFinancialHistoryTest, "Shoot.Gameplay.DailyFinancialHistoryKeepsRealLastSevenDays",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDailyFinancialHistoryTest::RunTest(const FString&)
{
	USeasonSystem* Season = NewObject<USeasonSystem>();
	TestEqual(TEXT("A season starts with genuinely empty history"), Season->DailyFinancialHistory.Num(), 0);
	for (int32 Day = 1; Day <= 10; ++Day)
	{
		Season->SeasonDay = Day;
		FBusinessReport Report;
		Report.Day = 29;
		Report.Income = Day * 100;
		Report.Investment = Day * 5;
		Report.Expense = Day * 10 + Report.Investment;
		Report.Money = 5000 - Day * 17;
		Season->RecordDailyReport(Report);
		TestEqual(TEXT("Only reported days exist, capped at seven"), Season->DailyFinancialHistory.Num(), FMath::Min(Day, 7));
	}
	if (Season->DailyFinancialHistory.Num() == 7)
	{
		for (int32 Index = 0; Index < 7; ++Index)
		{
			const FDailyFinancialRecord& Record = Season->DailyFinancialHistory[Index];
			const int32 Day = Index + 4;
			TestEqual(TEXT("Oldest records are trimmed chronologically"), Record.Day, Day);
			TestEqual(TEXT("Historical revenue remains the reported value"), Record.Revenue, Day * 100);
			TestEqual(TEXT("Historical operating expense remains the reported value"), Record.OperatingExpense, Day * 10);
			TestEqual(TEXT("Historical investment remains the reported value"), Record.Investment, Day * 5);
			TestEqual(TEXT("Historical cash is not inferred from profit"), Record.Cash, 5000 - Day * 17);
		}
	}

	FBusinessReport Replacement;
	Replacement.Income = 123;
	Replacement.Expense = 70;
	Replacement.Investment = 40;
	Replacement.Money = 321;
	Season->RecordDailyReport(Replacement);
	TestEqual(TEXT("Same-day report replaces rather than duplicates"), Season->DailyFinancialHistory.Num(), 7);
	if (!Season->DailyFinancialHistory.IsEmpty())
	{
		TestEqual(TEXT("Same-day replacement keeps the season ordinal"), Season->DailyFinancialHistory.Last().Day, 10);
		TestEqual(TEXT("Same-day replacement uses new actual revenue"), Season->DailyFinancialHistory.Last().Revenue, 123);
	}
	Season->SeasonDay = 7;
	Season->RecordDailyReport(Replacement);
	TestEqual(TEXT("Replaying a day removes that day and all later reports"), Season->DailyFinancialHistory.Num(), 4);
	if (Season->DailyFinancialHistory.Num() == 4)
	{
		TestEqual(TEXT("Replay retains earlier reports"), Season->DailyFinancialHistory[0].Day, 4);
		TestEqual(TEXT("Replay appends only its actual report"), Season->DailyFinancialHistory.Last().Day, 7);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDailyFinancialHistorySaveTest, "Shoot.Gameplay.DailyFinancialHistoryMemorySaveAndLegacy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDailyFinancialHistorySaveTest::RunTest(const FString&)
{
	UBaseGameInstance* GI = NewObject<UBaseGameInstance>();
	USeasonSystem* Season = NewObject<USeasonSystem>(GI);
	for (const int32 Count : {0, 1, 7, 10})
	{
		GI->curSaveGameData = NewObject<UMySaveGame>();
		Season->ResetForNewGame();
		for (int32 Day = 1; Day <= Count; ++Day)
		{
			Season->SeasonDay = Day;
			FBusinessReport Report;
			Report.Income = Day * 101;
			Report.Expense = Day * 13;
			Report.Investment = Day * 3;
			Report.Money = 1000 + Day * 7;
			Season->RecordDailyReport(Report);
			Season->DailyFinancialHistory.Last().UnpaidBills = Day * 2;
		}
		Season->SeasonDay = Count + 1;
		const TArray<FDailyFinancialRecord> Expected = Season->DailyFinancialHistory;
		Season->Save();
		TestEqual(TEXT("Season Save copies actual history"), GI->curSaveGameData->SeasonDailyFinancialHistory.Num(), FMath::Min(Count, 7));
		TArray<uint8> Bytes;
		if (!TestTrue(TEXT("Financial history serializes without a disk slot"), UGameplayStatics::SaveGameToMemory(GI->curSaveGameData, Bytes))) return false;
		UMySaveGame* Loaded = Cast<UMySaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
		if (!TestNotNull(TEXT("Financial history deserializes from memory"), Loaded)) return false;
		GI->curSaveGameData = Loaded;
		Season->DailyFinancialHistory.Reset();
		Season->Load();
		TestEqual(TEXT("History count survives the memory round trip"), Season->DailyFinancialHistory.Num(), Expected.Num());
		TestEqual(TEXT("Season day survives the memory round trip"), Season->SeasonDay, Count + 1);
		for (int32 Index = 0; Index < FMath::Min(Expected.Num(), Season->DailyFinancialHistory.Num()); ++Index)
		{
			const FDailyFinancialRecord& Actual = Season->DailyFinancialHistory[Index];
			const FDailyFinancialRecord& Original = Expected[Index];
			TestEqual(TEXT("Saved day"), Actual.Day, Original.Day);
			TestEqual(TEXT("Saved revenue"), Actual.Revenue, Original.Revenue);
			TestEqual(TEXT("Saved operating expense"), Actual.OperatingExpense, Original.OperatingExpense);
			TestEqual(TEXT("Saved investment"), Actual.Investment, Original.Investment);
			TestEqual(TEXT("Saved cash"), Actual.Cash, Original.Cash);
			TestEqual(TEXT("Saved unpaid bills"), Actual.UnpaidBills, Original.UnpaidBills);
		}
	}

	UMySaveGame* Oversized = NewObject<UMySaveGame>();
	for (int32 Day = 1; Day <= 10; ++Day)
	{
		FDailyFinancialRecord Record;
		Record.Day = Day;
		Record.Revenue = Day * 100;
		Oversized->SeasonDailyFinancialHistory.Add(Record);
	}
	GI->curSaveGameData = Oversized;
	Season->Load();
	TestEqual(TEXT("Loading oversized history caps it to seven"), Season->DailyFinancialHistory.Num(), 7);
	if (Season->DailyFinancialHistory.Num() == 7)
	{
		TestEqual(TEXT("Load trims oldest rather than newest history"), Season->DailyFinancialHistory[0].Day, 4);
		TestEqual(TEXT("Load retains the last real day"), Season->DailyFinancialHistory.Last().Day, 10);
	}
	UMySaveGame* Legacy = NewObject<UMySaveGame>();
	Legacy->SeasonDay = 20;
	Legacy->SeasonMoneyEarned = 9999;
	Legacy->Money = 4321;
	GI->curSaveGameData = Legacy;
	Season->Load();
	TestEqual(TEXT("Legacy data does not fabricate revenue from accumulated money"), Season->DailyFinancialHistory.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDailyFinancialHistoryRetryTest, "Shoot.Gameplay.DailyFinancialHistoryNewGame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDailyFinancialHistoryRetryTest::RunTest(const FString&)
{
	UBaseGameInstance* GI = NewObject<UBaseGameInstance>();
	GI->curSaveGameData = NewObject<UMySaveGame>();
	USeasonSystem* Season = NewObject<USeasonSystem>(GI);
	for (int32 Day = 14; Day <= 20; ++Day)
	{
		Season->SeasonDay = Day;
		FBusinessReport Report;
		Report.Income = Day * 100;
		Season->RecordDailyReport(Report);
	}
	Season->ResetForNewGame();
	TestEqual(TEXT("New game clears all financial history"), Season->DailyFinancialHistory.Num(), 0);
	TestEqual(TEXT("New game restores day one"), Season->SeasonDay, 1);
	Season->Save();
	TestEqual(TEXT("Saving a new game clears the stored history"), GI->curSaveGameData->SeasonDailyFinancialHistory.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDailyFinancialSettlementTest, "Shoot.Gameplay.DailyFinancialHistoryCloseAndFallbackSettlement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDailyFinancialSettlementTest::RunTest(const FString&)
{
	UEconomySystem* Economy = NewObject<UEconomySystem>();
	UBusinessSimulation* Business = NewObject<UBusinessSimulation>();
	Business->Init(Economy);
	Business->TimeSystem->SetTickableTickType(ETickableTickType::Never);
	Business->TimeSystem->bAutoOpenBusiness = false;
	Business->TimeSystem->Year = 3;
	Business->TimeSystem->Month = 2;
	Business->TimeSystem->Day = 29;
	USeasonSystem* Season = NewObject<USeasonSystem>();
	Season->SeasonDay = 8;
	Season->Init(Economy, Business);
	Business->SeasonSystem = Season;
	Economy->AddReputation(600);
	Economy->AddMoney(1000, EMoneySource::Debug);
	Economy->AddMoney(500, EMoneySource::OrderComplete);
	TestTrue(TEXT("Equipment purchase succeeds"), Economy->SpendMoney(700, EMoneySource::ShopPurchase));
	TestTrue(TEXT("Operating purchase succeeds"), Economy->SpendMoney(20, EMoneySource::IngredientCost));
	Economy->AddUnpaidBill(75);
	Season->NotifyOrderServed(12.f, false, 500);
	Business->TimeSystem->OnBusinessDayEnded.Broadcast();
	TestEqual(TEXT("Closing records exactly one real day"), Season->DailyFinancialHistory.Num(), 1);
	if (Season->DailyFinancialHistory.Num() == 1)
	{
		const FDailyFinancialRecord& Record = Season->DailyFinancialHistory[0];
		TestEqual(TEXT("Close history uses the season ordinal"), Record.Day, 8);
		TestEqual(TEXT("Close revenue includes actual passive income"), Record.Revenue, 550);
		TestEqual(TEXT("Close expense includes paid operating costs only"), Record.OperatingExpense, 40);
		TestEqual(TEXT("Close keeps actual equipment investment"), Record.Investment, 700);
		TestEqual(TEXT("Close records the actual ending wallet"), Record.Cash, 810);
		TestEqual(TEXT("Close captures unpaid bills before evaluation consumes them"), Record.UnpaidBills, 75);
	}
	TestEqual(TEXT("Existing evaluation still consumes unpaid bills"), Economy->GetUnpaidBills(), 0);
	TestEqual(TEXT("Existing service snapshot remains unchanged"), Season->LastServed, 1);
	TestEqual(TEXT("Existing daily operating profit remains unchanged"), Season->LastDailyNet, 510);
	TestEqual(TEXT("Existing daily investment remains unchanged"), Season->LastDailyInvestment, 700);
	TestEqual(TEXT("Service statistics still reset after evaluation"), Season->TodayServed, 0);
	TestEqual(TEXT("Daily financial counters reset after evaluation"), Business->TodayIncome, 0);
	Business->TimeSystem->OnBusinessDayEnded.Broadcast();
	TestEqual(TEXT("Repeated close cannot duplicate history"), Season->DailyFinancialHistory.Num(), 1);
	TestEqual(TEXT("Repeated close cannot charge passive cash again"), Economy->GetMoney(), 810);
	Business->SkipNextDaySettlement();
	Business->TimeSystem->OnDayChanged.Broadcast(3, 2, 30);
	TestEqual(TEXT("Confirmation skips duplicate financial history"), Season->DailyFinancialHistory.Num(), 1);
	TestEqual(TEXT("Confirmation skips duplicate passive cash"), Economy->GetMoney(), 810);
	Business->TimeSystem->OnDayChanged.Broadcast(3, 3, 1);
	TestEqual(TEXT("Fallback OnDay also records real history"), Season->DailyFinancialHistory.Num(), 2);
	if (Season->DailyFinancialHistory.Num() == 2)
	{
		const FDailyFinancialRecord& Record = Season->DailyFinancialHistory[1];
		TestEqual(TEXT("Fallback uses season day rather than month day one"), Record.Day, 9);
		TestEqual(TEXT("Fallback revenue is only that day's actual income"), Record.Revenue, 50);
		TestEqual(TEXT("Fallback operating expense is only that day's paid maintenance"), Record.OperatingExpense, 20);
		TestEqual(TEXT("Fallback does not replay prior investment"), Record.Investment, 0);
		TestEqual(TEXT("Fallback ending cash is real"), Record.Cash, 840);
		TestEqual(TEXT("Consumed bills do not leak into next day's history"), Record.UnpaidBills, 0);
	}
	Business->Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDailyFinancialCountersSaveTest, "Shoot.Gameplay.DailyFinancialCountersSurviveMidDayMemoryLoad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDailyFinancialCountersSaveTest::RunTest(const FString&)
{
	UBaseGameInstance* GI = NewObject<UBaseGameInstance>();
	UEconomySystem* Economy = NewObject<UEconomySystem>();
	UBusinessSimulation* Business = NewObject<UBusinessSimulation>(GI);
	Business->Init(Economy);
	Business->TimeSystem->SetTickableTickType(ETickableTickType::Never);
	Business->TimeSystem->bAutoOpenBusiness = false;
	GI->curSaveGameData = NewObject<UMySaveGame>();
	Economy->AddMoney(1000, EMoneySource::Debug);
	Economy->AddMoney(500, EMoneySource::OrderComplete);
	TestTrue(TEXT("Mid-day investment succeeds"), Economy->SpendMoney(700, EMoneySource::ShopPurchase));
	TestTrue(TEXT("Mid-day operating cost succeeds"), Economy->SpendMoney(20, EMoneySource::Maintenance));
	TestEqual(TEXT("Revenue is mirrored into the current save during the money delegate"), GI->curSaveGameData->BizTodayIncome, 500);
	TestEqual(TEXT("All paid expenses are mirrored into the current save"), GI->curSaveGameData->BizTodayExpense, 720);
	TestEqual(TEXT("Investment is mirrored separately into the current save"), GI->curSaveGameData->BizTodayInvestment, 700);
	Economy->AddMoney(5, EMoneySource::Debug);
	Economy->AddMoney(-5, EMoneySource::Debug);
	TestEqual(TEXT("Debug changes are excluded from revenue"), GI->curSaveGameData->BizTodayIncome, 500);
	TestEqual(TEXT("Debug changes are excluded from expenses"), GI->curSaveGameData->BizTodayExpense, 720);

	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("Mid-day counters serialize without writing a slot"), UGameplayStatics::SaveGameToMemory(GI->curSaveGameData, Bytes)))
	{
		GI->curSaveGameData = nullptr;
		Business->Shutdown();
		return false;
	}
	UMySaveGame* Loaded = Cast<UMySaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!TestNotNull(TEXT("Mid-day counters deserialize from memory"), Loaded))
	{
		GI->curSaveGameData = nullptr;
		Business->Shutdown();
		return false;
	}
	GI->curSaveGameData = Loaded;
	Business->TodayIncome = Business->TodayExpense = Business->TodayInvestment = 0;
	Business->Load();
	const FBusinessReport Restored = Business->GetTodayReport();
	TestEqual(TEXT("Mid-day load restores actual revenue"), Restored.Income, 500);
	TestEqual(TEXT("Mid-day load restores paid expenses"), Restored.Expense, 720);
	TestEqual(TEXT("Mid-day load restores investment"), Restored.Investment, 700);
	TestEqual(TEXT("Mid-day load keeps correct cash flow"), Restored.Net, -220);
	TestEqual(TEXT("Mid-day load keeps correct operating profit"), Restored.OperatingNet, 480);
	Economy->AddMoney(25, EMoneySource::OrderComplete);
	TestTrue(TEXT("Post-load operating cost succeeds"), Economy->SpendMoney(5, EMoneySource::Maintenance));
	TestEqual(TEXT("Revenue continues from restored counters"), Loaded->BizTodayIncome, 525);
	TestEqual(TEXT("Expenses continue from restored counters"), Loaded->BizTodayExpense, 725);
	TestEqual(TEXT("Investment is not lost or duplicated after load"), Loaded->BizTodayInvestment, 700);
	GI->curSaveGameData = NewObject<UMySaveGame>();
	Business->Load();
	TestEqual(TEXT("Legacy save restores zero in-flight revenue"), Business->TodayIncome, 0);
	TestEqual(TEXT("Legacy save restores zero in-flight expenses"), Business->TodayExpense, 0);
	TestEqual(TEXT("Legacy save restores zero in-flight investment"), Business->TodayInvestment, 0);
	GI->curSaveGameData = nullptr;
	Business->Shutdown();
	return true;
}

#if WITH_EDITOR
#include "Editor.h"
#include "Environment/StylizedSkyBridge.h"
#include "Components/LightComponent.h"
#include "Components/TimelineComponent.h"
#include "Engine/PostProcessVolume.h"
#include "EngineUtils.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "UObject/Script.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"
#include "UI/PlateSupplyWidget.h"
#include "Components/UniformGridSlot.h"
#include "UI/CookingProgressWidget.h"
#include "UI/ResearchProgressWidget.h"
#include "Machine/ResearchStove.h"
#include "Components/WidgetComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "UI/KitchenFridgeWidget.h"
#include "Components/BackgroundBlur.h"
#include "Widgets/Layout/SSpacer.h"
#include "Machine/Microwave.h"
#include "Machine/CookingMachine.h"
#include "UI/SeatingLabelComponent.h"
#include "Game/BaseLevelBP.h"
#include "NPC/GuestCharacter.h"
#include "NPC/NPC.h"
#include "NPC/UpgradeNPC.h"
#include "Dialogue/DialogueComponent.h"
#include "UI/DialogueWidget.h"
#include "NPC/GuestManager.h"
#include "Animation/AnimSequence.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Materials/MaterialInterface.h"
#include "Components/SkeletalMeshComponent.h"
#include "Game/PlateSystem.h"
#include "NPC/ChairSeat.h"
#include "Components/ScrollBox.h"
#include "AssetCompilingManager.h"
#include "Item/FoodSpawner.h"
#include "Machine/StorageWarehouse.h"
#include "Machine/FridgeStock.h"
#include "Game/MenuShopping.h"
#include "Item/OutdoorBasket.h"
#include "Item/Plant.h"
#include "UI/RecipeBookWidget.h"
#include "Machine/GateCounter.h"
#include "Machine/CashRegister.h"
#include "UI/FieldCatalogWidget.h"
#include "UI/BusinessSignWidget.h"
#include "UI/DiscoveryToastWidget.h"
#include "UI/PlayerMenuWidget.h"
#include "UI/ShopScreenWidget.h"
#include "InputActionValue.h"
#include "UI/SeasonDailyCardWidget.h"
#include "UI/ShopGrowthWidget.h"
#include "UI/TutorialGuideWidget.h"
#include "Game/ShopGrowth.h"
#include "MySaveGame.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/GameViewportSubsystem.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CapsuleComponent.h"
#include "Components/Image.h"
#include "Components/HorizontalBox.h"
#include "Components/ProgressBar.h"
#include "Components/SphereComponent.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/OverlapInfo.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Misc/App.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "RenderingThread.h"
#include "Slate/SceneViewport.h"
#include "Slate/WidgetRenderer.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/SViewport.h"

namespace
{
	struct FIsolatedUiWorld
	{
		UWorld* World = nullptr;
		UBaseGameInstance* Instance = nullptr;
		UGameViewportClient* Client = nullptr;
		TArray<ULocalPlayer*> Players;
		TSharedPtr<SViewport> ViewportWidget;
		TSharedPtr<FSceneViewport> Viewport;
		TArray<TSharedPtr<SWidget>> PreviousFocus;

		FIsolatedUiWorld(FName WorldName = NAME_None)
		{
			for (int32 User = 0; User < 2; ++User)
			{
				PreviousFocus.Add(FSlateApplication::Get().GetUserFocusedWidget(User));
			}
			UWorld::InitializationValues Values;
			Values.AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false)
				.CreateAISystem(false).ShouldSimulatePhysics(false).CreateFXSystem(false).SetTransactional(false);
			UPackage* WorldPackage = WorldName.IsNone() ? nullptr
				: CreatePackage(*FString::Printf(TEXT("/Temp/%s"), *WorldName.ToString()));
			// 关卡名（GetCurrentLevelName）取自包名，因此包名保持 Kitchen_New 不变；
			// UWorld 对象名加序号，避免同一进程内连续创建 Kitchen_New 世界时复用包内旧 PersistentLevel。
			static int32 UniqueWorldIndex = 0;
			const FName UniqueWorldName = WorldName.IsNone() ? FName(TEXT("FinancialUiAutomation"))
				: FName(*FString::Printf(TEXT("%s_%d"), *WorldName.ToString(), ++UniqueWorldIndex));
			World = UWorld::CreateWorld(EWorldType::Game, false, UniqueWorldName,
				WorldPackage, true, ERHIFeatureLevel::Num, &Values);
			Instance = NewObject<UBaseGameInstance>(GEngine);
			Instance->AddToRoot();
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.OwningGameInstance = Instance;
			World->SetGameInstance(Instance);
			Context.SetCurrentWorld(World);
			Client = NewObject<UGameViewportClient>(GEngine);
			Client->AddToRoot();
			Context.GameViewport = Client;
			Client->Init(Context, Instance, false);
			ViewportWidget = SNew(SViewport);
			Viewport = Client->CreateViewport(ViewportWidget);
			Viewport->SetInitialSize(FIntPoint(1920, 1080));
			World->InitializeActorsForPlay(FURL());
		}

		APlayerController* AddPlayer()
		{
			ULocalPlayer* Player = NewObject<ULocalPlayer>(GEngine);
			Instance->AddLocalPlayer(Player, FPlatformUserId::CreateFromInternalId(Players.Num()));
			Players.Add(Player);
			APlayerController* Controller = World->SpawnActor<APlayerController>();
			Controller->SetPlayer(Player);
			return Controller;
		}

		~FIsolatedUiWorld()
		{
			for (TObjectIterator<UUserWidget> It; It; ++It)
			{
				if (!It->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) && It->GetWorld() == World)
				{
					It->RemoveFromParent();
					It->ReleaseSlateResources(true);
				}
			}
			for (ULocalPlayer* Player : Players)
			{
				Instance->RemoveLocalPlayer(Player);
			}
			Viewport->SetViewportClient(nullptr);
			Viewport.Reset();
			ViewportWidget.Reset();
			Client->DetachViewportClient();
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
			Instance->RemoveFromRoot();
			for (int32 User = 0; User < PreviousFocus.Num(); ++User)
			{
				if (PreviousFocus[User].IsValid())
				{
					FSlateApplication::Get().SetUserFocus(User, PreviousFocus[User], EFocusCause::SetDirectly);
				}
				else
				{
					FSlateApplication::Get().ClearUserFocus(User, EFocusCause::SetDirectly);
				}
			}
		}
	};

	template<typename T>
	T* FindTestWidget(UWorld* World, APlayerController* Player)
	{
		for (TObjectIterator<T> It; It; ++It)
		{
			if (!It->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)
				&& It->GetWorld() == World && It->GetOwningPlayer() == Player && It->IsInViewport())
			{
				return *It;
			}
		}
		return nullptr;
	}

	bool SaveTestWidget(UUserWidget* Widget, FVector2D Size, const TCHAR* Name, int32 Frames = 12)
	{
		FWidgetRenderer Renderer(false);
		UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(Size, TF_Bilinear, false);
		if (!Target) return false;
		Target->AddToRoot();
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Renderer.DrawWidget(Target, Widget->TakeWidget(), Size, 0.04f);
			if (UCookingProgressWidget* Timer = Cast<UCookingProgressWidget>(Widget))
			{
				Timer->NativeTick(Timer->GetCachedGeometry(), 0.04f);
			}
			else if (USeasonDailyCardWidget* Card = Cast<USeasonDailyCardWidget>(Widget))
			{
				Card->NativeTick(Card->GetCachedGeometry(), 0.04f);
			}
			else if (UTutorialGuideWidget* Guide = Cast<UTutorialGuideWidget>(Widget))
			{
				Guide->NativeTick(Guide->GetCachedGeometry(), 0.04f);
			}
			else if (UShopGrowthWidget* Book = Cast<UShopGrowthWidget>(Widget))
			{
				Book->TakeWidget()->Tick(Book->GetCachedGeometry(), FPlatformTime::Seconds(), 0.04f);
			}
			FlushRenderingCommands();
		}
		FImage Image;
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("Screenshots/WindowsEditor");
		IFileManager::Get().MakeDirectory(*Directory, true);
		const bool bSaved = FImageUtils::GetRenderTargetImage(Target, Image)
			&& FImageUtils::SaveImageByExtension(*(Directory / Name), Image);
		Target->RemoveFromRoot();
		return bSaved;
	}
}

#include "UI/OrderHUDWidget.h"
#include "Components/SizeBox.h"
#include "Data/TutorialSpotlight.h"

// Trigger the actual CommonUI button so its Blueprint binding chooses the action.
static bool ClickDialogueChoice(UDialogueWidget* Dialogue, const FText& Label)
{
	UUserWidget* Choice = nullptr;
	Dialogue->WidgetTree->ForEachWidget([&](UWidget* Widget)
	{
		auto* Button = Cast<UUserWidget>(Widget);
		if (!Button || !Button->FindFunction(TEXT("HandleButtonClicked"))) return;
		Button->WidgetTree->ForEachWidget([&](UWidget* Child)
		{
			const auto* Caption = Cast<UTextBlock>(Child);
			if (Caption && Caption->GetText().EqualTo(Label)) Choice = Button;
		});
	});
	if (!Choice) return false;
	const auto* Clicked = FindFProperty<FMulticastDelegateProperty>(Choice->GetClass(), TEXT("OnButtonBaseClicked"));
	if (!Clicked) return false;
	const auto* Event = Clicked->GetMulticastDelegate(Clicked->ContainerPtrToValuePtr<void>(Choice));
	if (!Event || !Event->IsBound()) return false;
	Event->ProcessDelegate<UObject>(&Choice);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNPCInteractionTest, "Shoot.Gameplay.NPCInteraction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNPCInteractionTest::RunTest(const FString&)
{
	FIsolatedUiWorld Fixture(TEXT("Kitchen_New"));
	APlayerController* PC = Fixture.AddPlayer();
	auto* PlayerClass = LoadClass<AShootCharacter>(nullptr, TEXT("/Game/_Demo/Blueprints/Character/BP_RobotCharacter.BP_RobotCharacter_C"));
	auto* ShopClass = LoadClass<ANPC>(nullptr, TEXT("/Game/_Demo/Blueprints/NPC/BP_Shopkeeper.BP_Shopkeeper_C"));
	auto* UpgradeClass = LoadClass<AUpgradeNPC>(nullptr, TEXT("/Game/_Demo/Blueprints/NPC/BP_UpgradeNPC.BP_UpgradeNPC_C"));
	if (!PlayerClass || !ShopClass || !UpgradeClass) return false;
	auto* Player = Fixture.World->SpawnActor<AShootCharacter>(PlayerClass);
	auto* Shop = Fixture.World->SpawnActor<ANPC>(ShopClass, FVector(500,0,0), FRotator::ZeroRotator);
	auto* Upgrade = Fixture.World->SpawnActor<AUpgradeNPC>(UpgradeClass, FVector(-500,0,0), FRotator::ZeroRotator);
	if (!Player || !Shop || !Upgrade) return false;
	PC->Possess(Player);
	TestNotNull(TEXT("Configured shop model"), Shop->GetMesh()->GetSkeletalMeshAsset());
	TestTrue(TEXT("Existing upgrade blueprint inherits upgrade row"), Upgrade->GetNPCProfile().NPCType == ENPCType::Upgrade);
	Fixture.Instance->curSaveGameData = nullptr;
	TestFalse(TEXT("No empty growth page without a save"), Upgrade->OpenNPCPage(Player));
	Fixture.Instance->curSaveGameData = NewObject<UMySaveGame>(Fixture.Instance);
	Upgrade->UpgradeOptions.AddDefaulted();
	const auto Data = IDialogueProvider::Execute_RequestDialogueData(Upgrade, Player);
	TestTrue(TEXT("Upgrade action survives"), Data.Buttons.ContainsByPredicate([](const FDialogueButton& B){return B.ButtonID == 1;}));
	TestTrue(TEXT("Upgrade has page action"), Data.Buttons.ContainsByPredicate([](const FDialogueButton& B){return B.ButtonID == DIALOGUE_OPEN_PAGE_BUTTON_ID;}));

	TestEqual(TEXT("Shopkeeper prompt"), Shop->DialogueComponent->GetInteractionLabel(), FString(TEXT("开始对话")));
	const auto ShopData = IDialogueProvider::Execute_RequestDialogueData(Shop, Player);
	TestEqual(TEXT("Shopkeeper greeting"), ShopData.Body.ToString(), FString(TEXT("你要买什么呀？")));
	if (!TestEqual(TEXT("Two shopkeeper choices"), ShopData.Buttons.Num(), 2)) return false;
	TestEqual(TEXT("Shop action"), ShopData.Buttons[0].Label.ToString(), FString(TEXT("商城")));
	TestEqual(TEXT("Exit action"), ShopData.Buttons[1].Label.ToString(), FString(TEXT("退出")));
	Shop->DialogueComponent->StartDialogue(Player);
	auto* ShopDialog = FindTestWidget<UDialogueWidget>(Fixture.World, PC);
	if (!TestNotNull(TEXT("Shopkeeper greets player"), ShopDialog)) return false;
	TestTrue(TEXT("Dialogue activates when shown"), ShopDialog->IsActivated());
	TestFalse(TEXT("No shop until selected"), UPlayerMenuWidget::IsOpenForPlayer(PC));
	SaveTestWidget(ShopDialog, FVector2D(1600, 900), TEXT("ShopkeeperDialogue.png"));
	if (!TestTrue(TEXT("Click exit button"), ClickDialogueChoice(ShopDialog, ShopData.Buttons[1].Label))) return false;
	TestFalse(TEXT("Exit closes dialogue"), Shop->DialogueComponent->IsDialogueOpen());
	TestFalse(TEXT("Closed dialogue deactivates"), ShopDialog->IsActivated());
	TestFalse(TEXT("Exit leaves player in game"), PC->bShowMouseCursor || UPlayerMenuWidget::IsOpenForPlayer(PC));
	Shop->DialogueComponent->StartDialogue(Player);
	ShopDialog = FindTestWidget<UDialogueWidget>(Fixture.World, PC);
	if (!TestNotNull(TEXT("Talk to shopkeeper again"), ShopDialog)) return false;
	if (!TestTrue(TEXT("Click shop button"), ClickDialogueChoice(ShopDialog, ShopData.Buttons[0].Label))) return false;
	TestFalse(TEXT("Shop replaces dialogue"), Shop->DialogueComponent->IsDialogueOpen());
	TestTrue(TEXT("Menu owns input"), PC->bShowMouseCursor && UPlayerMenuWidget::IsOpenForPlayer(PC));
	auto* Menu = FindTestWidget<UPlayerMenuWidget>(Fixture.World, PC);
	if (!TestNotNull(TEXT("Player menu visible"), Menu)) return false;
	TestTrue(TEXT("Open menu is activated"), Menu->IsActivated());
	TestEqual(TEXT("Shopkeeper opens shop"), Menu->GetCurrentTab(), static_cast<int32>(EPlayerMenuTab::Shop));
	auto* ShopPanel = FindTestWidget<UShopScreenWidget>(Fixture.World, PC);
	if (!TestNotNull(TEXT("Shop panel is on screen"), ShopPanel)) return false;
	TestTrue(TEXT("Shop content visible"), ShopPanel->IsVisible());
	TestTrue(TEXT("Visible shop page is activated"), ShopPanel->IsActivated());
	auto* Growth = UShopGrowthWidget::FindForPlayer(PC);
	if (!TestNotNull(TEXT("Growth page is available"), Growth)) return false;
	TestFalse(TEXT("Hidden growth page is inactive"), Growth->IsActivated());
	UPlayerMenuWidget::OpenForPlayer(PC, Player, static_cast<int32>(EPlayerMenuTab::Growth));
	TestTrue(TEXT("Growth page activates on tab switch"), Growth->IsActivated());
	TestFalse(TEXT("Shop page deactivates on tab switch"), ShopPanel->IsActivated());
	UPlayerMenuWidget::OpenForPlayer(PC, Player, static_cast<int32>(EPlayerMenuTab::Shop));
	TestFalse(TEXT("Growth page deactivates on tab switch"), Growth->IsActivated());
	TestTrue(TEXT("Shop page reactivates on tab switch"), ShopPanel->IsActivated());
	SaveTestWidget(ShopPanel, FVector2D(1600, 900), TEXT("ShopkeeperStore.png"));
	TestTrue(TEXT("Opening the same page twice keeps it open"), Shop->OpenNPCPage(Player));
	UPlayerMenuWidget::CloseForPlayer(PC);
	TestFalse(TEXT("Closing deactivates the menu"), Menu->IsActivated());
	TestFalse(TEXT("Closing deactivates the current page"), ShopPanel->IsActivated());
	TestFalse(TEXT("Closing restores game cursor"), PC->bShowMouseCursor);

	Upgrade->DialogueComponent->StartDialogue(Player);
	auto* Dialog = FindTestWidget<UDialogueWidget>(Fixture.World, PC);
	if (!TestNotNull(TEXT("Upgrade still uses dialogue"), Dialog)) return false;
	const auto* GrowthButton = Data.Buttons.FindByPredicate([](const FDialogueButton& B) { return B.ButtonID == DIALOGUE_OPEN_PAGE_BUTTON_ID; });
	if (!GrowthButton || !TestTrue(TEXT("Click growth button"), ClickDialogueChoice(Dialog, GrowthButton->Label))) return false;
	TestTrue(TEXT("Switch to growth"), UShopGrowthWidget::IsOpenForPlayer(PC));
	UPlayerMenuWidget::CloseForPlayer(PC);

	auto* Table = NewObject<UDataTable>();
	Table->RowStruct = FNPCProfileRow::StaticStruct();
	FNPCProfileRow Custom = Shop->GetNPCProfile();
	Custom.InteractionMode = ENPCInteractionMode::Direct;
	Custom.PageMode = ENPCPageMode::Specific;
	Custom.Page = EPlayerMenuTab::Recipes;
	Table->AddRow(TEXT("Reader"), Custom);
	Custom.PageMode = ENPCPageMode::None;
	Table->AddRow(TEXT("NoPage"), Custom);
	Shop->NPCProfile.DataTable = Table;
	Shop->NPCProfile.RowName = TEXT("Reader");
	Shop->DialogueComponent->StartDialogue(Player);
	Menu = FindTestWidget<UPlayerMenuWidget>(Fixture.World, PC);
	if (!TestNotNull(TEXT("Custom menu visible"), Menu)) return false;
	TestEqual(TEXT("Recipe tab active"), Menu->GetCurrentTab(), static_cast<int32>(EPlayerMenuTab::Recipes));
	UPlayerMenuWidget::CloseForPlayer(PC);
	Shop->NPCProfile.RowName = TEXT("NoPage");
	TestEqual(TEXT("Only cancel remains"), IDialogueProvider::Execute_RequestDialogueData(Shop, Player).Buttons.Num(), 1);
	TestFalse(TEXT("Disabled page cannot open"), Shop->OpenNPCPage(Player));
	Shop->DialogueComponent->StartDialogue(Player);
	TestTrue(TEXT("No page falls back to dialogue"), Shop->DialogueComponent->IsDialogueOpen());
	Shop->DialogueComponent->CloseDialogue();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShopkeeperCameraTest, "Shoot.Gameplay.ShopkeeperCamera",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FShopkeeperCameraTest::RunTest(const FString&)
{
	FIsolatedUiWorld Fixture(TEXT("Kitchen_New"));
	auto* PC = Fixture.AddPlayer();
	auto* PlayerClass = LoadClass<AShootCharacter>(nullptr, TEXT("/Game/_Demo/Blueprints/Character/BP_RobotCharacter.BP_RobotCharacter_C"));
	if (!TestNotNull(TEXT("Concrete player blueprint"), PlayerClass)) return false;
	auto* Player = Fixture.World->SpawnActor<AShootCharacter>(PlayerClass);
	auto* Shop = Fixture.World->SpawnActor<ANPC>(FVector(75, 0, 0), FRotator(0, 180, 0));
	auto* OriginalView = Fixture.World->SpawnActor<ACameraActor>();
	if (!PC || !PC->PlayerCameraManager || !Player || !Shop || !OriginalView) return false;
	PC->Possess(Player);
	PC->SetViewTarget(OriginalView);
	PC->PlayerCameraManager->UpdateCamera(0.f);
	const FVector Start = PC->PlayerCameraManager->GetCameraLocation();

	auto* Profiles = NewObject<UDataTable>();
	Profiles->RowStruct = FNPCProfileRow::StaticStruct();
	FNPCProfileRow Profile;
	Profile.NPCType = ENPCType::Shopkeeper;
	Profiles->AddRow(TEXT("Shopkeeper"), Profile);
	Shop->NPCProfile.DataTable = Profiles;
	Shop->NPCProfile.RowName = TEXT("Shopkeeper");
	Shop->DialogueComponent->StartDialogue(Player);
	if (!TestTrue(TEXT("Merchant interaction opens the shop directly"), UPlayerMenuWidget::IsOpenForPlayer(PC))) return false;
	TestFalse(TEXT("No dialogue inserted before the shop"), Shop->DialogueComponent->IsDialogueOpen());
	AActor* Shot = PC->GetViewTarget();
	if (!TestTrue(TEXT("Merchant supplies a temporary camera"), Shot != OriginalView && Cast<ACameraActor>(Shot))) return false;
	PC->PlayerCameraManager->UpdateCamera(.16f);
	const FVector Mid = PC->PlayerCameraManager->GetCameraLocation();
	TestFalse(TEXT("Camera has moved by halfway"), Mid.Equals(Start, 1.f));
	TestFalse(TEXT("Camera has not cut straight to the final view"), Mid.Equals(Shot->GetActorLocation(), 1.f));
	PC->PlayerCameraManager->UpdateCamera(.2f);
	TestTrue(TEXT("Camera settles at the merchant shot"), PC->PlayerCameraManager->GetCameraLocation().Equals(Shot->GetActorLocation(), 1.f));
	Shop->OpenNPCPage(Player);
	TestTrue(TEXT("Opening the same shop does not restart the move"), PC->GetViewTarget() == Shot);

	UPlayerMenuWidget::OpenForPlayer(PC, Player, static_cast<int32>(EPlayerMenuTab::Roles));
	TestTrue(TEXT("Other tabs return to the prior view"), PC->GetViewTarget() == OriginalView);
	PC->PlayerCameraManager->UpdateCamera(.4f);
	UPlayerMenuWidget::OpenForPlayer(PC, Player, static_cast<int32>(EPlayerMenuTab::Shop));
	TestTrue(TEXT("The merchant shot returns on the shop tab"), PC->GetViewTarget() != OriginalView);
	UPlayerMenuWidget::CloseForPlayer(PC);
	TestTrue(TEXT("Closing during the move restores the prior view"), PC->GetViewTarget() == OriginalView);
	PC->PlayerCameraManager->UpdateCamera(.4f);
	UPlayerMenuWidget::ToggleForPlayer(PC, Player, static_cast<int32>(EPlayerMenuTab::Shop));
	TestTrue(TEXT("Opening the generic menu leaves the gameplay camera alone"), PC->GetViewTarget() == OriginalView);
	UPlayerMenuWidget::CloseForPlayer(PC);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTutorialSpotlightTest, "Shoot.Gameplay.TutorialSpotlight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTutorialSpotlightTest::RunTest(const FString&)
{
	auto* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Tutorial/DT_TutorialSpotlights"));
	if (!TestNotNull(TEXT("Guide table loads"), Table)) return false;
	const auto* Row = Table->FindRow<FTutorialSpotlight>(TEXT("MenuSign"), TEXT("Test"));
	if (!TestNotNull(TEXT("MenuSign is a spotlight row"), Row)) return false;
	FTutorialSpotlight Settings = *Row;
	Settings.ComponentName = TEXT("MovingSign");
	Settings.Offset = FVector(0, 0, 15);
	FIsolatedUiWorld Fixture;
	auto* Target = Fixture.World->SpawnActor<AActor>();
	auto* Root = NewObject<USceneComponent>(Target);
	Target->SetRootComponent(Root);
	Root->RegisterComponent();
	auto* Sign = NewObject<USceneComponent>(Target, Settings.ComponentName);
	Sign->SetupAttachment(Root);
	Sign->RegisterComponent();
	Settings.TargetName = Target->GetFName();
	TestTrue(TEXT("Resolve object name"), Settings.FindNamedActor(Fixture.World, FVector::ZeroVector) == Target);
	Settings.TargetName = TEXT("GuideDoor");
	Target->Tags.Add(Settings.TargetName);
	auto* Anchor = Settings.FindAnchor(Settings.FindNamedActor(Fixture.World, FVector::ZeroVector));
	if (!TestTrue(TEXT("Resolve tag and child component"), Anchor == Sign)) return false;
	TestTrue(TEXT("Initial offset"), Settings.GetCenter(*Anchor).Equals(FVector(0, 0, 15)));
	Target->SetActorLocation(FVector(400, -200, 10));
	Sign->SetRelativeLocation(FVector(0, 30, 70));
	TestTrue(TEXT("Anchor follows actor and component movement"), Settings.GetCenter(*Anchor).Equals(FVector(400, -170, 95)));
	Target->Destroy();
	TestNull(TEXT("Destroyed actor no longer matches"), Settings.FindNamedActor(Fixture.World, FVector::ZeroVector));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoleMenuProgressTest, "Shoot.Gameplay.RoleMenuProgress",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRoleMenuProgressTest::RunTest(const FString&)
{
	FIsolatedUiWorld Fixture;
	auto* GI = Fixture.Instance;
	GI->bUseTemporaryKitchenProgress = true;
	GI->RoleInfoTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/DT_CharacterRoles"));
	GI->NewGameData();
	if (!TestEqual(TEXT("Four characters are listed"), GI->GetSelectableRoleIDs().Num(), 4)) return false;
	TestEqual(TEXT("A new game starts as the panda"), GI->SelectedRoleID, 1);
	TestFalse(TEXT("Fox is locked before serving a guest"), GI->TrySelectRole(2));
	TestFalse(TEXT("Raccoon is locked before serving a researched dish"), GI->TrySelectRole(3));
	TestFalse(TEXT("Rabbit is locked before a four-star day"), GI->TrySelectRole(4));

	GI->curSaveGameData->FirstDayOrdersServed = 1;
	auto* PC = Fixture.AddPlayer();
	UPlayerMenuWidget::OpenForPlayer(PC, nullptr, static_cast<int32>(EPlayerMenuTab::Roles));
	auto* Menu = FindTestWidget<UPlayerMenuWidget>(Fixture.World, PC);
	if (!TestNotNull(TEXT("Role tab opens in the player menu"), Menu)) return false;
	UFieldCatalogWidget* Catalog = nullptr;
	Menu->WidgetTree->ForEachWidget([&](UWidget* Widget)
	{
		if (auto* Candidate = Cast<UFieldCatalogWidget>(Widget)) Catalog = Candidate;
	});
	if (!TestNotNull(TEXT("Role tab reuses the catalog"), Catalog)) return false;
	TestTrue(TEXT("Role catalog is visible"), Catalog->IsVisible() && Catalog->IsActivated());
	Catalog->Select(1);
	UButton* Equip = nullptr;
	Catalog->WidgetTree->ForEachWidget([&](UWidget* Widget)
	{
		auto* Button = Cast<UButton>(Widget);
		const auto* Label = Button ? Cast<UTextBlock>(Button->GetContent()) : nullptr;
		if (Label && Label->GetText().EqualTo(FText::FromString(TEXT("切换角色")))) Equip = Button;
	});
	if (!TestNotNull(TEXT("Unlocked fox has an equip button"), Equip)) return false;
	Equip->OnClicked.Broadcast();
	TestEqual(TEXT("The button equips the fox"), GI->SelectedRoleID, 2);
	TestEqual(TEXT("Chosen role is stored on the save"), GI->curSaveGameData->SelectedRoleID, 2);
	TestTrue(TEXT("Chosen role stays unlocked"), GI->curSaveGameData->UnlockedRoleIDs.Contains(2));
	GI->curSaveGameData->bServedDiscoveryDish = true;
	TestTrue(TEXT("Serving a researched dish unlocks raccoon"), GI->TrySelectRole(3));
	GI->curSaveGameData->ShopGrowth.FourStarDays.Add(4);
	TestTrue(TEXT("A four-star day unlocks rabbit"), GI->TrySelectRole(4));
	UPlayerMenuWidget::CloseForPlayer(PC);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHarvestBasketCapacityTest, "Shoot.Gameplay.HarvestBasketCapacity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHarvestBasketCapacityTest::RunTest(const FString&)
{
	FIsolatedUiWorld Fixture;
	auto* PC = Fixture.AddPlayer();
	auto* CookClass = LoadClass<AShootCharacter>(nullptr, TEXT("/Game/_Demo/Blueprints/Character/BP_RobotCharacter.BP_RobotCharacter_C"));
	auto* BasketClass = LoadClass<AOutdoorBasket>(nullptr, TEXT("/Game/_Demo/Blueprints/Cooking/Machine/BP_OutdoorBasket.BP_OutdoorBasket_C"));
	auto* ProduceClass = LoadClass<AItemActor>(nullptr, TEXT("/Game/_Demo/Blueprints/Pickable/BP_Tomato.BP_Tomato_C"));
	if (!CookClass || !BasketClass || !ProduceClass) return false;
	auto* Cook = Fixture.World->SpawnActor<AShootCharacter>(CookClass);
	auto* Basket = Fixture.World->SpawnActor<AOutdoorBasket>(BasketClass);
	PC->Possess(Cook);
	Cook->HoldItemInHand(Basket);
	TestEqual(TEXT("Initial capacity is 100"), Basket->BasketCapacity, 100);
	auto Add = [&](int32 Count)
	{
		auto* Produce = Fixture.World->SpawnActor<AItemActor>(ProduceClass);
		Produce->bCanStoreInBasket = true;
		return Cook->StoreHarvestInBasket(Produce, Count);
	};
	TestTrue(TEXT("Basket accepts the first 99 items"), Add(99));
	TestNull(TEXT("No full-basket toast while space remains"), FindTestWidget<UDiscoveryToastWidget>(Fixture.World, PC));
	TestTrue(TEXT("The hundredth item fits"), Add(1));
	TestEqual(TEXT("Basket is full"), Basket->GetRemainingSpace(), 0);
	TestNotNull(TEXT("A toast appears as soon as the basket fills"), FindTestWidget<UDiscoveryToastWidget>(Fixture.World, PC));
	TestFalse(TEXT("Basket refuses another item"), Add(1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpeningSignGuestArrivalTest, "Shoot.Gameplay.OpeningSignGuestArrival",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOpeningSignGuestArrivalTest::RunTest(const FString&)
{
	FIsolatedUiWorld Fixture;
	Fixture.AddPlayer();
	auto* Business = NewObject<UBusinessSimulation>(Fixture.Instance);
	Fixture.Instance->businessSimulation = Business;
	auto* Time = NewObject<UTimeSystem>(Business);
	Business->TimeSystem = Time;
	Time->SetTickableTickType(ETickableTickType::Never);
	Time->bAutoOpenBusiness = false;
	Time->OpenHour = Time->DayStartHour;
	Time->Init();

	auto* Manager = Fixture.World->SpawnActor<AGuestManager>();
	Manager->GuestClass = LoadClass<AGuestCharacter>(nullptr, TEXT("/Game/_Demo/Blueprints/Guest/BP_Guest.BP_Guest_C"));
	if (!TestNotNull(TEXT("Guest class"), Manager->GuestClass.Get())) return false;
	Manager->bShowDebugInfo = false;
	Manager->bUseArrivalSchedule = false;
	Manager->BusinessSignSeconds = 1.f;
	Manager->FirstGuestArrivalDelay = 0.1f;
	Manager->ResumeSpawning();

	TGuardValue<uint64> Frame(GFrameCounter, GFrameCounter + 1);
	auto TickTimers = [&Fixture](float DeltaTime)
	{
		++GFrameCounter;
		Fixture.World->GetTimerManager().Tick(DeltaTime);
	};
	TickTimers(0.f);
	if (!TestTrue(TEXT("Open for business"), Time->OpenBusiness())) return false;
	TickTimers(0.5f);
	TestTrue(TEXT("Opening sign is still showing"), Manager->IsShowingBusinessSign());
	TestTrue(TEXT("Automatic arrivals wait for the sign"), Manager->ActiveGuests.IsEmpty());
	TestNull(TEXT("Manual spawns wait for the sign"), Manager->SpawnGuest());

	Time->CloseBusiness();
	TickTimers(0.75f);
	TestTrue(TEXT("Closing during the flip cancels the pending arrival"), Manager->ActiveGuests.IsEmpty());

	if (!TestTrue(TEXT("Reopen for business"), Time->OpenBusiness())) return false;
	Manager->ResumeSpawning();
	TickTimers(0.9f);
	TestTrue(TEXT("An explicit resume still waits for the new sign"), Manager->ActiveGuests.IsEmpty());
	TickTimers(0.15f);
	TestFalse(TEXT("Opening sign has been removed"), Manager->IsShowingBusinessSign());
	TickTimers(0.2f);
	TestEqual(TEXT("First guest arrives after the sign"), Manager->ActiveGuests.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FClosingSignCheckoutTest, "Shoot.Gameplay.ClosingSignBeforeGuestSettlement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FClosingSignCheckoutTest::RunTest(const FString&)
{
	FIsolatedUiWorld Fixture;
	APlayerController* PC = Fixture.AddPlayer();
	auto* Business = NewObject<UBusinessSimulation>(Fixture.Instance);
	Fixture.Instance->businessSimulation = Business;
	auto* Economy = NewObject<UEconomySystem>(Fixture.Instance);
	Business->DailyRentIncome = 100;
	Business->DailyMaintenance = 0;
	Business->Init(Economy);
	auto* Time = Business->TimeSystem.Get();
	Time->SetTickableTickType(ETickableTickType::Never);
	Time->bAutoOpenBusiness = false;
	Time->DayStartHour = 8.f;
	Time->DayEndHour = 22.f;
	Time->OpenHour = 14.f;
	Time->CloseHour = 21.f;
	Time->RealSecondsPerDay = 140.f;

	auto* Manager = Fixture.World->SpawnActor<AGuestManager>();
	Manager->bAutoSpawn = false;
	Manager->ResumeSpawning();
	const auto GuestClass = LoadClass<AGuestCharacter>(nullptr, TEXT("/Game/_Demo/Blueprints/Guest/BP_Guest.BP_Guest_C"));
	if (!TestNotNull(TEXT("Guest class"), GuestClass)) return false;
	auto* Guest = Fixture.World->SpawnActor<AGuestCharacter>(GuestClass);
	if (!TestNotNull(TEXT("Guest in the restaurant"), Guest)) return false;
	Guest->GuestState = EGuestState::Eating;

	TGuardValue<uint64> Frame(GFrameCounter, GFrameCounter + 1);
	Fixture.World->GetTimerManager().Tick(0.f);
	if (!TestTrue(TEXT("Open for business"), Time->OpenBusiness())) return false;
	auto* OpeningSign = FindTestWidget<UBusinessSignWidget>(Fixture.World, PC);
	if (!TestNotNull(TEXT("Opening sign is on screen"), OpeningSign)) return false;

	Time->Tick(71.f);
	auto* ClosingSign = FindTestWidget<UBusinessSignWidget>(Fixture.World, PC);
	TestTrue(TEXT("Closing time replaces the opening sign"), ClosingSign && ClosingSign != OpeningSign);
	TestTrue(TEXT("The restaurant is waiting for its last guest"), Time->IsWaitingForCheckout());
	TestFalse(TEXT("The day has not reached settlement"), Time->IsEndOfDayReached());
	TestEqual(TEXT("No daily income is settled at closing time with guests"), Economy->GetMoney(), 0);
	++GFrameCounter;
	Fixture.World->GetTimerManager().Tick(Manager->BusinessSignSeconds + 0.1f);
	Time->Tick(1.f);
	TestFalse(TEXT("The closing sign clears during checkout"), Manager->IsShowingBusinessSign());
	TestFalse(TEXT("Finishing the sign does not trigger settlement"), Time->IsEndOfDayReached());

	Guest->GuestState = EGuestState::Leaving;
	Time->Tick(1.f);
	TestTrue(TEXT("Settlement starts after the last guest leaves"), Time->IsEndOfDayReached());
	TestEqual(TEXT("Daily income is settled after checkout"), Economy->GetMoney(), 100);
	TestFalse(TEXT("Settlement does not show the closing sign a second time"), Manager->IsShowingBusinessSign());
	Business->Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDayTwoKitchenOrdersTest, "Shoot.Gameplay.DayTwoKitchenOrders",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDayTwoKitchenOrdersTest::RunTest(const FString&)
{
	FIsolatedUiWorld Fixture(TEXT("Kitchen_New"));
	auto* GI = Fixture.Instance;
	GI->bUseTemporaryKitchenProgress = true;
	GI->bLinkSpawnerToWarehouse = false;
	GI->curSaveGameData = NewObject<UMySaveGame>(GI);
	GI->foodSystem = NewObject<UFoodSystem>(GI);
	GI->foodSystem->InitMenuData(LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Menu/DT_Menu")));
	GI->economySystem = NewObject<UEconomySystem>(GI);
	GI->economySystem->Init();
	GI->businessSimulation = NewObject<UBusinessSimulation>(GI);
	GI->businessSimulation->Init(GI->economySystem);
	auto* Time = GI->businessSimulation->TimeSystem.Get();
	Time->SetTickableTickType(ETickableTickType::Never);
	Time->bAutoOpenBusiness = false;
	Time->CloseBusiness();
	Time->Day = 2;

	auto* Level = Fixture.World->SpawnActor<ABaseLevelBP>();
	GI->curLevelBP = Level;
	auto* Guide = Fixture.World->SpawnActor<ATutorialTaskManager>();
	Guide->TaskTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Tutorial/DT_TutorialTasks"));
	const auto EggClass = LoadClass<AItemActor>(nullptr, TEXT("/Game/_Demo/Blueprints/Pickable/BP_Egg.BP_Egg_C"));
	const auto PlayerClass = LoadClass<AShootCharacter>(nullptr, TEXT("/Game/_Demo/Blueprints/Character/BP_RobotCharacter.BP_RobotCharacter_C"));
	const auto GuestClass = LoadClass<AGuestCharacter>(nullptr, TEXT("/Game/_Demo/Blueprints/Guest/BP_Guest.BP_Guest_C"));
	if (!Guide->TaskTable || !EggClass || !PlayerClass || !GuestClass) return false;

	auto* EggBox = Fixture.World->SpawnActor<AFoodSpawner>();
	EggBox->SpawnItemActorClass = EggClass;
	EggBox->RemainingCount = 6;
	Fixture.World->SpawnActor<ACookingMachine>()->MachineID = 1001;
	auto* SoupPot = Fixture.World->SpawnActor<ACookingMachine>();
	SoupPot->MachineID = 1002;
	auto* Orders = Fixture.World->SpawnActor<AOrderSystem>();
	Level->orderSystem = Orders;
	GI->curSaveGameData->DailyMenuFoodIDs = {1001};
	Orders->InitCfg(LoadObject<ULevelOrderCfg>(nullptr, TEXT("/Game/_Demo/Data/Order/Level_01_Order")));
	Orders->StartSystem();
	Orders->OnFinishOrder.AddDynamic(Level, &ABaseLevelBP::HandleOrderFinished);

	TestTrue(TEXT("A legacy day-two save starts with an empty menu"), Orders->GetDailyMenu().IsEmpty());
	Time->Day = 1;
	Orders->RebuildOrderPool();
	TestTrue(TEXT("Day one still has its default dish"), Orders->GetDailyMenu().Contains(1001));
	Time->Day = 2;
	Orders->RebuildOrderPool();
	TestTrue(TEXT("Day two starts without any day-one listings"), Orders->GetDailyMenu().IsEmpty());
	Orders->RebuildOrderPool();
	TestTrue(TEXT("Refreshing day two keeps the menu empty"), Orders->GetDailyMenu().IsEmpty());
	TestTrue(TEXT("Day-two teaching dishes come from the opening task"), Guide->GetTeachingOrderFoodIDs(2) == TArray<int32>{1001, 1001, 1001});
	TestFalse(TEXT("Opening through the clock still requires tutorial preparation"), Time->OpenBusiness());
	TestFalse(TEXT("Initializing the order system does not unlock new orders"), Orders->CanAcceptNewOrder());
	TestFalse(TEXT("Tomato soup is unavailable on day two"), SoupPot->CanAddFoodMateral(0));

	auto* Player = Fixture.World->SpawnActor<AShootCharacter>(PlayerClass);
	auto* PlayerController = Fixture.AddPlayer();
	PlayerController->Possess(Player);
	if (!Player->GetPlayerState()) Player->SetPlayerState(Fixture.World->SpawnActor<APlayerState>());
	auto* Gate = Fixture.World->SpawnActor<AGateCounter>();
	auto* Menu = CreateWidget<UGateMenuWidget>(PlayerController);
	if (!TestTrue(TEXT("Day two opens the actual daily menu"), Menu->Open(Gate, Orders))) return false;
	UFieldCatalogWidget* Catalog = nullptr;
	Menu->WidgetTree->ForEachWidget([&Catalog](UWidget* Widget)
	{
		if (auto* Found = Cast<UFieldCatalogWidget>(Widget)) Catalog = Found;
	});
	if (!TestNotNull(TEXT("The daily menu contains its dish catalog"), Catalog)) return false;
	const auto Shows = [Catalog](const FString& Expected)
	{
		bool bFound = false;
		Catalog->WidgetTree->ForEachWidget([&](UWidget* Widget)
		{
			const auto* Label = Cast<UTextBlock>(Widget);
			bFound |= Label && Label->GetText().ToString().Contains(Expected);
		});
		return bFound;
	};
	TestTrue(TEXT("The menu displays zero listed dishes"), Shows(TEXT("已上架 0 /")));
	TestTrue(TEXT("The fried egg remains visible as an unlisted dish"), Shows(GI->foodSystem->GetMenuData(1001).FoodName));
	TestTrue(TEXT("The fried egg can be listed on day two"), Orders->CanEditDish(1001));
	for (const int32 JuiceID : {1011, 1012, 1013})
		TestFalse(FString::Printf(TEXT("Locked juice %d does not appear in the daily menu"), JuiceID),
			Shows(GI->foodSystem->GetMenuData(JuiceID).FoodName));
	Menu->RemoveFromParent();
	auto* Book = CreateWidget<URecipeBookWidget>(PlayerController);
	Book->TakeWidget();
	Book->Refresh();
	const auto BookShows = [Book](const FString& Expected)
	{
		bool bFound = false;
		Book->WidgetTree->ForEachWidget([&](UWidget* Widget)
		{
			if (const auto* Label = Cast<UTextBlock>(Widget))
				bFound |= Label->GetText().ToString().Contains(Expected);
		});
		return bFound;
	};
	TestTrue(TEXT("Day two recipe book only knows the starter dish"), BookShows(TEXT("已学会  1 / 15")));
	TestFalse(TEXT("Roast corn stays undiscovered during the tutorial"), BookShows(TEXT("烤玉米")));
	TestFalse(TEXT("Lettuce salad stays undiscovered during the tutorial"), BookShows(TEXT("生菜沙拉")));
	TestFalse(TEXT("Juices stay undiscovered before the juicer"), BookShows(TEXT("番茄汁")));
	TestTrue(TEXT("Day two starts by checking the fridge inventory"),
		Guide->GetChecklistEntries()[0].Text.ToString().Contains(TEXT("打开冰箱查看库存")));
	ATutorialTaskManager::NotifyAction(Fixture.World, ETutorialTaskType::ViewFridgeInventory, INDEX_NONE, nullptr);
	TestTrue(TEXT("Checking the fridge completes the first step"), Guide->GetChecklistEntries()[0].bCompleted);
	TestTrue(TEXT("Checking the fridge advances to the daily menu"),
		Guide->GetChecklistEntries()[1].Text.ToString().Contains(TEXT("打开菜单")));
	ATutorialTaskManager::NotifyAction(Fixture.World, ETutorialTaskType::ViewDailyMenu, -1);
	ATutorialTaskManager::NotifyAction(Fixture.World, ETutorialTaskType::HarvestQuest, 0, nullptr, 6);
	TestFalse(TEXT("Tomatoes do not fulfill the egg preparation step"), Time->OpenBusiness());
	TestTrue(TEXT("Six eggs picked into the backpack count"), Player->AddItemsToInventory(Fixture.World->SpawnActor<AItemActor>(EggClass), 6));
	TestFalse(TEXT("Eggs still need to be stored"), Time->OpenBusiness());
	ATutorialTaskManager::NotifyAction(Fixture.World, ETutorialTaskType::StoreToWarehouse, 2);
	FText Reason;
	TestFalse(TEXT("An empty daily menu cannot open the restaurant"), Guide->CanOpenForTutorial(Reason));
	TestTrue(TEXT("Opening hint asks to list a dish first"), Reason.ToString().Contains(TEXT("上架")));
	TestTrue(TEXT("Listing the fried egg succeeds on day two"), Orders->ToggleDailyMenuDish(1001));
	if (!TestTrue(TEXT("Opening after tutorial preparation and menu listing"), Time->OpenBusiness())) return false;
	TestTrue(TEXT("New orders are now enabled"), Orders->CanAcceptNewOrder());

	ATutorialTaskManager::NotifyAction(Fixture.World, ETutorialTaskType::OpenBusiness, INDEX_NONE);
	const auto CashRegisterClass = LoadClass<ACashRegister>(nullptr, TEXT("/Game/_Demo/Blueprints/Guest/BP_CashRegister.BP_CashRegister_C"));
	if (!TestNotNull(TEXT("Cash register blueprint"), CashRegisterClass)) return false;
	auto* Register = Fixture.World->SpawnActor<ACashRegister>(CashRegisterClass);
	if (!TestNotNull(TEXT("A cashier is available"), Register)) return false;
	const auto ChecklistContains = [Guide](const TCHAR* Text)
	{
		return Guide->GetChecklistEntries().ContainsByPredicate([Text](const FTutorialChecklistEntry& Entry)
		{
			return Entry.Text.ToString().Contains(Text);
		});
	};
	FVector Focus;
	Guide->Tick(.6f);
	TestFalse(TEXT("The order-taking task has no navigation marker"), Guide->GetFocusTargetLocation(Focus));
	auto* Manager = Fixture.World->SpawnActor<AGuestManager>();
	Manager->bAutoSpawn = false;
	Manager->bStopAdmissionBeforeClose = false;
	Manager->ResumeSpawning();
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* Guest = Fixture.World->SpawnActor<AGuestCharacter>(GuestClass, FVector(400 + 200 * Index, 0, 0), FRotator::ZeroRotator, Spawn);
		if (!TestNotNull(TEXT("A guest is available"), Guest)) return false;
		if (Index == 2)
		{
			Player->SetActorLocation(Guest->GetActorLocation() + FVector(80.f, 0.f, 0.f));
			Guest->GuestState = EGuestState::AwaitingHost;
			Guest->bArrivedAtDoor = true;
			if (!TestTrue(TEXT("The player greets the last guest before closing"), Guest->Greet(Player))) return false;

			Time->Tick(Time->RealSecondsPerDay * 2.f);
			TestTrue(TEXT("The clock waits for the guest who is being guided"), Time->IsWaitingForCheckout());
			TestTrue(TEXT("Closing stops guest admissions even with the early cutoff disabled"), Manager->IsAdmissionStopped());
			TestFalse(TEXT("Closing rejects orders without a seated guest"), Orders->CanAcceptNewOrder());
			TestFalse(TEXT("A guest without a seat cannot order during closing"), Orders->CanAcceptOrderForGuest(Guest));

			auto* Seat = Fixture.World->SpawnActor<AChairSeat>(Player->GetActorLocation(), FRotator::ZeroRotator, Spawn);
			if (!TestNotNull(TEXT("The last guest has an available seat"), Seat)) return false;
			const FOverlapInfo PlayerOverlap(Player->GetCapsuleComponent());
			Seat->InteractionSphere->BeginComponentOverlap(PlayerOverlap, false);
			if (!TestTrue(TEXT("The guest can be seated after closing"), Guest->OfferSeat(Player, Seat))) return false;
			Guest->SitDown();
			Guest->SitDown();
			Guest->FinishReadingMenu();
			TestTrue(TEXT("The table offers the take-order interaction during closing"), Seat->CanPlayerTakeOrder(Player));
			if (!TestTrue(TEXT("The player can take the last guest's order after closing"), Seat->TryTakeOrderByPlayer(Player))) return false;
			TestEqual(TEXT("The order is bound to the guest's table"), Seat->GetMenuOrder(), Guest->CurrentOrder.Get());
			TestFalse(TEXT("The day still awaits checkout after taking the order"), Time->IsEndOfDayReached());
		}
		else
		{
			TGuardValue<bool> TakingOrder(Guest->bTakingTableOrder, true);
			Guest->CurrentOrder = Orders->RequestOrderForGuest(Guest);
		}
		if (!TestNotNull(TEXT("The guest receives a teaching order"), Guest->CurrentOrder.Get())) return false;
		TestTrue(TEXT("Every teaching order, including the third, is fried egg"), Guest->CurrentOrder->OrderData.FoodIDs == TArray<int32>{1001});
		if (!TestTrue(TEXT("Serving the order creates an unpaid bill"), Orders->PushFoodsForGuest({1001}, Guest, false, false)
			&& Guest->HasUnpaidBill())) return false;
		Guest->GuestState = EGuestState::WaitingToPay;
		Guide->Tick(.6f);
		TestTrue(TEXT("Serving alone does not advance the paid-group count"), ChecklistContains(*FString::Printf(TEXT("%d/3"), Index)));
		TestFalse(TEXT("An unpaid bill shows no tutorial navigation marker"), Guide->GetFocusTargetLocation(Focus));
		Player->SetActorLocation(Register->GetActorLocation() + FVector(0, 0, 70), false, nullptr, ETeleportType::TeleportPhysics);
		if (!TestTrue(TEXT("Player can reach the cashier"), Guest->GetCashierForPlayer(Player) == Register)) return false;
		TestTrue(TEXT("Receiving payment advances the group count"), Guest->CollectTableBill(Player));
		TestFalse(TEXT("The same bill cannot be collected again"), Guest->CollectTableBill(Player));
		TestTrue(TEXT("Exactly one group is counted per bill"), ChecklistContains(*FString::Printf(TEXT("%d/3"), Index + 1)));
	}
	TestEqual(TEXT("The listed fried egg stays on the menu after three lessons"), Orders->GetDailyMenu(), TArray<int32>{1001});
	Time->Day = 3;
	Orders->RebuildOrderPool();
	TestTrue(TEXT("Day three starts with an empty menu again"), Orders->GetDailyMenu().IsEmpty());
	Time->Day = 5;
	Book->Refresh();
	// 烤玉米 / 生菜沙拉改为需研究解锁：第 5 天仍待探索，且不得出现在今日菜单
	TestFalse(TEXT("Roast corn stays undiscovered on day five"), BookShows(TEXT("烤玉米")));
	TestFalse(TEXT("Lettuce salad stays undiscovered on day five"), BookShows(TEXT("生菜沙拉")));
	Orders->RebuildOrderPool();
	for (const int32 LockedID : {1007, 1010})
	{
		TestFalse(FString::Printf(TEXT("Locked dish %d is hidden from the daily menu"), LockedID),
			Orders->IsDailyMenuDishVisible(LockedID));
		TestFalse(FString::Printf(TEXT("Locked dish %d cannot be supplied"), LockedID),
			Orders->GetAvailableDailyDishes().Contains(LockedID));
	}
	TestFalse(TEXT("Juices still wait for the juicer"), BookShows(TEXT("番茄汁")));
	auto* Juicer = Fixture.World->SpawnActor<ACookingMachine>();
	Juicer->MachineID = Juicer->RequiredShopItemID = EconomyShopItemIDs::Juicer;
	Juicer->DispatchBeginPlay();
	TestFalse(TEXT("An unpurchased juicer rejects ingredients"), Juicer->CanAddFoodMateral(0));
	GI->economySystem->AddMoney(1000, EMoneySource::Debug);
	if (TestTrue(TEXT("Juicer can be purchased"), GI->economySystem->BuyItem(EconomyShopItemIDs::Juicer, EconomyShopItemIDs::JuicerPrice)))
	{
		Book->Refresh();
		Orders->RebuildOrderPool();
		auto* ResearchStove = Fixture.World->SpawnActor<AResearchStove>();
		ResearchStove->Tags.Add(TEXT("ForestTrial"));
		ResearchStove->DispatchBeginPlay();
		for (const int32 JuiceID : {1011, 1012, 1013})
		{
			const auto Juice = GI->foodSystem->GetMenuData(JuiceID);
			TestFalse(TEXT("Buying the juicer leaves the unresearched juice hidden in the recipe book"), BookShows(Juice.FoodName));
			TestFalse(TEXT("An unresearched juice cannot be listed"), Orders->IsDailyMenuDishVisible(JuiceID));
			TestFalse(TEXT("An unresearched juice cannot be supplied"), Orders->GetAvailableDailyDishes().Contains(JuiceID));
			TestFalse(TEXT("The research stove has no juicer recipe"), ResearchStove->Recipes.ContainsByPredicate(
				[JuiceID](const FResearchRecipe& Recipe) { return Recipe.UnlockFoodID == JuiceID; }));
			for (const auto& Item : Juice.MenuItems)
				for (int32 Count = 0; Count < Item.Value; ++Count)
					TestTrue(TEXT("The juicer accepts the ingredient for a locked recipe"), Juicer->AddFoodMateral(Item.Key));
			const float Duration = Juicer->GetRequiredCookTime();
			Juicer->TickActor(Duration * 0.5f, LEVELTICK_All, Juicer->PrimaryActorTick);
			TestFalse(TEXT("An unfinished batch does not unlock the recipe"), GI->IsRecipeUnlocked(JuiceID));
			Juicer->TickActor(Duration * 0.5f, LEVELTICK_All, Juicer->PrimaryActorTick);
			TestTrue(TEXT("The research unlock is recorded in the save"), GI->curSaveGameData->UnlockedRecipes.Contains(JuiceID));
			TestEqual(TEXT("The first batch can be served"), Juicer->GetMenuFood(), JuiceID);
			Book->Refresh();
			TestTrue(TEXT("A researched juice is named in the recipe book"), BookShows(Juice.FoodName));
			TestTrue(TEXT("A researched juice appears in today's menu"), Orders->IsDailyMenuDishVisible(JuiceID));
		}
	}
	Book->RemoveFromParent();
	GI->businessSimulation->Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGuestProfilesTest, "Shoot.Gameplay.GuestProfiles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGuestProfilesTest::RunTest(const FString&)
{
	FIsolatedUiWorld Fixture;
	auto* Business = NewObject<UBusinessSimulation>(Fixture.Instance);
	Fixture.Instance->businessSimulation = Business;
	Business->TimeSystem = NewObject<UTimeSystem>(Business);
	Business->TimeSystem->bIsBusinessOpen = true;
	auto* ManagerClass = LoadClass<AGuestManager>(nullptr, TEXT("/Game/_Demo/Blueprints/Guest/BP_GuestManger.BP_GuestManger_C"));
	auto* Walk = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/CropCharacters/Animations/A_Walk.A_Walk"));
	auto* Ready = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/_Demo/GuestReception/A_SeatedReadyToOrder.A_SeatedReadyToOrder"));
	auto* Eat = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/_Demo/GuestReception/A_SeatedEating.A_SeatedEating"));
	if (!ManagerClass || !Walk || !Ready || !Eat) return false;
	TArray<AGuestCharacter*> Guests;
	for (FName Id : {FName("NormalMale"), FName("XiaoYang"), FName("TaiShangLaoJun")})
	{
		auto* Manager = Fixture.World->SpawnActor<AGuestManager>(ManagerClass);
		if (!Manager || !TestNotNull(TEXT("Default profile table"), Manager->GuestProfileTable.Get())) return false;
		Manager->bShowDebugInfo = false;
		Manager->SpecialGuestChance = Id == TEXT("NormalMale") ? 1.f : 0.f;
		const FName RandomId = Manager->ChooseGuestProfile(NAME_None);
		TestTrue(TEXT("Random type respects probability"), !RandomId.IsNone() && (RandomId == TEXT("NormalMale")) == (Manager->SpecialGuestChance == 0));
		auto* Guest = Manager->SpawnGuestById(Id);
		Guests.Add(Guest);
		if (!TestNotNull(*Id.ToString(), Guest) || !TestNotNull(TEXT("Retarget mesh"), Guest->GuestAppearance.Get())) return false;
		TestEqual(TEXT("Requested ID overrides random pool"), Guest->GuestProfileId, Id);
		TestEqual(TEXT("Special reward eligibility"), Guest->GuestType == EGuestType::Special, Id != TEXT("NormalMale"));
		const auto* Row = Manager->GuestProfileTable->FindRow<FGuestProfileRow>(Id, TEXT("Test"));
		auto* Visible = Guest->GuestAppearance.Get();
		auto* Driver = Guest->GetMesh();
		TestTrue(TEXT("Shared driver is hidden and target is visible"), !Driver->IsVisible() && Visible->IsVisible());
		TestTrue(TEXT("Selected mesh"), Visible->GetSkinnedAsset() == Row->Mesh.Get());
		const auto Sample = [&](UAnimSequence* Clip, float Seconds, FName Joint)
		{
			Driver->PlayAnimation(Clip, false);
			Driver->SetPosition(Seconds, false);
			Driver->TickAnimation(0.f, false);
			Driver->RefreshBoneTransforms();
			const FVector P = Visible->GetSocketLocation(Row->BoneMap.FindChecked(Joint));
			return Guest->GetActorTransform().InverseTransformPosition(P);
		};
		const FVector Foot = Sample(Walk, .2f, TEXT("foot_l"));
		const FVector Step = Sample(Walk, .6f, TEXT("foot_l"));
		const FVector Raised = Sample(Ready, .2f, TEXT("hand_r"));
		const FVector Eating = Sample(Eat, .2f, TEXT("hand_r"));
		AddInfo(FString::Printf(TEXT("%s feet %s -> %s, hands %s -> %s"), *Id.ToString(), *Foot.ToString(), *Step.ToString(), *Raised.ToString(), *Eating.ToString()));
		TestTrue(TEXT("Stride is forward/back and within capsule height"), FMath::Abs(Foot.X-Step.X) > 4 && Foot.Z > -95 && Foot.Z < -30);
		TestTrue(TEXT("Ready and eating gestures differ"), Raised.Z > Eating.Z + 5 && Raised.X > 0 && Raised.Size() < 120);
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("GuestPreview")))
	{
		auto* Cap = NewObject<USceneCaptureComponent2D>(Fixture.World->SpawnActor<AActor>());
		Cap->TextureTarget = NewObject<UTextureRenderTarget2D>();
		Cap->TextureTarget->InitCustomFormat(1200, 1500, PF_B8G8R8A8, false);
		Cap->CaptureSource = ESceneCaptureSource::SCS_BaseColor;
		Cap->bCaptureEveryFrame = Cap->bCaptureOnMovement = false;
		Cap->FOVAngle = 38;
		Cap->RegisterComponent();
		Cap->SetWorldLocationAndRotation(FVector(700,0,0), FRotator(0,180,0));
		FAssetCompilingManager::Get().FinishAllCompilation();
		int32 Height = 190;
		for (auto* Clip : {Walk, Ready, Eat})
		{
			int32 Index = 0;
			for (auto* Original : Guests)
			{
				auto* G = Fixture.World->SpawnActor<AGuestCharacter>(Original->GetClass());
				const auto* Data = Original->Manager->GuestProfileTable->FindRow<FGuestProfileRow>(Original->GuestProfileId,TEXT("Test"));
				G->InitializeGuestProfile(Original->GuestProfileId,*Data);
				Original->SetActorHiddenInGame(true);
				G->SetActorLocationAndRotation(FVector(0,145-145*Index++,Height),FRotator(0,-20,0));
				FindFProperty<FBoolProperty>(G->GetClass(),TEXT("bIsSitting"))->SetPropertyValue_InContainer(G, Clip != Walk);
				for (auto* Mat : G->GuestAppearance->GetMaterials()) if (Mat) Mat->EnsureIsComplete();
				G->GetMesh()->PlayAnimation(Clip, false);
				G->GetMesh()->SetPosition(.2f, false);
				G->GetMesh()->TickAnimation(0.f, false);
				G->GetMesh()->RefreshBoneTransforms();
			}
			Height -= 190;
		}
		{
			UMaterialInterface::SubmitRemainingJobsForWorld(Fixture.World);
			FAssetCompilingManager::Get().FinishAllCompilation();
			Fixture.World->SendAllEndOfFrameUpdates();
			FlushRenderingCommands();
			Cap->CaptureScene();
			FlushRenderingCommands();
			FAssetCompilingManager::Get().FinishAllCompilation();
			Fixture.World->SendAllEndOfFrameUpdates();
			FlushRenderingCommands();
			Cap->CaptureScene();
			FlushRenderingCommands();
			FImage Image;
			if (FImageUtils::GetRenderTargetImage(Cap->TextureTarget, Image))
			{
				FImageCore::SetAlphaOpaque(Image);
				FImageUtils::SaveImageByExtension(*(FPaths::ProjectSavedDir() / TEXT("GuestRetargetPreview.png")), Image);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOrderPosterWarningTest, "Shoot.UI.OrderPosterDeadlineAndIngredients",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FOrderPosterWarningTest::RunTest(const FString&)
{
	FIsolatedUiWorld Fixture(TEXT("OrderPosterPreview"));
	auto* PC = Fixture.AddPlayer();
	auto* Orders = Fixture.World->SpawnActor<AOrderSystem>();
	auto* Foods = NewObject<UFoodSystem>(Fixture.Instance);
	Fixture.Instance->foodSystem = Foods;
	Foods->InitMenuData(LoadObject<UDataTable>(nullptr,TEXT("/Game/_Demo/Data/Menu/DT_Menu")));
	Foods->InitItemInfoTable(LoadObject<UDataTable>(nullptr,TEXT("/Game/_Demo/Data/Menu/DT_FoodID")));
	auto* HUD = CreateWidget<UOrderHUDWidget>(PC);
	HUD->AddToPlayerScreen();
	const TSharedRef<SWidget> LivePoster = HUD->TakeWidget();
	HUD->BindOrderSystem(Orders);
	for (int32 ID : {1001,1002})
	{
		auto* Handle = NewObject<UOrderHandle>(Orders);
		Handle->OrderData.FoodIDs.Add(ID);
		Handle->InitializePatience(nullptr,10);
		HUD->WaitingOrders.Add(Handle);
	}
	auto Tick = [&]{ HUD->NativeTick(HUD->GetCachedGeometry(),.04f); };
	Tick();
	if (!TestEqual(TEXT("Two posters render"), HUD->Cards.Num(), 2)) return false;
	for (auto& Card : HUD->Cards)
	{
		Card.SpawnTime -= .25f;
		const auto IDs = Foods->GetFoodItemIDs(Card.Handle->OrderData.FoodIDs[0]);
		if (!TestTrue(TEXT("Recipe has an ingredient"), !IDs.IsEmpty())) return false;
		const auto Icons = Card.Handle->GetOrderFoodIcons();
		for (int32 ID : IDs)
			TestTrue(TEXT("Poster uses ingredient art from item table"), Foods->GetItemIcon(ID) && Icons.Contains(Foods->GetItemIcon(ID)));
		for (int32 Index = 0; Index < Card.IngredientTiles.Num(); ++Index)
			TestEqual(TEXT("Only populated ingredient frames are visible"), Card.IngredientTiles[Index]->IsVisible(), Icons.IsValidIndex(Index) && Icons[Index] != nullptr);
	}
	auto& Urgent = HUD->Cards[1];
	Urgent.Handle->waitTime = Urgent.Handle->GetOrderTimeout() - 2.f;
	Tick();
	TestTrue(TEXT("Only the expiring poster swings"), FMath::IsNearlyZero(HUD->Cards[0].Root->GetRenderTransformAngle())
		&& FMath::Abs(Urgent.Root->GetRenderTransformAngle()) > .25f);
	TestTrue(TEXT("Patience counts down"), Urgent.WaitBar->GetPercent() < HUD->Cards[0].WaitBar->GetPercent());
	if (FApp::CanEverRender() && !FParse::Param(FCommandLine::Get(),TEXT("nullrhi")))
	{
		FAssetCompilingManager::Get().FinishAllCompilation();
		TestTrue(TEXT("Capture posters"), SaveTestWidget(HUD,FVector2D(980,340),TEXT("OrderPosters.png")));
	}
	Urgent.Handle->SetPrepWindowGraceSeconds(30.f);
	Tick();
	TestTrue(TEXT("An extended deadline settles the poster"), FMath::IsNearlyZero(Urgent.Root->GetRenderTransformAngle()));
	for (int32 Index = 2; Index < 7; ++Index)
	{
		auto* Extra = NewObject<UOrderHandle>(Orders);
		Extra->OrderData.FoodIDs.Add(Index % 2 ? 1002 : 1001);
		Extra->InitializePatience(nullptr, 10);
		HUD->WaitingOrders.Add(Extra);
	}
	Tick();
	if (!TestEqual(TEXT("Seven pending orders occupy six slots"), HUD->Cards.Num(), 6)) return false;
	for (int32 Index = 0; Index < HUD->Cards.Num(); ++Index)
	{
		auto& Card = HUD->Cards[Index];
		const auto* GridSlot = CastChecked<UUniformGridSlot>(Card.Cell->Slot);
		TestEqual(TEXT("Cards stay on the top row"), GridSlot->GetRow(), 0);
		TestEqual(TEXT("Cards start on the left"), GridSlot->GetColumn(), Index);
		TestTrue(TEXT("Cards follow order arrival"), Card.Handle == HUD->WaitingOrders[Index]);
		Card.SpawnTime -= .25f;
	}
	Tick();
	if (FApp::CanEverRender() && !FParse::Param(FCommandLine::Get(),TEXT("nullrhi")))
		TestTrue(TEXT("Capture single row with seven pending orders"), SaveTestWidget(HUD,FVector2D(1280,720),TEXT("OrderSixAcross.png")));
	HUD->WaitingOrders.RemoveAt(0);
	Tick();
	TestTrue(TEXT("Seventh order waits during card exit"), HUD->Cards.Last().Handle != HUD->WaitingOrders.Last());
	for (int32 Step = 0; Step < 4; ++Step) Fixture.World->Tick(LEVELTICK_TimeOnly, .1f);
	Tick();
	TestTrue(TEXT("Seventh order fills the last slot after exit"), HUD->Cards.Num() == 6 && HUD->Cards.Last().Handle == HUD->WaitingOrders.Last());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFinancialUiRenderTest, "Shoot.UI.FinancialReportAndChecklist",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FFinancialUiRenderTest::RunTest(const FString&)
{
	if (!GEngine || GEngine->GameViewport || !FSlateApplication::IsInitialized() || !FApp::CanEverRender())
	{
		AddError(TEXT("UI isolation test requires a renderer and no active game viewport."));
		return false;
	}
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game)
		{
			AddError(TEXT("UI isolation test requires no running gameplay world."));
			return false;
		}
	}
	FIsolatedUiWorld Fixture;
	APlayerController* PC = Fixture.AddPlayer();
	if (!TestNotNull(TEXT("Isolated local controller"), PC)) return false;
	TestTrue(TEXT("Controller is associated with a real local player"), PC->IsLocalPlayerController());
	TestNull(TEXT("UI fixture never has a user save object"), Fixture.Instance->curSaveGameData);
	USeasonSystem* Season = NewObject<USeasonSystem>(Fixture.Instance);
	Fixture.Instance->seasonSystem = Season;
	Season->LastGrade = ESeasonGrade::Great;
	Season->LastGradeScore = 82;
	Season->LastServed = 8;
	Season->LastFailed = 1;
	Season->LastAvgWait = 12.5f;
	Season->LastHint = TEXT("今天服务很顺利，明天可以尝试不同菜单。");
	Season->LastDailyNet = 480;
	Season->LastMoney = 1000;
	for (const int32 Count : {0, 1, 7})
	{
		Season->DailyFinancialHistory.Reset();
		for (int32 Day = 1; Day <= Count; ++Day)
		{
			Season->SeasonDay = Day;
			FBusinessReport Report;
			Report.Income = 240 + Day * 110;
			Report.Investment = Day == 7 ? 300 : 0;
			Report.Expense = 60 + Day * 15 + Report.Investment;
			Report.Money = 900 + Day * 210;
			Season->RecordDailyReport(Report);
		}
		USeasonDailyCardWidget::ShowForPlayer(PC, Season, true);
		USeasonDailyCardWidget* Card = FindTestWidget<USeasonDailyCardWidget>(Fixture.World, PC);
		if (!TestNotNull(TEXT("Public entry creates a real player-screen financial card"), Card)) return false;
		TestTrue(TEXT("Financial card waits for confirmation"), Card->IsAwaitingNextDay());
		const FString Filename = FString::Printf(TEXT("DailyFinancialReport_UIValidation_%dDays.png"), Count);
		TestTrue(TEXT("Actual UMG renders into a screenshot"), SaveTestWidget(Card, FVector2D(1920, 1080), *Filename, 80));
		UTextBlock* Revenue = Cast<UTextBlock>(Card->WidgetTree->FindWidget(TEXT("MetricValue0")));
		if (!TestNotNull(TEXT("Revenue text is an editable UMG control"), Revenue)) return false;
		TestEqual(TEXT("UI uses actual fixture revenue and leaves missing history unknown"), Revenue->GetText().ToString(),
			Count == 0 ? FString(TEXT("暂无记录")) : FText::AsNumber(240 + Count * 110).ToString());
		UBorder* Border = Cast<UBorder>(Card->WidgetTree->FindWidget(TEXT("Card")));
		const FGeometry Geometry = Border->GetCachedGeometry();
		const FVector2D Start = Geometry.LocalToAbsolute(FVector2D::ZeroVector);
		const FVector2D End = Geometry.LocalToAbsolute(Geometry.GetLocalSize());
		TestTrue(TEXT("Large card stays inside the render surface"), Start.X >= -1.0 && Start.Y >= -1.0
			&& End.X <= 1921.0 && End.Y <= 1081.0);
	}
	USeasonDailyCardWidget* Card = FindTestWidget<USeasonDailyCardWidget>(Fixture.World, PC);
	TestTrue(TEXT("Financial card fits a smaller viewport"), SaveTestWidget(Card, FVector2D(1366, 768), TEXT("DailyFinancialReport_UIValidation_1366x768.png"), 80));
	Season->SeasonDay = 8;
	FBusinessReport Loss;
	Loss.Expense = 75;
	Loss.Money = 2295;
	Season->RecordDailyReport(Loss);
	Season->LastHint = TEXT("今天的营业支出高于营收。可以调整备料和菜单，减少浪费；设备投资单独列出，不会混入营业亏损。明天再试试更适合客人的菜品。");
	USeasonDailyCardWidget::ShowForPlayer(PC, Season, true);
	TestTrue(TEXT("Loss and long Chinese hints render"), SaveTestWidget(Card, FVector2D(1366, 768), TEXT("DailyFinancialReport_UIValidation_Loss.png"), 80));
	UTextBlock* Profit = Cast<UTextBlock>(Card->WidgetTree->FindWidget(TEXT("MetricValue2")));
	TestEqual(TEXT("Loss is shown rather than clamped to zero"), Profit->GetText().ToString(), FText::AsNumber(-75).ToString());

	UTextBlock* ReasonZero = Cast<UTextBlock>(Card->WidgetTree->FindWidget(TEXT("Reason0")));
	if (!TestNotNull(TEXT("Reason row exposes its text block"), ReasonZero)) return false;
	ReasonZero->SetText(FText::FromString(TEXT("服务 13 位客人，招待到位；翻台节奏保持得不错，客人几乎没有催促")));
	TestTrue(TEXT("Long reason renders"), SaveTestWidget(Card, FVector2D(1366, 768), TEXT("DailyFinancialReport_UIValidation_Wrap.png"), 80));
	TestTrue(TEXT("Long reason uses the full row width instead of a one-character column"),
		ReasonZero->GetCachedGeometry().GetLocalSize().X > 400.f);

	Fixture.Instance->businessSimulation = NewObject<UBusinessSimulation>(Fixture.Instance);
	UTimeSystem* Clock = NewObject<UTimeSystem>(Fixture.Instance);
	Clock->SetTickableTickType(ETickableTickType::Never);
	Fixture.Instance->businessSimulation->TimeSystem = Clock;
	Clock->DayStartHour = 8.f;
	Clock->OpenHour = 8.f;
	Clock->bAutoOpenBusiness = false;
	Clock->Init();
	TestTrue(TEXT("Fixture opens without a real economy or disk save"), Clock->OpenBusiness());
	TestTrue(TEXT("Fixture reaches the ordinary end-of-day gate"), Clock->FinishBusinessDayEarly());
	UButton* NextDay = Cast<UButton>(Card->WidgetTree->FindWidget(TEXT("NextDayButton")));
	if (!TestNotNull(TEXT("Next day is a real bound UMG button"), NextDay)) return false;
	NextDay->OnClicked.Broadcast();
	TestEqual(TEXT("Actual button callback advances exactly one day"), Clock->Day, 2);
	TestFalse(TEXT("Actual button dismisses the card"), Card->IsAwaitingNextDay());
	NextDay->OnClicked.Broadcast();
	TestEqual(TEXT("A repeated callback cannot advance twice"), Clock->Day, 2);

	Clock->Day = 1;
	TestTrue(TEXT("Checklist fixture is in the open-business phase"), Clock->OpenBusiness());
	ATutorialTaskManager* Manager = Fixture.World->SpawnActor<ATutorialTaskManager>();
	UDataTable* Tasks = NewObject<UDataTable>(Manager);
	Tasks->RowStruct = FTutorialTaskRow::StaticStruct();
	const TCHAR* Descriptions[] = {TEXT("拿起篮子"), TEXT("捡起鸡蛋"), TEXT("制作煎鸡蛋")};
	const ETutorialTaskType Types[] = {ETutorialTaskType::PickupItem, ETutorialTaskType::AddToCooker, ETutorialTaskType::CookDish};
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FTutorialTaskRow Task;
		Task.StepOrder = Index;
		Task.TaskType = Types[Index];
		Task.Description = FText::FromString(Descriptions[Index]);
		Tasks->AddRow(*FString::Printf(TEXT("Fixture%d"), Index), Task);
	}
	Manager->TaskTable = Tasks;
	Manager->DayExtraNotes.Add(1, FText::FromString(TEXT("跟随箭头前往目标位置")));
	Manager->Tick(0.5f);
	ATutorialTaskManager::NotifyAction(Fixture.World, Types[0], -1);
	ATutorialTaskManager::NotifyAction(Fixture.World, Types[1], -1);
	Manager->Tick(0.5f);
	UTutorialGuideWidget::EnsureForPlayer(PC, Manager);
	UTutorialGuideWidget* Guide = FindTestWidget<UTutorialGuideWidget>(Fixture.World, PC);
	if (!TestNotNull(TEXT("Actual local-player tutorial HUD exists"), Guide)) return false;
	TestTrue(TEXT("Task checklist renders actual controls"), SaveTestWidget(Guide, FVector2D(1366, 768), TEXT("TutorialChecklist_UIValidation.png")));
	const TArray<FTutorialChecklistEntry> Entries = Manager->GetChecklistEntries();
	TestEqual(TEXT("Completed tasks, first incomplete and an unmarked note remain visible"), Entries.Num(), 4);
	int32 CompleteImages = 0;
	Guide->WidgetTree->ForEachWidget([&CompleteImages](UWidget* Widget)
	{
		if (const UImage* Image = Cast<UImage>(Widget))
		{
			if (const UObject* Resource = Image->GetBrush().GetResourceObject(); Resource
				&& Resource->GetName() == TEXT("T_TutorialComplete_Pastoral_v1")) ++CompleteImages;
		}
	});
	TestEqual(TEXT("Completed rows use two genuine texture images"), CompleteImages, 2);

	APlayerController* SecondPC = Fixture.AddPlayer();
	USeasonDailyCardWidget::ShowForPlayer(PC, Season, true);
	USeasonDailyCardWidget::ShowForPlayer(SecondPC, Season, true);
	USeasonDailyCardWidget* SecondCard = FindTestWidget<USeasonDailyCardWidget>(Fixture.World, SecondPC);
	if (!TestNotNull(TEXT("Split-screen has a distinct second-player card"), SecondCard)) return false;
	TestTrue(TEXT("Second player's local dimensions fit the same actual UI"), SaveTestWidget(SecondCard,
		FVector2D(1920, 1080) * FVector2D(SecondPC->GetLocalPlayer()->Size), TEXT("DailyFinancialReport_UIValidation_SplitPlayer.png"), 80));
	TestNull(TEXT("No screenshot or UI operation created a user save"), Fixture.Instance->curSaveGameData);
	return true;
}

static FAutoConsoleCommand ValidateFinancialUiCommand(
	TEXT("Shoot.ValidateFinancialUI"), TEXT("Render the isolated financial/checklist automation test without starting gameplay."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		FAutomationTestFramework& Framework = FAutomationTestFramework::Get();
		if (Framework.GetCurrentTest())
		{
			UE_LOG(LogTemp, Warning, TEXT("[FinancialUIValidation] Another automation test is running."));
			return;
		}
		Framework.StartTestByName(TEXT("FFinancialUiRenderTest"), 0, TEXT("Shoot.UI.FinancialReportAndChecklist"));
		FAutomationTestExecutionInfo Info;
		const bool bSuccess = Framework.StopTest(Info);
		for (const FAutomationExecutionEntry& Entry : Info.GetEntries())
		{
			UE_LOG(LogTemp, Display, TEXT("[FinancialUIValidation] %s"), *Entry.ToString());
		}
		UE_LOG(LogTemp, Display, TEXT("[FinancialUIValidation] Success=%d Errors=%d"), bSuccess, Info.GetErrorTotal());
	}));

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGrowthRoadmapUiRenderTest, "Shoot.UI.GrowthRoadmap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGrowthRoadmapUiRenderTest::RunTest(const FString&)
{
	if (!GEngine || GEngine->GameViewport || !FSlateApplication::IsInitialized() || !FApp::CanEverRender())
	{
		AddError(TEXT("Roadmap UI test requires a renderer and no active game viewport."));
		return false;
	}
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game)
		{
			AddError(TEXT("Roadmap UI test requires no running gameplay world."));
			return false;
		}
	}
	FIsolatedUiWorld Fixture(TEXT("Kitchen_New"));
	APlayerController* PC = Fixture.AddPlayer();
	if (!TestNotNull(TEXT("Isolated local controller"), PC)) return false;
	UMySaveGame* Save = NewObject<UMySaveGame>(Fixture.Instance);
	Fixture.Instance->curSaveGameData = Save;
	FShopGrowth& Growth = Save->ShopGrowth;
	Growth.ChapterDays = {2, 5};
	Growth.FourStarDays = {1, 2};
	Growth.AchievementDays = {3};
	Growth.ShopName = TEXT("暖阳小店");

	UShopGrowthWidget* Book = CreateWidget<UShopGrowthWidget>(PC);
	if (!TestNotNull(TEXT("Roadmap widget is created for the local player"), Book)) return false;
	Book->AddToViewport();
	UShopGrowthWidget::Toggle(PC);
	TestTrue(TEXT("Book opens for the local player"), UShopGrowthWidget::IsOpenForPlayer(PC));
	TestTrue(TEXT("Roadmap renders at 1920x1080"), SaveTestWidget(Book, FVector2D(1920, 1080),
		TEXT("ShopGrowth_UIValidation_1920.png"), 80));
	TestTrue(TEXT("Roadmap fits a smaller viewport"), SaveTestWidget(Book, FVector2D(1366, 768),
		TEXT("ShopGrowth_UIValidation_1366x768.png"), 80));

	int32 VisibleBars = 0;
	int32 RewardLabels = 0;
	Book->WidgetTree->ForEachWidget([&VisibleBars, &RewardLabels](UWidget* Widget)
	{
		if (const UProgressBar* Bar = Cast<UProgressBar>(Widget))
		{
			const UWidget* MeterSize = Bar->GetParent();
			if (MeterSize && MeterSize->GetVisibility() != ESlateVisibility::Collapsed) ++VisibleBars;
		}
		if (const UTextBlock* Text = Cast<UTextBlock>(Widget))
		{
			const FString Value = Text->GetText().ToString();
			if (Value == TEXT("营业木牌") || Value == TEXT("墙面自研菜单")
				|| Value == TEXT("可命名的门头") || Value == TEXT("金边招牌")) ++RewardLabels;
		}
	});
	TestEqual(TEXT("Only the in-progress chapter shows its progress bar"), VisibleBars, 1);
	TestEqual(TEXT("Every chapter card shows its unlock reward"), RewardLabels, 4);
	UShopGrowthWidget::CloseForPlayer(PC);
	ATutorialTaskManager* Manager = Fixture.World->SpawnActor<ATutorialTaskManager>();
	Manager->DayExtraNotes.Add(INDEX_NONE, FText::FromString(TEXT("Menu checklist fixture")));
	UTutorialGuideWidget::EnsureForPlayer(PC, Manager);
	UTutorialGuideWidget* Guide = FindTestWidget<UTutorialGuideWidget>(Fixture.World, PC);
	if (!TestNotNull(TEXT("Player has a task list"), Guide)) return false;
	TestFalse(TEXT("Checklist has a row to show"), Manager->GetChecklistEntries().IsEmpty());
	for (EPlayerMenuTab Tab : {EPlayerMenuTab::Shop, EPlayerMenuTab::Growth, EPlayerMenuTab::Shop})
	{
		UPlayerMenuWidget::ToggleForPlayer(PC, nullptr, static_cast<int32>(Tab));
		TestTrue(TEXT("Player menu is open"), UPlayerMenuWidget::IsOpenForPlayer(PC));
		TestEqual(TEXT("Requested tab is active"), UShopGrowthWidget::IsOpenForPlayer(PC), Tab == EPlayerMenuTab::Growth);
		Guide->NativeTick(Guide->GetCachedGeometry(), 0.04f);
		TestEqual(TEXT("Active task list stays opaque across menu tabs"), Guide->GetRenderOpacity(), 1.f);
	}
	UPlayerMenuWidget::CloseForPlayer(PC);
	Fixture.Instance->curSaveGameData = nullptr;
	return true;
}

static FAutoConsoleCommand ValidateGrowthUiCommand(
	TEXT("Shoot.ValidateGrowthUI"), TEXT("Render the isolated shop growth roadmap test without starting gameplay."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		FAutomationTestFramework& Framework = FAutomationTestFramework::Get();
		if (Framework.GetCurrentTest())
		{
			UE_LOG(LogTemp, Warning, TEXT("[GrowthUIValidation] Another automation test is running."));
			return;
		}
		Framework.StartTestByName(TEXT("FGrowthRoadmapUiRenderTest"), 0, TEXT("Shoot.UI.GrowthRoadmap"));
		FAutomationTestExecutionInfo Info;
		const bool bSuccess = Framework.StopTest(Info);
		for (const FAutomationExecutionEntry& Entry : Info.GetEntries())
		{
			UE_LOG(LogTemp, Display, TEXT("[GrowthUIValidation] %s"), *Entry.ToString());
		}
		UE_LOG(LogTemp, Display, TEXT("[GrowthUIValidation] Success=%d Errors=%d"), bSuccess, Info.GetErrorTotal());
	}));

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FForestTrialTest, "Shoot.Gameplay.ForestTrial",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FForestTrialTest::RunTest(const FString&)
{
	FIsolatedUiWorld Fixture;
	auto* GI = Fixture.Instance;
	GI->bUseTemporaryKitchenProgress = true;
	GI->curSaveGameData = NewObject<UMySaveGame>(GI);
	GI->foodSystem = NewObject<UFoodSystem>(GI);
	GI->foodSystem->InitMenuData(LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Menu/DT_Menu")));
	GI->foodSystem->InitItemInfoTable(LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Menu/DT_FoodID")));
	auto* Station = Fixture.World->SpawnActor<AResearchStove>();
	Station->Tags.Add(TEXT("ForestTrial"));
	Station->DispatchBeginPlay();
	auto* Basket = Fixture.World->SpawnActor<AOutdoorBasket>();
	UClass* AppleClass = LoadClass<AItemActor>(nullptr, TEXT("/Game/_Demo/Blueprints/Pickable/BP_Apple.BP_Apple_C"));
	UClass* CapClass = LoadClass<AItemActor>(nullptr, TEXT("/Game/_Demo/Blueprints/Pickable/BP_ForestCap.BP_ForestCap_C"));
	if (!TestNotNull(TEXT("Apple class"),AppleClass) || !TestNotNull(TEXT("Forest cap class"),CapClass)) return false;
	TestEqual(TEXT("Two wild items have distinct ingredient identities"), CapClass->GetDefaultObject<AItemActor>()->GetItemID(),11);
	auto* Apple = Fixture.World->SpawnActor<AItemActor>(AppleClass);
	TestEqual(TEXT("Fruit uses the apple row"),Apple->GetItemID(),10);
	TestTrue(TEXT("Reserve the second apple in the basket"),Basket->TryAddItem(Fixture.World->SpawnActor<AItemActor>(AppleClass),1));
	TestTrue(TEXT("Put the first apple on the tray"),Station->AddFood(Apple));
	auto Finish = [&]{ Station->TickActor(3.1f,LEVELTICK_All,Station->PrimaryActorTick); };
	TestTrue(TEXT("Roast starts"),Station->TryStartMatchingResearch());
	TestFalse(TEXT("Name stays undiscovered during cooking"),GI->IsRecipeUnlocked(1014));
	Finish();
	TestTrue(TEXT("Roast reveals baked apple"),GI->IsRecipeUnlocked(1014));
	TestFalse(TEXT("Boiled dish still unknown"),GI->IsRecipeUnlocked(1015));
	TestEqual(TEXT("Remaining apple supplies one portion"),MenuShopping::Portions(Fixture.World,GI->foodSystem->GetMenuData(1014).MenuItems),1);
	Station->Method = ETrialMethod::Boil;
	Station->StoredItemIDs = {10};
	TestTrue(TEXT("Same ingredient accepts the other method"),Station->TryStartMatchingResearch());
	Finish();
	TestTrue(TEXT("Boil reveals stewed apple"),GI->IsRecipeUnlocked(1015));
	Station->StoredItemIDs = {11,0};
	TestTrue(TEXT("Forest specialty accepts shop tomato"),Station->TryStartMatchingResearch());
	Finish();
	TestTrue(TEXT("Forest soup discovered"),GI->IsRecipeUnlocked(1016));
	Station->StoredItemIDs = {10,11};
	TestTrue(TEXT("Unknown combination can be cooked"),Station->TryStartMatchingResearch());
	const auto BeforeFailure = GI->UnlockedRecipeIDs;
	Finish();
	TestTrue(TEXT("A failed trial leaves learned recipes intact"),GI->UnlockedRecipeIDs == BeforeFailure);
	TestTrue(TEXT("Tray clears after failure"),Station->StoredItemIDs.IsEmpty());

	GI->economySystem = NewObject<UEconomySystem>(GI);
	GI->economySystem->Init();
	GI->businessSimulation = NewObject<UBusinessSimulation>(GI);
	GI->businessSimulation->Init(GI->economySystem);
	auto* Time = GI->businessSimulation->TimeSystem.Get();
	Time->SetTickableTickType(ETickableTickType::Never);
	Time->bAutoOpenBusiness = false;
	Time->CloseBusiness();
	Time->Day = 2;
	GI->bLinkSpawnerToWarehouse = false;
	auto* Plant = Fixture.World->SpawnActor<APlant>();
	Plant->PlantInfoRow.DataTable = LoadObject<UDataTable>(nullptr,TEXT("/Game/_Demo/Data/Plants/DT_PlantInfo"));
	Plant->PlantInfoRow.RowName = TEXT("apple_tree");
	auto* Pan = Fixture.World->SpawnActor<ACookingMachine>();
	Pan->MachineID = 1001;
	auto* EggBox = Fixture.World->SpawnActor<AFoodSpawner>();
	EggBox->SpawnItemActorClass = LoadClass<AItemActor>(nullptr,TEXT("/Game/_Demo/Blueprints/Pickable/BP_Egg.BP_Egg_C"));
	EggBox->RemainingCount = 4;
	auto* Orders = Fixture.World->SpawnActor<AOrderSystem>();
	auto* Config = NewObject<ULevelOrderCfg>(GI);
	Config->bEnableDailyMenu = true;
	Config->FixedTutorialThroughDay = 2;
	Config->DailyMenuCapacity = 4;
	Orders->InitCfg(Config);
	Orders->RebuildOrderPool();
	TestFalse(TEXT("Discovery leaves menu choice to the cook"),Orders->GetDailyMenu().Contains(1014));
	TestTrue(TEXT("One apple lets the cook list the dish"),Orders->ToggleDailyMenuDish(1014));
	Time->Day = 3;
	Orders->StartSystem();
	Orders->RebuildOrderPool();
	TestTrue(TEXT("A new day clears the previous listing"),Orders->GetDailyMenu().IsEmpty());
	TestTrue(TEXT("The cook relists the baked apple on day three"),Orders->ToggleDailyMenuDish(1014));
	UClass* GuestType = LoadClass<AGuestCharacter>(nullptr,TEXT("/Game/_Demo/Blueprints/Guest/BP_Guest.BP_Guest_C"));
	auto* Guest = Fixture.World->SpawnActor<AGuestCharacter>(GuestType);
	const auto* Order = Orders->RequestOrderForGuest(Guest);
	TestTrue(TEXT("Next service asks for the listed baked apple"),Order && Order->OrderData.FoodIDs == TArray<int32>{1014});
	TestFalse(TEXT("Last apple cannot be promised to another guest"),Orders->HasUnpromisedIngredients(1014));
	GI->businessSimulation->Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDiscoveryLessonTest, "Shoot.Gameplay.DiscoveryLesson",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDiscoveryLessonTest::RunTest(const FString&)
{
	FIsolatedUiWorld Fixture(TEXT("Kitchen_New"));
	auto* GI = Fixture.Instance;
	GI->bUseTemporaryKitchenProgress = true;
	GI->curSaveGameData = NewObject<UMySaveGame>(GI);
	GI->foodSystem = NewObject<UFoodSystem>(GI);
	GI->foodSystem->InitMenuData(LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Menu/DT_Menu")));
	GI->foodSystem->InitItemInfoTable(LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Menu/DT_FoodID")));
	GI->economySystem = NewObject<UEconomySystem>(GI);
	GI->economySystem->Init();
	GI->businessSimulation = NewObject<UBusinessSimulation>(GI);
	GI->businessSimulation->Init(GI->economySystem);
	auto* Time = GI->businessSimulation->TimeSystem.Get();
	Time->SetTickableTickType(ETickableTickType::Never);
	Time->bAutoOpenBusiness = false;
	Time->CloseBusiness();
	Time->Day = 1;
	GI->bLinkSpawnerToWarehouse = false;
	auto* Level = Fixture.World->SpawnActor<ABaseLevelBP>();
	GI->curLevelBP = Level;
	auto* Orders = Fixture.World->SpawnActor<AOrderSystem>();
	Level->orderSystem = Orders;
	auto* Pan = Fixture.World->SpawnActor<ACookingMachine>();
	Pan->MachineID = 1001;
	auto* EggBox = Fixture.World->SpawnActor<AFoodSpawner>();
	EggBox->SpawnItemActorClass = LoadClass<AItemActor>(nullptr,TEXT("/Game/_Demo/Blueprints/Pickable/BP_Egg.BP_Egg_C"));
	EggBox->RemainingCount = 4;
	auto* Plant = Fixture.World->SpawnActor<APlant>();
	Plant->PlantInfoRow.DataTable = LoadObject<UDataTable>(nullptr,TEXT("/Game/_Demo/Data/Plants/DT_PlantInfo"));
	Plant->PlantInfoRow.RowName = TEXT("apple_tree");
	auto* Cfg = NewObject<ULevelOrderCfg>(GI);
	Cfg->bEnableDailyMenu = true;
	Cfg->DailyMenuCapacity = 4;
	Orders->InitCfg(Cfg);
	Fixture.World->SpawnActor<AGateCounter>();
	auto* Guide = Fixture.World->SpawnActor<ATutorialTaskManager>();
	Guide->TaskTable = LoadObject<UDataTable>(nullptr,TEXT("/Game/_Demo/Data/Tutorial/DT_TutorialTasks"));
	FText Reason;
	auto* PowerSource = Fixture.World->SpawnActor<APowerConnectionPoint>();
	PowerSource->bSource = true;
	PowerSource->SetActorLabel(TEXT("PowerOutlet_Plant"));
	auto* KitchenInlet = Fixture.World->SpawnActor<APowerConnectionPoint>();
	KitchenInlet->SetActorLabel(TEXT("PowerInlet_Restaurant"));
	TestFalse(TEXT("First opening still waits for menu review"), Guide->CanOpenForTutorial(Reason));
	TestTrue(TEXT("Opening hint points to the daily menu"), Reason.ToString().Contains(TEXT("今日菜单")));
	for (const auto& Entry : Guide->GetChecklistEntries())
		TestFalse(TEXT("The tutorial skips kitchen power"), Entry.Text.ToString().Contains(TEXT("通电")));
	ATutorialTaskManager::NotifyAction(Fixture.World, ETutorialTaskType::ViewDailyMenu, -1);
	TestTrue(TEXT("Reviewing the menu permits opening with no cable connected"), Guide->CanOpenForTutorial(Reason));
	Time->Day = 2;
	Orders->RebuildOrderPool();
	TestTrue(TEXT("Day two also starts with an empty menu"), Orders->GetDailyMenu().IsEmpty());
	TestTrue(TEXT("The cook lists a dish before opening"), Orders->ToggleDailyMenuDish(1001));
	// A legacy save may contain the old day-two harvest/research checklist.
	for (int32 Step : {1, 2, 3, 4, 5, 101, 102, 103, 104, 105})
		GI->curSaveGameData->TutorialDays.FindOrAdd(2).Steps.Add(Step, 1);
	TestTrue(TEXT("No ingredients or discovery needed to open on day two"), Guide->CanOpenForTutorial(Reason));
	const auto CountDone = [&] {
		Guide->Tick(.6f);
		int32 Count = 0;
		for (const auto& Step : Guide->GetVisibleChecklistEntries()) Count += Step.bCompleted;
		return Count;
	};
	TestEqual(TEXT("No starter dish is mistaken for research"), CountDone(), 0);
	TestEqual(TEXT("Discovery replaces the legacy checklist with three goals"), Guide->GetVisibleChecklistEntries().Num(), 3);
	TestTrue(TEXT("Discovery still admits a guest when one is waiting"), Guide->CanAdmitDayTwoGuest(1));
	TestFalse(TEXT("Discovery does not flood the kitchen after removing old service tasks"), Guide->CanAdmitDayTwoGuest(2));
	Plant->DispatchBeginPlay();
	TestTrue(TEXT("The gathering destination has ripe wild apples"), Plant->CanHarvest());
	GI->DiscoveredItemKeys.AddUnique(TEXT("10"));
	Guide->Tick(.6f);
	TestTrue(TEXT("Previously discovered but exhausted apples lead back to gathering"), Guide->GetFocusActor() == Plant);
	auto* Journal = Fixture.World->SpawnActor<AResearchStove>();
	Journal->Tags.Add(TEXT("RecipeJournal"));
	Journal->StoredItemIDs = {10};
	Guide->Tick(.6f);
	TestTrue(TEXT("An apple already on the research tray can be cooked"), Guide->GetFocusActor() == Journal);
	Journal->StoredItemIDs.Reset();
	auto* Basket = Fixture.World->SpawnActor<AOutdoorBasket>();
	auto* AppleClass = LoadClass<AItemActor>(nullptr,TEXT("/Game/_Demo/Blueprints/Pickable/BP_Apple.BP_Apple_C"));
	auto* Apple = Fixture.World->SpawnActor<AItemActor>(AppleClass);
	Basket->TryAddItem(Apple,1);
	Guide->Tick(.6f);
	TestTrue(TEXT("One apple is enough to start exploring without a forced gathering quota"), Guide->GetFocusActor() == Journal);
	Basket->BasketItems.Reset();
	Guide->Tick(.6f);
	TestTrue(TEXT("Spending the last apple restores the gathering route"), Guide->GetFocusActor() == Plant);
	ShopGrowth::RecordResearch(*GI, MenuShopping::RoastApple);
	GI->UnlockRecipes({MenuShopping::RoastApple});
	TestEqual(TEXT("Learning the recipe only completes research"), CountDone(), 1);
	TestTrue(TEXT("Known recipe without sale ingredients points back to the ingredient source"), Guide->GetFocusActor() == Plant);
	Basket->TryAddItem(Fixture.World->SpawnActor<AItemActor>(AppleClass),1);
	TestTrue(TEXT("Player lists the new dish"), Orders->ToggleDailyMenuDish(MenuShopping::RoastApple));
	const int32 PreviousPick = Orders->GetChefRecommendation();
	TestNotEqual(TEXT("Newly listed dish does not replace the recommendation"), PreviousPick, MenuShopping::RoastApple);
	int32 MenuRefreshes = 0;
	const auto Watch = Orders->OnDailyMenuRefreshed.AddLambda([&MenuRefreshes] { ++MenuRefreshes; });
	TestTrue(TEXT("Choose the listed apple as the chef's pick"), Orders->SetChefRecommendation(MenuShopping::RoastApple));
	TestEqual(TEXT("Notify the menu and wall immediately"), MenuRefreshes, 1);
	Orders->OnDailyMenuRefreshed.Remove(Watch);
	TestEqual(TEXT("The save remembers the chosen dish"), GI->curSaveGameData->DailyMenuChefPickID, MenuShopping::RoastApple);
	auto* Restored = Fixture.World->SpawnActor<AOrderSystem>();
	Restored->InitCfg(Cfg);
	TestEqual(TEXT("Reopening the restaurant restores the pick"), Restored->GetChefRecommendation(), MenuShopping::RoastApple);
	auto* Posters = CreateWidget<UDailyMenuPosters>(Fixture.AddPlayer());
	Posters->TakeWidget();
	auto CheckPoster = [&](int32 ExpectedDish)
	{
		Posters->Draw(Orders->GetDailyMenu(), Orders->GetChefRecommendation());
		int32 RibbonCount = 0;
		bool bCorrectDish = false;
		Posters->WidgetTree->ForEachWidget([&](UWidget* Widget)
		{
			const auto* Caption = Cast<UTextBlock>(Widget);
			if (!Caption || Caption->GetText().ToString() != TEXT("主厨推荐")) return;
			++RibbonCount;
			auto* Card = Caption->GetParent()->GetParent();
			for (UWidget* Child : Card->GetAllChildren())
				if (const auto* Name = Cast<UTextBlock>(Child))
					bCorrectDish |= Name->GetText().ToString() == GI->foodSystem->GetMenuData(ExpectedDish).FoodName;
		});
		TestEqual(TEXT("Exactly one poster carries the recommendation ribbon"), RibbonCount, 1);
		TestTrue(TEXT("The ribbon is on the selected dish's poster"), bCorrectDish);
	};
	CheckPoster(MenuShopping::RoastApple);
	Orders->SetChefRecommendation(PreviousPick);
	CheckPoster(PreviousPick);
	Orders->SetChefRecommendation(MenuShopping::RoastApple);
	TestEqual(TEXT("Posting the recipe doesn't count as serving"), CountDone(), 2);
	TestTrue(TEXT("Player can take down the poster"), Orders->ToggleDailyMenuDish(MenuShopping::RoastApple));
	TestFalse(TEXT("Unlisted dish cannot be recommended"), Orders->SetChefRecommendation(MenuShopping::RoastApple));
	CheckPoster(PreviousPick);
	TestEqual(TEXT("Guide returns to menu wall"), CountDone(), 1);
	Orders->ToggleDailyMenuDish(MenuShopping::RoastApple);
	Orders->StartSystem();
	auto Serve = [&](int32 Dish){
		auto* Ticket = NewObject<UOrderHandle>(Orders);
		Ticket->OrderData.FoodIDs = {Dish};
		Ticket->InitializePatience(Cfg, 2);
		Orders->waitList.Add(Ticket);
		return Orders->PushFoods({Dish});
	};
	TestTrue(TEXT("Ordinary dish delivered"), Serve(1001));
	TestEqual(TEXT("An egg does not finish the lesson"), CountDone(), 2);
	TestTrue(TEXT("Discovered dish delivered"), Serve(MenuShopping::RoastApple));
	TestEqual(TEXT("Serving completes all three steps"), CountDone(), 3);
	GI->businessSimulation->Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDailyMenuRecommendationsTest, "Shoot.Gameplay.DailyMenuRecommendations",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDailyMenuRecommendationsTest::RunTest(const FString&)
{
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game)
		{
			AddError(TEXT("Daily menu validation requires no running gameplay world."));
			return false;
		}
	FDailyMenuSupply Supply;
	const TMap<int32,int32> TwoItems = {{0,2},{1,1}};
	Supply.Ingredients = {{0,10},{1,3}};
	TestEqual(TEXT("Limiting ingredient determines servings"),Supply.RemainingServings(1001,TwoItems),3);
	Supply.ReserveDish(1001,TwoItems);
	TestEqual(TEXT("Accepted orders reserve every ingredient"),Supply.RemainingServings(1001,TwoItems),2);
	Supply.Prepared.Add(1001,1);
	const int32 RawBefore = Supply.Ingredients[0];
	Supply.ReserveDish(1001,TwoItems);
	TestEqual(TEXT("Prepared food satisfies the promise before raw materials"),Supply.Ingredients[0],RawBefore);
	TestEqual(TEXT("The prepared serving cannot be promised twice"),Supply.Prepared[1001],0);
	Supply.Ingredients = {{0,MAX_int32},{1,MAX_int32}};
	Supply.ReserveDish(1001,TwoItems);
	TestEqual(TEXT("Unlimited supplies retain their sentinel"),Supply.RemainingServings(1001,TwoItems),MAX_int32);
	Supply.Ingredients[1] = 2;
	TestEqual(TEXT("Finite ingredients still limit unlimited sources"),Supply.RemainingServings(1001,TwoItems),2);
	Supply.Ingredients[1] = -1;
	TestEqual(TEXT("Overcommitted materials never show negative servings"),Supply.RemainingServings(1001,TwoItems),0);

	FIsolatedUiWorld Fixture(TEXT("DailyMenuAutomation"));
	auto* GI = Fixture.Instance;
	GI->bUseTemporaryKitchenProgress = true;
	GI->bLinkSpawnerToWarehouse = false;
	GI->curSaveGameData = NewObject<UMySaveGame>(GI);
	GI->foodSystem = NewObject<UFoodSystem>(GI);
	auto* Table = NewObject<UDataTable>(GI);
	Table->RowStruct = FMenuData::StaticStruct();
	FMenuData First{};
	First.FoodID = 1001;
	First.FoodName = TEXT("番茄小炒");
	First.Price = 100;
	First.MenuItems = {{0,1}};
	First.CookedActorClass = AItemActor::StaticClass();
	First.MachineID = 0;
	First.Probabilitys = 1.f;
	First.MaxWaitTime = 60.f;
	Table->AddRow(TEXT("1001"),First);
	FMenuData Second = First;
	Second.FoodID = 1002;
	Second.FoodName = TEXT("番茄浓汤");
	Second.Price = 80;
	Second.MenuItems = {{0,2}};
	Table->AddRow(TEXT("1002"),Second);
	GI->foodSystem->InitMenuData(Table);
	GI->foodSystem->InitItemInfoTable(LoadObject<UDataTable>(nullptr,TEXT("/Game/_Demo/Data/Menu/DT_FoodID")));
	GI->economySystem = NewObject<UEconomySystem>(GI);
	GI->economySystem->Init();
	GI->businessSimulation = NewObject<UBusinessSimulation>(GI);
	GI->businessSimulation->Init(GI->economySystem);
	auto* Time = GI->businessSimulation->TimeSystem.Get();
	Time->SetTickableTickType(ETickableTickType::Never);
	Time->bAutoOpenBusiness = false;
	Time->CloseBusiness();
	Time->Day = 4;
	auto* Box = Fixture.World->SpawnActor<AFoodSpawner>();
	Box->SpawnItemActorClass = LoadClass<AItemActor>(nullptr,TEXT("/Game/_Demo/Blueprints/Pickable/BP_Tomato.BP_Tomato_C"));
	Box->RemainingCount = 12;
	auto* Orders = Fixture.World->SpawnActor<AOrderSystem>();
	auto* Config = NewObject<ULevelOrderCfg>(GI);
	Config->bEnableDailyMenu = true;
	Config->FixedTutorialThroughDay = 1;
	Orders->InitCfg(Config);
	if (!TestTrue(TEXT("No dish is listed by default"),Orders->GetDailyMenu().IsEmpty())) return false;
	if (!TestTrue(TEXT("The player lists the first dish"),Orders->ToggleDailyMenuDish(1001))) return false;
	if (!TestTrue(TEXT("The player lists the second dish"),Orders->ToggleDailyMenuDish(1002))) return false;
	if (!TestEqual(TEXT("Both player-listed dishes are on the menu"),Orders->GetDailyMenu().Num(),2)) return false;
	const int32 Pick = Orders->GetSystemRecommendation();
	if (!TestTrue(TEXT("The daily system pick is listed"),Orders->GetDailyMenu().Contains(Pick))) return false;
	const int32 Other = Pick == 1001 ? 1002 : 1001;
	const int32 Base = GI->foodSystem->GetMenuData(Pick).Price;
	TestEqual(TEXT("Only the system pick gets the daily premium"),Orders->GetDishPrice(Pick),FMath::RoundToInt(Base * 1.2f));
	TestEqual(TEXT("Other dishes retain normal prices"),Orders->GetDishPrice(Other),GI->foodSystem->GetMenuData(Other).Price);
	Orders->RebuildOrderPool();
	TestEqual(TEXT("Refreshing cannot reroll the daily pick"),Orders->GetSystemRecommendation(),Pick);
	auto* Restored = Fixture.World->SpawnActor<AOrderSystem>();
	Restored->InitCfg(Config);
	TestEqual(TEXT("Loading restores the same daily recommendation"),Restored->GetSystemRecommendation(),Pick);
	TestEqual(TEXT("The recommendation day is persisted"),GI->curSaveGameData->DailyMenuSystemPickDay,4);
	TestTrue(TEXT("System and chef recommendations can overlap"),Orders->SetChefRecommendation(Pick));
	TestEqual(TEXT("Chef selection does not change the daily price"),Orders->GetDishPrice(Pick),FMath::RoundToInt(Base * 1.2f));
	TestEqual(TEXT("One tomato supplies twelve small dishes"),Orders->GetRemainingServings(1001),12);
	TestEqual(TEXT("Two tomatoes supply six soups"),Orders->GetRemainingServings(1002),6);

	int32 ChefOrders = 0;
	for (int32 I = 0; I < 6000; ++I)
	{
		const auto* Next = Orders->GetRandomOrder();
		if (!TestNotNull(TEXT("Stocked menu produces random orders"),Next)) return false;
		ChefOrders += Next->FoodIDs[0] == Pick;
	}
	TestTrue(TEXT("A two-dish menu gives the chef pick a meaningful majority, including repeats"),ChefOrders > 3300 && ChefOrders < 4500);
	GI->curSaveGameData->TastedFoodIDs = {1001,1002};
	Orders->OrderPool = {FOrderData{}};
	Orders->OrderPool[0].FoodIDs = {Pick};
	Orders->OrderWeights = {1.f};
	Orders->IsStarted = true;
	auto* Guest = Fixture.World->SpawnActor<AGuestCharacter>(LoadClass<AGuestCharacter>(nullptr,
		TEXT("/Game/_Demo/Blueprints/Guest/BP_Guest.BP_Guest_C")));
	auto* Accepted = Orders->RequestOrderForGuest(Guest);
	if (!TestNotNull(TEXT("A guest accepts the recommended dish"),Accepted)) return false;
	TestEqual(TEXT("The accepted dish follows the chosen random pool"),Accepted->OrderData.FoodIDs[0],Pick);
	TestEqual(TEXT("Order display uses the premium"),Accepted->GetOrderPrice(),Orders->GetDishPrice(Pick));
	TestEqual(TEXT("Failure penalties retain the normal base"),Accepted->GetBaseOrderPrice(),Base);
	const int32 PromisedTomatoes = GI->foodSystem->GetMenuData(Pick).MenuItems[0];
	TestEqual(TEXT("Accepted dishes reduce shared raw materials"),Orders->GetUnpromisedSupply().Ingredients[0],12-PromisedTomatoes);
	const int32 LockedPrice = Accepted->GetOrderPrice();
	Orders->StopSystem();
	Time->Day = 5;
	Orders->TickActor(.01f,LEVELTICK_All,Orders->PrimaryActorTick);
	TestEqual(TEXT("A new day starts without a recommendation until the player lists dishes"),Orders->GetSystemRecommendation(),int32(INDEX_NONE));
	const int32 NextDayFirst = Pick == 1001 ? 1002 : 1001;
	TestTrue(TEXT("The player lists the first dish for the new day"),Orders->ToggleDailyMenuDish(NextDayFirst));
	TestTrue(TEXT("The player lists the second dish for the new day"),Orders->ToggleDailyMenuDish(Pick));
	TestTrue(TEXT("Preparation updates the next day's recommendation before business opens"),Orders->GetSystemRecommendation() != INDEX_NONE);
	TestNotEqual(TEXT("The next day recommends a different dish when possible"),Orders->GetSystemRecommendation(),Pick);
	TestEqual(TEXT("Yesterday's special returns to normal price"),Orders->GetDishPrice(Pick),Base);
	TestEqual(TEXT("Already accepted prices remain locked across days and refreshes"),Accepted->GetOrderPrice(),LockedPrice);
	Accepted->SetWildOrder(2.f);
	TestEqual(TEXT("Existing wild modifiers apply after the daily premium"),Accepted->GetOrderPrice(),LockedPrice*2);
	Accepted->waitTime = Accepted->GetOrderMaxWaitTime()+1.f;
	TestEqual(TEXT("Late settlement discounts the agreed premium price"),Accepted->GetOrderSettlementPrice(),FMath::RoundToInt(LockedPrice*2*.8f));
	Orders->waitList.Reset();
	Box->RemainingCount = 1;
	Orders->RebuildOrderPool();
	Orders->OrderPool = {FOrderData{}};
	Orders->OrderPool[0].FoodIDs = {1001,1001};
	Orders->OrderWeights = {1.f};
	TestNull(TEXT("A multi-dish order cannot promise the same final ingredient twice"),Orders->GetRandomOrder());
	auto* Pan = Fixture.World->SpawnActor<ACookingMachine>();
	Pan->TargetMenuData = First;
	Pan->IsFull = true;
	Pan->IsFinish = true;
	Box->RemainingCount = 0;
	TestEqual(TEXT("A prepared serving remains available after raw stock is exhausted"),Orders->GetRemainingServings(1001),1);
	auto* Pending = NewObject<UOrderHandle>(Orders);
	Pending->OrderData.FoodIDs = {1001};
	Pending->RefreshOrderStats();
	Pending->InitializePatience(Config,5);
	Orders->waitList.Add(Pending);
	TestEqual(TEXT("An accepted order reserves the last prepared serving"),Orders->GetRemainingServings(1001),0);
	Orders->waitList.Reset();
	Pan->IsFull = false;
	Box->RemainingCount = 12;
	Orders->RebuildOrderPool();
	auto* PC = Fixture.AddPlayer();
	auto* Gate = Fixture.World->SpawnActor<AGateCounter>();
	auto* Menu = CreateWidget<UGateMenuWidget>(PC);
	if (!TestTrue(TEXT("The actual menu opens"),Menu->Open(Gate,Orders))) return false;
	UFieldCatalogWidget* Catalog = nullptr;
	Menu->WidgetTree->ForEachWidget([&Catalog](UWidget* Widget)
	{
		if (auto* Found = Cast<UFieldCatalogWidget>(Widget)) Catalog = Found;
	});
	if (!TestNotNull(TEXT("The menu contains the catalog"),Catalog)) return false;
	auto Shows = [Catalog](const FString& Expected)
	{
		bool bFound = false;
		Catalog->WidgetTree->ForEachWidget([&](UWidget* Widget)
		{
			const auto* Text = Cast<UTextBlock>(Widget);
			bFound |= Text && Text->GetText().ToString().Contains(Expected);
		});
		return bFound;
	};
	TestTrue(TEXT("Menu shows remaining servings"),Shows(TEXT("还能供应 12 份")));
	TestTrue(TEXT("Menu shows per-serving ingredient quantities and stock"),Shows(TEXT("每份需 1 个 / 库存 12 / 可用 12")));
	auto ClickMenuAction = [Catalog](const FString& Caption)
	{
		UButton* Button = nullptr;
		Catalog->WidgetTree->ForEachWidget([&](UWidget* Widget)
		{
			auto* Candidate = Cast<UButton>(Widget);
			const auto* Label = Candidate ? Cast<UTextBlock>(Candidate->GetContent()) : nullptr;
			if (Label && Label->GetText().ToString() == Caption) Button = Candidate;
		});
		if (!Button || !Button->GetIsEnabled()) return false;
		Button->OnClicked.Broadcast();
		return true;
	};
	TestTrue(TEXT("Material descriptions do not disable a valid menu action"),ClickMenuAction(TEXT("下架")));
	TestTrue(TEXT("A stocked dish can be listed again through the menu"),ClickMenuAction(TEXT("上架")));
	TestTrue(TEXT("The chef recommendation button remains usable"),ClickMenuAction(TEXT("设为主厨推荐")));
	TestEqual(TEXT("The button updates the chef pick immediately"),Orders->GetChefRecommendation(),1001);
	TestTrue(TEXT("System and chef recommendations stay visible after the player relists"),Shows(TEXT("系统推荐")) && Shows(TEXT("主厨推荐")));
	if (FApp::CanEverRender() && !FParse::Param(FCommandLine::Get(),TEXT("nullrhi")))
		TestTrue(TEXT("Full menu renders at a smaller viewport"),SaveTestWidget(Menu,FVector2D(1280,720),TEXT("DailyMenu_Recommendations.png"),8));
	Box->RemainingCount = 0;
	Fixture.World->GetTimerManager().Tick(0.f);
	{
		TGuardValue<uint64> NextFrame(GFrameCounter, GFrameCounter + 1);
		Fixture.World->GetTimerManager().Tick(.6f);
	}
	TestTrue(TEXT("An open menu updates live stock without a menu action"),Shows(TEXT("还能供应 0 份")));
	Menu->RemoveFromParent();
	TestFalse(TEXT("Closing releases the menu cursor"),PC->bShowMouseCursor);
	Box->RemainingCount = 12;
	Time->Day = 1;
	Orders->RebuildOrderPool();
	TestEqual(TEXT("Fixed teaching days have no system premium"),Orders->GetSystemRecommendation(),int32(INDEX_NONE));
	TestEqual(TEXT("Teaching dish retains its base price"),Orders->GetDishPrice(1001),100);
	return true;
}

static FAutoConsoleCommand ValidateDailyMenuCommand(
	TEXT("Shoot.ValidateDailyMenu"), TEXT("Verify daily recommendations, reservations and the actual menu without starting PIE."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		FAutomationTestFramework& Framework = FAutomationTestFramework::Get();
		if (Framework.GetCurrentTest()) return;
		Framework.StartTestByName(TEXT("FDailyMenuRecommendationsTest"),0,TEXT("Shoot.Gameplay.DailyMenuRecommendations"));
		FAutomationTestExecutionInfo Info;
		const bool bSuccess = Framework.StopTest(Info);
		for (const FAutomationExecutionEntry& Entry : Info.GetEntries())
			UE_LOG(LogTemp,Display,TEXT("[DailyMenuValidation] %s"),*Entry.ToString());
		UE_LOG(LogTemp,Display,TEXT("[DailyMenuValidation] Success=%d Errors=%d"),bSuccess,Info.GetErrorTotal());
	}));

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMenuShoppingTest, "Shoot.Gameplay.MenuShopping",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FMenuShoppingTest::RunTest(const FString&)
{
	FIsolatedUiWorld Fixture;
	auto* GI = Fixture.Instance;
	GI->bUseTemporaryKitchenProgress = true;
	GI->curSaveGameData = NewObject<UMySaveGame>(GI);
	GI->foodSystem = NewObject<UFoodSystem>(GI);
	GI->foodSystem->InitMenuData(LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Menu/DT_Menu.DT_Menu")));
	GI->foodSystem->InitItemInfoTable(LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Menu/DT_FoodID.DT_FoodID")));
	GI->economySystem = NewObject<UEconomySystem>(GI);
	auto* Economy = GI->economySystem.Get();
	Economy->DefaultConfig.IngredientCostRate = .2f;
	Economy->Init();
	GI->businessSimulation = NewObject<UBusinessSimulation>(GI);
	GI->businessSimulation->Init(Economy);
	auto* Time = GI->businessSimulation->TimeSystem.Get();
	Time->SetTickableTickType(ETickableTickType::Never);
	Time->bAutoOpenBusiness = false;
	Time->CloseBusiness();
	Time->Day = 2;
	GI->bLinkSpawnerToWarehouse = false;
	auto* Box = Fixture.World->SpawnActor<AFoodSpawner>();
	Box->SpawnItemActorClass = LoadClass<AItemActor>(nullptr, TEXT("/Game/_Demo/Blueprints/Pickable/BP_Tomato.BP_Tomato_C"));
	Box->RemainingCount = 0;
	auto* Fridge = Fixture.World->SpawnActor<AStorageWarehouse>();
	auto* Pan = Fixture.World->SpawnActor<ACookingMachine>();
	Pan->MachineID = 1002;
	auto* EggPan = Fixture.World->SpawnActor<ACookingMachine>();
	EggPan->MachineID = 1001;
	auto* EggBox = Fixture.World->SpawnActor<AFoodSpawner>();
	EggBox->SpawnItemActorClass = LoadClass<AItemActor>(nullptr, TEXT("/Game/_Demo/Blueprints/Pickable/BP_Egg.BP_Egg_C"));
	EggBox->RemainingCount = 5;
	auto* Juicer = Fixture.World->SpawnActor<ACookingMachine>();
	Juicer->MachineID = Juicer->RequiredShopItemID = EconomyShopItemIDs::Juicer;
	auto* Corn = Fixture.World->SpawnActor<AFoodSpawner>();
	Corn->SpawnItemActorClass = LoadClass<AItemActor>(nullptr, TEXT("/Game/_Demo/Blueprints/Pickable/BP_Yumi.BP_Yumi_C"));
	Corn->RemainingCount = 2;
	auto* Orders = Fixture.World->SpawnActor<AOrderSystem>();
	auto* Cfg = NewObject<ULevelOrderCfg>(GI);
	Cfg->bEnableDailyMenu = true;
	Cfg->FixedTutorialThroughDay = 2;
	Cfg->DailyMenuCapacity = 4;
	Orders->InitCfg(Cfg);
	TestEqual(TEXT("No purchase prompt on day two"), MenuShopping::TomatoesMissing(*Orders), 0);
	Time->Day = 3;
	Orders->RebuildOrderPool();
	TestFalse(TEXT("Empty box cannot prepare soup"), Orders->CanPrepareDishToday(MenuShopping::TomatoSoup));
	TestEqual(TEXT("Two bowls need two tomatoes"), MenuShopping::TomatoesMissing(*Orders), 2);
	Box->RemainingCount = 1;
	TestEqual(TEXT("One in stock reduces the quote"), MenuShopping::TomatoesMissing(*Orders), 1);
	Box->RemainingCount = 0;
	bool bAvailable = false;
	const int32 Price = UShopScreenWidget::GetIngredientPrice(0, bAvailable);
	FString Message;
	GI->curSaveGameData->Money = 0;
	Economy->Load();
	TestFalse(TEXT("No cash leaves the fridge empty"), MenuShopping::BuyTomatoes(*Orders, Message));
	Economy->AddMoney(1000, EMoneySource::Debug);
	auto* Level = Fixture.World->SpawnActor<ABaseLevelBP>();
	GI->curLevelBP = Level;
	Level->orderSystem = Orders;
	auto* PC = Fixture.AddPlayer();
	auto* Book = CreateWidget<URecipeBookWidget>(PC);
	Book->TakeWidget();
	Book->Refresh();
	Book->SelectDish(MenuShopping::TomatoSoup);
	if (FApp::CanEverRender() && !FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
	{
		#if WITH_EDITOR
		FAssetCompilingManager::Get().FinishAllCompilation();
#endif
		Book->SelectDish(1001);
		TestTrue(TEXT("Known recipe layout renders"), SaveTestWidget(Book,FVector2D(1440,810),TEXT("RecipeBook_Known.png"),3));
		Book->SelectDish(MenuShopping::ForestSoup);
		TestTrue(TEXT("Unknown recipe layout renders"), SaveTestWidget(Book,FVector2D(1280,720),TEXT("RecipeBook_Unknown.png"),3));
		Book->SelectDish(MenuShopping::TomatoSoup);
	}
	auto* Journal = Fixture.World->SpawnActor<AResearchStove>();
	Journal->Tags.Add(TEXT("RecipeJournal"));
	auto* Trial = Fixture.World->SpawnActor<AResearchStove>();
	Trial->SetActorLocation(Journal->GetActorLocation()+FVector(220,0,0));
	Trial->Tags.Add(TEXT("ForestTrial"));
	auto* ReaderType = LoadClass<AShootCharacter>(nullptr,TEXT("/Game/_Demo/Blueprints/Character/BP_RobotCharacter.BP_RobotCharacter_C"));
	auto* Reader = Fixture.World->SpawnActor<AShootCharacter>(ReaderType,FVector(0,500,300),FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Local cook can open the book"),Reader)) return false;
	PC->Possess(Reader);
	Reader->SetOverlappingResearchStove(Journal);
	Book->SelectDish(MenuShopping::ForestSoup);
	auto FindAction = [&](const FString& Caption) -> UButton*
	{
		UButton* Found = nullptr;
		Book->WidgetTree->ForEachWidget([&](UWidget* W)
		{
			auto* B = Cast<UButton>(W);
			const auto* L = B ? Cast<UTextBlock>(B->GetContent()) : nullptr;
			if (B && ((L && L->GetText().ToString() == Caption) || B->GetToolTipText().ToString() == Caption)) Found = B;
		});
		return Found;
	};
	auto Click = [&](const FString& Caption)
	{
		auto* B = FindAction(Caption);
		if (!TestTrue(*Caption,B && B->GetIsEnabled())) return false;
		B->OnClicked.Broadcast(); return true;
	};
	const bool Render = FApp::CanEverRender() && !FParse::Param(FCommandLine::Get(), TEXT("nullrhi"));
	if (!Click(TEXT("探索菜肴"))) return false;
	if (Render) TestTrue(TEXT("Empty exploration renders"),SaveTestWidget(Book,FVector2D(1440,810),TEXT("RecipeBook_Explore.png"),3));
	auto* Empty = FindAction(TEXT("请选择食材"));
	TestTrue(TEXT("Empty pot cannot cook"),Empty && !Empty->GetIsEnabled());
	const int32 EggID = EggBox->SpawnItemActorClass->GetDefaultObject<AItemActor>()->GetItemID();
	const FString Egg = GI->foodSystem->GetItemDisplayName(EggID);
	if (!Click(Egg)) return false;
	if (Render) TestTrue(TEXT("Selected ingredient renders"),SaveTestWidget(Book,FVector2D(1440,810),TEXT("RecipeBook_Selected.png"),3));
	if (!Click(TEXT("− 1")) || !Click(Egg) || !Click(TEXT("返回菜谱册"))) return false;
	TestEqual(TEXT("Browsing and backing out spend nothing"),EggBox->RemainingCount,5);
	if (!Click(TEXT("探索菜肴")) || !Click(Egg) || !Click(TEXT("⇄   烧烤炉 · 烤")) || !Click(TEXT("开始烹饪"))) return false;
	TestTrue(TEXT("Journal starts a single ingredient on the actual station"),Trial->bResearching && Trial->StoredItemIDs == TArray<int32>{EggID} && Trial->Method == ETrialMethod::Boil);
	TestTrue(TEXT("Book stays empty"),Journal->StoredItemIDs.IsEmpty());
	TestEqual(TEXT("Confirm spends just one egg"),EggBox->RemainingCount,4);
	TestNull(TEXT("No result before the timer finishes"),FindAction(TEXT("返回")));
	Trial->TickActor(3.1f,LEVELTICK_All,Trial->PrimaryActorTick);
	auto ShowsResult = [Book](const FString& Expected)
	{
		bool bFound = false;
		Book->WidgetTree->ForEachWidget([&](UWidget* Widget)
		{
			const auto* Text = Cast<UTextBlock>(Widget);
			if (Text && Text->GetText().ToString() == Expected) bFound = true;
		});
		return bFound;
	};
	TestTrue(TEXT("Unrelated ingredients get a neutral observation"), ShowsResult(TEXT("这些味道不太合拍，试试换一种搭配。")));
	if (!Click(TEXT("返回"))) return false;
	auto AddRecipe = [&](int32 Dish, ETrialMethod Method)
	{
		auto& Recipe = Trial->Recipes.AddDefaulted_GetRef();
		Recipe.RequiredItems = GI->foodSystem->GetMenuData(Dish).MenuItems;
		Recipe.UnlockFoodID = Dish;
		Recipe.Method = Method;
	};
	AddRecipe(MenuShopping::StewedApple, ETrialMethod::Boil);
	AddRecipe(MenuShopping::RoastApple, ETrialMethod::Roast);
	AddRecipe(MenuShopping::ForestSoup, ETrialMethod::Boil);
	AddRecipe(1001, ETrialMethod::Fry);
	AddRecipe(1003, ETrialMethod::Fry);
	auto TryCombination = [&](TArray<int32> Items, ETrialMethod Method, const FString& Expected)
	{
		Trial->StoredItemIDs = MoveTemp(Items);
		Trial->Method = Method;
		FString Hint;
		const auto Binding = Trial->TrialResult.AddLambda([&](int32 Dish, const FString& Detail)
		{
			TestEqual(TEXT("Hint does not unlock a dish"), Dish, INDEX_NONE);
			Hint = Detail;
		});
		TestTrue(TEXT("Can try this combination"), Trial->TryStartMatchingResearch());
		TestTrue(TEXT("No hints before cooking finishes"), Hint.IsEmpty());
		Trial->TickActor(3.1f,LEVELTICK_All,Trial->PrimaryActorTick);
		Trial->TrialResult.Remove(Binding);
		TestEqual(TEXT("Observation matches ingredients and method"), Hint, Expected);
	};
	TryCombination({10}, ETrialMethod::Fry, TEXT("这种食材直接烤，似乎更能激发香味。"));
	TryCombination({0}, ETrialMethod::Boil, TEXT("味道有些单调，也许可以加点菌菇。"));
	TryCombination({0,0}, ETrialMethod::Boil, TEXT("这些味道不太合拍，试试换一种搭配。"));
	if (!Click(TEXT("探索菜肴")) || !Click(Egg) || !Click(TEXT("⇄   烧烤炉 · 烤")) || !Click(TEXT("⇄   煮锅 · 煮")) || !Click(TEXT("开始烹饪"))) return false;
	TestTrue(TEXT("Frying selects the third method"),Trial->Method == ETrialMethod::Fry);
	Trial->TickActor(3.1f,LEVELTICK_All,Trial->PrimaryActorTick);
	TestTrue(TEXT("Starter dish is already in the book"), ShowsResult(TEXT("这道菜已经记录在菜谱册中。")));
	if (!Click(TEXT("返回"))) return false;
	Box->RemainingCount = 2;
	const FString Tomato = GI->foodSystem->GetItemDisplayName(0);
	if (!Click(TEXT("探索菜肴")) || !Click(Tomato) || !Click(TEXT("⇄   烧烤炉 · 烤")) || !Click(TEXT("开始烹饪"))) return false;
	Trial->TickActor(3.1f,LEVELTICK_All,Trial->PrimaryActorTick);
	TestTrue(TEXT("Missing mushroom hint reaches the result panel"), ShowsResult(TEXT("味道有些单调，也许可以加点菌菇。")));
	if (Render) TestTrue(TEXT("Hint panel renders"),SaveTestWidget(Book,FVector2D(1440,810),TEXT("RecipeBook_Hint.png"),3));
	if (!Click(TEXT("返回"))) return false;
	FString SuccessSupply;
	const auto SupplyListener = Trial->TrialResult.AddLambda([&SuccessSupply](int32 Dish, const FString& Detail)
	{
		if (Dish == 1003) SuccessSupply = Detail;
	});
	if (!Click(TEXT("探索菜肴")) || !Click(Egg) || !Click(Tomato) || !Click(TEXT("⇄   烧烤炉 · 烤")) || !Click(TEXT("⇄   煮锅 · 煮")) || !Click(TEXT("开始烹饪"))) return false;
	Trial->TickActor(3.1f,LEVELTICK_All,Trial->PrimaryActorTick);
	Trial->TrialResult.Remove(SupplyListener);
	TestTrue(TEXT("New combination unlocks a recipe"),GI->IsRecipeUnlocked(1003));
	TryCombination({0,EggID}, ETrialMethod::Fry, TEXT("这道菜已经记录在菜谱册中。"));
	bool bSuccessShown = false;
	Book->WidgetTree->ForEachWidget([&](UWidget* W) {
		const auto* L = Cast<UTextBlock>(W);
		bSuccessShown |= L && L->GetText().ToString() == TEXT("研究成功");
	});
	TestTrue(TEXT("A matched trial reports success"),bSuccessShown);
	TestTrue(TEXT("Success retains the station's remaining supply feedback"), !SuccessSupply.IsEmpty() && ShowsResult(SuccessSupply));
	TestTrue(TEXT("A successful trial that exhausts stock explains restocking before listing"), ShowsResult(TEXT("下一步：先补齐这道菜的食材，再到门口上架。")));
	if (Render) TestTrue(TEXT("Result panel renders"),SaveTestWidget(Book,FVector2D(1440,810),TEXT("RecipeBook_Success.png"),3));
	if (!Click(TEXT("返回"))) return false;
	Book->SelectDish(MenuShopping::TomatoSoup);
	TestNull(TEXT("Research book keeps shopping on the shop screen"), FindAction(FString::Printf(TEXT("买齐 2 个 · %d 金币"), 2 * Price)));
	TestNull(TEXT("Research book has no restock route"), FindAction(TEXT("去向阳坡采番茄")));
	TestTrue(TEXT("Shop purchases two tomatoes at the quoted price"), MenuShopping::BuyTomatoes(*Orders, Message));
	TestEqual(TEXT("Fridge receives both tomatoes"), Fridge->GetStoredQuantity(Box->SpawnItemActorClass), 2);
	TestEqual(TEXT("One charge at the displayed unit price"), Economy->GetMoney(), 1000 - Price * 2);
	TestTrue(TEXT("Soup immediately ready"), Orders->CanPrepareDishToday(MenuShopping::TomatoSoup));
	TestFalse(TEXT("Repeat click spends nothing"), MenuShopping::BuyTomatoes(*Orders, Message));
	Economy->Load();
	const int32 Before = Economy->GetMoney();
	const int32 Sale = Economy->SettleDishes(100, false, false, {1002, 1002});
	TestEqual(TEXT("Both prepaid units cover two soups after reload"), Economy->GetMoney() - Before, Sale);
	const int32 After = Economy->GetMoney();
	const int32 NextSale = Economy->SettleDishes(50, false, false, {1002});
	TestEqual(TEXT("Later soup uses normal cost once"), Economy->GetMoney() - After, NextSale - 10);
	TestTrue(TEXT("Purchase the juicer"), Economy->BuyItem(EconomyShopItemIDs::Juicer, EconomyShopItemIDs::JuicerPrice));
	Orders->RebuildOrderPool();
	TestFalse(TEXT("Buying the juicer does not unlock corn juice"), Orders->IsDailyMenuDishVisible(1013));
	GI->UnlockRecipes({1013});
	Orders->RebuildOrderPool();
	TestTrue(TEXT("Researched corn juice can be supplied with the juicer"), Orders->GetAvailableDailyDishes().Contains(1013));
	Time->Day = 4;
	Orders->RebuildOrderPool();
	TestTrue(TEXT("Juice available tomorrow"), Orders->GetAvailableDailyDishes().Contains(1013));
	TestFalse(TEXT("Owner chooses whether to list it"), Orders->GetDailyMenu().Contains(1013));
	TestTrue(TEXT("Write juice on the board"), Orders->ToggleDailyMenuDish(1013));
	Orders->StartSystem();
	auto* GuestType = LoadClass<AGuestCharacter>(nullptr, TEXT("/Game/_Demo/Blueprints/Guest/BP_Guest.BP_Guest_C"));
	auto* Guest = Fixture.World->SpawnActor<AGuestCharacter>(GuestType, FVector(1200, 0, 0), FRotator::ZeroRotator);
	const auto* Order = Orders->RequestOrderForGuest(Guest);
	TestTrue(TEXT("First customer orders the listed juice"), Order && Order->OrderData.FoodIDs == TArray<int32>{1013});
	GI->businessSimulation->Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKitchenFridgeFlowTest, "Shoot.Gameplay.KitchenFridge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FKitchenFridgeFlowTest::RunTest(const FString&)
{
	FIsolatedUiWorld Fixture(TEXT("Kitchen_New"));
	auto* PC = Fixture.AddPlayer();
	auto SharedHint = SNew(SSpacer);
	Fixture.Client->AddViewportWidgetContent(SharedHint);
	auto ViewportHUD = SharedHint->GetParentWidget();
	if (!TestTrue(TEXT("Shared hint attached to viewport"), ViewportHUD.IsValid())) return false;
	const auto OriginalHUDVisibility = ViewportHUD->GetVisibility();
	auto Guide = SNew(SSpacer).Visibility(EVisibility::HitTestInvisible);
	auto LateHint = SNew(SSpacer);
	Fixture.Client->AddViewportWidgetForPlayer(PC->GetLocalPlayer(), Guide, 60);
	auto* CookClass = LoadClass<AShootCharacter>(nullptr, TEXT("/Game/_Demo/Blueprints/Character/BP_RobotCharacter.BP_RobotCharacter_C"));
	auto* Egg = LoadClass<AItemActor>(nullptr, TEXT("/Game/_Demo/Blueprints/Pickable/BP_Egg.BP_Egg_C"));
	if (!TestNotNull(TEXT("Kitchen character"), CookClass) || !TestNotNull(TEXT("Kitchen ingredient"), Egg)) return false;
	auto* Cook = Fixture.World->SpawnActor<AShootCharacter>(CookClass);
	auto* Fridge = Fixture.World->SpawnActor<AStorageWarehouse>();
	auto* Box = Fixture.World->SpawnActor<AFoodSpawner>();
	PC->Possess(Cook);
	Box->SpawnItemActorClass = Egg;
	Box->RemainingCount = 2;
	Cook->AddOverlappingWarehouse(Fridge);
	const FInputActionValue Press(true);
	Fridge->WarehouseMesh->SetStaticMesh(Fridge->FridgeReferenceMesh);
	AActor* OriginalView = PC->GetViewTarget();
	auto Arrive = [&] { Cook->FridgeWidget->AdvancePresentation(.5f); };
	auto FinishExit = [&]
	{
		Cook->FridgeWidget->AdvancePresentation(.3f);
		TestFalse(TEXT("Cook revealed before return"), PC->HiddenActors.Contains(Cook));
		Cook->FridgeWidget->AdvancePresentation(.25f);
		TestTrue(TEXT("Gameplay view restored"), PC->GetViewTarget() == OriginalView);
	};
	TestFalse(TEXT("Remember ingredient defaults off"), Fridge->bRememberLastFridgeIngredient);
	Cook->Pick(Press);
	if (!TestNotNull(TEXT("First E opens fridge"), Cook->FridgeWidget.Get())) return false;
	TestFalse(TEXT("Opening hides shared HUD and player guide"),
		ViewportHUD->GetVisibility().IsVisible() || Guide->GetVisibility().IsVisible());
	Fixture.Client->AddViewportWidgetForPlayer(PC->GetLocalPlayer(), LateHint, 100);
	TestFalse(TEXT("Fridge claims held E from range pickup"), Cook->bPickHeld);
	Cook->PickReleased(Press);
	TestEqual(TEXT("Opening spends nothing"), Box->RemainingCount, 2);
	TestTrue(TEXT("Starts a camera move"), PC->GetViewTarget() != OriginalView);
	const FRotator FridgeFacing = PC->GetViewTarget()->GetActorRotation();
	const FVector Front = Fridge->WarehouseMesh->GetComponentTransform().TransformVectorNoScale(Fridge->FridgeFrontDirection);
	TestTrue(TEXT("Camera starts square to the refrigerator door"), FridgeFacing.Vector().Equals(-Front.GetSafeNormal2D(), 0.01f));
	TestFalse(TEXT("Cook visible during approach"), PC->HiddenActors.Contains(Cook));
	Cook->FridgeWidget->Select(Egg);
	TestNull(TEXT("Cannot take food before arrival"), Cook->GetPickingItem());
	Arrive();
	TestTrue(TEXT("Approach keeps the same camera rotation"), PC->GetViewTarget()->GetActorRotation().Equals(FridgeFacing, 0.01f));
	UBackgroundBlur* Blur = nullptr;
	Cook->FridgeWidget->WidgetTree->ForEachWidget([&](UWidget* W) { if (auto* B = Cast<UBackgroundBlur>(W)) Blur = B; });
	TestTrue(TEXT("Blur sits behind the fridge while the new hint is hidden"),
		Blur && Blur->GetVisibility() == ESlateVisibility::HitTestInvisible && !LateHint->GetVisibility().IsVisible());
	TestTrue(TEXT("Cook hidden at fridge"), PC->HiddenActors.Contains(Cook));
	TestTrue(TEXT("Fridge hidden at selection"), PC->HiddenActors.Contains(Fridge));
	if (FApp::CanEverRender() && !FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
	{
		FAssetCompilingManager::Get().FinishAllCompilation();
		TestTrue(TEXT("Selection preview"), SaveTestWidget(Cook->FridgeWidget, FVector2D(1280,720), TEXT("FridgeShelves.png"), 2));
	}
	Cook->FridgeWidget->Select(Egg);
	if (!TestNotNull(TEXT("Selected egg in hand"), Cook->GetPickingItem())) return false;
	TestTrue(TEXT("Normal holding state"), Cook->GetCharacterState() == ECharacterState::ECS_Holding);
	TestTrue(TEXT("Ingredient type retained for cooking"), Cook->GetPickingItem()->IsA(Egg));
	TestTrue(TEXT("Cook still hidden while door closes"), PC->HiddenActors.Contains(Cook));
	FinishExit();
	TestTrue(TEXT("Closing restores each HUD host's original visibility"),
		ViewportHUD->GetVisibility() == OriginalHUDVisibility &&
		Guide->GetVisibility() == EVisibility::HitTestInvisible && LateHint->GetVisibility().IsVisible());
	TestNull(TEXT("Selection closes menu"), Cook->FridgeWidget.Get());
	TestEqual(TEXT("One serving charged"), Box->RemainingCount, 1);
	auto* Recipes = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Menu/DT_Menu.DT_Menu"));
	if (!TestNotNull(TEXT("Kitchen menu is available"), Recipes)) return false;
	for (const FName RowName : Recipes->GetRowNames())
	{
		const auto* Recipe = Recipes->FindRow<FMenuData>(RowName, TEXT("Kitchen ingredients"));
		TestTrue(*FString::Printf(TEXT("Recipe %s has ingredients"), *RowName.ToString()), Recipe && !Recipe->MenuItems.IsEmpty());
	}
	Fixture.Instance->foodSystem = NewObject<UFoodSystem>(Fixture.Instance);
	Fixture.Instance->foodSystem->InitMenuData(Recipes);
	auto* Pan = Fixture.World->SpawnActor<ACookingMachine>(Cook->GetActorLocation() + Cook->GetActorForwardVector() * 160.f, FRotator::ZeroRotator);
	Pan->MachineID = 1001;
	Pan->DispatchBeginPlay();
	TestFalse(TEXT("First-day pan rejects tomato before research"), Pan->CanReceiveToss(0));
	TestTrue(TEXT("Pan rejection identifies the locked recipe and research stove"),
		Pan->GetIngredientRejectionHint(0).Contains(TEXT("番茄炒蛋")) && Pan->GetIngredientRejectionHint(0).Contains(TEXT("研究炉")));
	AItemActor* FridgeEgg = Cook->GetPickingItem();
	Cook->PushFoodStart(Press);
	Cook->PushFoodComplete(Press);
	if (!TestNull(TEXT("Throw releases fridge egg toward pan"), Cook->GetPickingItem())) return false;
	FridgeEgg->Tick(.5f);
	TestTrue(TEXT("Egg lands in pan and starts fried egg recipe"), Pan->FoodMaterial.FindRef(2) == 1 && Pan->TargetMenuData.FoodID == 1001 && Pan->IsCooking);
	FridgeEgg->Destroy();
	Pan->Destroy();
	auto* SoupPot = Fixture.World->SpawnActor<ACookingMachine>(Cook->GetActorLocation() + Cook->GetActorForwardVector() * 160.f, FRotator::ZeroRotator);
	SoupPot->MachineID = 1002;
	SoupPot->DispatchBeginPlay();
	auto* TomatoClass = LoadClass<AItemActor>(nullptr, TEXT("/Game/_Demo/Blueprints/Pickable/BP_Tomato.BP_Tomato_C"));
	if (!TestNotNull(TEXT("Tossable tomato"), TomatoClass)) return false;
	auto* Tomato = Fixture.World->SpawnActor<AItemActor>(TomatoClass);
	Cook->HoldItemInHand(Tomato);
	Cook->PushFoodStart(Press);
	Cook->PushFoodComplete(Press);
	Tomato->Tick(.5f);
	auto* SoupTimer = FindTestWidget<UCookingProgressWidget>(Fixture.World, PC);
	if (!TestNotNull(TEXT("Landing tomato shows a stew timer"), SoupTimer)) return false;
	SoupPot->TickActor(.5f, LEVELTICK_All, SoupPot->PrimaryActorTick);
	TestTrue(TEXT("Stew timer advances on the first tomato"), SoupTimer->Machine == SoupPot && SoupTimer->GetProgressFraction() > 0.f);
	SoupPot->Destroy();
	Cook->Pick(Press);
	if (!TestNotNull(TEXT("Default repeat E immediately opens selector"), Cook->FridgeWidget.Get())) return false;
	Cook->PickReleased(Press);
	TestNull(TEXT("Default release leaves hands empty"), Cook->GetPickingItem());
	TestEqual(TEXT("Reopening spends nothing"), Box->RemainingCount, 1);
	Fridge->bRememberLastFridgeIngredient = true;
	Box->RemainingCount = 2;
	Arrive();
	Cook->FridgeWidget->Select(Egg);
	if (!TestNotNull(TEXT("Selection with memory enabled equips egg"), Cook->GetPickingItem())) return false;
	FinishExit();
	Cook->GetPickingItem()->Destroy();
	Cook->ClearHeldItemState();
	Fridge->bRememberLastFridgeIngredient = false;
	Cook->Pick(Press);
	if (!TestNotNull(TEXT("Disabling memory overrides previous choice"), Cook->FridgeWidget.Get())) return false;
	Cook->PickReleased(Press);
	Cook->CloseFridge();
	Fridge->bRememberLastFridgeIngredient = true;
	Cook->Pick(Press);
	TestNull(TEXT("Repeat press waits for release or hold"), Cook->FridgeWidget.Get());
	// UE activates newly queued timers at the end of the first timer tick.
	Fixture.World->GetTimerManager().Tick(0.f);
	{
		TGuardValue<uint64> NextFrame(GFrameCounter, GFrameCounter + 1);
		Fixture.World->GetTimerManager().Tick(0.5f);
	}
	if (!TestNotNull(TEXT("Hold reopens selector"), Cook->FridgeWidget.Get())) return false;
	Cook->PickReleased(Press);
	TestEqual(TEXT("Releasing long press does not take food"), Box->RemainingCount, 1);
	Arrive();
	Cook->FridgeWidget->RequestClose();
	FinishExit();
	Cook->Pick(Press);
	Cook->PickReleased(Press);
	if (!TestNotNull(TEXT("Short press equips last ingredient"), Cook->GetPickingItem())) return false;
	TestEqual(TEXT("Last serving charged once"), Box->RemainingCount, 0);
	Cook->GetPickingItem()->Destroy();
	Cook->ClearHeldItemState();
	Cook->Pick(Press);
	Cook->PickReleased(Press);
	TestNotNull(TEXT("Sold-out quick pick opens alternatives"), Cook->FridgeWidget.Get());
	TestNull(TEXT("Sold-out food never equipped"), Cook->GetPickingItem());
	Cook->CloseFridge();
	// Depositing a harvest can fill both a box and the warehouse mirror.
	// Only the available box units should be offered in this supply mode.
	auto* SecondBox = Fixture.World->SpawnActor<AFoodSpawner>();
	SecondBox->SpawnItemActorClass = Egg;
	SecondBox->RemainingCount = 2;
	Box->RemainingCount = 1;
	FInventorySlot Slot;
	Slot.ItemClass = Egg;
	Slot.Quantity = 3;
	Fridge->StoredItems.Add(Slot);
	const auto Stock = FridgeStock::Read(*Fridge);
	if (!TestEqual(TEXT("One tile for both boxes"), Stock.Num(), 1)) return false;
	TestEqual(TEXT("Mirrored warehouse stock not counted twice"), Stock[0].Quantity, 3);
	auto* Basil = LoadClass<AItemActor>(nullptr, TEXT("/Game/_Demo/Blueprints/Pickable/BP_Luolei.BP_Luolei_C"));
	if (!TestNotNull(TEXT("Harvestable basil"), Basil)) return false;
	FInventorySlot BasilSlot;
	BasilSlot.ItemClass = Basil;
	BasilSlot.ItemInfoRow = Basil->GetDefaultObject<AItemActor>()->ItemInfoRow;
	BasilSlot.Quantity = 2;
	TArray<FInventorySlot> Harvest = {BasilSlot};
	TestEqual(TEXT("Two harvested basil deposited"), Fridge->DepositSlots(Harvest), 2);
	const auto HarvestStock = FridgeStock::Read(*Fridge);
	const auto* Herb = HarvestStock.FindByPredicate([Basil](const auto& Entry) { return Entry.ItemClass == Basil; });
	if (!TestNotNull(TEXT("Basil has a fridge tile without any recipe or dispenser"), Herb)) return false;
	TestTrue(TEXT("Basil tile has the harvest quantity and ingredient ID"), Herb->Quantity == 2 && Herb->ItemID == 9);
	// Pre-cook the only available plate before an order exists.
	auto* Plates = Fixture.World->SpawnActor<APlateSystem>();
	Plates->SetTotalCount(1, true);
	constexpr int32 CornJuiceID = 1013;
	const auto* Juice = Recipes->FindRow<FMenuData>(TEXT("1013"), TEXT("Hot corn juice"));
	if (!TestNotNull(TEXT("Corn juice recipe saved"), Juice)) return false;
	TestTrue(TEXT("Juicer uses two corn per cup"), Juice->MachineID == 2005 && Juice->MenuItems.FindRef(1) == 2 && Juice->GetNumOfItems() == 2);
	auto* Meal = Fixture.World->SpawnActor<AItemActor>(Juice->CookedActorClass.Get());
	if (!TestNotNull(TEXT("Corn juice serving cup"), Meal)) return false;
	Meal->SetMenuFoodID(CornJuiceID);
	Meal->SetIngredientQuality(EIngredientQuality::Premium);
	TestTrue(TEXT("Cooked meal occupies last plate"), Meal->ReserveServingPlate(*Plates));
	const FVector GatheringSpot(8000, 8000, 100);
	const FVector CookStart = Cook->GetActorLocation();
	Cook->SetActorLocation(GatheringSpot);
	Meal->SetActorLocation(GatheringSpot);
	auto* LooseEgg = Fixture.World->SpawnActor<AItemActor>(Egg, GatheringSpot + FVector(60, 0, 0), FRotator::ZeroRotator);
	TestTrue(TEXT("Held E skips the closer plated meal and still gathers raw food"),
		LooseEgg && Cook->FindNearestRangePickItem() == LooseEgg);
	if (LooseEgg) LooseEgg->Destroy();
	TestNull(TEXT("A finished meal alone cannot be swept into the backpack"), Cook->FindNearestRangePickItem());
	Cook->SetActorLocation(CookStart);
	Cook->HoldItemInHand(Meal);
	const FVector InitialFridgeLocation = Fridge->GetActorLocation();
	const FVector ToFridge = Cook->GetActorForwardVector() * 80.f;
	Fridge->SetActorLocation(InitialFridgeLocation + Cook->GetActorLocation() - Fridge->WarehouseMesh->Bounds.Origin - ToFridge);
	TestFalse(TEXT("Facing away does not target cold storage"), Cook->IsFacingFridgeForStorage());
	Fridge->AddActorWorldOffset(2.f * ToFridge);
	TestTrue(TEXT("Facing fridge targets cold storage"), Cook->IsFacingFridgeForStorage());
	Cook->RefreshInteractionPromptTarget();
	TestTrue(TEXT("Entering fridge range leaves plate in hand"), Cook->GetPickingItem() == Meal && Fridge->ChilledMeals.IsEmpty());
	{
		TGuardValue<bool> Buffered(Cook->bConsumingBufferedPick, true);
		Cook->Pick(Press);
		TestTrue(TEXT("Buffered pickup cannot shelve a plate"), Cook->GetPickingItem() == Meal && Fridge->ChilledMeals.IsEmpty());
	}
	Cook->Pick(Press);
	Cook->PickReleased(Press);
	if (!TestTrue(TEXT("E refrigerates the held meal"), Fridge->ChilledMeals.Contains(Meal))) return false;
	Fridge->SetActorLocation(InitialFridgeLocation);
	TestNull(TEXT("Hands freed by storage"), Cook->GetPickingItem());
	TestEqual(TEXT("Chilled meal keeps the plate"), Plates->GetAvailablePlates(), 0);
	auto* Orders = Fixture.World->SpawnActor<AOrderSystem>();
	TMap<int32,int32> Prepared;
	Orders->CollectPreparedFoodPortions(Prepared);
	TestEqual(TEXT("Stored meal is available once for a future order"), Prepared.FindRef(CornJuiceID), 1);
	auto* Level = Fixture.World->SpawnActor<ABaseLevelBP>();
	Fixture.Instance->curLevelBP = Level;
	Level->PlateSystem = Plates;
	Level->orderSystem = Orders;
	Orders->IsStarted = true;
	auto* GuestClass = LoadClass<AGuestCharacter>(nullptr, TEXT("/Game/_Demo/Blueprints/Guest/BP_Guest.BP_Guest_C"));
	if (!TestNotNull(TEXT("Kitchen guest class"), GuestClass)) return false;
	auto* Guest = Fixture.World->SpawnActor<AGuestCharacter>(GuestClass, FVector(1200,0,0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Guest with a later order"), Guest)) return false;
	auto* Seat = Fixture.World->SpawnActor<AChairSeat>(FVector(1200,0,0), FRotator::ZeroRotator);
	auto* Order = NewObject<UOrderHandle>(Orders);
	Order->OrderData.FoodIDs.Add(CornJuiceID);
	Order->Guest = Guest;
	Orders->waitList.Add(Order);
	Seat->Occupant = Guest;
	Guest->SeatActor = Seat;
	Guest->GuestState = EGuestState::WaitingFood;
	Guest->CurrentOrder = Order;
	Seat->BindOrder(Order);
	Fridge->bRememberLastFridgeIngredient = false;
	Cook->Pick(Press);
	Cook->PickReleased(Press);
	if (!TestNotNull(TEXT("Reopen fridge to select meal"), Cook->FridgeWidget.Get())) return false;
	Arrive();
	UFridgeIngredientButton* MealCell = nullptr;
	Cook->FridgeWidget->WidgetTree->ForEachWidget([&](UWidget* Widget)
	{
		if (auto* Cell = Cast<UFridgeIngredientButton>(Widget); Cell && Cell->PreparedMeal.Get() == Meal) MealCell = Cell;
	});
	if (!TestNotNull(TEXT("Plate appears in fridge grid"), MealCell)) return false;
	MealCell->OnClicked.Broadcast();
	FinishExit();
	TestTrue(TEXT("Fridge gives back original plate"), Cook->GetPickingItem() == Meal);
	TestFalse(TEXT("Cold meal cannot be served"), Meal->TryPrepareServingPlate());
	TestTrue(TEXT("Cold meal cannot satisfy chair order"), AChairSeat::GetDishFoodIDs(Meal).IsEmpty());
	Cook->RemoveOverlappingWarehouse(Fridge);
	Cook->SetOverlappingChairSeat(Seat);
	Cook->Pick(Press);
	Cook->PickReleased(Press);
	auto* Speech = Guest->FindComponentByClass<USeatingLabelComponent>();
	TestTrue(TEXT("E makes waiting guest request reheating"), Speech && Speech->IsVisible());
	TestTrue(TEXT("Cold rejection preserves hand and order"), Cook->GetPickingItem() == Meal && Orders->waitList.Contains(Order));
	Cook->SetOverlappingChairSeat(nullptr);
	auto* Oven = Fixture.World->SpawnActor<AMicrowave>(FVector(80,0,-80), FRotator::ZeroRotator);
	Cook->Pick(Press);
	Cook->PickReleased(Press);
	if (!TestTrue(TEXT("E loads one cold meal"), Oven->Meal == Meal && !Cook->GetPickingItem())) return false;
	TestFalse(TEXT("Cannot collect before heating finishes"), Oven->Interact(*Cook));
	const FVector AtOven = Cook->GetActorLocation();
	Cook->SetActorLocation(AtOven + FVector(700,0,0));
	Fixture.World->GetTimerManager().Tick(0.f);
	{
		TGuardValue<uint64> NextFrame(GFrameCounter, GFrameCounter + 1);
		Fixture.World->GetTimerManager().Tick(Oven->HeatSeconds + .1f);
	}
	TestTrue(TEXT("Dish appears on shelf without player present"), Oven->GetReadyMeal() == Meal && !Oven->Meal && !Meal->IsHidden() && !Cook->GetPickingItem());
	Cook->SetActorLocation(AtOven);
	Cook->Pick(Press);
	Cook->PickReleased(Press);
	TestTrue(TEXT("E collects the same reheated meal"), Cook->GetPickingItem() == Meal && !Oven->Meal);
	TestTrue(TEXT("Hot meal matches its dish again"), AChairSeat::GetDishFoodIDs(Meal).Contains(CornJuiceID));
	TestTrue(TEXT("Serving works even with no free plates"), Meal->TryPrepareServingPlate());
	TestTrue(TEXT("First heating lowers quality and preserves eligibility for tips"), Meal->GetIngredientQuality() == EIngredientQuality::Normal && !Meal->IsOverReheated() && Meal->ReheatCount == 1);
	for (int32 Cycle = 2; Cycle <= 3; ++Cycle)
	{
		const float PriorTaste = Meal->GetTastePercent();
		if (!TestTrue(TEXT("Same plate can be chilled, retrieved and heated again"),
			Fridge->StoreMeal(*Cook) && Fridge->TakeMeal(*Cook, Meal) && Oven->Interact(*Cook))) return false;
		{
			TGuardValue<uint64> Frame(GFrameCounter, GFrameCounter + Cycle * 2);
			Fixture.World->GetTimerManager().Tick(0.f);
			++GFrameCounter;
			Fixture.World->GetTimerManager().Tick(Oven->HeatSeconds + .1f);
		}
		TestTrue(TEXT("Every finished cycle lowers taste once"), Meal->ReheatCount == Cycle && FMath::IsNearlyEqual(Meal->GetTastePercent(), PriorTaste * .85f, .01f));
		TestEqual(TEXT("Complaint threshold"), Meal->IsOverReheated(), Cycle == 3);
		if (!TestTrue(TEXT("Collecting ready plate"), Oven->Interact(*Cook))) return false;
	}
	TestEqual(TEXT("One plate remains occupied through heating"), Plates->GetAvailablePlates(), 0);
	TestTrue(TEXT("Serve reheated dish to the guest that ordered it"), Seat->TryServeDishByPlayer(Cook, Meal));
	TestTrue(TEXT("Guest receives original plate and order is completed"), Seat->PlateOnSeat == Meal && Orders->waitList.IsEmpty());
	TestTrue(TEXT("Overheated plate receives a visible bad review"), Order->bOverReheated && Guest->bDislikedReheatedDish && Speech && Speech->IsVisible());
	auto* Economy = NewObject<UEconomySystem>(Fixture.Instance);
	Fixture.Instance->economySystem = Economy;
	Economy->DefaultConfig.IngredientCostRate = 0.f;
	Economy->DefaultConfig.MoneyPerOrder = 0;
	Economy->DefaultConfig.MoneyPriceMultiplier = 1.f;
	Economy->Init();
	Economy->AddReputation(10);
	const int32 ReputationBefore = Economy->GetReputation();
	const int32 CashBefore = Economy->GetMoney();
	const int32 Price = Order->GetOrderSettlementPrice();
	TestTrue(TEXT("Real menu price"), Price > 0);
	Level->SettleTableOrder(Order, Order->OrderData, 1);
	TestEqual(TEXT("Pays full price without any tip"), Economy->GetMoney() - CashBefore, Price);
	TestEqual(TEXT("Bad review costs one reputation"), Economy->GetReputation(), ReputationBefore - 1);
	TestEqual(TEXT("Plate still in use at the table"), Plates->GetAvailablePlates(), 0);
	TestTrue(TEXT("Plate returned once"), Meal->ReturnServingPlate());
	TestFalse(TEXT("Plate cannot be refunded twice"), Meal->ReturnServingPlate());
	TestEqual(TEXT("Available plates restored"), Plates->GetAvailablePlates(), 1);
	Cook->ClearHeldItemState();
	Meal->Destroy();
	auto* Salad = Fixture.World->SpawnActor<AItemActor>(Egg);
	for (int32 ColdID : {1010, 1011, 1012})
	{
		Salad->SetMenuFoodID(ColdID);
		TestTrue(TEXT("Salad and juices may be served chilled"), Salad->CanServeChilled());
	}
	Salad->SetMenuFoodID(1010);
	Salad->FoodIdArray = {1010, 1002};
	TestFalse(TEXT("Plate including soup must be reheated"), Salad->CanServeChilled());
	Salad->FoodIdArray.Reset();
	Cook->HoldItemInHand(Salad);
	TestTrue(TEXT("Store salad on the available plate"), Fridge->StoreMeal(*Cook));
	TestTrue(TEXT("Take cold salad ready to serve"), Fridge->TakeMeal(*Cook, Salad) && !Salad->bNeedsReheating);
	TestFalse(TEXT("Microwave skips salad"), Oven->Interact(*Cook));
	auto* SaladSeat = Fixture.World->SpawnActor<AChairSeat>(FVector(1500,0,0), FRotator::ZeroRotator);
	Order->OrderData.FoodIDs = {1010};
	Guest->CurrentOrder = Order;
	Guest->GuestState = EGuestState::WaitingFood;
	Guest->SeatActor = SaladSeat;
	SaladSeat->Occupant = Guest;
	Orders->waitList.Add(Order);
	SaladSeat->BindOrder(Order);
	TestTrue(TEXT("Guest accepts refrigerated salad directly"), SaladSeat->TryServeDishByPlayer(Cook, Salad));
	TestTrue(TEXT("Salad served with original plate and no heating prompt"), SaladSeat->PlateOnSeat == Salad && Orders->waitList.IsEmpty() && Speech && !Speech->IsVisible());
	Oven->Destroy();
	Cook->AddOverlappingWarehouse(Fridge);
	if (FApp::CanEverRender() && !FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
	{
		const TCHAR* ExtraItems[] = {
			TEXT("BP_Beef"), TEXT("BP_Bread"), TEXT("BP_ChickenLeg"), TEXT("BP_Yumi"), TEXT("BP_Tomato"),
			TEXT("BP_RawMushroom"), TEXT("BP_Lettuce"), TEXT("BP_Mushroom"), TEXT("BP_Luolei"),
			TEXT("FriedState/BP_Yumi_Fried"), TEXT("FriedState/BP_Shala_Fried"), TEXT("FriedState/BP_Mushroom_Fried"),
			TEXT("FriedState/BP_fried_egg"), TEXT("FriedState/BP_Fanqie_Fried"), TEXT("FriedState/BP_Beef_Fried")
		};
		for (const TCHAR* Relative : ExtraItems)
		{
			const FString Path = FString::Printf(TEXT("/Game/_Demo/Blueprints/Pickable/%s.%s_C"),
				Relative, *FPaths::GetCleanFilename(Relative));
			auto* Type = LoadClass<AItemActor>(nullptr, *Path);
			if (!TestNotNull(*Path, Type)) return false;
			auto* Extra = Fixture.World->SpawnActor<AFoodSpawner>();
			Extra->SpawnItemActorClass = Type;
			Extra->RemainingCount = 8;
			Extra->bAllowWildOnlyItems = true;
		}
		const auto FullStock = FridgeStock::Read(*Fridge);
		if (!TestEqual(TEXT("Sixteen distinct stock entries"), FullStock.Num(), 16)) return false;
		Fridge->bRememberLastFridgeIngredient = false;
		Cook->Pick(Press);
		if (!TestNotNull(TEXT("Open full fridge"), Cook->FridgeWidget.Get())) return false;
		Arrive();
		auto* Menu = Cook->FridgeWidget.Get();
		FAssetCompilingManager::Get().FinishAllCompilation();
		auto Render = [&](const TCHAR* Filename)
		{
			return SaveTestWidget(Menu, FVector2D(1280,720), Filename, 8);
		};
		TestTrue(TEXT("Render first fifteen slots"), Render(TEXT("FridgeGridFirst.png")));
		UScrollBox* Scroll = nullptr;
		UFridgeIngredientButton* Sixteenth = nullptr;
		Menu->WidgetTree->ForEachWidget([&](UWidget* Widget)
		{
			if (auto* List = Cast<UScrollBox>(Widget)) Scroll = List;
			if (auto* Cell = Cast<UFridgeIngredientButton>(Widget); Cell && Cell->Ingredient == FullStock.Last().ItemClass)
				Sixteenth = Cell;
		});
		if (!TestNotNull(TEXT("Scrollable stock"), Scroll) || !TestNotNull(TEXT("Fourth-row item"), Sixteenth)) return false;
		const float ScrollHeight = Scroll->GetCachedGeometry().GetLocalSize().Y;
		TestTrue(TEXT("Fourth row adds one third of the visible list height"),
			ScrollHeight > 0 && FMath::IsNearlyEqual(Scroll->GetScrollOffsetOfEnd(), ScrollHeight / 3.f, 2.f));
		Scroll->SetScrollOffset(Scroll->GetScrollOffsetOfEnd());
		TestTrue(TEXT("Render fourth row"), Render(TEXT("FridgeGridScrolled.png")));
		const auto& Window = Scroll->GetCachedGeometry();
		const auto& Cell = Sixteenth->GetCachedGeometry();
		const auto Center = Window.AbsoluteToLocal(Cell.LocalToAbsolute(Cell.GetLocalSize() * .5f));
		TestTrue(TEXT("Sixteenth ingredient scrolls into bottom left slot"),
			Center.Y > ScrollHeight * .66f && Center.Y < ScrollHeight && Center.X < Window.GetLocalSize().X / 5.f);
		Sixteenth->OnClicked.Broadcast();
		TestTrue(TEXT("Clicking fourth row takes the correct ingredient"),
			Cook->GetPickingItem() && Cook->GetPickingItem()->IsA(FullStock.Last().ItemClass));
		FinishExit();
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCookingTimerUiRenderTest, "Shoot.UI.CookingTimer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCookingTimerUiRenderTest::RunTest(const FString&)
{
	if (!GEngine || GEngine->GameViewport || !FSlateApplication::IsInitialized() || !FApp::CanEverRender())
	{
		AddError(TEXT("Cooking timer test requires rendering and no running gameplay world."));
		return false;
	}
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game)
		{
			AddError(TEXT("Cooking timer test requires no running gameplay world."));
			return false;
		}
	}
	FIsolatedUiWorld Fixture;
	Fixture.Instance->foodSystem = NewObject<UFoodSystem>(Fixture.Instance);
	Fixture.Instance->foodSystem->InitItemInfoTable(LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Menu/DT_FoodID.DT_FoodID")));
	Fixture.Instance->businessSimulation = NewObject<UBusinessSimulation>(Fixture.Instance);
	Fixture.Instance->businessSimulation->Init(nullptr);
	auto* Time = Fixture.Instance->businessSimulation->TimeSystem.Get();
	Time->SetTickableTickType(ETickableTickType::Never);
	Time->Day = 10;

	APlayerController* PC = Fixture.AddPlayer();
	APlayerController* SecondPC = Fixture.AddPlayer();
	if (!TestNotNull(TEXT("Primary local controller"), PC)
		|| !TestNotNull(TEXT("Second local controller"), SecondPC)) return false;
	ACameraActor* Camera = Fixture.World->SpawnActor<ACameraActor>();
	if (!TestNotNull(TEXT("Timer test camera"), Camera)) return false;
	Camera->SetActorLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	PC->SetViewTarget(Camera);
	SecondPC->SetViewTarget(Camera);
	PC->PlayerCameraManager->UpdateCamera(0.04f);
	SecondPC->PlayerCameraManager->UpdateCamera(0.04f);
	UClass* CookClass = LoadClass<AShootCharacter>(nullptr,
		TEXT("/Game/_Demo/Blueprints/Character/BP_RobotCharacter.BP_RobotCharacter_C"));
	if (!TestNotNull(TEXT("Concrete kitchen character class"), CookClass)) return false;
	FActorSpawnParameters CharacterParams;
	CharacterParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AShootCharacter* Cook = Fixture.World->SpawnActor<AShootCharacter>(CookClass,
		FVector(400, -200, 0), FRotator::ZeroRotator, CharacterParams);
	AShootCharacter* SecondCook = Fixture.World->SpawnActor<AShootCharacter>(CookClass,
		FVector(400, 200, 0), FRotator::ZeroRotator, CharacterParams);
	if (!TestNotNull(TEXT("Primary kitchen character"), Cook)
		|| !TestNotNull(TEXT("Second kitchen character"), SecondCook)) return false;
	PC->Possess(Cook);
	SecondPC->Possess(SecondCook);
	PC->SetViewTarget(Camera);
	SecondPC->SetViewTarget(Camera);
	PC->PlayerCameraManager->UpdateCamera(0.04f);
	SecondPC->PlayerCameraManager->UpdateCamera(0.04f);

	ACookingMachine* Pan = Fixture.World->SpawnActor<ACookingMachine>();
	if (!TestNotNull(TEXT("Timer test cooking machine"), Pan)) return false;
	Pan->DispatchBeginPlay();
	Pan->SetActorLocation(FVector(600, 0, 0));
	Pan->MachineID = 1001;
	Fixture.Instance->foodSystem->InitMenuData(LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Menu/DT_Menu.DT_Menu")));
	Fixture.Instance->UnlockedRecipeIDs.AddUnique(1003);
	Cook->SetCookMachineItem(Pan);
	Pan->TickActor(0.f, LEVELTICK_All, Pan->PrimaryActorTick);
	auto* Empty = FindTestWidget<UCookingProgressWidget>(Fixture.World, PC);
	if (!TestNotNull(TEXT("A targeted idle machine offers ingredient slots"), Empty)) return false;
	TestEqual(TEXT("Unlocked tomato and egg recipe provides two slots"), Pan->GetIngredientSlotCapacity(), 2);
	TestFalse(TEXT("An empty machine has no countdown"), Empty->ShouldShowTimer());
	TestNull(TEXT("Idle slots are local to the player at the machine"), FindTestWidget<UCookingProgressWidget>(Fixture.World, SecondPC));
	TestTrue(TEXT("Empty plus slots render"), SaveTestWidget(Empty, FVector2D(1920, 1080), TEXT("CookingSlots_Empty.png")));
	Cook->SetCookMachineItem(nullptr);
	Pan->TargetMenuData.CookingTime = 20.f;
	Pan->TargetMenuData.bRequiresAttention = false;
	Pan->IsCooking = Pan->IsFull = true;
	Pan->CurCookingTime = 12.2f;
	Pan->FoodMaterial = {{0, 1}, {2, 2}};
	TestNotNull(TEXT("Tomato ingredient icon is available"), Fixture.Instance->foodSystem->GetItemIcon(0));
	TestNotNull(TEXT("Egg ingredient icon is available"), Fixture.Instance->foodSystem->GetItemIcon(2));
	Pan->TickActor(0.f, LEVELTICK_All, Pan->PrimaryActorTick);
	auto* Timer = FindTestWidget<UCookingProgressWidget>(Fixture.World, PC);
	auto* SecondTimer = FindTestWidget<UCookingProgressWidget>(Fixture.World, SecondPC);
	if (!TestNotNull(TEXT("Cooking creates a primary-player timer"), Timer)
		|| !TestNotNull(TEXT("Cooking creates a separate second-player timer"), SecondTimer)) return false;
	TestTrue(TEXT("Timers belong to different local players"), Timer != SecondTimer && Timer->GetOwningPlayer() != SecondTimer->GetOwningPlayer());
	TestEqual(TEXT("Fractional remaining seconds round up"), Timer->GetRemainingSeconds(), 8);
	TestTrue(TEXT("Ring shows elapsed proportion"), FMath::IsNearlyEqual(Timer->GetProgressFraction(), 0.61f));
	TestTrue(TEXT("Cooking ingredients stay visible while the player is away"), Timer->IsShowingIngredients());
	TestTrue(TEXT("Compact cooking timer renders"), SaveTestWidget(Timer, FVector2D(1920, 1080), TEXT("CookingTimer_Normal.png")));

	Pan->FoodMaterial = {{2, 1}};
	TestEqual(TEXT("One egg leaves room for tomato"), Pan->GetIngredientSlotCapacity(), 2);
	TestTrue(TEXT("One icon and one empty slot render"), SaveTestWidget(Timer, FVector2D(1920, 1080), TEXT("CookingSlots_Partial.png")));
	Pan->FoodMaterial = {{0, 1}, {2, 1}};
	Cook->SetCookMachineItem(Pan);
	TestTrue(TEXT("Selected machine retains its ingredient strip"), Timer->IsShowingIngredients());
	TestTrue(TEXT("Other player can also see the cooking ingredients"), SecondTimer->IsShowingIngredients());
	TestTrue(TEXT("Selected ingredients render"), SaveTestWidget(Timer, FVector2D(1920, 1080), TEXT("CookingTimer_Ingredients.png")));
	for (int32 ID = 1003; ID <= 1006; ++ID) Pan->FoodMaterial.Add(ID, 1);
	TestTrue(TEXT("More than four ingredient types render compactly"), SaveTestWidget(Timer, FVector2D(1366, 768), TEXT("CookingTimer_ManyIngredients.png")));

	Pan->TargetMenuData.bRequiresAttention = true;
	Pan->TargetMenuData.AttentionUnlockDay = 1;
	Pan->TargetMenuData.AttentionProgress = 0.5f;
	Pan->TargetMenuData.AttentionWindowSeconds = 4.f;
	TestTrue(TEXT("Timer reaches the real attention window"), Pan->IsAttentionAvailable());
	TestTrue(TEXT("Short flip prompt renders"), SaveTestWidget(Timer, FVector2D(1920, 1080), TEXT("CookingTimer_Flip.png")));
	TestTrue(TEXT("Real flip action succeeds"), Pan->PerformAttentionFor(PC));
	TestTrue(TEXT("Flip is marked without treating the food as done"), Pan->HasPerformedAttention() && !Pan->IsFinish);
	TestTrue(TEXT("Confirmed flip returns to small countdown"), SaveTestWidget(Timer, FVector2D(1920, 1080), TEXT("CookingTimer_Confirmed.png")));

	Pan->CurCookingTime = 19.9f;
	TestEqual(TEXT("Sub-second cooking does not claim zero prematurely"), Timer->GetRemainingSeconds(), 1);
	Pan->OverCookTime = 2.f;
	TestEqual(TEXT("Overtime does not show negative seconds"), Timer->GetRemainingSeconds(), 0);
	TestEqual(TEXT("Overtime ring clamps to full"), Timer->GetProgressFraction(), 1.f);
	Pan->TargetMenuData.CookingTime = 0.f;
	TestFalse(TEXT("Zero-duration timer is hidden"), Timer->ShouldShowTimer());
	TestEqual(TEXT("Zero-duration ring is safe"), Timer->GetProgressFraction(), 0.f);
	Pan->TargetMenuData.CookingTime = 20.f;
	Pan->OnFire = true;
	TestFalse(TEXT("Fire hides the timer"), Timer->ShouldShowTimer());
	Pan->OnFire = false;
	Pan->SetActorHiddenInGame(true);
	TestFalse(TEXT("Hidden machine hides the timer"), Timer->ShouldShowTimer());
	Pan->SetActorHiddenInGame(false);
	Pan->IsFinish = true;
	TestFalse(TEXT("Finished food leaves the existing pickup prompt in charge"), Timer->ShouldShowTimer());
	Pan->TickActor(0.f, LEVELTICK_All, Pan->PrimaryActorTick);
	TestNull(TEXT("Primary timer is removed on completion"), FindTestWidget<UCookingProgressWidget>(Fixture.World, PC));
	TestNull(TEXT("Second timer is also removed on completion"), FindTestWidget<UCookingProgressWidget>(Fixture.World, SecondPC));
	Pan->TargetMenuData.FoodID = 10001;
	TestEqual(TEXT("Picking up returns the completed dish"), Pan->GetMenuFood(), 10001);
	TestFalse(TEXT("Picking up resets the cooking state"), Pan->IsCooking);
	Pan->TargetMenuData.CookingTime = 20.f;
	Pan->TargetMenuData.bRequiresAttention = false;
	Pan->IsCooking = Pan->IsFull = true;
	Pan->TickActor(0.f, LEVELTICK_All, Pan->PrimaryActorTick);
	auto* Restarted = FindTestWidget<UCookingProgressWidget>(Fixture.World, PC);
	if (!TestNotNull(TEXT("Next batch creates a new timer"), Restarted)) return false;
	TestEqual(TEXT("Next batch starts at zero progress"), Restarted->GetProgressFraction(), 0.f);
	TestFalse(TEXT("Next batch clears the flip confirmation"), Pan->HasPerformedAttention());
	TestTrue(TEXT("Second player timer renders at split-screen size"), SaveTestWidget(
		FindTestWidget<UCookingProgressWidget>(Fixture.World, SecondPC), FVector2D(960, 540), TEXT("CookingTimer_SecondPlayer.png")));
	Pan->Destroy();
	TestNull(TEXT("Destroying the machine removes player timers"), FindTestWidget<UCookingProgressWidget>(Fixture.World, PC));

	auto* Stove = Fixture.World->SpawnActor<AResearchStove>();
	Stove->Recipes.Reset();
	Stove->Recipes.AddDefaulted_GetRef().RequiredItems = {{0, 1}, {2, 1}};
	Stove->DispatchBeginPlay();
	auto* Research = Cast<UResearchProgressWidget>(Stove->ProgressWidgetComp->GetWidget());
	if (!TestNotNull(TEXT("Research stove owns its progress widget"), Research)) return false;
	Research->TakeWidget();
	Cook->SetOverlappingResearchStove(Stove);
	auto UpdateStove = [&] { Stove->TickActor(.01f, LEVELTICK_All, Stove->PrimaryActorTick); };
	UpdateStove();
	TestTrue(TEXT("Targeted empty stove shows just the slot row"), Stove->ProgressWidgetComp->IsVisible() && Research->GetCardDrawSize().Y == 50);
	TestTrue(TEXT("Empty research slots render"), SaveTestWidget(Research, Research->GetCardDrawSize(), TEXT("ResearchSlots_Empty.png")));
	Stove->StoredItemIDs = {2};
	UpdateStove();
	TestTrue(TEXT("Partial research slots render"), SaveTestWidget(Research, Research->GetCardDrawSize(), TEXT("ResearchSlots_Partial.png")));
	Stove->StoredItemIDs.Add(0);
	TestTrue(TEXT("Matching ingredients still require and accept manual start"), !Stove->bResearching && Stove->TryStartMatchingResearch());
	TestTrue(TEXT("Running research retains both slots and progress"), SaveTestWidget(Research, Research->GetCardDrawSize(), TEXT("ResearchSlots_Running.png")));
	Cook->SetOverlappingResearchStove(nullptr);
	Stove->TickActor(10.f, LEVELTICK_All, Stove->PrimaryActorTick);
	TestFalse(TEXT("Completed research leaves no stale slots when away"), Stove->ProgressWidgetComp->IsVisible());
	return true;
}

static FAutoConsoleCommand ValidateCookingTimerUiCommand(
	TEXT("Shoot.ValidateCookingTimerUI"), TEXT("Render and verify the isolated cooking timers for two local players."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		FAutomationTestFramework& Framework = FAutomationTestFramework::Get();
		if (Framework.GetCurrentTest()) return;
		Framework.StartTestByName(TEXT("FCookingTimerUiRenderTest"), 0, TEXT("Shoot.UI.CookingTimer"));
		FAutomationTestExecutionInfo Info;
		const bool bSuccess = Framework.StopTest(Info);
		for (const FAutomationExecutionEntry& Entry : Info.GetEntries())
		{
			UE_LOG(LogTemp, Display, TEXT("[CookingTimerValidation] %s"), *Entry.ToString());
		}
		UE_LOG(LogTemp, Display, TEXT("[CookingTimerValidation] Success=%d Errors=%d"), bSuccess, Info.GetErrorTotal());
	}));

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlateSupplyUiRenderTest, "Shoot.UI.PlateSupply",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPlateSupplyUiRenderTest::RunTest(const FString&)
{
	if (!GEngine || GEngine->GameViewport || !FSlateApplication::IsInitialized() || !FApp::CanEverRender())
	{
		AddError(TEXT("Plate supply UI test requires a renderer and no active game viewport."));
		return false;
	}
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game)
		{
			AddError(TEXT("Plate supply UI test requires no running gameplay world."));
			return false;
		}
	}
	FIsolatedUiWorld Fixture;
	APlayerController* PC = Fixture.AddPlayer();
	if (!TestNotNull(TEXT("Isolated local controller"), PC)) return false;
	UPlateSupplyWidget* Card = CreateWidget<UPlateSupplyWidget>(PC);
	if (!TestNotNull(TEXT("Plate card is created for the local player"), Card)) return false;
	Card->AddToViewport();

	Card->SetSupply(3, 5);
	TestTrue(TEXT("Normal plate card renders"), SaveTestWidget(Card, FVector2D(1920, 1080),
		TEXT("PlateSupply_UIValidation_Normal.png"), 24));
	Card->SetSupply(1, 5);
	TestTrue(TEXT("Low supply plate card renders"), SaveTestWidget(Card, FVector2D(1920, 1080),
		TEXT("PlateSupply_UIValidation_Low.png"), 24));
	Card->SetSupply(0, 5);
	TestTrue(TEXT("Empty plate card renders"), SaveTestWidget(Card, FVector2D(1920, 1080),
		TEXT("PlateSupply_UIValidation_Empty.png"), 24));

	auto HasVisibleText = [Card](const FString& Expected)
	{
		bool bFound = false;
		Card->WidgetTree->ForEachWidget([&](UWidget* Widget)
		{
			const UTextBlock* Text = Cast<UTextBlock>(Widget);
			if (Text && Text->IsVisible() && Text->GetText().ToString() == Expected) bFound = true;
		});
		return bFound;
	};
	TestTrue(TEXT("Empty counter includes the recovery action"), HasVisibleText(TEXT("0/5 · 去洗盘")));
	Card->SetSupply(1, 5);
	TestTrue(TEXT("Returning a plate clears the wash prompt"), HasVisibleText(TEXT("1/5")));
	return true;
}

#include "UI/GladeDevelopmentWidget.h"
#include "Environment/KitchenGladeRegion.h"
#include "Item/ChoppableTree.h"
#include "Item/ClearableRock.h"
#include "Components/BoxComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGladeUiRenderTest, "Shoot.UI.GladeDevelopment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGladeUiRenderTest::RunTest(const FString&)
{
	if (!GEngine || GEngine->GameViewport || !FSlateApplication::IsInitialized() || !FApp::CanEverRender()) return false;
	FIsolatedUiWorld Fixture;
	auto SpawnRegion = [&](float X)
	{
		auto* Region = Fixture.World->SpawnActor<AKitchenGladeRegion>();
		auto* Box = NewObject<UBoxComponent>(Region, TEXT("ScatterOrigin"));
		Region->SetRootComponent(Box);
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Box->SetBoxExtent(FVector(900.f, 900.f, 50.f));
		Box->RegisterComponent();
		Region->SetActorLocation(FVector(X, 0.f, 0.f));
		return Region;
	};
	auto* RegionA = SpawnRegion(0.f);
	RegionA->RegionName = FText::FromString(TEXT("河畔林地"));
	auto* RegionB = SpawnRegion(4000.f);
	RegionB->RegionName = FText::FromString(TEXT("山坡林地"));
	auto* Tree = Fixture.World->SpawnActor<AChoppableTree>();
	Tree->AttachToActor(RegionA, FAttachmentTransformRules::KeepWorldTransform);
	auto* Rock = Fixture.World->SpawnActor<AClearableRock>();
	Rock->AttachToActor(RegionA, FAttachmentTransformRules::KeepWorldTransform);
	auto* OtherTree = Fixture.World->SpawnActor<AChoppableTree>();
	OtherTree->AttachToActor(RegionB, FAttachmentTransformRules::KeepWorldTransform);
	auto AddPlayer = [&](float X)
	{
		auto* PC = Fixture.AddPlayer();
		auto* Pawn = Fixture.World->SpawnActor<APawn>();
		auto* Root = NewObject<USceneComponent>(Pawn);
		Pawn->SetRootComponent(Root);
		Root->RegisterComponent();
		Pawn->SetActorLocation(FVector(X, 0.f, 1000.f));
		PC->Possess(Pawn);
		UGladeDevelopmentWidget::EnsureForPlayer(PC);
		return PC;
	};
	auto* FirstPC = AddPlayer(0.f);
	auto* SecondPC = AddPlayer(4000.f);
	auto* FirstCard = FindTestWidget<UGladeDevelopmentWidget>(Fixture.World, FirstPC);
	auto* SecondCard = FindTestWidget<UGladeDevelopmentWidget>(Fixture.World, SecondPC);
	if (!TestNotNull(TEXT("First player has region UI"), FirstCard) || !TestNotNull(TEXT("Second player has independent UI"), SecondCard)) return false;
	TestNotEqual(TEXT("Split-screen cards are not shared"), FirstCard, SecondCard);
	auto Text = [](UGladeDevelopmentWidget* Card, const TCHAR* Name)
	{
		return CastChecked<UTextBlock>(Card->GetWidgetFromName(Name))->GetText().ToString();
	};
	FirstCard->NativeTick(FirstCard->GetCachedGeometry(), 0.3f);
	SecondCard->NativeTick(SecondCard->GetCachedGeometry(), 0.3f);
	TestEqual(TEXT("First player sees their region"), Text(FirstCard, TEXT("GladeTitle")), FString(TEXT("河畔林地")));
	TestEqual(TEXT("Second player sees another region"), Text(SecondCard, TEXT("GladeTitle")), FString(TEXT("山坡林地")));
	TestTrue(TEXT("Initial card renders"), SaveTestWidget(FirstCard, FVector2D(1366, 768), TEXT("GladeDevelopment_Initial.png")));
	Tree->bFelled = true;
	FirstCard->NativeTick(FirstCard->GetCachedGeometry(), 0.3f);
	TestTrue(TEXT("Partial progress reads fifty percent"), Text(FirstCard, TEXT("GladeStatus")).Contains(TEXT("50%")));
	TestTrue(TEXT("Partial progress renders"), SaveTestWidget(FirstCard, FVector2D(1366, 768), TEXT("GladeDevelopment_Half.png")));
	Rock->bCleared = true;
	FirstCard->NativeTick(FirstCard->GetCachedGeometry(), 0.3f);
	SecondCard->NativeTick(SecondCard->GetCachedGeometry(), 0.3f);
	TestTrue(TEXT("Opened region reads available"), Text(FirstCard, TEXT("GladeStatus")).Contains(TEXT("已开放")));
	TestTrue(TEXT("Other player retains zero progress"), Text(SecondCard, TEXT("GladeStatus")).Contains(TEXT("0%")));
	TestTrue(TEXT("Opened region renders"), SaveTestWidget(FirstCard, FVector2D(1366, 768), TEXT("GladeDevelopment_Open.png")));
	FirstPC->GetPawn()->SetActorLocation(FVector(10000.f, 0.f, 0.f));
	FirstCard->NativeTick(FirstCard->GetCachedGeometry(), 0.3f);
	TestEqual(TEXT("Leaving the region hides the card"), FirstCard->GetWidgetFromName(TEXT("GladeCard"))->GetVisibility(), ESlateVisibility::Collapsed);
	TestTrue(TEXT("Region membership ignores projected landscape height"), RegionA->ContainsLocation(FVector(0.f, 0.f, 9000.f)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVillageNightLightingTest, "Shoot.Environment.VillageNightLighting",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FVillageNightLightingTest::RunTest(const FString&)
{
	UWorld* World = GEditor->GetEditorWorldContext().World();
	UStylizedSkyBridge* Bridge = nullptr;
	APostProcessVolume* NightVolume = nullptr;
	TArray<ULightComponent*> NightLights;
	TMap<ULightComponent*, float> Intensities;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (UStylizedSkyBridge* Component = It->FindComponentByClass<UStylizedSkyBridge>())
		{
			Bridge = Component;
		}
		if (It->ActorHasTag(TEXT("VillageNightPostProcess")))
		{
			NightVolume = Cast<APostProcessVolume>(*It);
		}
		if (It->ActorHasTag(TEXT("VillageNightLighting")))
		{
			TInlineComponentArray<ULightComponent*> Lights(*It);
			for (ULightComponent* Light : Lights)
			{
				if (Light->ComponentHasTag(TEXT("VillageNightLight")))
				{
					NightLights.Add(Light);
					Intensities.Add(Light, Light->Intensity);
				}
			}
		}
	}
	if (!TestNotNull(TEXT("Sky bridge is placed"), Bridge)
		|| !TestNotNull(TEXT("Night postprocess is placed"), NightVolume)
		|| !TestEqual(TEXT("All 26 accent lights are bound"), NightLights.Num(), 26))
	{
		return false;
	}
	AActor* Sky = Bridge->GetOwner();
	UFunction* SetTime = Sky->FindFunction(TEXT("Set Time"));
	UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr,
		TEXT("/Game/SoStylized/Environment/MPC_GlobalEnvironment.MPC_GlobalEnvironment"));
	if (!TestNotNull(TEXT("Sky sampling function exists"), SetTime)
		|| !TestNotNull(TEXT("Sky material parameters exist"), Collection))
	{
		return false;
	}
	const FNumericProperty* CurrentTime = FindFProperty<FNumericProperty>(Sky->GetClass(), TEXT("Current Time of Day"));
	const double OriginalTime = CurrentTime->GetFloatingPointPropertyValue(CurrentTime->ContainerPtrToValuePtr<void>(Sky));
	const FNumericProperty* DayLengthProperty = FindFProperty<FNumericProperty>(Sky->GetClass(), TEXT("Day Length"));
	const double DayLength = DayLengthProperty->GetFloatingPointPropertyValue(DayLengthProperty->ContainerPtrToValuePtr<void>(Sky));
	const auto Sample = [&](double Time)
	{
		FEditorScriptExecutionGuard ScriptGuard;
		FStructOnScope Parameters(SetTime);
		FNumericProperty* TimeParameter = FindFProperty<FNumericProperty>(SetTime, TEXT("New Time"));
		TimeParameter->SetFloatingPointPropertyValue(TimeParameter->ContainerPtrToValuePtr<void>(Parameters.GetStructMemory()), Time);
		Sky->ProcessEvent(SetTime, Parameters.GetStructMemory());
		for (UTimelineComponent* Timeline : TInlineComponentArray<UTimelineComponent*>(Sky))
		{
			Timeline->Stop();
		}
		Bridge->bTickInEditor = true;
		Bridge->TickComponent(0.f, LEVELTICK_All, nullptr);
	};
	for (double Time : {DayLength * 0.5, DayLength, DayLength + 240.0, 0.0, DayLength - 0.01, DayLength})
	{
		Sample(Time);
		const bool bNight = Time >= DayLength;
		const FString Phase = FString::Printf(TEXT("Sky time %.2f"), Time);
		TestEqual(Phase + TEXT(" is sampled"),
			CurrentTime->GetFloatingPointPropertyValue(CurrentTime->ContainerPtrToValuePtr<void>(Sky)), Time);
		for (ULightComponent* Light : NightLights)
		{
			TestEqual(Phase + TEXT(" switches ") + Light->GetPathName(), Light->IsVisible(), bNight);
			TestEqual(TEXT("Switching preserves the original intensity"), Light->Intensity, Intensities[Light]);
		}
		TestEqual(TEXT("Night postprocess follows the same phase"), bool(NightVolume->bEnabled), bNight);
		const float MaterialTime = UKismetMaterialLibrary::GetScalarParameterValue(World, Collection, TEXT("Current Time"));
		const float MaterialDayLength = UKismetMaterialLibrary::GetScalarParameterValue(World, Collection, TEXT("Day Length"));
		TestEqual(TEXT("Emissive materials follow the same sky phase"), MaterialTime >= MaterialDayLength, bNight);
	}
	Sample(OriginalTime);
	return true;
}

static FAutoConsoleCommand ValidateVillageNightLightingCommand(
	TEXT("Shoot.ValidateVillageNightLighting"), TEXT("Validate village lights against the current editor sky."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		FAutomationTestFramework& Framework = FAutomationTestFramework::Get();
		if (Framework.GetCurrentTest())
		{
			UE_LOG(LogTemp, Warning, TEXT("[VillageNightValidation] Another automation test is running."));
			return;
		}
		Framework.StartTestByName(TEXT("FVillageNightLightingTest"), 0, TEXT("Shoot.Environment.VillageNightLighting"));
		FAutomationTestExecutionInfo Info;
		const bool bSuccess = Framework.StopTest(Info);
		for (const FAutomationExecutionEntry& Entry : Info.GetEntries())
		{
			UE_LOG(LogTemp, Display, TEXT("[VillageNightValidation] %s"), *Entry.ToString());
		}
		UE_LOG(LogTemp, Display, TEXT("[VillageNightValidation] Success=%d Errors=%d"), bSuccess, Info.GetErrorTotal());
	}));

static FAutoConsoleCommand ValidatePlateUiCommand(
	TEXT("Shoot.ValidatePlateUI"), TEXT("Render the isolated plate supply card test without starting gameplay."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		FAutomationTestFramework& Framework = FAutomationTestFramework::Get();
		if (Framework.GetCurrentTest())
		{
			UE_LOG(LogTemp, Warning, TEXT("[PlateUIValidation] Another automation test is running."));
			return;
		}
		Framework.StartTestByName(TEXT("FPlateSupplyUiRenderTest"), 0, TEXT("Shoot.UI.PlateSupply"));
		FAutomationTestExecutionInfo Info;
		const bool bSuccess = Framework.StopTest(Info);
		for (const FAutomationExecutionEntry& Entry : Info.GetEntries())
		{
			UE_LOG(LogTemp, Display, TEXT("[PlateUIValidation] %s"), *Entry.ToString());
		}
		UE_LOG(LogTemp, Display, TEXT("[PlateUIValidation] Success=%d Errors=%d"), bSuccess, Info.GetErrorTotal());
	}));

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDayFourDiningMessTest, "Shoot.Gameplay.DayFourDiningMess",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDayFourDiningMessTest::RunTest(const FString&)
{
	FIsolatedUiWorld Fixture(TEXT("Kitchen_New"));
	auto* GI = Fixture.Instance;
	GI->bUseTemporaryKitchenProgress = true;
	GI->curSaveGameData = NewObject<UMySaveGame>(GI);
	GI->economySystem = NewObject<UEconomySystem>(GI);
	GI->economySystem->Init();
	GI->businessSimulation = NewObject<UBusinessSimulation>(GI);
	GI->businessSimulation->Init(GI->economySystem);
	auto* Time = GI->businessSimulation->TimeSystem.Get();
	Time->SetTickableTickType(ETickableTickType::Never);
	Time->bAutoOpenBusiness = false;
	Time->CloseBusiness();
	Time->Day = 4;

	auto* Level = Fixture.World->SpawnActor<ABaseLevelBP>();
	GI->curLevelBP = Level;
	auto* Guide = Fixture.World->SpawnActor<ATutorialTaskManager>();
	Guide->TaskTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Tutorial/DT_TutorialTasks"));
	if (!TestTrue(TEXT("Tutorial task table"), Guide->TaskTable != nullptr)) return false;
	auto* Hygiene = Fixture.World->SpawnActor<ADiningHygieneManager>();
	Hygiene->bAutoSpawn = true;
	Hygiene->SpawnIntervalMin = 8.f;
	Hygiene->SpawnIntervalMax = 12.f;
	Hygiene->bShowDebugInfo = false;
	Fixture.World->BeginPlay();
	Guide->Tick(0.5f);
	Guide->Tick(0.25f);

	TestTrue(TEXT("Day four enables timed automatic mess spawning"), Hygiene->bAutoSpawn);
	TestEqual(TEXT("Guaranteed mess count matches the CleanTrash target"), Hygiene->GuaranteedSpawnCount, 2);
	TestEqual(TEXT("Day four does not spawn messes before opening"), Hygiene->GetActiveMessCount(), 0);

	// 直接置营业态，跳过引导开门前置（本测试只验证营业期撒点与保底）
	Time->bIsBusinessOpen = true;
	Time->DayProgress = (Time->OpenHour - Time->DayStartHour) / FMath::Max(0.01f, Time->DayEndHour - Time->DayStartHour);
	Hygiene->Tick(0.25f);
	TestEqual(TEXT("Opening does not immediately place two messes"), Hygiene->GetActiveMessCount(), 0);

	auto Advance = [&](float Seconds)
	{
		constexpr float Step = 0.25f;
		for (float Elapsed = 0.f; Elapsed < Seconds; Elapsed += Step)
		{
			Fixture.World->Tick(LEVELTICK_TimeOnly, Step);
			Hygiene->Tick(Step);
		}
	};
	Advance(2.f);
	TestEqual(TEXT("Opening does not immediately place two messes"), Hygiene->GetActiveMessCount(), 0);
	Advance(10.f);
	TestTrue(TEXT("Messes start appearing one by one during business"), Hygiene->SpawnedToday >= 1);

	// 推进到打烊前保底窗口，确认随机间隔漏掉时也一定补足 2 处
	Hygiene->ClearAllMesses();
	Hygiene->SpawnedToday = 0;
	Time->DayProgress = (Time->CloseHour - Hygiene->GuaranteedSpawnBeforeCloseHours - Time->DayStartHour)
		/ FMath::Max(0.01f, Time->DayEndHour - Time->DayStartHour);
	Advance(3.f);
	TestTrue(TEXT("Guaranteed minimum of two messes is reached before closing"), Hygiene->SpawnedToday >= 2);
	TestTrue(TEXT("Both messes exist in the dining area"), Hygiene->GetActiveMessCount() >= 2);

	const auto PlayerClass = LoadClass<AShootCharacter>(nullptr, TEXT("/Game/_Demo/Blueprints/Character/BP_RobotCharacter.BP_RobotCharacter_C"));
	auto* Player = Fixture.World->SpawnActor<AShootCharacter>(PlayerClass);
	if (!TestNotNull(TEXT("A player is available to clean"), Player)) return false;
	const TArray<TObjectPtr<ADiningMessActor>> ToClean = Hygiene->ActiveMesses;
	int32 Cleaned = 0;
	for (ADiningMessActor* Mess : ToClean)
	{
		if (Cleaned >= 2) break;
		if (Mess && Mess->TryClean(Player)) ++Cleaned;
	}
	TestEqual(TEXT("Two messes can be cleaned"), Cleaned, 2);
	TestEqual(TEXT("Manager counts two cleaned messes"), Hygiene->GetTotalCleanedCount(), 2);
	GI->businessSimulation->Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDayFiveTutorialTest, "Shoot.Gameplay.DayFiveTutorial",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDayFiveTutorialTest::RunTest(const FString&)
{
	FIsolatedUiWorld Fixture(TEXT("Kitchen_New"));
	auto* GI = Fixture.Instance;
	GI->bUseTemporaryKitchenProgress = true;
	GI->curSaveGameData = NewObject<UMySaveGame>(GI);
	GI->economySystem = NewObject<UEconomySystem>(GI);
	GI->economySystem->Init();
	GI->foodSystem = NewObject<UFoodSystem>(GI);
	GI->foodSystem->InitMenuData(LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Menu/DT_Menu")));
	GI->businessSimulation = NewObject<UBusinessSimulation>(GI);
	GI->businessSimulation->Init(GI->economySystem);
	auto* Time = GI->businessSimulation->TimeSystem.Get();
	Time->SetTickableTickType(ETickableTickType::Never);
	Time->bAutoOpenBusiness = false;
	Time->CloseBusiness();
	Time->Day = 5;

	auto* Level = Fixture.World->SpawnActor<ABaseLevelBP>();
	GI->curLevelBP = Level;
	auto* AppleTree = Fixture.World->SpawnActor<APlant>();
	AppleTree->PlantInfoRow.DataTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Plants/DT_PlantInfo"));
	AppleTree->PlantInfoRow.RowName = TEXT("apple_tree");
	auto* Merchant = Fixture.World->SpawnActor<ANPC>();
	Merchant->NPCProfile.DataTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/DT_NPCProfiles"));
	Merchant->NPCProfile.RowName = TEXT("Shopkeeper");
	auto* Juicer = Fixture.World->SpawnActor<ACookingMachine>();
	Juicer->MachineID = Juicer->RequiredShopItemID = EconomyShopItemIDs::Juicer;
	auto* ResearchStove = Fixture.World->SpawnActor<AResearchStove>();
	ResearchStove->Tags.Add(TEXT("ForestTrial"));
	ResearchStove->DispatchBeginPlay();
	auto* Gate = Fixture.World->SpawnActor<AGateCounter>();
	auto* Guide = Fixture.World->SpawnActor<ATutorialTaskManager>();
	Guide->TaskTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Tutorial/DT_TutorialTasks"));
	if (!TestNotNull(TEXT("Tutorial task table"), Guide->TaskTable.Get())) return false;
	Fixture.World->BeginPlay();
	Guide->Tick(0.5f);

	const TArray<FTutorialChecklistEntry> Entries = Guide->GetVisibleChecklistEntries();
	TestEqual(TEXT("Day five lists five tutorial tasks"), Entries.Num(), 5);
	TestEqual(TEXT("Starting title is stocking up"), Guide->GetDayTitle().ToString(), FString(TEXT("备货")));
	TestTrue(TEXT("Navigation points at the apple tree"), Guide->GetFocusActor() == AppleTree);
	FText Reason;
	TestTrue(TEXT("Day five never blocks opening for business"), Guide->CanOpenForTutorial(Reason));
	TestTrue(TEXT("Time system allows opening while prep tasks are pending"), Time->OpenBusiness());
	Time->CloseBusiness();

	ATutorialTaskManager::NotifyAction(Fixture.World, ETutorialTaskType::HarvestQuest, 10, nullptr, 3);
	Guide->Tick(0.5f);
	TestEqual(TEXT("Title moves to equipment purchase"), Guide->GetDayTitle().ToString(), FString(TEXT("采购设备")));
	TestTrue(TEXT("Navigation points at the shopkeeper"), Guide->GetFocusActor() == Merchant);

	GI->economySystem->AddMoney(EconomyShopItemIDs::JuicerPrice);
	TestTrue(TEXT("Juicer can be bought with 600 coins"),
		GI->economySystem->BuyItem(EconomyShopItemIDs::Juicer, EconomyShopItemIDs::JuicerPrice));
	Juicer->RefreshShopLock();
	Guide->Tick(0.5f);
	TestEqual(TEXT("Title moves to recipe research"), Guide->GetDayTitle().ToString(), FString(TEXT("研发菜式")));
	TestTrue(TEXT("Navigation points at the research station"), Guide->GetFocusActor() == ResearchStove);

	ResearchStove->Method = ETrialMethod::Juice;
	ResearchStove->StoredItemIDs = {10};
	TestTrue(TEXT("An apple starts the juice research at the station"), ResearchStove->TryStartMatchingResearch());
	ResearchStove->TickActor(3.1f, LEVELTICK_All, ResearchStove->PrimaryActorTick);
	TestTrue(TEXT("Finishing the station research learns apple juice"), GI->IsRecipeUnlocked(1017));
	Guide->Tick(0.5f);
	TestEqual(TEXT("Title moves to business"), Guide->GetDayTitle().ToString(), FString(TEXT("营业")));
	TestTrue(TEXT("Navigation points at the entrance gate"), Guide->GetFocusActor() == Gate);

	ATutorialTaskManager::NotifyAction(Fixture.World, ETutorialTaskType::AddDishToMenu, 1017);
	Guide->Tick(0.5f);
	TestEqual(TEXT("Opening step keeps the business title"), Guide->GetDayTitle().ToString(), FString(TEXT("营业")));
	ATutorialTaskManager::NotifyAction(Fixture.World, ETutorialTaskType::OpenBusiness, INDEX_NONE);
	Guide->Tick(0.5f);
	TestEqual(TEXT("All five steps are in the checklist"), Guide->GetChecklistEntries().Num(), 5);
	TestEqual(TEXT("Finished day keeps the last title"), Guide->GetDayTitle().ToString(), FString(TEXT("营业")));

	// 读档兜底：新存档里已拥有榨汁机时，购买设备步骤由已购数量补齐
	GI->curSaveGameData = NewObject<UMySaveGame>(GI);
	auto* FallbackGuide = Fixture.World->SpawnActor<ATutorialTaskManager>();
	FallbackGuide->TaskTable = Guide->TaskTable;
	FallbackGuide->Tick(0.5f);
	ATutorialTaskManager::NotifyAction(Fixture.World, ETutorialTaskType::HarvestQuest, 10, nullptr, 3);
	FallbackGuide->Tick(0.5f);
	const TArray<FTutorialChecklistEntry> Restored = FallbackGuide->GetChecklistEntries();
	TestTrue(TEXT("Owned juicer completes the BuyEquipment step"), Restored.Num() >= 2 && Restored[1].bCompleted);
	GI->businessSimulation->Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNewPlayerStartingCoinTest, "Shoot.Gameplay.NewPlayerStartingCoin",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNewPlayerStartingCoinTest::RunTest(const FString&)
{
	FIsolatedUiWorld Fixture;
	auto* GI = Fixture.Instance;
	GI->bUseTemporaryKitchenProgress = true;
	GI->economySystem = NewObject<UEconomySystem>(GI);
	GI->economySystem->Init();
	TestEqual(TEXT("Blueprint default starting coin is 5000"), GI->NewGameStartingCoin, 5000);
	GI->NewGameData();
	if (!TestNotNull(TEXT("A new game has save data"), GI->curSaveGameData.Get())) return false;
	TestEqual(TEXT("A new game gifts 5000 coins to the player"), GI->economySystem->GetMoney(), 5000);
	TestEqual(TEXT("The gift is written to the save"), GI->curSaveGameData->Money, 5000);
	TestEqual(TEXT("The legacy player info coin is in sync"), GI->playerInfo.Coin, 5000);

	GI->economySystem->AddMoney(300, EMoneySource::Debug);
	TestEqual(TEXT("Daily earnings accumulate on top of the gift"), GI->economySystem->GetMoney(), 5300);

	GI->NewGameStartingCoin = 1234;
	GI->NewGameData();
	TestEqual(TEXT("A changed blueprint starting coin applies to a new game"), GI->economySystem->GetMoney(), 1234);

	GI->curSaveGameData->Money = 77;
	GI->economySystem->Load();
	TestEqual(TEXT("Loading a save keeps its own balance"), GI->economySystem->GetMoney(), 77);
	return true;
}
#endif

#endif
