#include "ShootCharacter.h"
#include "Item/FoodSpawner.h"
#include "UI/SpawnerIngredientWidget.h"
#include "GameFramework/PlayerController.h"
#include "Item/HarvestBasketArea.h"
#include "Game/ShopGrowth.h"
#include "EngineUtils.h"

bool AShootCharacter::IsInKitchenInteractionArea() const
{
	bool bHasKitchenBoundary = false;
	for (TActorIterator<AHarvestBasketArea> It(GetWorld()); It; ++It)
	{
		bHasKitchenBoundary = true;
		if (It->IsInsideKitchen(GetActorLocation())) return true;
	}
	// Older kitchen-only maps have no basket boundary.
	return !bHasKitchenBoundary && ShopGrowth::IsKitchen(this);
}

bool AShootCharacter::ConsumeInventoryIngredient(TSubclassOf<AItemActor> Ingredient)
{
	for (int32 Index = 0; Index < InventoryItems.Num(); ++Index)
	{
		auto& Entry = InventoryItems[Index];
		if (Entry.ItemClass != Ingredient || !Entry.FoodIdArray.IsEmpty() || Entry.Quantity <= 0) continue;
		if (--Entry.Quantity == 0) InventoryItems.RemoveAt(Index);
		OnInventoryChanged.Broadcast();
		return true;
	}
	return false;
}

bool AShootCharacter::TryOpenSpawnerSelection()
{
	auto* Box = Cast<AFoodSpawner>(OverlappingItem);
	auto* PC = Cast<APlayerController>(GetController());
	if (!IsValid(Box) || !Box->bAllowIngredientSelection || Box->IsDayLocked() || Box->IsHidden()
		|| !Box->bIngredientUnlocked || !IsLocallyControlled() || !PC || PC->bShowMouseCursor || FridgeWidget
		|| CharacterState == ECharacterState::ECS_Dead || IsInteractionAnimPlaying()
		|| !HasInteractionLineOfSight(Box)) return false;
	SpawnerSelectionWidget = CreateWidget<USpawnerIngredientWidget>(PC);
	if (!SpawnerSelectionWidget) return false;
	SpawnerSelectionWidget->Open(*Box, *this);
	return true;
}

void AShootCharacter::CloseSpawnerSelection()
{
	if (!SpawnerSelectionWidget) return;
	auto* Menu = SpawnerSelectionWidget.Get();
	SpawnerSelectionWidget = nullptr;
	Menu->RemoveFromParent();
}
