#include "Item/ChoppableTree.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/BaseGameInstance.h"
#include "Environment/KitchenGladeRegion.h"
#include "Item/ItemActor.h"
#include "Item/Weapon.h"
#include "ShootCharacter.h"
#include "TimerManager.h"

AChoppableTree::AChoppableTree()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	TreeVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TreeVisual"));
	TreeVisual->SetupAttachment(RootComponent);
	TreeVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StumpVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StumpVisual"));
	StumpVisual->SetupAttachment(RootComponent);
	StumpVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	TrunkCollision = CreateDefaultSubobject<UCapsuleComponent>(TEXT("TrunkCollision"));
	TrunkCollision->SetupAttachment(RootComponent);
	TrunkCollision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	TrunkCollision->SetCollisionObjectType(ECC_WorldDynamic);
	TrunkCollision->SetCollisionResponseToAllChannels(ECR_Ignore);
	TrunkCollision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	TrunkCollision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void AChoppableTree::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyTreeState();
}

void AChoppableTree::BeginPlay()
{
	Super::BeginPlay();
	// PCG attaches generated actors after BeginPlay, so resolve their identity on the next tick.
	GetWorldTimerManager().SetTimerForNextTick(this, &AChoppableTree::RestoreTreeState);
}

FString AChoppableTree::GetTreeSaveKey() const
{
	return AKitchenGladeRegion::BuildResourceSaveKey(*this, StandingMesh, GenerationSeed);
}

void AChoppableTree::ApplyTreeState()
{
	TreeVisual->SetStaticMesh(StandingMesh);
	TreeVisual->SetRelativeRotation(FRotator::ZeroRotator);
	TreeVisual->SetVisibility(!bFelled);
	StumpVisual->SetStaticMesh(StumpMesh);
	StumpVisual->SetVisibility(bFelled);
	const float Radius = bFelled ? 24.f : 30.f;
	const float HalfHeight = bFelled ? 24.f : 110.f;
	TrunkCollision->SetCollisionEnabled(bFelled ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	TrunkCollision->SetCapsuleSize(Radius, HalfHeight);
	TrunkCollision->SetRelativeLocation(FVector(0.f, 0.f, HalfHeight));
	SetActorTickEnabled(false);
}

void AChoppableTree::RestoreTreeState()
{
	if (!GetWorld() || !GetWorld()->IsGameWorld()) return;
	if (const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
	{
		bFelled = GI->IsTreeFelled(GetTreeSaveKey());
		RemainingHealth = bFelled ? 0.f : MaxHealth;
		ApplyTreeState();
	}
}

void AChoppableTree::TakeAxeHit(AWeapon* Weapon)
{
	if (bFelled || !IsValid(Weapon) || !Weapon->CanChopTrees()) return;
	const AShootCharacter* Character = Cast<AShootCharacter>(Weapon->GetOwner());
	UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (!GI || !Character || Character->GetEqiuppedWeapon() != Weapon ||
		Character->GetActionState() != ECharacterActionState::EAS_Attacking) return;

	if (GI->IsTreeFelled(GetTreeSaveKey()))
	{
		RestoreTreeState();
		return;
	}
	RemainingHealth = FMath::Max(0.f, RemainingHealth - FMath::Max(0.f, Weapon->GetDamage()));
	if (RemainingHealth > 0.f) return;

	bFelled = true;
	const bool bFirstFelling = GI->RegisterFelledTree(GetTreeSaveKey());
	ApplyTreeState();
	if (!bFirstFelling) return;

	FVector Away = GetActorLocation() - Character->GetActorLocation();
	Away.Z = 0.f;
	Away = Away.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	FallAxis = GetActorQuat().UnrotateVector(FVector::CrossProduct(FVector::UpVector, Away).GetSafeNormal());
	FallElapsed = 0.f;
	TreeVisual->SetVisibility(true);
	SetActorTickEnabled(true);
	DropWood(Away);
	if (AKitchenGladeRegion* Region = Cast<AKitchenGladeRegion>(GetAttachParentActor())) Region->RefreshDevelopmentProgress();
	GI->SaveGameData();
}

void AChoppableTree::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	FallElapsed = FMath::Min(1.f, FallElapsed + DeltaSeconds);
	const float Alpha = FallElapsed * FallElapsed;
	TreeVisual->SetRelativeRotation(FQuat(FallAxis, Alpha * HALF_PI));
	if (FallElapsed >= 1.f)
	{
		TreeVisual->SetVisibility(false);
		SetActorTickEnabled(false);
	}
}

void AChoppableTree::DropWood(const FVector& AwayDirection)
{
	if (!WoodDropClass) return;
	FRandomStream Random(GenerationSeed);
	for (int32 Index = 0; Index < WoodDropCount; ++Index)
	{
		const float Angle = 2.f * PI * Index / WoodDropCount;
		const FVector Spread(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		const FVector Location = GetActorLocation() + Spread * 70.f + FVector(0.f, 0.f, 65.f);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AItemActor* Wood = GetWorld()->SpawnActor<AItemActor>(WoodDropClass, Location, FRotator(0.f, Random.FRandRange(-180.f, 180.f), 0.f), Params))
		{
			Wood->EnablePhysicsDrop();
			Wood->ItemMesh->AddImpulse((Spread + AwayDirection) * 80.f + FVector(0.f, 0.f, 110.f), NAME_None, true);
		}
	}
}
