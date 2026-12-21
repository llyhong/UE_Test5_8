#include "Environment/PowerRoutingComponent.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SplineComponent.h"
#include "Environment/GladeBuildingUnlockComponent.h"
#include "Environment/PowerCable.h"
#include "Environment/PowerConnectionPoint.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

UPowerRoutingComponent::UPowerRoutingComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

bool UPowerRoutingComponent::BeginRouting(APowerConnectionPoint* Source)
{
	APawn* Player = Cast<APawn>(GetOwner());
	if (!Player || ActiveCable || bPlayingConnectionShot || !IsValid(Source) || !Source->bSource
		|| !Source->CableClass || !IsValid(Source->ConnectionPole)) return false;
	FActorSpawnParameters Params;
	Params.Owner = Player;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ActiveCable = GetWorld()->SpawnActor<APowerCable>(Source->CableClass, Source->GetActorTransform(), Params);
	if (!ActiveCable) return false;
	SourcePoint = Source;
	ActiveCable->StartActor = Source;
	ActiveCable->StartOffset = FVector::ZeroVector;
	ActiveCable->EndActor = Player;
	ActiveCable->EndOffset = FVector(25.f, 0.f, -30.f);
	ActiveCable->PowerColor = Source->WireColor;
	ActiveCable->SetPowered(false);
	Trail.Reset();
	UpdateDraggedCable();
	return true;
}

void UPowerRoutingComponent::UpdateDraggedCable()
{
	if (!IsValid(ActiveCable) || !IsValid(SourcePoint))
	{
		CancelRouting();
		return;
	}
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const float FootHeight = Character ? Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 70.f;
	const FVector Foot = GetOwner()->GetActorLocation() - FVector(0.f, 0.f, FootHeight - 15.f);
	if (Trail.Num() > 1 && FVector::Dist2D(Foot, Trail[Trail.Num() - 2]) < 100.f) Trail.Pop();
	if (Trail.IsEmpty() || FVector::Dist2D(Foot, Trail.Last()) > 100.f) Trail.Add(Foot);
	if (Trail.Num() > 256)
	{
		CancelRouting();
		return;
	}
	USplineComponent* Path = ActiveCable->CablePath;
	Path->ClearSplinePoints(false);
	Path->AddSplinePoint(SourcePoint->GetActorLocation(), ESplineCoordinateSpace::World, false);
	for (const FVector& Point : Trail) Path->AddSplinePoint(Point, ESplineCoordinateSpace::World, false);
	Path->AddSplinePoint(GetOwner()->GetActorTransform().TransformPosition(ActiveCable->EndOffset), ESplineCoordinateSpace::World, false);
	for (int32 Index = 0; Index < Path->GetNumberOfSplinePoints(); ++Index)
		Path->SetSplinePointType(Index, ESplinePointType::CurveClamped, false);
	Path->UpdateSpline();
	if (Path->GetSplineLength() > MaxCableLength)
	{
		CancelRouting();
		return;
	}
	ActiveCable->RefreshCable();
}

bool UPowerRoutingComponent::CompleteRouting(APowerConnectionPoint* Target)
{
	APawn* Player = Cast<APawn>(GetOwner());
	if (!IsValid(ActiveCable) || !IsValid(SourcePoint) || !IsValid(Target) || Target->bSource
		|| !Target->CanInteract(Player) || !IsValid(SourcePoint->ConnectionPole)) return false;
	AActor* Pole = Target->EnsurePole();
	if (!Pole) return false;
	const FVector StartTop = SourcePoint->ConnectionPole->GetActorTransform().TransformPosition(SourcePoint->PoleWireOffset);
	const FVector EndTop = Pole->GetActorTransform().TransformPosition(Target->PoleWireOffset);
	const float Sag = FMath::Min(140.f, FVector::Dist2D(StartTop, EndTop) * 0.08f);
	USplineComponent* Path = ActiveCable->CablePath;
	Path->ClearSplinePoints(false);
	for (const FVector& Point : {SourcePoint->GetActorLocation(), StartTop,
		(StartTop + EndTop) * 0.5f - FVector(0.f, 0.f, Sag), EndTop, Target->GetActorLocation()})
		Path->AddSplinePoint(Point, ESplineCoordinateSpace::World, false);
	Path->SetSplinePointType(0, ESplinePointType::Linear, false);
	Path->SetSplinePointType(3, ESplinePointType::Linear, false);
	Path->UpdateSpline();
	ActiveCable->EndActor = Target;
	ActiveCable->EndOffset = FVector::ZeroVector;
	ActiveCable->PowerColor = Target->WireColor;
	ActiveCable->RefreshCable();
	ActiveCable->SetOwner(Target);
	Target->ConnectedCable = ActiveCable;
	APowerCable* Cable = ActiveCable;
	ActiveCable = nullptr;
	SourcePoint = nullptr;
	Trail.Reset();
	BeginConnectionShot(Cable);
	if (IsValid(Target->Building))
	{
		if (auto* Unlock = Target->Building->FindComponentByClass<UGladeBuildingUnlockComponent>())
			Unlock->NotifyPowerConnected();
	}
	return true;
}

void UPowerRoutingComponent::CancelRouting()
{
	if (IsValid(ActiveCable)) ActiveCable->Destroy();
	ActiveCable = nullptr;
	SourcePoint = nullptr;
	Trail.Reset();
}

void UPowerRoutingComponent::BeginConnectionShot(APowerCable* Cable)
{
	Cable->SetPowered(true);
	APawn* Player = Cast<APawn>(GetOwner());
	APlayerController* PC = Player ? Cast<APlayerController>(Player->GetController()) : nullptr;
	if (!PC || !PC->IsLocalController() || PC->GetViewTarget() != Player) return;
	FVector Eye;
	FRotator Facing;
	PC->GetPlayerViewPoint(Eye, Facing);
	FActorSpawnParameters Params;
	Params.Owner = Player;
	Params.ObjectFlags |= RF_Transient;
	ShotCamera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Eye, Facing, Params);
	if (!ShotCamera) return;
	ShotCamera->GetCameraComponent()->SetConstraintAspectRatio(false);
	ShotCamera->GetCameraComponent()->SetFieldOfView(55.f);
	ShotController = PC;
	PreviousViewTarget = PC->GetViewTarget();
	ShotStartView = FTransform(Facing, Eye);
	ShotReturnView = ShotStartView;
	ShotCable = Cable;
	ShotElapsed = 0.f;
	bPlayingConnectionShot = true;
	PC->SetIgnoreMoveInput(true);
	PC->SetIgnoreLookInput(true);
	bLockedShotInput = true;
	if (ACharacter* Character = Cast<ACharacter>(Player)) Character->GetCharacterMovement()->StopMovementImmediately();
	PC->SetViewTarget(ShotCamera);
	Cable->SetEnergizedDistance(0.f);
}

void UPowerRoutingComponent::AdvanceConnectionShot(float DeltaTime)
{
	APlayerController* PC = ShotController.Get();
	if (!PC || !IsValid(ShotCamera) || !IsValid(ShotCable) || PC->GetPawn() != GetOwner() || PC->GetViewTarget() != ShotCamera)
	{
		FinishConnectionShot();
		return;
	}
	ShotElapsed += DeltaTime;
	const float Duration = FMath::Max(1.5f, ConnectionShotSeconds);
	const float Approach = 0.45f;
	const float Return = 0.5f;
	const float Hold = 0.35f;
	const float TravelEnd = Duration - Return - Hold;
	const float Progress = FMath::Clamp((ShotElapsed - Approach) / FMath::Max(0.1f, TravelEnd - Approach), 0.f, 1.f);
	USplineComponent* Path = ShotCable->CablePath;
	const float Distance = Path->GetSplineLength() * Progress;
	ShotCable->SetEnergizedDistance(Distance);
	const FVector Focus = Path->GetLocationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World);
	const FVector Offset(-400.f, -360.f, 470.f);
	FTransform View((-Offset).Rotation(), Focus + Offset);
	if (ShotElapsed < Approach)
	{
		FTransform Blended;
		Blended.Blend(ShotStartView, View, FMath::SmoothStep(0.f, Approach, ShotElapsed));
		View = Blended;
	}
	else if (ShotElapsed > Duration - Return)
	{
		FTransform Blended;
		Blended.Blend(ShotReturnView, ShotStartView, FMath::SmoothStep(Duration - Return, Duration, ShotElapsed));
		View = Blended;
	}
	else ShotReturnView = View;
	ShotCamera->SetActorTransform(View);
	if (ShotElapsed >= Duration) FinishConnectionShot();
}

void UPowerRoutingComponent::FinishConnectionShot()
{
	if (IsValid(ShotCable)) ShotCable->SetEnergizedDistance(TNumericLimits<float>::Max());
	if (APlayerController* PC = ShotController.Get())
	{
		if (IsValid(ShotCamera) && PC->GetViewTarget() == ShotCamera)
			PC->SetViewTarget(PreviousViewTarget.IsValid() ? PreviousViewTarget.Get() : PC->GetPawn());
		if (bLockedShotInput)
		{
			PC->SetIgnoreMoveInput(false);
			PC->SetIgnoreLookInput(false);
		}
	}
	if (IsValid(ShotCamera)) ShotCamera->Destroy();
	ShotCamera = nullptr;
	ShotCable = nullptr;
	ShotController.Reset();
	PreviousViewTarget.Reset();
	bPlayingConnectionShot = false;
	bLockedShotInput = false;
}

void UPowerRoutingComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bPlayingConnectionShot) AdvanceConnectionShot(DeltaTime);
	if (ActiveCable || SourcePoint)
	{
		RouteUpdateTime -= DeltaTime;
		if (RouteUpdateTime <= 0.f)
		{
			RouteUpdateTime = 0.1f;
			UpdateDraggedCable();
		}
	}
}

void UPowerRoutingComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelRouting();
	FinishConnectionShot();
	Super::EndPlay(EndPlayReason);
}
