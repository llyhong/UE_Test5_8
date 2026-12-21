#include "Environment/PowerConnectionPoint.h"

#include "Components/StaticMeshComponent.h"
#include "Environment/PowerCable.h"
#include "Environment/PowerRoutingComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Interaction/InteractionConfig.h"
#include "UObject/ConstructorHelpers.h"

APowerConnectionPoint::APowerConnectionPoint()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("ConnectionRoot"));
	RootComponent->SetMobility(EComponentMobility::Movable);
	SocketMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SocketMesh"));
	SocketMesh->SetupAttachment(RootComponent);
	SocketMesh->SetMobility(EComponentMobility::Movable);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	SocketMesh->SetStaticMesh(Mesh.Object);
	SocketMesh->SetRelativeScale3D(FVector(0.32f, 0.38f, 0.5f));
	SocketMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SocketMesh->SetGenerateOverlapEvents(false);
	SocketMesh->SetCanEverAffectNavigation(false);
}

bool APowerConnectionPoint::CanInteract(APawn* Player) const
{
	if (!IsValid(Player)) return false;
	const FVector Delta = Player->GetActorLocation() - GetActorLocation();
	if (Delta.Size2D() > InteractionRadius * InteractionScale::Get() || FMath::Abs(Delta.Z) > 180.f) return false;
	const auto* Routing = Player->FindComponentByClass<UPowerRoutingComponent>();
	if (!Routing || Routing->bPlayingConnectionShot) return false;
	if (bSource) return Routing->SourcePoint == this || (!Routing->ActiveCable && CableClass && IsValid(ConnectionPole));
	return IsValid(Routing->ActiveCable) && IsValid(Routing->SourcePoint) && !IsValid(ConnectedCable) && PoleClass;
}

FString APowerConnectionPoint::GetInteractionLabel(APawn* Player) const
{
	const auto* Routing = IsValid(Player) ? Player->FindComponentByClass<UPowerRoutingComponent>() : nullptr;
	if (!bSource) return TEXT("连接电线");
	return Routing && Routing->SourcePoint == this ? TEXT("收回电线") : TEXT("拉电线");
}

bool APowerConnectionPoint::Interact(APawn* Player)
{
	if (!CanInteract(Player)) return false;
	auto* Routing = Player->FindComponentByClass<UPowerRoutingComponent>();
	if (!bSource) return Routing->CompleteRouting(this);
	if (Routing->SourcePoint == this)
	{
		Routing->CancelRouting();
		return true;
	}
	return Routing->BeginRouting(this);
}

AActor* APowerConnectionPoint::EnsurePole()
{
	if (IsValid(ConnectionPole)) return ConnectionPole;
	if (!PoleClass) return nullptr;
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FTransform Transform(GetActorQuat(), GetActorTransform().TransformPositionNoScale(PoleOffset));
	ConnectionPole = GetWorld()->SpawnActor<AActor>(PoleClass, Transform, Params);
	bSpawnedPole = IsValid(ConnectionPole);
	return ConnectionPole;
}

void APowerConnectionPoint::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(ConnectedCable)) ConnectedCable->Destroy();
	if (bSpawnedPole && IsValid(ConnectionPole)) ConnectionPole->Destroy();
	Super::EndPlay(EndPlayReason);
}
