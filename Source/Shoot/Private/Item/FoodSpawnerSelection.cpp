#include "Item/FoodSpawner.h"
#include "ShootCharacter.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/ItemActorInfo.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Game/BaseGameInstance.h"
#include "Game/FoodSystem.h"
#include "Machine/StorageWarehouse.h"
#include "MySaveGame.h"

TSubclassOf<AItemActor> AFoodSpawner::GetStockItemClass() const
{
	return (bIngredientSelectionActive || StockItemClass) ? StockItemClass : SpawnItemActorClass;
}

int32 AFoodSpawner::GetStoredIngredientStock() const
{
	const auto* GI = GetGameInstance<UBaseGameInstance>();
	return GI && GI->bLinkSpawnerToWarehouse ? GI->GetWarehouseStock(GetStockItemClass()) : RemainingCount;
}

bool AFoodSpawner::CanSpawnStoredIngredient() const
{
	if (IsDayLocked() || !bIngredientUnlocked || !GetStockItemClass()) return false;
	const auto* Default = GetStockItemClass()->GetDefaultObject<AItemActor>();
	const auto* Info = Default->ItemInfoRow.GetRow<FItemActorInfo>(TEXT("SpawnerStock"));
	return (bAllowWildOnlyItems || !Info || !Info->bWildOnly) && GetStoredIngredientStock() != 0;
}

void AFoodSpawner::ConsumeStoredIngredient()
{
	if (auto* GI = GetGameInstance<UBaseGameInstance>(); GI && GI->bLinkSpawnerToWarehouse)
	{
		GI->ConsumeWarehouseItem(GetStockItemClass());
		return;
	}
	if (RemainingCount > 0)
	{
		--RemainingCount;
		if (auto* GI = GetGameInstance<UBaseGameInstance>()) GI->SetSpawnerRemaining(GetSpawnerSaveGuid(), RemainingCount);
	}
}

const UDataTable* AFoodSpawner::GetIngredientTable() const
{
	if (IngredientTable) return IngredientTable;
	if (const auto* GI = GetGameInstance<UBaseGameInstance>(); GI && GI->foodSystem && GI->foodSystem->ItemInfoTable)
		return GI->foodSystem->ItemInfoTable;
	if (const auto Type = GetStockItemClass()) return Type->GetDefaultObject<AItemActor>()->ItemInfoRow.DataTable;
	return nullptr;
}

int32 AFoodSpawner::GetSelectedIngredientID() const
{
	return SpawnItemActorClass ? SpawnItemActorClass->GetDefaultObject<AItemActor>()->GetItemID() : INDEX_NONE;
}

int32 AFoodSpawner::GetIngredientStock(TSubclassOf<AItemActor> Type, AShootCharacter* Player) const
{
	if (!Type || !GetWorld()) return 0;
	if (!Player)
	{
		for (TActorIterator<AShootCharacter> It(GetWorld()); It; ++It)
			if (It->GetOverlapItem() == this) { Player = *It; break; }
	}
	const auto* GI = GetGameInstance<UBaseGameInstance>();
	const bool bWarehouse = GI && GI->bLinkSpawnerToWarehouse;
	int32 Total = 0;
	bool bHasBox = false;
	for (TActorIterator<AFoodSpawner> It(GetWorld()); It; ++It)
	{
		if (It->GetStockItemClass() != Type) continue;
		// Existing warehouse entries mirror these crate stocks in legacy mode.
		bHasBox = true;
		if (bWarehouse || It->IsHidden() || !It->GetActorEnableCollision() || !It->CanSpawnStoredIngredient()) continue;
		if (It->RemainingCount < 0) return -1;
		Total = FMath::Min<int64>(MAX_int32, int64(Total) + It->RemainingCount);
	}
	if (bWarehouse || !bHasBox)
	{
		for (TActorIterator<AStorageWarehouse> It(GetWorld()); It; ++It)
			Total = FMath::Min<int64>(MAX_int32, int64(Total) + It->GetStoredQuantity(Type));
	}
	if (IsValid(Player))
	{
		for (const auto& Slot : Player->GetInventoryItems())
			if (Slot.ItemClass == Type && Slot.FoodIdArray.IsEmpty() && Slot.Quantity > 0)
				Total = FMath::Min<int64>(MAX_int32, int64(Total) + Slot.Quantity);
	}
	return Total;
}

bool AFoodSpawner::ConsumeIngredientStock(TSubclassOf<AItemActor> Type, AShootCharacter* Player)
{
	const auto* GI = GetGameInstance<UBaseGameInstance>();
	const bool bWarehouse = GI && GI->bLinkSpawnerToWarehouse;
	bool bHasBox = false;
	for (TActorIterator<AFoodSpawner> It(GetWorld()); It; ++It)
	{
		if (It->GetStockItemClass() != Type) continue;
		bHasBox = true;
		if (bWarehouse || It->IsHidden() || !It->GetActorEnableCollision() || !It->CanSpawnStoredIngredient()) continue;
		It->ConsumeStoredIngredient();
		return true;
	}
	if (bWarehouse || !bHasBox)
	{
		for (TActorIterator<AStorageWarehouse> It(GetWorld()); It; ++It)
			if (It->ConsumeOne(Type)) return true;
	}
	return IsValid(Player) && Player->ConsumeInventoryIngredient(Type);
}

TArray<FSpawnerIngredientOption> AFoodSpawner::GetIngredientOptions(AShootCharacter* Player) const
{
	TArray<FSpawnerIngredientOption> Options;
	const UDataTable* Table = GetIngredientTable();
	if (!bAllowIngredientSelection || IsDayLocked() || !bIngredientUnlocked || !Table
		|| !Table->GetRowStruct()->IsChildOf(FItemActorInfo::StaticStruct())) return Options;
	const auto* GI = GetGameInstance<UBaseGameInstance>();
	for (const auto& Pair : Table->GetRowMap())
	{
		const auto& Row = *reinterpret_cast<const FItemActorInfo*>(Pair.Value);
		if (Row.IngredientActorClass.IsNull()) continue;
		const auto Type = Row.IngredientActorClass.LoadSynchronous();
		if (!Type) continue;
		const auto* Default = Type->GetDefaultObject<AItemActor>();
		if (!Default->IsLooseIngredient() || !Default->ItemMesh->GetStaticMesh()
			|| (GI && !GI->IsIngredientUnlocked(Default->IngredientUnlockID))) continue;
		const int32 ID = Row.ResolveItemID(Pair.Key);
		// A bad row must never switch to an actor with another ingredient's ID.
		if (Default->GetItemID() != ID) continue;
		const int32 Count = GetIngredientStock(Type, Player);
		if (Count == 0 && ID != GetSelectedIngredientID()) continue;
		auto& Option = Options.AddDefaulted_GetRef();
		Option.ItemID = ID;
		Option.Name = Row.DisplayName.IsEmpty() ? Row.ItemDes : Row.DisplayName;
		Option.Icon = Row.Icon;
		Option.Quantity = Count;
	}
	Options.Sort([](const auto& A, const auto& B) { return A.ItemID < B.ItemID; });
	return Options;
}

bool AFoodSpawner::ApplyIngredient(int32 ItemID)
{
	const auto* Table = GetIngredientTable();
	if (!Table || !Table->GetRowStruct()->IsChildOf(FItemActorInfo::StaticStruct())) return false;
	for (const auto& Pair : Table->GetRowMap())
	{
		const auto& Row = *reinterpret_cast<const FItemActorInfo*>(Pair.Value);
		if (Row.ResolveItemID(Pair.Key) != ItemID) continue;
		const auto Type = Row.IngredientActorClass.LoadSynchronous();
		if (!Type || Type->GetDefaultObject<AItemActor>()->GetItemID() != ItemID
			|| !Type->GetDefaultObject<AItemActor>()->ItemMesh->GetStaticMesh()) return false;
		if (!bIngredientSelectionActive) StockItemClass = SpawnItemActorClass;
		SpawnItemActorClass = Type;
		bIngredientSelectionActive = true;
		RefreshIngredientDisplay();
		LastRestockTipSignature = INDEX_NONE;
		return true;
	}
	return false;
}

bool AFoodSpawner::SelectIngredient(int32 ItemID, AShootCharacter* Player)
{
	const auto Options = GetIngredientOptions(Player);
	const auto* Found = Options.FindByPredicate([ItemID](const auto& E) { return E.ItemID == ItemID && E.Quantity != 0; });
	if (!Found || !ApplyIngredient(ItemID)) return false;
	StockPlayer = Player;
	if (auto* GI = GetGameInstance<UBaseGameInstance>(); GI && GI->curSaveGameData)
		GI->curSaveGameData->SpawnerSelectedIngredients.Add(GetSpawnerSaveGuid().ToString(), ItemID);
	return true;
}

void AFoodSpawner::RestoreIngredientSelection()
{
	StockItemClass = SpawnItemActorClass;
	if (const auto* GI = GetGameInstance<UBaseGameInstance>(); GI && GI->curSaveGameData)
		if (const auto* ID = GI->curSaveGameData->SpawnerSelectedIngredients.Find(GetSpawnerSaveGuid().ToString())) ApplyIngredient(*ID);
	RefreshIngredientDisplay();
}

AItemActor* AFoodSpawner::SpawnIngredientFor(AShootCharacter& Player)
{
	StockPlayer = &Player;
	if (!SpawnItemActorClass || !CanSpawn()) return nullptr;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Item = GetWorld()->SpawnActor<AItemActor>(SpawnItemActorClass, Player.GetActorLocation(), Player.GetActorRotation(), Params);
	if (!IsValid(Item)) return nullptr;
	if (bIngredientSelectionActive)
	{
		if (!ConsumeIngredientStock(SpawnItemActorClass, &Player)) { Item->Destroy(); return nullptr; }
	}
	else ConsumeStoredIngredient();
	return Item;
}

FVector AFoodSpawner::GetSelectionAnchor() const
{
	const auto Bounds = ItemMesh->CalcBounds(ItemMesh->GetComponentTransform());
	return FVector(Bounds.Origin.X, Bounds.Origin.Y, Bounds.Origin.Z + Bounds.BoxExtent.Z + 35.f);
}

void AFoodSpawner::RefreshIngredientDisplay()
{
	if (!IngredientDisplay || !SpawnItemActorClass) return;
	const auto* Default = SpawnItemActorClass->GetDefaultObject<AItemActor>();
	UStaticMesh* Mesh = Default->ItemMesh->GetStaticMesh();
	if (!Mesh) return;
	// Preserve the crate; replace all visible ingredient decorations with one consistent set.
	TInlineComponentArray<UStaticMeshComponent*> Parts(this);
	for (auto* Part : Parts)
	{
		if (Part == ItemMesh || Part == IngredientDisplay || !Part->IsVisible() || Part->bHiddenInGame) continue;
		Part->SetVisibility(false);
		Part->SetHiddenInGame(true);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	IngredientDisplay->ClearInstances();
	IngredientDisplay->SetStaticMesh(Mesh);
	IngredientDisplay->EmptyOverrideMaterials();
	for (int32 Slot = 0; Slot < Default->ItemMesh->GetNumMaterials(); ++Slot)
		IngredientDisplay->SetMaterial(Slot, Default->ItemMesh->GetMaterial(Slot));
	const auto Bounds = Mesh->GetBoundingBox();
	const float Scale = 18.f / FMath::Max(1.f, Bounds.GetSize().GetMax());
	for (int32 Index = 0; Index < 6; ++Index)
	{
		const FVector Base(Index % 2 ? 10 : -10, (Index / 2 - 1) * 20, 30);
		const FVector Centered = Base - FVector(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Min.Z) * Scale;
		IngredientDisplay->AddInstance(FTransform(FRotator::ZeroRotator, Centered, FVector(Scale)));
	}
}
