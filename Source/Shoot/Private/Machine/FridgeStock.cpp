#include "Machine/FridgeStock.h"
#include "Machine/StorageWarehouse.h"
#include "Item/FoodSpawner.h"
#include "Game/BaseGameInstance.h"
#include "EngineUtils.h"

namespace
{
	FFridgeIngredient MakeEntry(TSubclassOf<AItemActor> Type, const FDataTableRowHandle& Handle)
	{
		FFridgeIngredient Entry;
		Entry.ItemClass = Type;
		Entry.Row = Handle;
		if (const FItemActorInfo* Info = Handle.GetRow<FItemActorInfo>(TEXT("Fridge")))
		{
			Entry.ItemID = Info->ResolveItemID(Handle.RowName);
			Entry.Name = Info->DisplayName.IsEmpty() ? Info->ItemDes : Info->DisplayName;
		}
		if (Entry.Name.IsEmpty())
		{
			Entry.Name = Type->GetName();
			Entry.Name.RemoveFromEnd(TEXT("_C"));
		}
		return Entry;
	}
}

TArray<FFridgeIngredient> FridgeStock::Read(AStorageWarehouse& Fridge)
{
	const auto* GI = Fridge.GetGameInstance<UBaseGameInstance>();
	const bool bSharedWarehouse = GI && GI->bLinkSpawnerToWarehouse;
	TMap<TSubclassOf<AItemActor>, FFridgeIngredient> Entries;
	TSet<TSubclassOf<AItemActor>> BoxClasses;
	for (TActorIterator<AFoodSpawner> It(Fridge.GetWorld()); It; ++It)
	{
		const auto Type = It->SpawnItemActorClass;
		if (!Type) continue;
		// Even a locked box owns its stock. Never expose its mirror in StoredItems.
		BoxClasses.Add(Type);
		if (It->IsHidden() || !It->GetActorEnableCollision() || !It->bIngredientUnlocked || It->IsDayLocked()) continue;
		const auto* Item = Type->GetDefaultObject<AItemActor>();
		const auto* Info = Item->ItemInfoRow.GetRow<FItemActorInfo>(TEXT("Fridge"));
		if (!It->bAllowWildOnlyItems && Info && Info->bWildOnly) continue;
		auto& Entry = Entries.FindOrAdd(Type);
		if (!Entry.ItemClass) Entry = MakeEntry(Type, Item->ItemInfoRow);
		const int32 Stock = It->GetEffectiveStock();
		if (bSharedWarehouse) Entry.Quantity = Stock;
		else if (Stock < 0 || Entry.Quantity < 0) Entry.Quantity = -1;
		else Entry.Quantity += Stock;
		if (!Entry.Source && It->CanSpawn()) Entry.Source = *It;
	}

	// Harvests without a matching dispenser are real stock too. Only offer raw
	// ingredients used by recipes, never plates, equipment or finished dishes.
	if (!Fridge.StoredItems.IsEmpty() && GI && GI->foodSystem)
	{
		TSet<int32> Ingredients;
		for (int32 Dish : GI->foodSystem->GetAllFoodIDs())
			Ingredients.Append(GI->foodSystem->GetFoodItemIDs(Dish));
		for (const FInventorySlot& Slot : Fridge.StoredItems)
		{
			if (!Slot.ItemClass || Slot.Quantity <= 0 || BoxClasses.Contains(Slot.ItemClass) || !Slot.FoodIdArray.IsEmpty()) continue;
			const auto* Item = Slot.ItemClass->GetDefaultObject<AItemActor>();
			if (Item->bIsDirtyPlate || Item->bIsEmptyPlate || Item->GetMenuFoodID() >= 0) continue;
			const auto& Row = Slot.ItemInfoRow.DataTable ? Slot.ItemInfoRow : Item->ItemInfoRow;
			auto Entry = MakeEntry(Slot.ItemClass, Row);
			if (!Ingredients.Contains(Entry.ItemID)) continue;
			Entry.Quantity = Slot.Quantity;
			Entries.Add(Slot.ItemClass, MoveTemp(Entry));
		}
	}
	TArray<FFridgeIngredient> Result;
	Entries.GenerateValueArray(Result);
	Result.Sort([](const auto& A, const auto& B)
	{
		if (A.ItemID != B.ItemID) return A.ItemID < B.ItemID;
		return A.ItemClass->GetPathName() < B.ItemClass->GetPathName();
	});
	return Result;
}
