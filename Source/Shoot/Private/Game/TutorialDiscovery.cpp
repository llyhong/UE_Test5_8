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
		PointAt(Actor);
	};
	auto PointToGate = [&] { Point(UGameplayStatics::GetActorOfClass(this, AGateCounter::StaticClass())); };
	if (AppliedDay == 1)
	{
		Say(TEXT("小青"), TEXT("看，门口那块牌子，还是你外婆写的字。"));
		FocusHint = FText::FromString(TEXT("门口按 E，查看上架菜品"));
		PointToGate();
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
			Say(TEXT("李爷爷"), TEXT("别急，听听炉子里的动静。等出锅再看。"));
			FocusHint = FText::FromString(TEXT("等待出锅"));
			return;
		}
		const int32 Apples = MenuShopping::Stock(GetWorld(), 10) + CountItemInResearch(10, NAME_None);
		if (Apples == 0)
		{
			Say(TEXT("李爷爷"), TEXT("林边的苹果熟了。带两颗回来，一颗试菜，一颗留着招待客人。"));
			FocusHint = FText::FromString(TEXT("去林边摇树，捡两颗苹果"));
			Point(FindIngredientSource(10, true));
		}
		else
		{
			Say(TEXT("李爷爷"), TEXT("你外婆也爱试菜。挑手边有的食材，试试这台炉子。"));
			FocusHint = FText::FromString(Apples == 1
				? TEXT("到研究所选择「探索菜肴」。这一颗可以试菜，卖新菜前记得再补一颗。")
				: TEXT("到研究所选择「探索菜肴」，试试一颗苹果和不同的烹饪方法。"));
			Point(Journal);
		}
		return;
	}
	const FString Name = GI->foodSystem->GetMenuData(Known).FoodName;
	const FString Issue = Orders->PreparationIssue(Known);
	if (Orders->HasPendingDish(Known))
		Say(TEXT("李爷爷"), TEXT("已经有客人点了新菜，照着订单做好，趁热端过去吧。"));
	else if (!Issue.IsEmpty())
		Say(TEXT("李爷爷"), TEXT("先看看还缺什么，备齐了我再来尝。"));
	else if (Listed == INDEX_NONE)
		Say(TEXT("李爷爷"), TEXT("这道新菜，记得挂到门口的菜单上。"));
	else
		Say(TEXT("李爷爷"), TEXT("瞧见菜单上的新菜了，给我留一份。"));
	if (bOpen && Listed == INDEX_NONE)
		FocusHint = FText::FromString(FString::Printf(TEXT("打烊后，到门口上架%s"), *Name));
	else if ((!Orders->HasPendingDish(Known)) && !Issue.IsEmpty())
	{
		FocusHint = FText::FromString(FString::Printf(TEXT("%s：%s。补齐食材再卖新菜，也可以先卖其他菜。"), *Name, *Issue));
		for (const auto& Item : GI->foodSystem->GetMenuData(Known).MenuItems)
			if (MenuShopping::Stock(GetWorld(), Item.Key) < Item.Value)
			{
				Point(FindIngredientSource(Item.Key, true));
				break;
			}
	}
	else if (Listed == INDEX_NONE)
	{
		FocusHint = FText::FromString(FString::Printf(TEXT("门口按 E，上架%s"), *Name));
		PointToGate();
	}
	else if (GetTimeSystem() && GetTimeSystem()->IsEndOfDayReached())
		FocusHint = FText::FromString(FString::Printf(TEXT("%s已经上架。下次开门后，客人就能点这道菜。"), *Name));
	else if (!bOpen)
	{
		FocusHint = FText::FromString(FString::Printf(TEXT("%s已上架，去门口营业"), *Name));
		Point(UGameplayStatics::GetActorOfClass(this, AGateCounter::StaticClass()));
	}
	else
		FocusHint = FText::FromString(FString::Printf(TEXT("按订单做好%s并上菜"), *Name));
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
