#include "UI/KitchenFridgeWidget.h"
#include "UI/MenuNavigation.h"
#include "ShootCharacter.h"
#include "Machine/StorageWarehouse.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/Border.h"
#include "Components/BackgroundBlur.h"
#include "Components/CanvasPanel.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

namespace
{
	constexpr float ApproachSeconds = .46f;
	constexpr float ShutSeconds = .27f;
	constexpr float ReturnSeconds = .22f;
	constexpr float ArmLength = 70.f;
	constexpr float ApproachDistance = 38.f;
}

void UKitchenFridgeWidget::PrepareCamera(AShootCharacter& Character)
{
	auto* PC = GetOwningPlayer();
	auto* Fridge = Character.ActiveFridge.Get();
	PreviousTarget = PC->GetViewTarget();
	auto* Mesh = Fridge->WarehouseMesh.Get();
	ModelTransform = Mesh->GetComponentTransform();
	const FVector LocalFront = Fridge->FridgeFrontDirection.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::YAxisVector);
	const FBox Bounds = Mesh->GetStaticMesh() ? Mesh->GetStaticMesh()->GetBoundingBox()
		: FBox(FVector(-39,-36,0), FVector(39,42,179));
	const float FrontDepth = FVector::DotProduct(Bounds.GetExtent(), LocalFront.GetAbs());
	FVector LocalSurface = Bounds.GetCenter() + LocalFront * FrontDepth;
	LocalSurface.Z = FMath::Lerp(Bounds.Min.Z, Bounds.Max.Z, .57f);
	const FVector Surface = ModelTransform.TransformPosition(LocalSurface);
	const FVector Normal = ModelTransform.TransformVector(LocalFront).GetSafeNormal2D(UE_SMALL_NUMBER, FVector::YAxisVector);
	const FRotator Facing = (-Normal).Rotation();
	NearViewLocation = Surface + Normal * ArmLength;
	StartViewLocation = NearViewLocation + Normal * ApproachDistance;

	FActorSpawnParameters Spawn;
	Spawn.Owner = &Character;
	Spawn.ObjectFlags |= RF_Transient;
	Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), StartViewLocation, Facing, Spawn);
	if (!Camera.IsValid()) return;
	auto* Lens = Camera->GetCameraComponent();
	Lens->SetConstraintAspectRatio(false);
	if (PC->PlayerCameraManager) Lens->SetFieldOfView(PC->PlayerCameraManager->GetFOVAngle());
	PC->SetViewTarget(Camera.Get());
	Character.GetCharacterMovement()->StopMovementImmediately();

	if (!Fridge->FridgeReferenceMesh || Mesh->GetStaticMesh() != Fridge->FridgeReferenceMesh ||
		!Fridge->FridgeCaseMesh || !Fridge->FridgeDoorMesh) return;
	auto MakePart = [&](UStaticMesh* Shape)
	{
		auto* Part = NewObject<UStaticMeshComponent>(Camera.Get());
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetOnlyOwnerSee(true);
		Part->SetStaticMesh(Shape);
		for (int32 I = 0; I < Mesh->GetNumMaterials(); ++I) Part->SetMaterial(I, Mesh->GetMaterial(I));
		Camera->AddInstanceComponent(Part);
		Part->SetWorldTransform(ModelTransform);
		Part->RegisterComponent();
		return Part;
	};
	CasePreview = MakePart(Fridge->FridgeCaseMesh);
	SwingDoor = MakePart(Fridge->FridgeDoorMesh);
	HideForViewer(Fridge);
}

void UKitchenFridgeWidget::HideForViewer(AActor* Actor)
{
	auto* PC = GetOwningPlayer();
	if (IsValid(Actor) && PC && !PC->HiddenActors.Contains(Actor))
	{
		PC->HiddenActors.Add(Actor);
		HiddenForFridge.Add(Actor);
	}
}

void UKitchenFridgeWidget::RevealModels()
{
	if (auto* PC = GetOwningPlayer())
		for (const auto& Actor : HiddenForFridge)
			if (Actor.IsValid()) PC->HiddenActors.Remove(Actor.Get());
	HiddenForFridge.Reset();
	if (SwingDoor.IsValid()) SwingDoor->DestroyComponent();
	if (CasePreview.IsValid()) CasePreview->DestroyComponent();
}

void UKitchenFridgeWidget::RequestClose()
{
	if (Phase == EPhase::Approach) { BeginReturn(); return; }
	if (Phase != EPhase::Select) return;
	// 关门声在门开始合上的瞬间播放（CloseFridge 要等镜头退回后才调用，太晚）
	if (Player.IsValid())
	{
		if (USoundBase* CloseCue = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/SFX/S_FridgeClose.S_FridgeClose")))
		{
			UGameplayStatics::PlaySound2D(Player.Get(), CloseCue, 0.45f);
		}
	}
	Phase = EPhase::Shutting;
	Elapsed = 0.f;
	DoorCover->SetRenderScale(FVector2D(.01, 1));
	DoorCover->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (Player.IsValid()) HideForViewer(Player->GetPickingItem());
}

void UKitchenFridgeWidget::BeginReturn()
{
	Phase = EPhase::Return;
	Elapsed = 0.f;
	Panel->SetVisibility(ESlateVisibility::Collapsed);
	Backdrop->SetVisibility(ESlateVisibility::Collapsed);
	RevealModels();
	if (Camera.IsValid()) ReturnStartLocation = Camera->GetActorLocation();
}

void UKitchenFridgeWidget::AdvancePresentation(float DeltaTime)
{
	if (Phase == EPhase::Done || !Player.IsValid()) return;
	UpdateGameplayUIMask();
	if (!Camera.IsValid() || !GetOwningPlayer() || Player->GetController() != GetOwningPlayer() ||
		GetOwningPlayer()->GetViewTarget() != Camera.Get() || !Player->ActiveFridge.IsValid())
	{
		Player->CloseFridge();
		return;
	}
	if ((Phase == EPhase::Approach || Phase == EPhase::Select) && !Player->CanUseFridge()) RequestClose();
	Elapsed += DeltaTime;
	if (Phase == EPhase::Approach)
	{
		const float A = FMath::SmoothStep(0.f, ApproachSeconds, Elapsed);
		Camera->SetActorLocation(FMath::Lerp(StartViewLocation, NearViewLocation, A));
		if (SwingDoor.IsValid())
		{
			const FVector Hinge(37,37,0);
			const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians(-96.f * A));
			const FTransform AboutHinge(Turn, Hinge - Turn.RotateVector(Hinge));
			SwingDoor->SetWorldTransform(AboutHinge * ModelTransform);
		}
		if (Elapsed < ApproachSeconds) return;
		HideForViewer(Player.Get());
		TArray<AActor*> Attachments;
		Player->GetAttachedActors(Attachments, true, true);
		for (auto* Actor : Attachments) HideForViewer(Actor);
		HideForViewer(Player->ActiveFridge.Get());
		if (CasePreview.IsValid()) CasePreview->SetVisibility(false);
		if (SwingDoor.IsValid()) SwingDoor->SetVisibility(false);
		Phase = EPhase::Select;
		Refresh();
		Backdrop->SetVisibility(ESlateVisibility::HitTestInvisible);
		Panel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		ActivateWidget();
		GetOwningPlayer()->bShowMouseCursor = true;
	}
	else if (Phase == EPhase::Shutting)
	{
		const float A = FMath::SmoothStep(0.f, ShutSeconds, Elapsed);
		DoorCover->SetRenderScale(FVector2D(FMath::Max(.01f, A), 1));
		DoorCover->SetRenderShear(FVector2D(0, 8.f * (1.f - A)));
		if (Elapsed >= ShutSeconds) BeginReturn();
	}
	else if (Phase == EPhase::Return)
	{
		const float A = FMath::SmoothStep(0.f, ReturnSeconds, Elapsed);
		Camera->SetActorLocation(FMath::Lerp(ReturnStartLocation, StartViewLocation, A));
		if (Elapsed >= ReturnSeconds) Player->CloseFridge();
	}
}

void UKitchenFridgeWidget::RestoreScene()
{
	if (Phase == EPhase::Done) return;
	Phase = EPhase::Done;
	HudMask.Reset();
	RevealModels();
	if (auto* PC = GetOwningPlayer())
	{
		if (Camera.IsValid() && PC->GetViewTarget() == Camera.Get())
			PC->SetViewTarget(PreviousTarget.IsValid() ? PreviousTarget.Get() : PC->GetPawn());
		MenuNavigation::RestoreGameInput(*this, bPreviousCursor);
	}
	if (Camera.IsValid()) Camera->Destroy();
}
