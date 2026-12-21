#include "Environment/GladeBuildingUnlockComponent.h"
#include "Environment/KitchenGladeRegion.h"
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"

UGladeBuildingUnlockComponent::UGladeBuildingUnlockComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UGladeBuildingUnlockComponent::BeginPlay()
{
	Super::BeginPlay();
	if (IsValid(LinkedRegion) && LockedMaterial)
	{
		InitializePresentation();
		ApplyLockedPresentation();
	}
	// PCG resource actors restore their saved state on the first world tick.
	GetWorld()->GetTimerManager().SetTimer(InitializeTimer, this, &UGladeBuildingUnlockComponent::RefreshUnlockState, 0.5f, false);
}

void UGladeBuildingUnlockComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorld()->GetTimerManager().ClearTimer(InitializeTimer);
	if (BoundRegion.IsValid()) BoundRegion->OnRegionOpened.RemoveDynamic(this, &UGladeBuildingUnlockComponent::HandleRegionOpened);
	if (bInitialized) RestorePresentation();
	if (ScanRing) ScanRing->DestroyComponent();
	Super::EndPlay(EndPlayReason);
}

void UGladeBuildingUnlockComponent::InitializePresentation()
{
	TInlineComponentArray<UStaticMeshComponent*> Meshes(GetOwner());
	for (UStaticMeshComponent* Mesh : Meshes)
	{
		if (!Mesh->GetStaticMesh()) continue;
		FGladeBuildingMeshState& State = MeshStates.AddDefaulted_GetRef();
		State.Mesh = Mesh;
		State.Overrides = Mesh->OverrideMaterials;
		State.Overlay = Mesh->GetOverlayMaterial();
		State.Collision = Mesh->GetCollisionEnabled();
		State.bCastShadow = Mesh->CastShadow;
		State.bDisallowNanite = Mesh->bDisallowNanite;
		BuildingBounds += Mesh->Bounds.GetBox();
		for (UMaterialInterface* Material : Mesh->GetMaterials())
		{
			State.Materials.Add(Material);
			if (!Material || RevealInstances.Contains(Material)) continue;
			const TObjectPtr<UMaterialInterface>* Reveal = RevealMaterials.Find(Material);
			if (Reveal && *Reveal) RevealInstances.Add(Material, UMaterialInstanceDynamic::Create(*Reveal, this));
		}
	}
	TInlineComponentArray<ULightComponent*> OwnerLights(GetOwner());
	for (ULightComponent* Light : OwnerLights)
	{
		Lights.Add(Light);
		LightVisibility.Add(Light->IsVisible());
	}
	if (LockedMaterial) LockedInstance = UMaterialInstanceDynamic::Create(LockedMaterial, this);
	if (RingMaterial && BuildingBounds.IsValid)
	{
		ScanRing = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		ScanRing->SetupAttachment(GetOwner()->GetRootComponent());
		ScanRing->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
		ScanRing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ScanRing->SetCastShadow(false);
		RingInstance = UMaterialInstanceDynamic::Create(RingMaterial, this);
		ScanRing->SetMaterial(0, RingInstance);
		ScanRing->SetVisibility(false);
		ScanRing->RegisterComponent();
	}
	bInitialized = true;
}

void UGladeBuildingUnlockComponent::NotifyPowerConnected()
{
	if (!LockedMaterial) return;
	bPowerConnected = true;
	if (!bInitialized) InitializePresentation();
	HandleRegionOpened();
	SetComponentTickEnabled(true);
}

void UGladeBuildingUnlockComponent::RefreshUnlockState()
{
	if (bPowerConnected)
	{
		HandleRegionOpened();
		return;
	}
	if (!IsValid(LinkedRegion) || !LockedMaterial) return;
	const bool bFirst = !bInitialStateResolved;
	if (!bInitialized) InitializePresentation();
	bInitialStateResolved = true;
	if (BoundRegion.Get() != LinkedRegion)
	{
		if (BoundRegion.IsValid()) BoundRegion->OnRegionOpened.RemoveDynamic(this, &UGladeBuildingUnlockComponent::HandleRegionOpened);
		BoundRegion = LinkedRegion;
		LinkedRegion->OnRegionOpened.AddUniqueDynamic(this, &UGladeBuildingUnlockComponent::HandleRegionOpened);
	}
	LinkedRegion->RefreshDevelopmentProgress();
	if (bFirst && LinkedRegion->IsRegionOpen())
	{
		bUnlocked = true;
		bUnlocking = false;
		UnlockProgress = 1.f;
		RestorePresentation();
	}
	else if (!LinkedRegion->IsRegionOpen() && (bFirst || LinkedRegion->DevelopmentProgress.bGenerationReady))
	{
		ApplyLockedPresentation();
	}
	else if (!bUnlocked && !bUnlocking && LinkedRegion->IsRegionOpen())
	{
		HandleRegionOpened();
	}
	SetComponentTickEnabled(true);
}

void UGladeBuildingUnlockComponent::ApplyLockedPresentation()
{
	bUnlocked = false;
	bUnlocking = false;
	UnlockProgress = 0.f;
	for (const FGladeBuildingMeshState& State : MeshStates)
	{
		if (!IsValid(State.Mesh)) continue;
		State.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		State.Mesh->SetCastShadow(false);
		State.Mesh->bDisallowNanite = true;
		State.Mesh->SetOverlayMaterial(nullptr);
		for (int32 Slot = 0; Slot < State.Materials.Num(); ++Slot)
			State.Mesh->SetMaterial(Slot, LockedInstance);
		State.Mesh->MarkRenderStateDirty();
	}
	for (ULightComponent* Light : Lights) if (IsValid(Light)) Light->SetVisibility(false);
	UpdateScan();
}

void UGladeBuildingUnlockComponent::RestorePresentation()
{
	for (const FGladeBuildingMeshState& State : MeshStates)
	{
		if (!IsValid(State.Mesh)) continue;
		State.Mesh->EmptyOverrideMaterials();
		for (int32 Slot = 0; Slot < State.Overrides.Num(); ++Slot) State.Mesh->SetMaterial(Slot, State.Overrides[Slot]);
		State.Mesh->SetOverlayMaterial(State.Overlay);
		State.Mesh->SetCollisionEnabled(State.Collision);
		State.Mesh->SetCastShadow(State.bCastShadow);
		State.Mesh->bDisallowNanite = State.bDisallowNanite;
		State.Mesh->MarkRenderStateDirty();
	}
	for (int32 Index = 0; Index < Lights.Num(); ++Index)
		if (IsValid(Lights[Index])) Lights[Index]->SetVisibility(LightVisibility[Index]);
	if (ScanRing) ScanRing->SetVisibility(false);
}

void UGladeBuildingUnlockComponent::HandleRegionOpened()
{
	if (!bInitialized || bUnlocked || bUnlocking) return;
	if (!bPowerConnected && (!IsValid(LinkedRegion) || !LinkedRegion->IsRegionOpen())) return;
	for (const FGladeBuildingMeshState& State : MeshStates)
	{
		if (!IsValid(State.Mesh)) continue;
		for (int32 Slot = 0; Slot < State.Materials.Num(); ++Slot)
		{
			const TObjectPtr<UMaterialInstanceDynamic>* Reveal = RevealInstances.Find(State.Materials[Slot]);
			State.Mesh->SetMaterial(Slot, Reveal ? *Reveal : LockedInstance);
		}
		State.Mesh->SetOverlayMaterial(LockedInstance);
	}
	bUnlocking = true;
	UnlockProgress = 0.f;
	UpdateScan();
}

void UGladeBuildingUnlockComponent::UpdateScan()
{
	if (!BuildingBounds.IsValid) return;
	const float Width = FMath::Max(1.f, EdgeWidth);
	const float Height = FMath::Lerp(BuildingBounds.Max.Z + Width, BuildingBounds.Min.Z - Width, UnlockProgress);
	for (const auto& Pair : RevealInstances)
	{
		Pair.Value->SetScalarParameterValue(TEXT("ScanHeight"), Height);
		Pair.Value->SetScalarParameterValue(TEXT("EdgeWidth"), Width);
	}
	if (LockedInstance)
	{
		LockedInstance->SetScalarParameterValue(TEXT("ScanHeight"), Height);
		LockedInstance->SetScalarParameterValue(TEXT("EdgeWidth"), Width);
		LockedInstance->SetScalarParameterValue(TEXT("ScanActive"), bUnlocking ? 1.f : 0.f);
		LockedInstance->SetVectorParameterValue(TEXT("EffectColor"), EffectColor);
	}
	if (ScanRing)
	{
		const FVector Center = BuildingBounds.GetCenter();
		const FVector Extent = BuildingBounds.GetExtent();
		ScanRing->SetWorldLocation(FVector(Center.X, Center.Y, Height));
		ScanRing->SetWorldRotation(FRotator::ZeroRotator);
		ScanRing->SetWorldScale3D(FVector(Extent.X * 2.7f / 100.f, Extent.Y * 2.7f / 100.f, 1.f));
		ScanRing->SetVisibility(bUnlocking);
		RingInstance->SetVectorParameterValue(TEXT("EffectColor"), EffectColor);
	}
}

void UGladeBuildingUnlockComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bInitialized) return;
	if (!bPowerConnected)
	{
		if (!IsValid(LinkedRegion)) return;
		if (LinkedRegion->DevelopmentProgress.bGenerationReady && !LinkedRegion->IsRegionOpen())
		{
			if (bUnlocked || bUnlocking) ApplyLockedPresentation();
			return;
		}
		if (!bUnlocked && !bUnlocking && LinkedRegion->IsRegionOpen()) HandleRegionOpened();
	}
	if (!bUnlocking) return;
	UnlockProgress = FMath::Min(1.f, UnlockProgress + DeltaTime / FMath::Max(0.1f, UnlockDuration));
	UpdateScan();
	if (UnlockProgress >= 1.f)
	{
		bUnlocking = false;
		bUnlocked = true;
		RestorePresentation();
	}
}
