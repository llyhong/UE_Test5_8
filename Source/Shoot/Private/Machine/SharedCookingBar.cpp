#include "Machine/SharedCookingBar.h"

#include "Components/ArrowComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Item/ItemActor.h"

ASharedCookingBar::ASharedCookingBar()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	CounterMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CounterMesh"));
	CounterMesh->SetupAttachment(RootComponent);
	CounterMesh->SetCollisionProfileName(TEXT("BlockAll"));
	OutputStart = CreateDefaultSubobject<UArrowComponent>(TEXT("OutputStart"));
	OutputStart->SetupAttachment(RootComponent);
	OutputStart->SetRelativeLocation(FVector(0, -203, 97));
	OutputStart->SetRelativeRotation(FRotator(0, 90, 0));
	OutputStart->ArrowColor = FColor(80, 220, 160);
}

void ASharedCookingBar::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyCounterReplacement();
}

void ASharedCookingBar::BeginPlay()
{
	Super::BeginPlay();
	ApplyCounterReplacement();
}

void ASharedCookingBar::ApplyCounterReplacement()
{
	if (!IsValid(ReplacedCounterActor) || ReplacedCounterActor == this || ReplacedCounterComponentName.IsNone()) return;
	TInlineComponentArray<UStaticMeshComponent*> Parts(ReplacedCounterActor);
	for (UStaticMeshComponent* Part : Parts)
	{
		if (Part->GetFName() != ReplacedCounterComponentName) continue;
		Part->SetVisibility(false);
		Part->SetHiddenInGame(true);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		break;
	}
}

FVector ASharedCookingBar::GetSlotLocation(int32 Index) const
{
	return OutputStart->GetComponentLocation() + OutputStart->GetForwardVector() * FMath::Max(1.f, SlotSpacing) * FMath::Max(0, Index);
}

void ASharedCookingBar::PositionDish(AActor* Dish, int32 Index)
{
	const FVector Slot = GetSlotLocation(Index);
	FVector Target = Slot;
	// Mesh bounds exclude pickup spheres, widgets and cooked-ready effects.
	if (const AItemActor* Item = Cast<AItemActor>(Dish); Item && Item->ItemMesh && Item->ItemMesh->GetStaticMesh())
	{
		const FBox Bounds = Item->ItemMesh->CalcBounds(Item->ItemMesh->GetComponentTransform()).GetBox();
		Target.Z -= Bounds.Min.Z - Dish->GetActorLocation().Z;
	}
	if (!Dish->GetActorLocation().Equals(Target, 0.01))
		Dish->SetActorLocation(Target, false, nullptr, ETeleportType::TeleportPhysics);
}

void ASharedCookingBar::RefreshDishes()
{
	WaitingDishes.RemoveAll([this](const TObjectPtr<AActor>& Dish)
	{
		return !IsValid(Dish) || Dish->GetAttachParentActor() != this;
	});
	for (int32 Index = 0; Index < WaitingDishes.Num(); ++Index) PositionDish(WaitingDishes[Index], Index);
}

bool ASharedCookingBar::HasSpace()
{
	RefreshDishes();
	return bEnabled && WaitingDishes.Num() < FMath::Max(1, Capacity);
}

bool ASharedCookingBar::TryPlaceDish(AActor* Dish)
{
	if (!IsValid(Dish) || Dish == this || Dish->GetWorld() != GetWorld()) return false;
	RefreshDishes();
	if (WaitingDishes.Contains(Dish)) return true;
	if (!HasSpace() || !Dish->GetRootComponent()) return false;
	if (AItemActor* Item = Cast<AItemActor>(Dish))
	{
		Item->DeAttachMeshToSocket();
		Item->AttachMeshToSocket(OutputStart, NAME_None);
		Item->SetItemState(EItemState::EIS_Idle);
	}
	else
	{
		if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Dish->GetRootComponent()))
		{
			Root->SetSimulatePhysics(false);
			Root->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		Dish->AttachToComponent(OutputStart, FAttachmentTransformRules::KeepWorldTransform);
	}
	if (Dish->GetAttachParentActor() != this) return false;
	WaitingDishes.Add(Dish);
	PositionDish(Dish, WaitingDishes.Num() - 1);
	return true;
}

void ASharedCookingBar::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	RefreshDishes();
}
