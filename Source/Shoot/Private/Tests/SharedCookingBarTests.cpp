#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Machine/SharedCookingBar.h"
#include "Machine/CookingMachine.h"
#include "Item/ItemActor.h"
#include "Item/FoodSpawner.h"
#include "ShootCharacter.h"
#include "Game/PlateSystem.h"
#include "Components/ArrowComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/DataTable.h"

namespace SharedCookingBarTests
{
	struct FWorld
	{
		UWorld* World;
		FWorld()
		{
			UWorld::InitializationValues Values;
			Values.AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false)
				.CreateAISystem(false).ShouldSimulatePhysics(false).CreateFXSystem(false).SetTransactional(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		}
		~FWorld()
		{
			World->BeginTearingDown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};

	void Finish(ACookingMachine* Machine, int32 FoodID)
	{
		Machine->bProductsDecay = false;
		Machine->CookedActorClass = AItemActor::StaticClass();
		Machine->TargetMenuData.FoodID = FoodID;
		Machine->TargetMenuData.CookingTime = 1.f;
		Machine->TargetMenuData.CanOverCook = true;
		Machine->CurCookingTime = 1.f;
		Machine->IsCooking = true;
		Machine->IsFull = true;
		Machine->FoodMaterial.Add(100, 1);
		Machine->TickActor(0.01f, LEVELTICK_All, Machine->PrimaryActorTick);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSharedCookingBarFlowTest, "Shoot.Gameplay.SharedCookingBar.SharedOrderAndBackpressure",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSharedCookingBarFlowTest::RunTest(const FString&)
{
	using namespace SharedCookingBarTests;
	FWorld Fixture;
	UWorld* World = Fixture.World;
	ASharedCookingBar* Bar = World->SpawnActor<ASharedCookingBar>();
	Bar->SetActorLocation(FVector(100, 200, 50));
	Bar->Capacity = 3;
	APlateSystem* Plates = World->SpawnActor<APlateSystem>();
	Plates->SetTotalCount(8, true);
	ACookingMachine* First = World->SpawnActor<ACookingMachine>();
	ACookingMachine* Second = World->SpawnActor<ACookingMachine>();
	// No per-machine wiring or legacy auto-spawn flag is needed when a shared bar exists.
	Finish(Second, 202);
	Finish(First, 101);
	Finish(Second, 303);
	if (!TestEqual(TEXT("Both machines use the same counter"), Bar->WaitingDishes.Num(), 3)) return false;
	TestEqual(TEXT("First finished dish is first"), CastChecked<AItemActor>(Bar->WaitingDishes[0])->GetMenuFoodID(), 202);
	TestEqual(TEXT("Second dish follows completion order"), CastChecked<AItemActor>(Bar->WaitingDishes[1])->GetMenuFoodID(), 101);
	TestEqual(TEXT("Exactly one plate per dish"), Plates->GetAvailablePlates(), 5);
	TestEqual(TEXT("Shared dishes do not build up machine stacks"), First->CookedActorStack.Num(), 0);
	TestTrue(TEXT("Row follows output arrow"), (Bar->WaitingDishes[1]->GetActorLocation() - Bar->WaitingDishes[0]->GetActorLocation()).Equals(Bar->OutputStart->GetForwardVector() * Bar->SlotSpacing, 0.01));
	AActor* Survivor = Bar->WaitingDishes[1];
	Finish(First, 404);
	TestTrue(TEXT("Full counter holds the completed batch"), First->IsWaitingForOutputSpace());
	TestEqual(TEXT("Full counter does not spend a plate"), Plates->GetAvailablePlates(), 5);
	TestEqual(TEXT("Full counter preserves ingredients"), First->FoodMaterial.Num(), 1);
	TestEqual(TEXT("Cannot bypass counter by taking food directly"), First->GetMenuFood(), -1);
	First->TickActor(30.f, LEVELTICK_All, First->PrimaryActorTick);
	TestFalse(TEXT("Waiting food does not burn"), First->OnFire);
	AItemActor* Taken = CastChecked<AItemActor>(Bar->WaitingDishes[0]);
	Taken->DeAttachMeshToSocket();
	Taken->SetActorLocation(FVector(900, 900, 900));
	Bar->RefreshDishes();
	TestEqual(TEXT("Picked-up dish frees capacity"), Bar->WaitingDishes.Num(), 2);
	TestTrue(TEXT("Remaining order compacts"), Bar->WaitingDishes[0] == Survivor);
	TestTrue(TEXT("Picked-up food stays with player"), Taken->GetActorLocation().Equals(FVector(900, 900, 900)));
	First->TickActor(0.1f, LEVELTICK_All, First->PrimaryActorTick);
	TestFalse(TEXT("Waiting machine resumes automatically"), First->IsWaitingForOutputSpace());
	TestEqual(TEXT("New dish appends after existing dishes"), CastChecked<AItemActor>(Bar->WaitingDishes.Last())->GetMenuFoodID(), 404);
	TestEqual(TEXT("Resumed output consumes one plate"), Plates->GetAvailablePlates(), 4);
	First->TickActor(1.f, LEVELTICK_All, First->PrimaryActorTick);
	TestEqual(TEXT("Retry cannot duplicate the dish"), Bar->WaitingDishes.Num(), 3);
	Bar->WaitingDishes[1]->Destroy();
	Bar->RefreshDishes();
	TestEqual(TEXT("Destroyed dish frees its slot"), Bar->WaitingDishes.Num(), 2);
	Plates->CurOrderIndex = 0;
	Finish(Second, 505);
	TestTrue(TEXT("Missing plates safely pauses output"), Second->IsWaitingForPlate());
	TestEqual(TEXT("Missing plate does not leave a phantom dish"), Bar->WaitingDishes.Num(), 2);
	Plates->AddPlate();
	Second->TickActor(0.1f, LEVELTICK_All, Second->PrimaryActorTick);
	TestEqual(TEXT("Clean plate resumes exactly one pending output"), Bar->WaitingDishes.Num(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSharedCookingBarGeometryTest, "Shoot.Gameplay.SharedCookingBar.MeshAlignmentAndLegacyFallback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSharedCookingBarGeometryTest::RunTest(const FString&)
{
	using namespace SharedCookingBarTests;
	FWorld Fixture;
	ASharedCookingBar* Bar = Fixture.World->SpawnActor<ASharedCookingBar>();
	AItemActor* Dish = Fixture.World->SpawnActor<AItemActor>();
	Dish->ItemMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Dish->SetActorScale3D(FVector(0.3, 0.4, 0.1));
	TestTrue(TEXT("Bar accepts a pickable dish"), Bar->TryPlaceDish(Dish));
	TestTrue(TEXT("Dish remains pickable"), Dish->bPickable);
	TestTrue(TEXT("World scale is preserved"), Dish->GetActorScale3D().Equals(FVector(0.3, 0.4, 0.1), 0.001));
	TestTrue(TEXT("Mesh bottom sits on surface"), FMath::IsNearlyEqual(Dish->ItemMesh->CalcBounds(Dish->ItemMesh->GetComponentTransform()).GetBox().Min.Z, Bar->GetSlotLocation(0).Z, 0.01));
	Bar->TryPlaceDish(Dish);
	TestEqual(TEXT("Re-adding a dish is idempotent"), Bar->WaitingDishes.Num(), 1);
	Bar->bEnabled = false;
	ACookingMachine* Machine = Fixture.World->SpawnActor<ACookingMachine>();
	Machine->bSpawnOnCookingFinish = true;
	Machine->bConsumePlateOnFinish = false;
	Finish(Machine, 606);
	TestEqual(TEXT("Without an enabled bar legacy output still works"), Machine->CookedActorStack.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSharedCookingBarAssetsTest, "Shoot.Gameplay.SharedCookingBar.BlueprintAndRealDishes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSharedCookingBarAssetsTest::RunTest(const FString&)
{
	using namespace SharedCookingBarTests;
	FWorld Fixture;
	UClass* BarClass = LoadClass<ASharedCookingBar>(nullptr, TEXT("/Game/_Demo/Blueprints/Cooking/Machine/BP_SharedCookingBar.BP_SharedCookingBar_C"));
	if (!TestNotNull(TEXT("Saved counter blueprint loads with its native parent"), BarClass)) return false;
	ASharedCookingBar* Bar = Fixture.World->SpawnActor<ASharedCookingBar>(BarClass);
	if (!TestNotNull(TEXT("Blueprint retains the chosen counter mesh"), Bar->CounterMesh->GetStaticMesh().Get())) return false;
	TestEqual(TEXT("Blueprint uses the selected scene counter"), Bar->CounterMesh->GetStaticMesh()->GetName(), FString(TEXT("main_counter__2723")));
	TestTrue(TEXT("Blueprint retains the scene mesh scale"), Bar->CounterMesh->GetRelativeScale3D().Equals(FVector(1.131878, 0.773264, 1.374495), 0.001));
	TestEqual(TEXT("Eight output slots"), Bar->Capacity, 8);
	UDataTable* Menu = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Menu/DT_Menu.DT_Menu"));
	if (!TestNotNull(TEXT("Actual menu table loads"), Menu)) return false;
	int32 Count = 0;
	for (const auto& Row : Menu->GetRowMap())
	{
		const FMenuData& Recipe = *reinterpret_cast<const FMenuData*>(Row.Value);
		if (!Recipe.CookedActorClass) continue;
		AItemActor* Dish = Cast<AItemActor>(Fixture.World->SpawnActor<AActor>(Recipe.CookedActorClass));
		if (!TestNotNull(*FString::Printf(TEXT("Recipe %s spawns a pickable item"), *Row.Key.ToString()), Dish)) continue;
		const FVector Scale = Dish->GetActorScale3D();
		TestTrue(TEXT("Real menu dish enters the shared row"), Bar->TryPlaceDish(Dish));
		TestTrue(TEXT("Real dish preserves visual size"), Dish->GetActorScale3D().Equals(Scale, 0.001));
		TestTrue(TEXT("Real dish can still be picked up"), Dish->bPickable);
		if (Dish->ItemMesh->GetStaticMesh())
		{
			const FBox Box = Dish->ItemMesh->CalcBounds(Dish->ItemMesh->GetComponentTransform()).GetBox();
			TestTrue(TEXT("Real dish bottom rests on the output surface"), FMath::IsNearlyEqual(Box.Min.Z, Bar->GetSlotLocation(0).Z, 0.01));
		}
		Dish->DeAttachMeshToSocket();
		Bar->RefreshDishes();
		Dish->Destroy();
		++Count;
	}
	TestTrue(TEXT("Actual restaurant recipes were verified"), Count >= 10);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurfacePickupTest, "Shoot.Gameplay.SharedCookingBar.SurfacePickup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSurfacePickupTest::RunTest(const FString&)
{
	SharedCookingBarTests::FWorld Fixture;
	auto* World = Fixture.World;
	World->InitializeActorsForPlay(FURL());
	World->SetBegunPlay(true);
	auto* BarClass = LoadClass<ASharedCookingBar>(nullptr, TEXT("/Game/_Demo/Blueprints/Cooking/Machine/BP_SharedCookingBar.BP_SharedCookingBar_C"));
	auto* DishClass = LoadClass<AItemActor>(nullptr, TEXT("/Game/_Demo/Blueprints/Pickable/FriedState/BP_fried_egg.BP_fried_egg_C"));
	auto* PlayerClass = LoadClass<AShootCharacter>(nullptr, TEXT("/Game/_Demo/Blueprints/Character/BP_RobotCharacter.BP_RobotCharacter_C"));
	auto* IngredientClass = LoadClass<AItemActor>(nullptr, TEXT("/Game/_Demo/Blueprints/Pickable/BP_Egg.BP_Egg_C"));
	auto* BoxMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/_Other/Model/model/wood_crate__2377.wood_crate__2377"));
	if (!BarClass || !DishClass || !PlayerClass || !IngredientClass || !BoxMesh) return false;

	auto* Bar = World->SpawnActor<ASharedCookingBar>(BarClass);
	auto* Dish = World->SpawnActor<AItemActor>(DishClass);
	if (!TestTrue(TEXT("Finished dish is placed on the shared counter"), Bar->TryPlaceDish(Dish))) return false;
	const FVector DishSlot = Bar->GetSlotLocation(0);
	auto* Player = World->SpawnActor<AShootCharacter>(PlayerClass, DishSlot + FVector(105, 0, 0), FRotator(0, 180, 0));
	if (!TestNotNull(TEXT("Player character spawned"), Player)) return false;
	TestTrue(TEXT("Dish is reachable from in front of the counter"), Dish->Sphere->IsOverlappingActor(Player));
	Player->AIPartnerDoInteract();
	TestTrue(TEXT("Interact takes the dish into the player's hand"), Player->GetPickingItem() == Dish);
	TestFalse(TEXT("Held dish no longer uses the counter pickup radius"), Dish->UsesSurfacePickup());
	auto* Box = World->SpawnActor<AFoodSpawner>(FVector(500, 0, 0), FRotator::ZeroRotator);
	Box->ItemMesh->SetStaticMesh(BoxMesh);
	Box->SpawnItemActorClass = IngredientClass;
	Box->RemainingCount = 1;
	Box->ApplyInteractionScale();
	const FVector BoxCenter = Box->ItemMesh->Bounds.Origin;
	auto* BoxPlayer = World->SpawnActor<AShootCharacter>(PlayerClass, BoxCenter + FVector(0, 108, 30), FRotator(0, -90, 0));
	if (!TestNotNull(TEXT("Player at the crate spawned"), BoxPlayer)) return false;
	TestTrue(TEXT("Box can be reached from outside its longer side"), Box->Sphere->IsOverlappingActor(BoxPlayer));
	TestTrue(TEXT("Box line of sight uses the crate instead of its pickup sphere"), BoxPlayer->HasInteractionLineOfSight(Box));
	BoxPlayer->AIPartnerDoInteract();
	TestTrue(TEXT("Interact takes the box's ingredient into the player's hand"), BoxPlayer->GetPickingItem() && BoxPlayer->GetPickingItem()->IsA(IngredientClass));
	return true;
}
#endif
