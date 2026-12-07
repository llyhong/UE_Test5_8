#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"

class AFoodSpawner;
class AItemActor;
class AStorageWarehouse;

struct FFridgeIngredient
{
	TSubclassOf<AItemActor> ItemClass;
	FDataTableRowHandle Row;
	FString Name;
	int32 ItemID = INDEX_NONE;
	int32 Quantity = 0;
	// Null for harvested ingredients drawn directly from this fridge's warehouse.
	AFoodSpawner* Source = nullptr;
	TWeakObjectPtr<AItemActor> PreparedMeal;
};

namespace FridgeStock
{
	TArray<FFridgeIngredient> Read(AStorageWarehouse& Fridge);
}
