#include "Environment/PowerCable.h"

#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

APowerCable::APowerCable()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.1f;
	CablePath = CreateDefaultSubobject<USplineComponent>(TEXT("CablePath"));
	RootComponent = CablePath;
	CablePath->SetMobility(EComponentMobility::Movable);
	CablePath->bInputSplinePointsToConstructionScript = true;
	CablePath->ClearSplinePoints(false);
	CablePath->AddSplinePoint(FVector::ZeroVector, ESplineCoordinateSpace::Local, false);
	CablePath->AddSplinePoint(FVector(300.f, 0.f, -30.f), ESplineCoordinateSpace::Local, false);
	CablePath->AddSplinePoint(FVector(600.f, 0.f, 0.f), ESplineCoordinateSpace::Local, true);
}

void APowerCable::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RefreshCable();
}

void APowerCable::BeginPlay()
{
	Super::BeginPlay();
	RefreshCable();
}

void APowerCable::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (UpdateConnections())
	{
		RebuildMeshes();
	}
}

bool APowerCable::UpdateConnections()
{
	const int32 Count = CablePath->GetNumberOfSplinePoints();
	if (Count < 2)
	{
		return false;
	}
	bool bChanged = false;
	const auto UpdateEnd = [&](AActor* Actor, const FVector& Offset, int32 Index)
	{
		if (IsValid(Actor))
		{
			const FVector Location = Actor->GetActorTransform().TransformPosition(Offset);
			if (!Location.Equals(CablePath->GetLocationAtSplinePoint(Index, ESplineCoordinateSpace::World), 0.1f))
			{
				CablePath->SetLocationAtSplinePoint(Index, Location, ESplineCoordinateSpace::World, false);
				bChanged = true;
			}
		}
	};
	UpdateEnd(StartActor, StartOffset, 0);
	UpdateEnd(EndActor, EndOffset, Count - 1);
	if (bChanged)
	{
		CablePath->UpdateSpline();
	}
	return bChanged;
}

void APowerCable::RefreshCable()
{
	UpdateConnections();
	RebuildMeshes();
}

void APowerCable::RebuildMeshes()
{
	// PIE copies generated components without the transient tracking arrays.
	for (USplineMeshComponent* Segment : TInlineComponentArray<USplineMeshComponent*>(this))
	{
		if (Segment->CreationMethod == EComponentCreationMethod::UserConstructionScript && Segment->GetAttachParent() == CablePath)
		{
			Segment->DestroyComponent();
		}
	}
	CableSegments.Reset();
	CableMaterials.Reset();
	const float Length = CablePath->GetSplineLength();
	if (!TubeMesh || Length <= KINDA_SMALL_NUMBER || CablePath->GetNumberOfSplinePoints() < 2)
	{
		return;
	}
	const int32 Count = FMath::Clamp(FMath::CeilToInt(Length / FMath::Max(25.f, SegmentLength)), 1, 512);
	const float Span = Length / Count;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Start = Index * Span;
		const float End = (Index + 1) * Span;
		USplineMeshComponent* Segment = NewObject<USplineMeshComponent>(this);
		Segment->CreationMethod = EComponentCreationMethod::UserConstructionScript;
		Segment->SetupAttachment(CablePath);
		Segment->SetMobility(EComponentMobility::Movable);
		Segment->SetStaticMesh(TubeMesh);
		Segment->SetForwardAxis(ESplineMeshAxis::X, false);
		Segment->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Segment->SetGenerateOverlapEvents(false);
		Segment->SetCanEverAffectNavigation(false);
		Segment->SetStartAndEnd(
			CablePath->GetLocationAtDistanceAlongSpline(Start, ESplineCoordinateSpace::Local),
			CablePath->GetDirectionAtDistanceAlongSpline(Start, ESplineCoordinateSpace::Local) * Span,
			CablePath->GetLocationAtDistanceAlongSpline(End, ESplineCoordinateSpace::Local),
			CablePath->GetDirectionAtDistanceAlongSpline(End, ESplineCoordinateSpace::Local) * Span, false);
		const FVector2D Radius(FMath::Max(0.5f, CableRadius));
		Segment->SetStartScale(Radius, false);
		Segment->SetEndScale(Radius, false);
		if (CableMaterial)
		{
			UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(CableMaterial, this);
			Material->SetScalarParameterValue(TEXT("DistanceOffset"), Start);
			Material->SetScalarParameterValue(TEXT("SegmentSpan"), Span);
			Segment->SetMaterial(0, Material);
			CableMaterials.Add(Material);
		}
		Segment->RegisterComponent();
		CableSegments.Add(Segment);
	}
	UpdatePowerMaterials();
}

void APowerCable::UpdatePowerMaterials()
{
	for (UMaterialInstanceDynamic* Material : CableMaterials)
	{
		Material->SetScalarParameterValue(TEXT("Powered"), bPowered ? 1.f : 0.f);
		Material->SetScalarParameterValue(TEXT("EnergizedDistance"), EnergizedDistance);
		Material->SetScalarParameterValue(TEXT("FlowSpeed"), FlowSpeed);
		Material->SetScalarParameterValue(TEXT("PulseSpacing"), FMath::Max(25.f, PulseSpacing));
		Material->SetScalarParameterValue(TEXT("GlowStrength"), GlowStrength);
		Material->SetVectorParameterValue(TEXT("PowerColor"), PowerColor);
	}
}

void APowerCable::SetPowered(bool bInPowered)
{
	bPowered = bInPowered;
	UpdatePowerMaterials();
}

void APowerCable::SetEnergizedDistance(float Distance)
{
	EnergizedDistance = FMath::Max(0.f, Distance);
	for (UMaterialInstanceDynamic* Material : CableMaterials)
	{
		Material->SetScalarParameterValue(TEXT("EnergizedDistance"), EnergizedDistance);
	}
}
