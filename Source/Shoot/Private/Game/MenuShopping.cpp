#include "Game/MenuShopping.h"
#include "Game/BaseGameInstance.h"
#include "Game/EconomySystem.h"
#include "Game/FoodSystem.h"
#include "Game/OrderSystem.h"
#include "Game/ShopGrowth.h"
#include "Item/FoodSpawner.h"
#include "Item/OutdoorBasket.h"
#include "Machine/StorageWarehouse.h"
#include "UI/ShopScreenWidget.h"
#include "EngineUtils.h"

int32 MenuShopping::Stock(UWorld* World, int32 ItemID)
{
	if (!World) return 0;
	const auto* GI = Cast<UBaseGameInstance>(World->GetGameInstance());
	const bool bShared = GI && GI->bLinkSpawnerToWarehouse;
	TSet<UClass*> BoxTypes;
	int32 Total = 0;
	for (TActorIterator<AFoodSpawner> It(World); It; ++It)
	{
		const auto Type = It->GetStockItemClass();
		if (!Type || Type->GetDefaultObject<AItemActor>()->GetItemID() != ItemID) continue;
		const bool bAlreadyCounted = BoxTypes.Contains(Type.Get());
		if (!It->CanSpawnStoredIngredient() || !It->bIngredientUnlocked || It->IsHidden())
		{
			// A box's warehouse mirror is not a second source.
			if (!bShared) BoxTypes.Add(Type.Get());
			continue;
		}
		BoxTypes.Add(Type.Get());
		if (bShared && bAlreadyCounted) continue;
		const int32 Quantity = It->GetStoredIngredientStock();
		if (Quantity < 0) return MAX_int32;
		Total += Quantity;
	}
	for (TActorIterator<AStorageWarehouse> It(World); It; ++It)
		for (const auto& Slot : It->StoredItems)
			if (Slot.ItemClass && !BoxTypes.Contains(Slot.ItemClass.Get()) &&
				Slot.ItemClass->GetDefaultObject<AItemActor>()->GetItemID() == ItemID)
				Total += Slot.Quantity;
	for (TActorIterator<AOutdoorBasket> It(World); It; ++It)
		for (const auto& Slot : It->BasketItems)
			if (Slot.ItemClass && Slot.ItemClass->GetDefaultObject<AItemActor>()->GetItemID() == ItemID) Total += Slot.Quantity;
	for (TActorIterator<AShootCharacter> It(World); It; ++It)
	{
		for (const auto& Slot : It->GetInventoryItems())
			if (Slot.ItemClass && Slot.ItemClass->GetDefaultObject<AItemActor>()->GetItemID() == ItemID)
				Total += Slot.Quantity;
		if (const auto* Held = It->GetPickingItem(); Held && !Held->IsFinishedMeal() && Held->GetItemID() == ItemID)
			++Total;
	}
	return Total;
}

int32 MenuShopping::Portions(UWorld* World, const TMap<int32,int32>& Ingredients)
{
	int32 Count = MAX_int32;
	for (const auto& Pair : Ingredients)
		if (Pair.Value > 0) Count = FMath::Min(Count, Stock(World,Pair.Key) / Pair.Value);
	return Ingredients.IsEmpty() ? 0 : Count;
}

int32 MenuShopping::TomatoesMissing(const AOrderSystem& Orders)
{
	const auto* GI = Orders.GetGameInstance<UBaseGameInstance>();
	if (!GI || !GI->foodSystem || ShopGrowth::CurrentDay(*GI) < 3 || !Orders.IsDailyMenuEditable()
		|| !GI->IsRecipeUnlocked(TomatoSoup)) return 0;
	return FMath::Max(0, SoupBatchSize * GI->foodSystem->GetMenuData(TomatoSoup).MenuItems.FindRef(Tomato) - Stock(Orders.GetWorld(), Tomato));
}

bool MenuShopping::BuyTomatoes(AOrderSystem& Orders, FString& Result)
{
	auto* GI = Orders.GetGameInstance<UBaseGameInstance>();
	const int32 Quantity = TomatoesMissing(Orders);
	bool bAvailable = false;
	const int32 Price = UShopScreenWidget::GetIngredientPrice(Tomato, bAvailable);
	if (!GI || !GI->economySystem || Quantity <= 0 || !bAvailable)
	{
		Result = TEXT("当前无需补货，或番茄暂未上架");
		return false;
	}
	if (GI->economySystem->GetMoney() < int64(Price) * Quantity)
	{
		Result = TEXT("金币不足，从厨房侧门到向阳坡采野番茄");
		return false;
	}
	FInventorySlot Slot;
	for (TActorIterator<AFoodSpawner> It(Orders.GetWorld()); It; ++It)
	{
		const auto Type = It->GetStockItemClass();
		if (!Type || It->IsDayLocked() || !It->bIngredientUnlocked || It->IsHidden()) continue;
		const auto* Item = Type->GetDefaultObject<AItemActor>();
		if (Item->GetItemID() != Tomato) continue;
		Slot.ItemClass = Type;
		Slot.ItemInfoRow = Item->ItemInfoRow;
		Slot.DisplayName = TEXT("番茄");
		Slot.Quantity = Quantity;
		break;
	}
	if (Slot.ItemClass)
	{
		TArray<FInventorySlot> Batch = {Slot};
		for (TActorIterator<AStorageWarehouse> It(Orders.GetWorld()); It; ++It)
		{
			if (It->IsLockedWhileOpen() || It->DepositSlots(Batch) != Quantity) continue;
			GI->economySystem->SpendMoney(Price * Quantity, EMoneySource::IngredientCost);
			GI->economySystem->RecordIngredientPurchase({{Tomato, Quantity}});
			Orders.RebuildOrderPool();
			Result = FString::Printf(TEXT("%d 个番茄已入库"), Quantity);
			return true;
		}
	}
	Result = TEXT("暂时无法补货，请检查冰箱空位");
	return false;
}
