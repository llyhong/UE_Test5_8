#include "Item/ClearableRock.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Environment/KitchenGladeRegion.h"
#include "Game/BaseGameInstance.h"
#include "Item/Weapon.h"
#include "ShootCharacter.h"
#include "TimerManager.h"

AClearableRock::AClearableRock()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	RockVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RockVisual"));
	RockVisual->SetupAttachment(RootComponent);
	RockVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RockCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("RockCollision"));
	RockCollision->SetupAttachment(RootComponent);
	RockCollision->SetCollisionObjectType(ECC_WorldDynamic);
	RockCollision->SetCollisionResponseToAllChannels(ECR_Ignore);
	RockCollision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	RockCollision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void AClearableRock::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyRockState();
}

void AClearableRock::BeginPlay()
{
	Super::BeginPlay();
	GetWorldTimerManager().SetTimerForNextTick(this, &AClearableRock::RestoreRockState);
}

FString AClearableRock::GetRockSaveKey() const
{
	return AKitchenGladeRegion::BuildResourceSaveKey(*this, RockMesh, GenerationSeed);
}

void AClearableRock::ApplyRockState()
{
	RockVisual->SetStaticMesh(RockMesh);
	RockVisual->SetVisibility(!bCleared);
	if (RockMesh)
	{
		const FBoxSphereBounds Bounds = RockMesh->GetBounds();
		RockCollision->SetRelativeLocation(Bounds.Origin);
		RockCollision->SetBoxExtent(Bounds.BoxExtent.ComponentMax(FVector(8.f)));
	}
	RockCollision->SetCollisionEnabled(bCleared ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
}

void AClearableRock::RestoreRockState()
{
	if (!GetWorld() || !GetWorld()->IsGameWorld()) return;
	if (const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
	{
		bCleared = GI->IsRockCleared(GetRockSaveKey());
		RemainingHealth = bCleared ? 0.f : MaxHealth;
		ApplyRockState();
	}
}

void AClearableRock::TakePickaxeHit(AWeapon* Weapon)
{
	if (bCleared || !IsValid(Weapon) || !Weapon->CanMineRocks()) return;
	const AShootCharacter* Character = Cast<AShootCharacter>(Weapon->GetOwner());
	UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (!GI || !Character || Character->GetEqiuppedWeapon() != Weapon ||
		Character->GetActionState() != ECharacterActionState::EAS_Attacking) return;
	if (GI->IsRockCleared(GetRockSaveKey()))
	{
		RestoreRockState();
		return;
	}
	RemainingHealth = FMath::Max(0.f, RemainingHealth - FMath::Max(0.f, Weapon->GetDamage()));
	if (RemainingHealth > 0.f) return;
	bCleared = true;
	GI->RegisterClearedRock(GetRockSaveKey());
	ApplyRockState();
	if (AKitchenGladeRegion* Region = Cast<AKitchenGladeRegion>(GetAttachParentActor())) Region->RefreshDevelopmentProgress();
	GI->SaveGameData();
}
