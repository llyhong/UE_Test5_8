#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Environment/GladeBuildingUnlockComponent.h"
#include "Environment/PowerCable.h"
#include "Environment/PowerConnectionPoint.h"
#include "Environment/PowerRoutingComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPowerCableTest, "Shoot.Environment.PowerCable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPowerCableTest::RunTest(const FString&)
{
	UWorld::InitializationValues Values;
	Values.AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false)
		.CreateAISystem(false).ShouldSimulatePhysics(false).CreateFXSystem(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("PowerCableAutomation"), nullptr, true, ERHIFeatureLevel::Num, &Values);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	APowerCable* Cable = World->SpawnActor<APowerCable>();
	Cable->TubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	Cable->RefreshCable();
	TestTrue(TEXT("Free spline creates tube segments"), TInlineComponentArray<USplineMeshComponent*>(Cable).Num() > 1);
	for (USplineMeshComponent* Segment : TInlineComponentArray<USplineMeshComponent*>(Cable))
	{
		TestEqual(TEXT("Cable does not block players"), Segment->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	}
	AStaticMeshActor* Source = World->SpawnActor<AStaticMeshActor>();
	AStaticMeshActor* Target = World->SpawnActor<AStaticMeshActor>();
	Source->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Target->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Source->SetActorLocationAndRotation(FVector(100.f, 200.f, 50.f), FRotator(0.f, 90.f, 0.f));
	Target->SetActorLocation(FVector(900.f, 100.f, 100.f));
	Cable->StartActor = Source;
	Cable->EndActor = Target;
	Cable->StartOffset = FVector(30.f, 20.f, 10.f);
	Cable->EndOffset = FVector(0.f, 0.f, 25.f);
	const FVector Middle = Cable->CablePath->GetLocationAtSplinePoint(1, ESplineCoordinateSpace::Local);
	Cable->RefreshCable();
	TestTrue(TEXT("Start uses the source actor's local offset"), Cable->CablePath->GetLocationAtSplinePoint(0, ESplineCoordinateSpace::World)
		.Equals(Source->GetActorTransform().TransformPosition(Cable->StartOffset), 0.01f));
	TestTrue(TEXT("End uses the target actor's local offset"), Cable->CablePath->GetLocationAtSplinePoint(2, ESplineCoordinateSpace::World)
		.Equals(Target->GetActorTransform().TransformPosition(Cable->EndOffset), 0.01f));
	TestTrue(TEXT("Binding leaves the artist's intermediate point unchanged"), Cable->CablePath->GetLocationAtSplinePoint(1, ESplineCoordinateSpace::Local).Equals(Middle));
	Target->SetActorLocation(FVector(1100.f, 300.f, 150.f));
	Cable->Tick(0.1f);
	TestTrue(TEXT("Moving a building updates its connection"), Cable->CablePath->GetLocationAtSplinePoint(2, ESplineCoordinateSpace::World)
		.Equals(Target->GetActorTransform().TransformPosition(Cable->EndOffset), 0.01f));
	Cable->EndActor = nullptr;
	Cable->CablePath->SetLocationAtSplinePoint(2, FVector(600.f, 50.f, 20.f), ESplineCoordinateSpace::Local);
	Cable->Tick(0.1f);
	TestTrue(TEXT("An unbound end remains freely editable"), Cable->CablePath->GetLocationAtSplinePoint(2, ESplineCoordinateSpace::Local).Equals(FVector(600.f, 50.f, 20.f)));
	Cable->SetPowered(false);
	TestFalse(TEXT("Power can be turned off"), Cable->bPowered);
	Cable->SetPowered(true);
	TestTrue(TEXT("Power can be restored"), Cable->bPowered);
	Cable->RefreshCable();
	const int32 SegmentCount = TInlineComponentArray<USplineMeshComponent*>(Cable).Num();
	Cable->RefreshCable();
	TestEqual(TEXT("Refreshing does not duplicate segments"), TInlineComponentArray<USplineMeshComponent*>(Cable).Num(), SegmentCount);
	USplineMeshComponent* CopiedSegment = NewObject<USplineMeshComponent>(Cable);
	CopiedSegment->CreationMethod = EComponentCreationMethod::UserConstructionScript;
	CopiedSegment->SetMobility(EComponentMobility::Movable);
	CopiedSegment->SetupAttachment(Cable->CablePath);
	CopiedSegment->RegisterComponent();
	TestEqual(TEXT("Copied component is not tracked by the cable"), TInlineComponentArray<USplineMeshComponent*>(Cable).Num(), SegmentCount + 1);
	Cable->RefreshCable();
	TestEqual(TEXT("Refreshing removes copied construction segments"), TInlineComponentArray<USplineMeshComponent*>(Cable).Num(), SegmentCount);
	Cable->CablePath->ClearSplinePoints();
	Cable->RefreshCable();
	TestEqual(TEXT("An empty path has no tube geometry"), TInlineComponentArray<USplineMeshComponent*>(Cable).Num(), 0);
	APowerConnectionPoint* Outlet = World->SpawnActor<APowerConnectionPoint>();
	Outlet->bSource = true;
	Outlet->CableClass = APowerCable::StaticClass();
	Outlet->ConnectionPole = World->SpawnActor<AStaticMeshActor>();
	APowerConnectionPoint* Inlet = World->SpawnActor<APowerConnectionPoint>();
	Inlet->SetActorLocation(FVector(500.f, 0.f, 80.f));
	Inlet->PoleClass = AStaticMeshActor::StaticClass();
	Inlet->PoleOffset = FVector(0.f, -75.f, -80.f);
	Inlet->Building = Target;
	Target->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	UMaterialInterface* Original = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/_Other/Model/Research/M_Research_Floor.M_Research_Floor"));
	Target->GetStaticMeshComponent()->SetMaterial(0, Original);
	UGladeBuildingUnlockComponent* Unlock = NewObject<UGladeBuildingUnlockComponent>(Target);
	Target->AddInstanceComponent(Unlock);
	Unlock->LockedMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/_Other/Model/Research/Unlock/M_ResearchLockedFresnel.M_ResearchLockedFresnel"));
	Unlock->RegisterComponent();
	TestNotNull(TEXT("Power unlock material exists"), Unlock->LockedMaterial.Get());
	ADefaultPawn* Player = World->SpawnActor<ADefaultPawn>();
	UPowerRoutingComponent* Routing = NewObject<UPowerRoutingComponent>(Player);
	Routing->RegisterComponent();
	ADefaultPawn* OtherPlayer = World->SpawnActor<ADefaultPawn>();
	UPowerRoutingComponent* OtherRouting = NewObject<UPowerRoutingComponent>(OtherPlayer);
	OtherRouting->RegisterComponent();
	TestFalse(TEXT("Buildings start without a wire or pole"), IsValid(Inlet->ConnectedCable) || IsValid(Inlet->ConnectionPole));
	TestFalse(TEXT("A building cannot connect without a wire"), Inlet->Interact(Player));
	TestFalse(TEXT("A failed connection does not reveal the building"), Unlock->bUnlocking || Unlock->bUnlocked);
	TestTrue(TEXT("E at the power outlet starts pulling"), Outlet->Interact(Player));
	TestFalse(TEXT("A dragged cable is not energized"), Routing->ActiveCable->bPowered);
	TestEqual(TEXT("Dragged cable follows its own player"), Routing->ActiveCable->EndActor.Get(), static_cast<AActor*>(Player));
	TestTrue(TEXT("Another player can pull an independent wire"), Outlet->Interact(OtherPlayer));
	TestTrue(TEXT("Each player owns a separate wire"), OtherRouting->ActiveCable != Routing->ActiveCable);
	OtherRouting->CancelRouting();
	Player->SetActorLocation(FVector(250.f, 0.f, 90.f));
	Routing->TickComponent(0.2f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Walking leaves intermediate routing points"), Routing->ActiveCable->CablePath->GetNumberOfSplinePoints() >= 4);
	TestFalse(TEXT("A distant connection does not consume the wire"), Inlet->Interact(Player));
	Player->SetActorLocation(FVector(500.f, 0.f, 90.f));
	TestTrue(TEXT("E at the building establishes a connection"), Inlet->Interact(Player));
	TestTrue(TEXT("A connection creates the building's pole"), IsValid(Inlet->ConnectionPole));
	TestTrue(TEXT("The permanent wire remains powered"), IsValid(Inlet->ConnectedCable) && Inlet->ConnectedCable->bPowered);
	TestEqual(TEXT("The permanent wire ends at the inlet"), Inlet->ConnectedCable->EndActor.Get(), static_cast<AActor*>(Inlet));
	TestEqual(TEXT("The permanent route runs through two poles"), Inlet->ConnectedCable->CablePath->GetNumberOfSplinePoints(), 5);
	TestFalse(TEXT("Successful connection releases the player's wire"), IsValid(Routing->ActiveCable));
	TestTrue(TEXT("Successful E connection starts the building reveal"), Unlock->bUnlocking);
	Unlock->TickComponent(Unlock->UnlockDuration, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Connected building completes its reveal"), Unlock->bUnlocked && !Unlock->bUnlocking);
	TestEqual(TEXT("Connected building recovers its original material"), Target->GetStaticMeshComponent()->GetMaterial(0), Original);
	TestFalse(TEXT("Repeated E does not create another connection"), Inlet->Interact(Player));
	TestTrue(TEXT("Repeated E leaves the building revealed"), Unlock->bUnlocked && !Unlock->bUnlocking);
	Player->SetActorLocation(FVector::ZeroVector);
	TestTrue(TEXT("The source can supply another building"), Outlet->Interact(Player));
	TestEqual(TEXT("Returning to the source offers cancellation"), Outlet->GetInteractionLabel(Player), FString(TEXT("收回电线")));
	TestTrue(TEXT("E at the source cancels pulling"), Outlet->Interact(Player));
	TestFalse(TEXT("Cancellation leaves no unfinished wire"), IsValid(Routing->ActiveCable));
	TestTrue(TEXT("A canceled route can be restarted"), Outlet->Interact(Player));
	Routing->MaxCableLength = 100.f;
	Player->SetActorLocation(FVector(1000.f, 0.f, 90.f));
	Routing->TickComponent(0.2f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("An overlong route is safely removed"), IsValid(Routing->ActiveCable));
	TestTrue(TEXT("The established connection survives cancellation"), IsValid(Inlet->ConnectedCable));
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#if WITH_EDITOR
static FAutoConsoleCommand ValidatePowerCableCommand(
	TEXT("Shoot.ValidatePowerCable"), TEXT("Validate free cable routing and actor connections."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		FAutomationTestFramework& Framework = FAutomationTestFramework::Get();
		if (Framework.GetCurrentTest())
		{
			return;
		}
		Framework.StartTestByName(TEXT("FPowerCableTest"), 0, TEXT("Shoot.Environment.PowerCable"));
		FAutomationTestExecutionInfo Info;
		const bool bSuccess = Framework.StopTest(Info);
		for (const FAutomationExecutionEntry& Entry : Info.GetEntries())
		{
			UE_LOG(LogTemp, Display, TEXT("[PowerCableValidation] %s"), *Entry.ToString());
		}
		UE_LOG(LogTemp, Display, TEXT("[PowerCableValidation] Success=%d Errors=%d"), bSuccess, Info.GetErrorTotal());
	}));
#endif
#endif
