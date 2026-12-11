#include "Game/TutorialTaskManager.h"
#include "Game/BaseGameInstance.h"
#include "Game/BaseLevelBP.h"
#include "Game/BusinessTime.h"
#include "Game/FoodSystem.h"
#include "Game/MenuShopping.h"
#include "Game/OrderSystem.h"
#include "Game/ShopGrowth.h"
#include "Machine/GateCounter.h"
#include "Machine/ResearchStove.h"
#include "UI/DailyMenuWall.h"
#include "Item/ItemActor.h"
#include "MySaveGame.h"
#include "ShootCharacter.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

bool ATutorialTaskManager::UsesDiscoveryLesson() const
{
	const auto* GI = GetGameInstance<UBaseGameInstance>();
	const auto* Save = GI ? GI->curSaveGameData.Get() : nullptr;
	return Save && ShopGrowth::IsKitchen(this) && AppliedDay >= 2 && Save->bDiscoveryLessonStarted
		&& (AppliedDay == 2 || (!Save->bServedDiscoveryDish && Save->ShopGrowth.FirstResearchSale == INDEX_NONE));
}

void ATutorialTaskManager::UpdateDiscoveryGuidance()
{
	auto Point = [&](AActor* Actor)
	{
		if (!Actor) return;
		bHasFocusTarget = true;
		FocusLocation = Actor->GetActorLocation();
		if (const auto* Wall = Cast<ADailyMenuWall>(Actor)) FocusLocation = Wall->GetInteractionLocation();
	};
	auto PointToWall = [&] { Point(UGameplayStatics::GetActorOfClass(this, ADailyMenuWall::StaticClass())); };
	if (AppliedDay == 1)
	{
		FocusHint = FText::FromString(TEXT("到「今日菜单」按 E，看看哪道菜标着“已上架”。"));
		PointToWall();
		return;
	}
	const auto* GI = GetGameInstance<UBaseGameInstance>();
	const auto* Orders = GetLevelBP() ? GetLevelBP()->orderSystem.Get() : nullptr;
	if (!GI || !GI->curSaveGameData || !GI->foodSystem || !Orders) return;
	const auto* Save = GI->curSaveGameData.Get();
	const bool bServed = Save->bServedDiscoveryDish || Save->ShopGrowth.FirstResearchSale != INDEX_NONE;
	const int32 Listed = Orders->GetDiscoveryDish(true);
	const int32 Known = Listed >= 0 ? Listed : Orders->GetDiscoveryDish(false);
	for (auto& Task : ActiveTasks)
	{
		switch (Task.Row.TaskType)
		{
		case ETutorialTaskType::DiscoverDish: Task.bDone = bServed || Known >= 0; break;
		case ETutorialTaskType::ListDiscoveredDish: Task.bDone = bServed || Listed >= 0; break;
		case ETutorialTaskType::ServeDiscoveredDish: Task.bDone = bServed; break;
		default: continue;
		}
		Task.Progress = Task.bDone ? 1 : 0;
	}
	if (bServed)
	{
		FocusHint = FText::FromString(TEXT("客人吃到了你发现的菜！接下来自己安排菜单吧。"));
		return;
	}
	const bool bOpen = GetTimeSystem() && GetTimeSystem()->IsBusinessOpen();
	if (Known == INDEX_NONE)
	{
		AResearchStove* Journal = nullptr;
		bool bCooking = false;
		for (TActorIterator<AResearchStove> It(GetWorld()); It; ++It)
		{
			if (It->IsJournal()) Journal = *It;
			bCooking |= It->bResearching;
		}
		if (!Journal)
		{
			// 食谱册已并入研究炉：场景没有打 Tag 的册子时，认第一台可研究炉。
			for (TActorIterator<AResearchStove> It(GetWorld()); It; ++It)
				if (!It->IsJournalOnly()) { Journal = *It; break; }
		}
		if (bCooking)
		{
			FocusHint = FText::FromString(TEXT("等这锅出炉，看看你发现了什么。"));
			return;
		}
		if (!GI->IsItemDiscovered(TEXT("10")) && MenuShopping::Stock(GetWorld(), 10) == 0)
		{
			FocusHint = FText::FromString(TEXT("从侧门去林边摇树，捡两颗苹果。一颗试菜，一颗留给客人。也可以先营业。"));
			Point(FindIngredientSource(10, true));
		}
		else
		{
			FocusHint = FText::FromString(TEXT("在厨房研究炉旁翻开菜谱册，选「探索菜肴」，搭配食材和做法。缺料时可以先营业。"));
			Point(Journal);
		}
		return;
	}
	const FString Name = GI->foodSystem->GetMenuData(Known).FoodName;
	const FString Issue = Orders->PreparationIssue(Known);
	if (bOpen && Listed == INDEX_NONE)
		FocusHint = FText::FromString(FString::Printf(TEXT("今天先照常营业。打烊后，到菜单墙上架%s。"), *Name));
	else if ((!Orders->HasPendingDish(Known)) && !Issue.IsEmpty())
		FocusHint = FText::FromString(FString::Printf(TEXT("%s：%s。可以先卖菜单上的其他菜，补好后再继续。"), *Name, *Issue));
	else if (Listed == INDEX_NONE)
	{
		FocusHint = FText::FromString(FString::Printf(TEXT("想让客人尝尝%s？到「今日菜单」按 E，点开这道菜，选择「上架」。"), *Name));
		PointToWall();
	}
	else if (GetTimeSystem() && GetTimeSystem()->IsEndOfDayReached())
		FocusHint = FText::FromString(FString::Printf(TEXT("%s已经上架。下次开门后，客人就能点这道菜。"), *Name));
	else if (!bOpen)
	{
		FocusHint = FText::FromString(FString::Printf(TEXT("%s的海报挂好了。到大门按 E 营业，接待想尝新菜的客人。"), *Name));
		Point(UGameplayStatics::GetActorOfClass(this, AGateCounter::StaticClass()));
	}
	else
		FocusHint = FText::FromString(FString::Printf(TEXT("接待客人，按订单做好%s，亲手端给客人。"), *Name));
}

void ATutorialTaskManager::ShowContextualKitchenTips()
{
	auto* GI = GetGameInstance<UBaseGameInstance>();
	auto* Save = GI ? GI->curSaveGameData.Get() : nullptr;
	if (!Save || !ShopGrowth::IsKitchen(this)) return;
	const auto* TS = GetTimeSystem();
	const auto* Orders = GetLevelBP() ? GetLevelBP()->orderSystem.Get() : nullptr;
	for (TActorIterator<AShootCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->IsLocallyControlled()) continue;
		if (AppliedDay == 1 && TS && TS->IsEndOfDayReached() && !Save->bEveningOrchardTipShown)
		{
			for (TActorIterator<AResearchStove> Stove(GetWorld()); Stove; ++Stove)
				if (!Stove->IsJournalOnly() && It->GetDistanceTo(*Stove) < 650.f)
				{
					It->ShowSimpleToast(TEXT("林边的果树"), TEXT("林边的苹果熟了，可以去摇一摇，也可以明早再去。"), FLinearColor(.6f,.8f,.4f));
					Save->bEveningOrchardTipShown = true;
					bSavePending = true;
					break;
				}
		}
		const auto* Held = It->GetPickingItem();
		if (AppliedDay >= 2 && Orders && Held && Held->IsFinishedMeal() && !Held->bNeedsReheating
			&& !Save->bSpareMealTipShown && !Orders->HasPendingDish(Held->GetMenuFoodID()))
		{
			It->ShowSimpleToast(TEXT("这盘可以留到下一单"), TEXT("端到冰箱按 E 冷藏。客人点这道菜时再取出，需要加热的送到微波炉。"), FLinearColor(.5f,.8f,1.f));
			Save->bSpareMealTipShown = true;
			GI->SaveGameData();
		}
	}
}
