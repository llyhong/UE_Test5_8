#include "Game/ShopGrowth.h"
#include "Game/BaseGameInstance.h"
#include "Game/BusinessSimulation.h"
#include "Game/BusinessTime.h"
#include "Game/FoodSystem.h"
#include "Game/OrderSystem.h"
#include "Machine/CookingMachine.h"
#include "Machine/ResearchStove.h"
#include "Item/ItemActor.h"
#include "ShootCharacter.h"
#include "MySaveGame.h"
#include "UI/ShopGrowthWidget.h"
#include "UI/StarSettlementData.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	constexpr int32 FirstFormalDay = UTimeSystem::FirstKitchenRevenueDay;
	constexpr int32 RequiredFourStarDays = 3;
	constexpr int32 RequiredSignatureDays = 3;
	constexpr int32 SalesGoal = UTimeSystem::FirstRegularKitchenSalesTarget;

	FShopGrowth* Write(UBaseGameInstance& GI)
	{
		return ShopGrowth::IsKitchen(&GI) && GI.curSaveGameData ? &GI.curSaveGameData->ShopGrowth : nullptr;
	}

	void Award(UBaseGameInstance& GI, TArray<int32>& Dates, int32 Index, const TCHAR* Name, bool bNotify = true)
	{
		if (!Dates.IsValidIndex(Index)) Dates.SetNum(Index + 1);
		if (Dates[Index] > 0) return;
		Dates[Index] = ShopGrowth::CurrentDay(GI);
		if (bNotify) UShopGrowthWidget::Stamp(GI.GetWorld(), FText::FromString(Name));
	}

	void AdvanceChapters(UBaseGameInstance& GI, FShopGrowth& Growth, bool bBusy)
	{
		if (Growth.FirstResearchSale >= 0 && Growth.ChapterDays.Num() >= 1)
			Award(GI, Growth.ChapterDays, 1, ShopGrowth::ChapterName(1), bBusy);
		if (Growth.ChapterDays.Num() >= 2 && Growth.ChapterDays[1] > 0
			&& Growth.ServiceDay >= FirstFormalDay && Growth.ServedDishes.Num() >= 2
			&& GI.businessSimulation && GI.businessSimulation->TodaySales >= SalesGoal)
			Award(GI, Growth.ChapterDays, 2, ShopGrowth::ChapterName(2), bBusy);
		if (Growth.ChapterDays.Num() >= 3 && Growth.ChapterDays[2] > 0 && Growth.FourStarDays.Num() >= RequiredFourStarDays)
			Award(GI, Growth.ChapterDays, 3, ShopGrowth::ChapterName(3), bBusy);
	}
}

bool FShopGrowth::IsSignature(int32 FoodID) const
{
	const FShopDishDays* Record = DishDays.Find(FoodID);
	return Record && Record->Days.Num() >= RequiredSignatureDays;
}

bool ShopGrowth::IsKitchen(const UObject* Context)
{
	return Context && Context->GetWorld() && UGameplayStatics::GetCurrentLevelName(Context) == TEXT("Kitchen_New");
}

const FShopGrowth* ShopGrowth::Read(const UObject* Context)
{
	const auto* GI = Context && Context->GetWorld() ? Cast<UBaseGameInstance>(Context->GetWorld()->GetGameInstance()) : nullptr;
	return GI && GI->curSaveGameData && IsKitchen(Context) ? &GI->curSaveGameData->ShopGrowth : nullptr;
}

int32 ShopGrowth::CurrentDay(const UBaseGameInstance& GI)
{
	return GI.businessSimulation && GI.businessSimulation->TimeSystem
		? GI.businessSimulation->TimeSystem->GetBusinessDayNumber() : 0;
}

int32 ShopGrowth::DailyStars(int32 Score)
{
	static TWeakObjectPtr<UDataTable> CachedTable;
	const UDataTable* Table = CachedTable.Get();
	if (!Table)
	{
		CachedTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/DT_StarTiers.DT_StarTiers"));
		Table = CachedTable.Get();
	}
	int32 BestStars = 0;
	int32 BestThreshold = MIN_int32;
	if (Table)
	{
		for (const FName& Row : Table->GetRowNames())
		{
			const auto* Tier = Table->FindRow<FStarTierRow>(Row, TEXT("Daily stars"));
			if (Tier && Tier->Stars >= 1 && Tier->Stars <= 5 && Tier->MinScore <= Score && Tier->MinScore > BestThreshold)
			{
				BestStars = Tier->Stars;
				BestThreshold = Tier->MinScore;
			}
		}
	}
	if (BestStars > 0) return BestStars;
	return Score >= 90 ? 5 : Score >= 75 ? 4 : Score >= 60 ? 3 : Score >= 45 ? 2 : 1;
}

const TCHAR* ShopGrowth::ChapterName(int32 Index)
{
	static const TCHAR* Names[] = {TEXT("开张大吉"), TEXT("灶台熟手"), TEXT("独当一面"), TEXT("街坊名店")};
	return Index >= 0 && Index < UE_ARRAY_COUNT(Names) ? Names[Index] : TEXT("筹备中");
}

const TCHAR* ShopGrowth::AchievementName(int32 Index)
{
	static const TCHAR* Names[] = {TEXT("一锅两用"), TEXT("本店招牌"), TEXT("你颠锅，我上菜")};
	return Index >= 0 && Index < UE_ARRAY_COUNT(Names) ? Names[Index] : TEXT("");
}

FString ShopGrowth::DishName(const UBaseGameInstance& GI, int32 FoodID)
{
	if (GI.foodSystem)
	{
		const FString Name = GI.foodSystem->GetMenuData(FoodID).FoodName;
		if (!Name.IsEmpty()) return Name;
	}
	return FString::Printf(TEXT("菜品 %d"), FoodID);
}

FString ShopGrowth::NextGoal(const UBaseGameInstance& GI, bool bAfterClosing)
{
	const FShopGrowth* Growth = Read(&GI);
	if (!Growth) return {};
	switch (Growth->ChapterDays.Num())
	{
	case 0:
		return TEXT("开张大吉 · 给第一桌客人上菜，收到第一笔菜钱");
	case 1:
		if (Growth->ResearchIDs.IsEmpty()) return TEXT("灶台熟手 · 到研究台研发一道新菜，再卖出一份");
		return FString::Printf(TEXT("灶台熟手 · 将一道自研菜放进当日菜单，卖给一桌客人（如%s）"), *DishName(GI, Growth->ResearchIDs[0]));
	case 2:
		if (bAfterClosing || Growth->LastRatedDay == CurrentDay(GI))
			return FString::Printf(TEXT("独当一面 · 下一班争取营业额 %d 金币，并卖出两种菜"), SalesGoal);
		return FString::Printf(TEXT("独当一面 · 第 2 天起，同一天营业额 %d/%d 金币，已上桌 %d/2 种菜"),
			GI.businessSimulation ? GI.businessSimulation->TodaySales : 0, SalesGoal,
			Growth->ServiceDay == CurrentDay(GI) ? FMath::Min(2, Growth->ServedDishes.Num()) : 0);
	case 3:
		return FString::Printf(TEXT("街坊名店 %d/3 · 再有 %d 个四星或以上营业日即可换招牌"),
			Growth->FourStarDays.Num(), FMath::Max(0, RequiredFourStarDays - Growth->FourStarDays.Num()));
	default:
		return FString::Printf(TEXT("街坊名店 · 第 %d 天首次获评，金边招牌已挂起"), Growth->ChapterDays[3]);
	}
}

void ShopGrowth::RecordResearch(UBaseGameInstance& GI, int32 FoodID)
{
	if (FShopGrowth* Growth = Write(GI); Growth && FoodID >= 0)
		Growth->ResearchIDs.AddUnique(FoodID);
}

void ShopGrowth::InitializeLegacy(UBaseGameInstance& GI)
{
	FShopGrowth* Growth = Write(GI);
	if (!Growth || Growth->bInitialized) return;
	for (TActorIterator<AResearchStove> Stove(GI.GetWorld()); Stove; ++Stove)
	{
		for (const FResearchRecipe& Recipe : Stove->Recipes)
			if (GI.curSaveGameData->UnlockedRecipes.Contains(Recipe.UnlockFoodID))
				Growth->ResearchIDs.AddUnique(Recipe.UnlockFoodID);
		Growth->bInitialized = true;
	}
	// The tutorial's debug skip fills its order counter without earning any money.
	if (Growth->ChapterDays.IsEmpty() && GI.curSaveGameData->FirstDayOrdersServed > 0
		&& GI.curSaveGameData->SeasonMoneyEarned > 0 && !GI.bUseTemporaryKitchenProgress)
		Growth->ChapterDays.Add(1);
}

void ShopGrowth::RecordSale(UBaseGameInstance& GI, const FOrderData& Order, bool bPaid)
{
	FShopGrowth* Growth = Write(GI);
	const int32 Day = CurrentDay(GI);
	if (!Growth || Day <= 0 || !bPaid) return;
	if (Growth->ServiceDay != Day)
	{
		Growth->ServiceDay = Day;
		Growth->ServedDishes.Reset();
	}
	Award(GI, Growth->ChapterDays, 0, ChapterName(0));
	for (const int32 FoodID : Order.FoodIDs)
	{
		if (FoodID < 0) continue;
		Growth->ServedDishes.AddUnique(FoodID);
		if (!Growth->ResearchIDs.Contains(FoodID)) continue;
		if (Growth->FirstResearchSale == INDEX_NONE) Growth->FirstResearchSale = FoodID;
		auto& Days = Growth->DishDays.FindOrAdd(FoodID).Days;
		if (Days.Num() < RequiredSignatureDays)
		{
			Days.AddUnique(Day);
			if (Days.Num() == RequiredSignatureDays) Award(GI, Growth->AchievementDays, 1, AchievementName(1));
		}
	}
	AdvanceChapters(GI, *Growth, true);
	GI.SaveGameData();
}

void ShopGrowth::RecordKitchenService(UBaseGameInstance& GI)
{
	FShopGrowth* Growth = Write(GI);
	if (!Growth) return;
	if (!Growth->AchievementDays.IsValidIndex(0) || Growth->AchievementDays[0] == 0)
	{
		for (TActorIterator<ACookingMachine> Machine(GI.GetWorld()); Machine; ++Machine)
		{
			if (Machine->MachineID == 1002 && Machine->IsCooking && Machine->IsFull && !Machine->IsFinish && !Machine->IsHidden())
			{
				Award(GI, Growth->AchievementDays, 0, AchievementName(0));
				GI.SaveGameData();
				break;
			}
		}
	}
}

void ShopGrowth::RecordHandoff(AShootCharacter* Server, const AItemActor* Dish)
{
	const APlayerController* ServingPlayer = Server ? Cast<APlayerController>(Server->GetController()) : nullptr;
	const APlayerController* FlippingPlayer = Dish ? Dish->ShopGrowthFlipper.Get() : nullptr;
	if (!ServingPlayer || !FlippingPlayer || ServingPlayer == FlippingPlayer ||
		!ServingPlayer->IsLocalController() || !FlippingPlayer->IsLocalController()) return;
	auto* GI = Cast<UBaseGameInstance>(Server->GetGameInstance());
	if (!GI || GI->GetNumLocalPlayers() < 2) return;
	if (FShopGrowth* Growth = Write(*GI); Growth && CurrentDay(*GI) > 0
		&& (!Growth->AchievementDays.IsValidIndex(2) || Growth->AchievementDays[2] == 0))
	{
		Award(*GI, Growth->AchievementDays, 2, AchievementName(2));
		GI->SaveGameData();
	}
}

void ShopGrowth::RecordClosing(UBaseGameInstance& GI, int32 Stars, int32 Served)
{
	FShopGrowth* Growth = Write(GI);
	const int32 Day = CurrentDay(GI);
	if (!Growth || Day <= 0 || Growth->LastRatedDay == Day) return;
	Growth->LastRatedDay = Day;
	Growth->LastStars = Stars;
	if (Day >= FirstFormalDay && Served > 0 && Stars >= 4 && Growth->FourStarDays.Num() < RequiredFourStarDays)
		Growth->FourStarDays.AddUnique(Day);
	AdvanceChapters(GI, *Growth, false);
}
