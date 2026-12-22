#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Item/FoodSpawner.h"
#include "ShootCharacter.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Game/BaseGameInstance.h"
#include "Game/FoodSystem.h"
#include "Game/MenuShopping.h"
#include "Machine/StorageWarehouse.h"
#include "Machine/FridgeStock.h"
#include "MySaveGame.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Item/HarvestBasketArea.h"
#include "Components/BoxComponent.h"
#include "InputActionValue.h"
#include "UI/SpawnerIngredientWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "RenderingThread.h"
#include "Slate/SceneViewport.h"
#include "Slate/WidgetRenderer.h"
#include "Widgets/SViewport.h"

namespace SpawnerSelectionTests
{
	struct FWorld
	{
		UWorld* World;
		UBaseGameInstance* GI;
		FWorld()
		{
			UWorld::InitializationValues Values;
			Values.AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false)
				.CreateAISystem(false).ShouldSimulatePhysics(false).CreateFXSystem(false).SetTransactional(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			GI = NewObject<UBaseGameInstance>(GEngine);
			GI->AddToRoot();
			auto& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.OwningGameInstance = GI;
			Context.SetCurrentWorld(World);
			World->SetGameInstance(GI);
			GI->curSaveGameData = NewObject<UMySaveGame>(GI);
			GI->foodSystem = NewObject<UFoodSystem>(GI);
			GI->foodSystem->InitItemInfoTable(LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Menu/DT_FoodID.DT_FoodID")));
			GI->UnlockedIngredientIDs = {0,1,2,3,4,5,8,9,10,11};
		}
		~FWorld()
		{
			World->BeginTearingDown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			GI->RemoveFromRoot();
		}
	};
	TSubclassOf<AItemActor> Type(const TCHAR* Name)
	{
		return LoadClass<AItemActor>(nullptr, *FString::Printf(TEXT("/Game/_Demo/Blueprints/Pickable/%s.%s_C"), Name, Name));
	}
	FInventorySlot Slot(TSubclassOf<AItemActor> Class, int32 Count)
	{
		FInventorySlot Entry;
		Entry.ItemClass = Class;
		Entry.ItemInfoRow = Class->GetDefaultObject<AItemActor>()->ItemInfoRow;
		Entry.Quantity = Count;
		return Entry;
	}
	AShootCharacter* AddCook(UWorld* World)
	{
		auto* Class = LoadClass<AShootCharacter>(nullptr, TEXT("/Game/_Demo/Blueprints/Character/BP_RobotCharacter.BP_RobotCharacter_C"));
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		return Class ? World->SpawnActor<AShootCharacter>(Class, FVector::ZeroVector, FRotator::ZeroRotator, Params) : nullptr;
	}
	struct FUiWorld : FWorld
	{
		UGameViewportClient* Client;
		ULocalPlayer* LocalPlayer;
		APlayerController* Controller;
		TSharedPtr<SViewport> ViewportWidget;
		TSharedPtr<FSceneViewport> Viewport;
		TSharedPtr<SWidget> PreviousFocus;
		FUiWorld()
		{
			PreviousFocus = FSlateApplication::Get().GetUserFocusedWidget(0);
			auto& Context = GEngine->GetWorldContextFromWorldChecked(World);
			Client = NewObject<UGameViewportClient>(GEngine);
			Client->AddToRoot();
			Context.GameViewport = Client;
			Client->Init(Context, GI, false);
			ViewportWidget = SNew(SViewport);
			Viewport = Client->CreateViewport(ViewportWidget);
			Viewport->SetInitialSize(FIntPoint(1280, 720));
			World->InitializeActorsForPlay(FURL());
			LocalPlayer = NewObject<ULocalPlayer>(GEngine);
			GI->AddLocalPlayer(LocalPlayer, FPlatformUserId::CreateFromInternalId(0));
			Controller = World->SpawnActor<APlayerController>();
			Controller->SetPlayer(LocalPlayer);
		}
		~FUiWorld()
		{
			GI->RemoveLocalPlayer(LocalPlayer);
			Viewport->SetViewportClient(nullptr);
			Viewport.Reset();
			ViewportWidget.Reset();
			Client->DetachViewportClient();
			Client->RemoveFromRoot();
			if (PreviousFocus) FSlateApplication::Get().SetUserFocus(0, PreviousFocus, EFocusCause::SetDirectly);
			else FSlateApplication::Get().ClearUserFocus(0, EFocusCause::SetDirectly);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnerSelectionStockTest, "Shoot.Gameplay.SpawnerSelection.StockIdentityAndSave",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSpawnerSelectionStockTest::RunTest(const FString&)
{
	using namespace SpawnerSelectionTests;
	FWorld Fixture;
	auto* Player = AddCook(Fixture.World);
	if (!TestNotNull(TEXT("Cook blueprint loads"), Player)) return false;
	auto Egg = Type(TEXT("BP_Egg"));
	auto Apple = Type(TEXT("BP_Apple"));
	auto* Box = Fixture.World->SpawnActor<AFoodSpawner>();
	Box->SpawnItemActorClass = Egg;
	Box->RemainingCount = 7;
	Box->SpawnerKeyOverride = TEXT("SpawnerSelectionSaveTest");
	auto* Fridge = Fixture.World->SpawnActor<AStorageWarehouse>();
	// Egg warehouse stock mirrors the crate. It must never count as seven more eggs.
	Fridge->StoredItems = {Slot(Egg,7), Slot(Apple,3)};
	Player->AddSlotToInventory(Slot(Apple,2));
	const auto Options = Box->GetIngredientOptions(Player);
	const auto* AppleOption = Options.FindByPredicate([](const auto& E) { return E.ItemID == 10; });
	const auto* EggOption = Options.FindByPredicate([](const auto& E) { return E.ItemID == 2; });
	if (!TestNotNull(TEXT("Owned apples appear"), AppleOption) || !TestNotNull(TEXT("Original eggs appear"), EggOption)) return false;
	TestEqual(TEXT("Apple count includes fridge and backpack"), AppleOption->Quantity, 5);
	TestEqual(TEXT("Egg mirror is not double counted"), EggOption->Quantity, 7);
	TestFalse(TEXT("Unowned corn is hidden"), Options.ContainsByPredicate([](const auto& E) { return E.ItemID == 1; }));
	TestTrue(TEXT("Select apples by the ingredient table ID"), Box->SelectIngredient(10, Player));
	TestEqual(TEXT("Output class changes with the ID"), Box->SpawnItemActorClass.Get(), Apple.Get());
	TestEqual(TEXT("Selected ID matches the produced actor"), Box->GetSelectedIngredientID(), 10);
	TestEqual(TEXT("Switching preserves original egg stock"), Box->RemainingCount, 7);
	TestEqual(TEXT("Switching does not consume apples"), Box->GetEffectiveStock(), 5);
	TestEqual(TEXT("All six crate decorations switch"), Box->IngredientDisplay->GetInstanceCount(), 6);
	TestEqual(TEXT("Crate shows the selected ingredient mesh"), Box->IngredientDisplay->GetStaticMesh().Get(), Apple->GetDefaultObject<AItemActor>()->ItemMesh->GetStaticMesh().Get());
	AItemActor* Produced = Box->SpawnIngredientFor(*Player);
	if (TestNotNull(TEXT("Apple can be dispensed"), Produced)) TestEqual(TEXT("Actual produced item is an apple"), Produced->GetItemID(), 10);
	TestEqual(TEXT("Taking one apple decreases supply by exactly one"), Box->GetEffectiveStock(), 4);
	TestEqual(TEXT("Taking an apple does not spend eggs"), Box->RemainingCount, 7);
	TestEqual(TEXT("Menu stock still sees seven eggs"), MenuShopping::Stock(Fixture.World, 2), 7);
	const auto FridgeEntries = FridgeStock::Read(*Fridge);
	const auto* EggEntry = FridgeEntries.FindByPredicate([](const auto& E) { return E.ItemID == 2; });
	TestTrue(TEXT("Fridge still exposes original egg stock after reassignment"), EggEntry && EggEntry->Quantity == 7);
	for (int32 Index = 0; Index < 4; ++Index) TestNotNull(TEXT("Remaining apples can be taken"), Box->SpawnIngredientFor(*Player));
	TestNull(TEXT("Empty apple stock cannot produce another item"), Box->SpawnIngredientFor(*Player));
	TestFalse(TEXT("Empty stock cannot be reselected"), Box->SelectIngredient(10,Player));
	TestTrue(TEXT("Original eggs remain selectable"), Box->SelectIngredient(2,Player));
	TestNotNull(TEXT("Egg can be dispensed after switching back"), Box->SpawnIngredientFor(*Player));
	TestEqual(TEXT("Only one original egg was used"), Box->RemainingCount, 6);
	// Re-create with the same stable save key and confirm the selection restores independently of stock.
	Fridge->StoredItems.Add(Slot(Apple,2));
	TestTrue(TEXT("Apples can be selected again after replenishment"), Box->SelectIngredient(10,Player));
	Box->Destroy();
	auto* Restored = Fixture.World->SpawnActor<AFoodSpawner>();
	Restored->SpawnItemActorClass = Egg;
	Restored->RemainingCount = 7;
	Restored->SpawnerKeyOverride = TEXT("SpawnerSelectionSaveTest");
	Restored->DispatchBeginPlay();
	TestEqual(TEXT("Reload restores selected apple ID"), Restored->GetSelectedIngredientID(), 10);
	TestEqual(TEXT("Reload keeps the egg bank's original class"), Restored->GetStockItemClass().Get(), Egg.Get());
	TestEqual(TEXT("Reload restores original remaining egg count"), Restored->RemainingCount, 6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnerSelectionSharedTest, "Shoot.Gameplay.SpawnerSelection.SharedSourcesAndRestrictions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSpawnerSelectionSharedTest::RunTest(const FString&)
{
	using namespace SpawnerSelectionTests;
	FWorld Fixture;
	auto* Player = AddCook(Fixture.World);
	if (!TestNotNull(TEXT("Cook blueprint loads"), Player)) return false;
	auto Apple = Type(TEXT("BP_Apple"));
	auto Egg = Type(TEXT("BP_Egg"));
	auto* First = Fixture.World->SpawnActor<AFoodSpawner>();
	auto* Second = Fixture.World->SpawnActor<AFoodSpawner>();
	First->SpawnItemActorClass = Egg;
	First->RemainingCount = 4;
	Second->SpawnItemActorClass = Apple;
	Second->RemainingCount = 2;
	TestTrue(TEXT("Can select apples owned by another crate"), First->SelectIngredient(10,Player));
	TestEqual(TEXT("Original egg bank survives"), First->GetStoredIngredientStock(), 4);
	TestNotNull(TEXT("First crate takes apple from shared source"), First->SpawnIngredientFor(*Player));
	TestEqual(TEXT("Actual apple source is decremented"), Second->RemainingCount, 1);
	TestEqual(TEXT("Egg quantity is unchanged"), First->RemainingCount, 4);
	First->SpawnIngredientFor(*Player);
	TestNull(TEXT("Both crates share finite supply"), Second->SpawnIngredientFor(*Player));
	First->bAllowIngredientSelection = false;
	TestFalse(TEXT("Disabled selection rejects changes"), First->SelectIngredient(2,Player));
	First->bAllowIngredientSelection = true;
	Fixture.GI->bLinkSpawnerToWarehouse = true;
	auto* Fridge = Fixture.World->SpawnActor<AStorageWarehouse>();
	Fridge->StoredItems = {Slot(Egg,3),Slot(Apple,2)};
	TestTrue(TEXT("Warehouse mode can select apples"), First->SelectIngredient(10,Player));
	TestEqual(TEXT("Warehouse stock is counted once"), First->GetEffectiveStock(), 2);
	First->SpawnIngredientFor(*Player);
	TestEqual(TEXT("Warehouse mode consumes one actual warehouse apple"), Fridge->GetStoredQuantity(Apple), 1);
	TestEqual(TEXT("Warehouse mode does not modify crate egg bank"), First->RemainingCount, 4);
	TestFalse(TEXT("Invalid ingredient ID cannot change the crate"), First->SelectIngredient(999999,Player));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnerSelectionKitchenTest, "Shoot.Gameplay.SpawnerSelection.KitchenDisablesAttack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSpawnerSelectionKitchenTest::RunTest(const FString&)
{
	using namespace SpawnerSelectionTests;
	FWorld Fixture;
	auto* Player = AddCook(Fixture.World);
	if (!TestNotNull(TEXT("Cook blueprint loads"), Player)) return false;
	auto* Kitchen = Fixture.World->SpawnActor<AHarvestBasketArea>();
	Kitchen->KitchenBounds->SetBoxExtent(FVector(500));
	Player->SetActorLocation(FVector::ZeroVector);
	TestTrue(TEXT("Actual kitchen boundary detects indoor position"), Player->IsInKitchenInteractionArea());
	Player->ResourceAttack(FInputActionValue(true));
	Player->Attack(FInputActionValue(true));
	TestTrue(TEXT("Both attack bindings stay idle inside the kitchen"), Player->CharacterActionState == ECharacterActionState::EAS_Unoccupied);
	Player->SetActorLocation(FVector(1000,0,0));
	TestFalse(TEXT("Outdoor part of the same level still permits attack input"), Player->IsInKitchenInteractionArea());
	Player->Attack(FInputActionValue(true));
	TestTrue(TEXT("Attack actually starts outdoors"), Player->CharacterActionState == ECharacterActionState::EAS_Attacking);
	Kitchen->SetActorRotation(FRotator(0,90,0));
	Kitchen->KitchenBounds->SetBoxExtent(FVector(800,200,500));
	Player->SetActorLocation(FVector(0,600,0));
	TestTrue(TEXT("Rotated kitchen boundaries are respected"), Player->IsInKitchenInteractionArea());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnerSelectionFlowTest, "Shoot.Gameplay.SpawnerSelection.PickerInputAndClick",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSpawnerSelectionFlowTest::RunTest(const FString&)
{
	using namespace SpawnerSelectionTests;
	FUiWorld Fixture;
	auto* Player = AddCook(Fixture.World);
	if (!TestNotNull(TEXT("Cook blueprint loads"), Player)) return false;
	Fixture.Controller->Possess(Player);
	auto* Camera = Fixture.World->SpawnActor<ACameraActor>();
	Camera->SetActorLocation(FVector(-320,0,260));
	Camera->SetActorRotation(FRotator(-30,0,0));
	Fixture.Controller->SetViewTarget(Camera);
	Fixture.Controller->PlayerCameraManager->UpdateCamera(.016f);
	auto* Box = Fixture.World->SpawnActor<AFoodSpawner>();
	Box->SpawnItemActorClass = Type(TEXT("BP_Egg"));
	Box->RemainingCount = 4;
	Player->AddSlotToInventory(Slot(Type(TEXT("BP_Apple")), 2));
	Player->OverlappingItem = Box;
	Player->ResourceAttack(FInputActionValue(true));
	auto* Menu = Player->SpawnerSelectionWidget.Get();
	if (!TestNotNull(TEXT("F opens the crate picker"), Menu)) return false;
	TestTrue(TEXT("Picker is on screen and enables the cursor"), Menu->IsInViewport() && Fixture.Controller->bShowMouseCursor);
	Player->Attack(FInputActionValue(true));
	TestTrue(TEXT("Opening the picker does not also attack"), Player->CharacterActionState == ECharacterActionState::EAS_Unoccupied);
	// Use a stable viewport geometry to check the panel's actual projected position.
	const auto Geometry = FGeometry::MakeRoot(FVector2D(1280,720), FSlateLayoutTransform());
	Menu->NativeTick(Geometry, .04f);
	const auto* PanelSlot = Cast<UCanvasPanelSlot>(Menu->Panel->Slot);
	TestTrue(TEXT("Projected picker stays within the viewport"), PanelSlot && PanelSlot->GetPosition().X >= 223
		&& PanelSlot->GetPosition().X <= 1057 && PanelSlot->GetPosition().Y >= 308 && PanelSlot->GetPosition().Y <= 712);
	if (FApp::CanEverRender())
	{
		FWidgetRenderer Renderer(false);
		auto* Target = FWidgetRenderer::CreateTargetFor(FVector2D(1280,720), TF_Bilinear, false);
		Target->AddToRoot();
		for (int32 Frame=0; Frame<12; ++Frame)
		{
			Renderer.DrawWidget(Target, Menu->TakeWidget(), FVector2D(1280,720), .04f);
			Menu->NativeTick(Geometry, .04f);
			FlushRenderingCommands();
		}
		FImage Image;
		const FString Path = FPaths::ProjectSavedDir() / TEXT("SpawnerSelection/IngredientPicker.png");
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		TestTrue(TEXT("Picker screenshot saved"), FImageUtils::GetRenderTargetImage(Target,Image) && FImageUtils::SaveImageByExtension(*Path,Image));
		Target->RemoveFromRoot();
	}
	USpawnerIngredientButton* AppleButton = nullptr;
	Menu->WidgetTree->ForEachWidget([&](UWidget* Widget)
	{
		if (auto* Button = Cast<USpawnerIngredientButton>(Widget); Button && Button->ItemID == 10) AppleButton = Button;
	});
	if (!TestNotNull(TEXT("Owned apple has a clickable icon"), AppleButton)) { Menu->Close(); return false; }
	AppleButton->OnClicked.Broadcast();
	TestEqual(TEXT("Click changes the produced ingredient ID"), Box->GetSelectedIngredientID(), 10);
	TestEqual(TEXT("Click preserves actual apple quantity"), Box->GetEffectiveStock(), 2);
	TestTrue(TEXT("Click closes picker and restores game cursor"), !Player->SpawnerSelectionWidget && !Menu->IsInViewport() && !Fixture.Controller->bShowMouseCursor);
	TestTrue(TEXT("Picker can open again"), Player->TryOpenSpawnerSelection());
	Menu = Player->SpawnerSelectionWidget.Get();
	if (Menu)
	{
		Menu->NativeOnPreviewKeyDown(Geometry, FKeyEvent(EKeys::F, FModifierKeysState(), 0, false, 0, 0));
		TestFalse(TEXT("F closes the picker"), Player->SpawnerSelectionWidget != nullptr);
	}
	return true;
}
#endif
