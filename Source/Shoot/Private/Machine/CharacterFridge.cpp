#include "ShootCharacter.h"
#include "Machine/FridgeStock.h"
#include "Machine/StorageWarehouse.h"
#include "Item/FoodSpawner.h"
#include "UI/KitchenFridgeWidget.h"
#include "Game/TutorialTaskManager.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

bool AShootCharacter::IsFacingFridgeForStorage() const
{
	if (!OverlappingWarehouse || !HasInteractionLineOfSight(OverlappingWarehouse)) return false;
	const auto* Cabinet = OverlappingWarehouse->WarehouseMesh.Get();
	const FVector Center = Cabinet->GetStaticMesh() ? Cabinet->Bounds.Origin : OverlappingWarehouse->GetActorLocation();
	const FVector ToCabinet = (Center - GetActorLocation()).GetSafeNormal2D();
	const FVector Closest = Cabinet->GetStaticMesh() ? Cabinet->Bounds.GetBox().GetClosestPointTo(GetActorLocation()) : Center;
	return FVector::Dist(GetActorLocation(), Closest) <= 95.f * InteractionScale::Get()
		&& FVector::DotProduct(GetInteractionFacing(), ToCabinet) >= .65f;
}

bool AShootCharacter::CanUseFridge() const
{
	return ActiveFridge.IsValid() && ActiveFridge.Get() == OverlappingWarehouse && IsLocallyControlled()
		&& !PickingItem && CharacterState == ECharacterState::ECS_Idle;
}

void AShootCharacter::BeginFridgePress()
{
	bPickHeld = false; // This press belongs to the fridge, including its hold.
	ActiveFridge = OverlappingWarehouse;
	if (!CanUseFridge()) return;
	if (!ActiveFridge->bRememberLastFridgeIngredient || !LastFridgeIngredient || bConsumingBufferedPick)
	{
		OpenFridge();
		return;
	}
	GetWorldTimerManager().SetTimer(FridgeHoldTimer, this, &AShootCharacter::OpenFridge, 0.35f);
}

void AShootCharacter::CancelFridgePress()
{
	GetWorldTimerManager().ClearTimer(FridgeHoldTimer);
	if (!FridgeWidget) ActiveFridge.Reset();
}

void AShootCharacter::OpenFridge()
{
	GetWorldTimerManager().ClearTimer(FridgeHoldTimer);
	auto* PC = Cast<APlayerController>(GetController());
	if (!CanUseFridge() || !PC || FridgeWidget) return;
	FridgeWidget = CreateWidget<UKitchenFridgeWidget>(PC);
	if (FridgeWidget)
	{
		FridgeWidget->Open(*this);
		ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::ViewFridgeInventory, INDEX_NONE, ActiveFridge.Get());
		// 开门：短促的开门+门架物品晃动声
		if (USoundBase* OpenCue = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/SFX/S_FridgeOpen.S_FridgeOpen")))
		{
			UGameplayStatics::PlaySound2D(this, OpenCue, 0.6f);
		}
	}
}

void AShootCharacter::CloseFridge()
{
	GetWorldTimerManager().ClearTimer(FridgeHoldTimer);
	if (FridgeWidget)
	{
		FridgeWidget->RestoreScene();
		FridgeWidget->RemoveFromParent();
		FridgeWidget = nullptr;
	}
	ActiveFridge.Reset();
}

bool AShootCharacter::TakeFridgeIngredient(TSubclassOf<AItemActor> Ingredient)
{
	if (!CanUseFridge() || !Ingredient) return false;
	const auto Stock = FridgeStock::Read(*ActiveFridge.Get());
	const auto* Entry = Stock.FindByPredicate([Ingredient](const auto& E) { return E.ItemClass == Ingredient; });
	if (!Entry || Entry->Quantity == 0) return false;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Item = GetWorld()->SpawnActor<AItemActor>(Ingredient, GetActorLocation(), GetActorRotation(), Params);
	if (!IsValid(Item)) return false;
	Item->ItemInfoRow = Entry->Row;
	if (Entry->Source)
	{
		if (!IsValid(Entry->Source) || !Entry->Source->CanSpawnStoredIngredient())
		{
			Item->Destroy();
			return false;
		}
		Entry->Source->ConsumeStoredIngredient();
	}
	else if (!ActiveFridge->ConsumeOne(Ingredient))
	{
		Item->Destroy();
		return false;
	}
	// The normal pickup path also notifies the first-day tutorial.
	HoldItemInHand(Item);
	if (ActiveFridge->bRememberLastFridgeIngredient)
	{
		LastFridgeIngredient = Ingredient;
		LastFridgeIngredientName = Entry->Name;
	}
	else
	{
		LastFridgeIngredient = nullptr;
		LastFridgeIngredientName.Reset();
	}
	if (IsValid(Entry->Source)) Entry->Source->OnSpawnActorEvent();
	if (FridgeWidget) FridgeWidget->RequestClose();
	else CloseFridge();
	RefreshAllInteractionTargets();
	UpdateInteractionPrompt();
	return true;
}
