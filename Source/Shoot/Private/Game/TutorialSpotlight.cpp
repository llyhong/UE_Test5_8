#include "Data/TutorialSpotlight.h"
#include "Components/PrimitiveComponent.h"
#include "EngineUtils.h"

AActor* FTutorialSpotlight::FindNamedActor(UWorld* World, const FVector& Reference) const
{
	if (!World || TargetName.IsNone()) return nullptr;
	const FString Label = TargetName.ToString();
	AActor* Best = nullptr;
	double BestDistance = TNumericLimits<double>::Max();
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (!It->ActorHasTag(TargetName) && It->GetFName() != TargetName &&
			!It->GetActorNameOrLabel().Equals(Label, ESearchCase::IgnoreCase)) continue;
		const double Distance = FVector::DistSquared(Reference, It->GetActorLocation());
		if (Distance < BestDistance)
		{
			Best = *It;
			BestDistance = Distance;
		}
	}
	return Best;
}

USceneComponent* FTutorialSpotlight::FindAnchor(AActor* Actor) const
{
	if (!IsValid(Actor)) return nullptr;
	if (ComponentName.IsNone()) return Actor->GetRootComponent();
	TInlineComponentArray<USceneComponent*> Components(Actor);
	for (USceneComponent* Component : Components)
		if (IsValid(Component) && Component->GetFName() == ComponentName) return Component;
	return nullptr;
}

FVector FTutorialSpotlight::GetCenter(const USceneComponent& Anchor) const
{
	if (const auto* Primitive = Cast<UPrimitiveComponent>(&Anchor); Primitive && Primitive->Bounds.SphereRadius > 0)
		return Primitive->Bounds.Origin + Offset;
	return Anchor.GetComponentLocation() + Offset;
}
