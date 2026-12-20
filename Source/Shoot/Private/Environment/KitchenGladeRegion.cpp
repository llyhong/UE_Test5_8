#include "Environment/KitchenGladeRegion.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Item/ChoppableTree.h"
#include "Item/ClearableRock.h"
#include "PCGComponent.h"

AKitchenGladeRegion::AKitchenGladeRegion()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
}

void AKitchenGladeRegion::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	RefreshDevelopmentProgress();
}

FString AKitchenGladeRegion::GetRegionSaveKey() const
{
	return UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName()) + TEXT("|") + GetName();
}

FString AKitchenGladeRegion::BuildResourceSaveKey(const AActor& Resource, const UStaticMesh* Mesh, int32 Seed)
{
	const AActor* Generator = Resource.GetAttachParentActor();
	if (!Generator) Generator = Resource.GetOwner();
	const FVector Local = Generator ? Generator->GetActorTransform().InverseTransformPosition(Resource.GetActorLocation()) : Resource.GetActorLocation();
	const FString Map = Resource.GetWorld() ? UWorld::RemovePIEPrefix(Resource.GetWorld()->GetOutermost()->GetName()) : FString();
	return FString::Printf(TEXT("%s|%s|%s|%d|%lld|%lld"), *Map,
		Generator ? *Generator->GetName() : TEXT("World"), Mesh ? *Mesh->GetPathName() : TEXT("Resource"),
		Seed, FMath::RoundToInt64(Local.X), FMath::RoundToInt64(Local.Y));
}

bool AKitchenGladeRegion::ContainsLocation(const FVector& Location, float Margin) const
{
	TInlineComponentArray<UBoxComponent*> Boxes(this);
	for (const UBoxComponent* Box : Boxes)
	{
		if (Box->GetFName() != TEXT("ScatterOrigin")) continue;
		const FVector Local = Box->GetComponentTransform().InverseTransformPosition(Location).GetAbs();
		const FVector Scale = Box->GetComponentScale().GetAbs();
		const FVector Extent = Box->GetUnscaledBoxExtent();
		return Local.X <= Extent.X + Margin / FMath::Max(Scale.X, UE_SMALL_NUMBER) &&
			Local.Y <= Extent.Y + Margin / FMath::Max(Scale.Y, UE_SMALL_NUMBER);
	}
	return false;
}

void AKitchenGladeRegion::RefreshDevelopmentProgress()
{
	FGladeDevelopmentProgress Progress;
	Progress.bGenerationReady = true;
	TInlineComponentArray<UPCGComponent*> Generators(this);
	for (const UPCGComponent* Generator : Generators)
	{
		Progress.bGenerationReady &= Generator->bGenerated && !Generator->IsGenerating() && !Generator->IsCleaningUp();
	}
	TArray<AActor*> AttachedResources;
	GetAttachedActors(AttachedResources);
	TSet<FString> TreeKeys;
	TSet<FString> RockKeys;
	for (AActor* Child : AttachedResources)
	{
		if (!IsValid(Child) || Child->IsActorBeingDestroyed()) continue;
		if (const AChoppableTree* Tree = Cast<AChoppableTree>(Child))
		{
			const FString Key = Tree->GetTreeSaveKey();
			if (TreeKeys.Contains(Key)) continue;
			TreeKeys.Add(Key);
			++Progress.TotalTrees;
			Progress.FelledTrees += Tree->bFelled ? 1 : 0;
		}
		else if (const AClearableRock* Rock = Cast<AClearableRock>(Child))
		{
			const FString Key = Rock->GetRockSaveKey();
			if (RockKeys.Contains(Key)) continue;
			RockKeys.Add(Key);
			++Progress.TotalRocks;
			Progress.ClearedRocks += Rock->bCleared ? 1 : 0;
		}
	}
	const int32 Total = Progress.TotalTrees + Progress.TotalRocks;
	const int32 Cleared = Progress.FelledTrees + Progress.ClearedRocks;
	Progress.bIsOpen = Progress.bGenerationReady && Cleared == Total;
	Progress.Completion = Total > 0 ? static_cast<float>(Cleared) / Total : (Progress.bIsOpen ? 1.f : 0.f);
	const bool bJustOpened = Progress.bIsOpen && !DevelopmentProgress.bIsOpen;
	DevelopmentProgress = Progress;
	if (bJustOpened) OnRegionOpened.Broadcast();
}
