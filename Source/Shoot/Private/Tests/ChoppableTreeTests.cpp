#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/BaseGameInstance.h"
#include "Item/ChoppableTree.h"
#include "Item/ClearableRock.h"
#include "Environment/KitchenGladeRegion.h"
#include "Components/BoxComponent.h"
#include "PCGComponent.h"
#include "Item/ItemActor.h"
#include "Item/Weapon.h"
#include "Kismet/GameplayStatics.h"
#include "MySaveGame.h"
#include "ShootCharacter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTreeSaveTest, "Shoot.Gameplay.Chopping.SavePersistence",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTreeSaveTest::RunTest(const FString&)
{
	UBaseGameInstance* GI = NewObject<UBaseGameInstance>();
	GI->bUseTemporaryKitchenProgress = true;
	GI->curSaveGameData = NewObject<UMySaveGame>(GI);
	const FString Key = TEXT("/Game/_BLOCKOUT/Kitchen_New|GeneratorA|Tree01|42|100|200");
	TestFalse(TEXT("Fresh tree is not felled"), GI->IsTreeFelled(Key));
	TestFalse(TEXT("Empty identities are rejected"), GI->RegisterFelledTree(TEXT("")));
	TestTrue(TEXT("First felling is registered"), GI->RegisterFelledTree(Key));
	TestFalse(TEXT("Duplicate felling cannot award wood"), GI->RegisterFelledTree(Key));
	TestTrue(TEXT("First rock clearing is registered"), GI->RegisterClearedRock(Key));
	TestFalse(TEXT("Duplicate rock clearing is rejected"), GI->RegisterClearedRock(Key));
	GI->SaveGameData();
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("Felling serializes without touching a disk slot"), UGameplayStatics::SaveGameToMemory(GI->curSaveGameData, Bytes))) return false;
	UMySaveGame* Loaded = Cast<UMySaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!TestNotNull(TEXT("Save restores"), Loaded)) return false;
	TestTrue(TEXT("Loaded save retains felled tree identity"), Loaded->FelledTreeKeys.Contains(Key));
	TestTrue(TEXT("Loaded save retains cleared rock identity"), Loaded->ClearedRockKeys.Contains(Key));
	TestTrue(TEXT("New and older saves default to no felled trees"), NewObject<UMySaveGame>()->FelledTreeKeys.IsEmpty());
	GI->NewGameData();
	TestFalse(TEXT("New game clears runtime felling state"), GI->IsTreeFelled(Key));
	TestFalse(TEXT("New game clears rock state"), GI->IsRockCleared(Key));
	TestTrue(TEXT("New game clears saved felling state"), GI->curSaveGameData->FelledTreeKeys.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTreeChoppingTest, "Shoot.Gameplay.Chopping.AxeStumpAndRegeneration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTreeChoppingTest::RunTest(const FString&)
{
	UWorld::InitializationValues Values;
	Values.AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false)
		.CreateAISystem(false).ShouldSimulatePhysics(false).CreateFXSystem(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ChoppingAutomation"), nullptr, true, ERHIFeatureLevel::Num, &Values);
	UBaseGameInstance* GI = NewObject<UBaseGameInstance>(GEngine);
	GI->AddToRoot();
	GI->bUseTemporaryKitchenProgress = true;
	GI->curSaveGameData = NewObject<UMySaveGame>(GI);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.OwningGameInstance = GI;
	Context.SetCurrentWorld(World);
	World->SetGameInstance(GI);

	AStaticMeshActor* Generator = World->SpawnActor<AStaticMeshActor>();
	UClass* CharacterClass = LoadClass<AShootCharacter>(nullptr, TEXT("/Game/_Demo/Blueprints/Character/BP_RobotCharacter.BP_RobotCharacter_C"));
	AShootCharacter* Character = CharacterClass ? World->SpawnActor<AShootCharacter>(CharacterClass) : nullptr;
	if (!TestNotNull(TEXT("Concrete gameplay character spawns"), Character))
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
		GI->RemoveFromRoot();
		return false;
	}
	AWeapon* Axe = World->SpawnActor<AWeapon>();
	AWeapon* OtherWeapon = World->SpawnActor<AWeapon>();
	Axe->bCanChopTrees = true;
	Character->SetEqiuppedWeapon(Axe);
	AChoppableTree* Tree = World->SpawnActor<AChoppableTree>();
	Tree->AttachToActor(Generator, FAttachmentTransformRules::KeepWorldTransform);
	Tree->GenerationSeed = 42;
	Tree->StandingMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/_Other/Model/model/Tree01__186.Tree01__186"));
	Tree->StumpMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/_Other/Model/model/Tree01_chopped__3553.Tree01_chopped__3553"));
	Tree->WoodDropClass = LoadClass<AItemActor>(nullptr, TEXT("/Game/_Demo/PCG/Chopping/BP_WoodLog.BP_WoodLog_C"));
	const bool bAssetsReady = TestNotNull(TEXT("Tree mesh exists"), Tree->StandingMesh.Get()) &&
		TestNotNull(TEXT("Stump mesh exists"), Tree->StumpMesh.Get()) &&
		TestNotNull(TEXT("Collectible wood blueprint installed"), Tree->WoodDropClass.Get());

	if (bAssetsReady)
	{
		Tree->RestoreTreeState();
		const FString Key = Tree->GetTreeSaveKey();
		Tree->TakeAxeHit(Axe);
		TestEqual(TEXT("Idle axe cannot damage trees"), Tree->RemainingHealth, 60.f);
		Character->CharacterActionState = ECharacterActionState::EAS_Attacking;
		Character->SetEqiuppedWeapon(OtherWeapon);
		Tree->TakeAxeHit(OtherWeapon);
		TestEqual(TEXT("Other weapons cannot damage trees"), Tree->RemainingHealth, 60.f);
		Character->SetEqiuppedWeapon(Axe);
		Tree->TakeAxeHit(Axe);
		Tree->TakeAxeHit(Axe);
		TestFalse(TEXT("Two hits do not fell a sixty-health tree"), Tree->bFelled);
		TestEqual(TEXT("Two axe hits leave twenty health"), Tree->RemainingHealth, 20.f);
		Tree->TakeAxeHit(Axe);
		TestTrue(TEXT("Third axe hit fells the tree"), Tree->bFelled);
		TestTrue(TEXT("Felling is recorded immediately"), GI->IsTreeFelled(Key));
		TestEqual(TEXT("Stump collision is low"), Tree->FindComponentByClass<UCapsuleComponent>()->GetUnscaledCapsuleHalfHeight(), 24.f);
		TestEqual(TEXT("Stumps do not obstruct the opened region"), Tree->FindComponentByClass<UCapsuleComponent>()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
		auto CountWood = [&]()
		{
			int32 Count = 0;
			for (TActorIterator<AItemActor> It(World); It; ++It)
			{
				if (It->IsA(Tree->WoodDropClass))
				{
					++Count;
					TestEqual(TEXT("Wood has a collectible item identity"), It->GetItemID(), 7001);
				}
			}
			return Count;
		};
		TestEqual(TEXT("One tree drops three collectible logs"), CountWood(), 3);
		Tree->TakeAxeHit(Axe);
		TestEqual(TEXT("Hitting a stump never awards more logs"), CountWood(), 3);
		AChoppableTree* Regenerated = World->SpawnActor<AChoppableTree>();
		Regenerated->AttachToActor(Generator, FAttachmentTransformRules::KeepWorldTransform);
		Regenerated->StandingMesh = Tree->StandingMesh;
		Regenerated->StumpMesh = Tree->StumpMesh;
		Regenerated->WoodDropClass = Tree->WoodDropClass;
		Regenerated->GenerationSeed = Tree->GenerationSeed;
		TestEqual(TEXT("Regenerated actor names do not affect identity"), Regenerated->GetTreeSaveKey(), Key);
		Regenerated->RestoreTreeState();
		TestTrue(TEXT("Regeneration restores a stump, not a tree"), Regenerated->bFelled);
		Regenerated->TakeAxeHit(Axe);
		Regenerated->RestoreTreeState();
		TestEqual(TEXT("Repeated regeneration never duplicates wood"), CountWood(), 3);
		Regenerated->GenerationSeed++;
		Regenerated->RestoreTreeState();
		TestFalse(TEXT("A different generated point retains its tree"), Regenerated->bFelled);
		Regenerated->GenerationSeed = Tree->GenerationSeed;
		Regenerated->AttachToActor(World->SpawnActor<AStaticMeshActor>(), FAttachmentTransformRules::KeepWorldTransform);
		Regenerated->RestoreTreeState();
		TestFalse(TEXT("Separate generators do not share tree state"), Regenerated->bFelled);
		GI->FelledTreeKeys.Reset();
		Tree->RestoreTreeState();
		TestFalse(TEXT("New-game state restores the standing tree"), Tree->bFelled);
		TestEqual(TEXT("New-game tree restores full health"), Tree->RemainingHealth, 60.f);
	}

	auto SpawnRegion = [&]()
	{
		auto* Region = World->SpawnActor<AKitchenGladeRegion>();
		auto* BoundsBox = NewObject<UBoxComponent>(Region, TEXT("ScatterOrigin"));
		Region->SetRootComponent(BoundsBox);
		BoundsBox->SetBoxExtent(FVector(900.f, 900.f, 50.f));
		BoundsBox->RegisterComponent();
		return Region;
	};
	auto* RegionA = SpawnRegion();
	auto* RegionB = SpawnRegion();
	auto* RegionTree = World->SpawnActor<AChoppableTree>();
	RegionTree->AttachToActor(RegionA, FAttachmentTransformRules::KeepWorldTransform);
	auto* Rock = World->SpawnActor<AClearableRock>();
	Rock->AttachToActor(RegionA, FAttachmentTransformRules::KeepWorldTransform);
	auto* OtherRock = World->SpawnActor<AClearableRock>();
	OtherRock->AttachToActor(RegionB, FAttachmentTransformRules::KeepWorldTransform);
	RegionA->RefreshDevelopmentProgress();
	TestEqual(TEXT("Region counts its own tree"), RegionA->DevelopmentProgress.TotalTrees, 1);
	TestEqual(TEXT("Region counts its own rock"), RegionA->DevelopmentProgress.TotalRocks, 1);
	TestFalse(TEXT("Uncleared region is closed"), RegionA->IsRegionOpen());
	Character->SetEqiuppedWeapon(Axe);
	Character->CharacterActionState = ECharacterActionState::EAS_Attacking;
	Rock->TakePickaxeHit(Axe);
	TestEqual(TEXT("Axe does not mine rock"), Rock->RemainingHealth, 60.f);
	auto* Pickaxe = World->SpawnActor<AWeapon>();
	Pickaxe->bCanMineRocks = true;
	Character->SetEqiuppedWeapon(Pickaxe);
	RegionTree->TakeAxeHit(Pickaxe);
	TestEqual(TEXT("Pickaxe does not fell trees"), RegionTree->RemainingHealth, 60.f);
	Rock->TakePickaxeHit(Pickaxe);
	Rock->TakePickaxeHit(Pickaxe);
	TestFalse(TEXT("Rock requires three hits"), Rock->bCleared);
	Rock->TakePickaxeHit(Pickaxe);
	TestTrue(TEXT("Third pickaxe hit clears rock"), Rock->bCleared);
	TestEqual(TEXT("Half-cleared region is fifty percent"), RegionA->DevelopmentProgress.Completion, 0.5f);
	Character->SetEqiuppedWeapon(Axe);
	for (int32 Hit = 0; Hit < 3; ++Hit) RegionTree->TakeAxeHit(Axe);
	TestTrue(TEXT("Felled tree plus cleared rock opens region"), RegionA->IsRegionOpen());
	RegionB->RefreshDevelopmentProgress();
	TestFalse(TEXT("Other region remains closed"), RegionB->IsRegionOpen());
	TestEqual(TEXT("Other region has no cleared rocks"), RegionB->DevelopmentProgress.ClearedRocks, 0);
	TestNotEqual(TEXT("Regions have independent rock identities"), Rock->GetRockSaveKey(), OtherRock->GetRockSaveKey());
	auto* RecreatedRock = World->SpawnActor<AClearableRock>();
	RecreatedRock->AttachToActor(RegionA, FAttachmentTransformRules::KeepWorldTransform);
	RecreatedRock->RestoreRockState();
	TestTrue(TEXT("Regeneration preserves removed rock"), RecreatedRock->bCleared);
	RegionA->RefreshDevelopmentProgress();
	TestEqual(TEXT("Regeneration does not double count stable identities"), RegionA->DevelopmentProgress.TotalRocks, 1);
	auto* EmptyRegion = SpawnRegion();
	auto* GeneratorComponent = NewObject<UPCGComponent>(EmptyRegion);
	EmptyRegion->AddInstanceComponent(GeneratorComponent);
	GeneratorComponent->RegisterComponent();
	EmptyRegion->RefreshDevelopmentProgress();
	TestFalse(TEXT("Pending generation cannot falsely open an empty region"), EmptyRegion->IsRegionOpen());
	GeneratorComponent->bGenerated = true;
	EmptyRegion->RefreshDevelopmentProgress();
	TestTrue(TEXT("Completed empty region is available"), EmptyRegion->IsRegionOpen());

	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	GI->RemoveFromRoot();
	return bAssetsReady;
}
#endif
