#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DecalComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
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
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "TimerManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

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
	UClass* WoodClass = LoadClass<AItemActor>(nullptr, TEXT("/Game/_Demo/PCG/Chopping/BP_WoodLog.BP_WoodLog_C"));
	UDataTable* ConfigTable = NewObject<UDataTable>(World);
	ConfigTable->RowStruct = FTreeChoppingRow::StaticStruct();
	FTreeChoppingRow ConfigRow;
	ConfigRow.ChopMarkMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/_Demo/PCG/Chopping/M_TreeChopMark.M_TreeChopMark"));
	FTreeChoppingDrop WoodDrop;
	WoodDrop.ItemClass = WoodClass;
	ConfigRow.Drops.Add(WoodDrop);
	ConfigTable->AddRow(TEXT("Tree"), ConfigRow);
	Tree->ChoppingConfig.DataTable = ConfigTable;
	Tree->ChoppingConfig.RowName = TEXT("Tree");
	const bool bAssetsReady = TestNotNull(TEXT("Tree mesh exists"), Tree->StandingMesh.Get()) &&
		TestNotNull(TEXT("Stump mesh exists"), Tree->StumpMesh.Get()) &&
		TestNotNull(TEXT("Collectible wood blueprint installed"), WoodClass) &&
		TestNotNull(TEXT("Chop mark material exists"), ConfigRow.ChopMarkMaterial.Get());

	if (bAssetsReady)
	{
		Tree->RestoreTreeState();
		const FString Key = Tree->GetTreeSaveKey();
		Tree->TakeAxeHit(Axe);
		TestEqual(TEXT("Idle axe cannot damage trees"), Tree->HitsReceived, 0);
		Character->CharacterActionState = ECharacterActionState::EAS_Attacking;
		Character->SetEqiuppedWeapon(OtherWeapon);
		Tree->TakeAxeHit(OtherWeapon);
		TestEqual(TEXT("Other weapons cannot damage trees"), Tree->HitsReceived, 0);
		Character->SetEqiuppedWeapon(Axe);
		FHitResult MarkHit;
		MarkHit.bBlockingHit = true;
		MarkHit.ImpactPoint = FVector(30.f, 0.f, 76.f);
		MarkHit.ImpactNormal = FVector::ForwardVector;
		Tree->TakeAxeHit(Axe, MarkHit);
		UDecalComponent* Mark = Tree->FindComponentByClass<UDecalComponent>();
		TestTrue(TEXT("Axe impact creates a visible decal"), Mark && Mark->IsVisible());
		if (!Mark)
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
			GI->RemoveFromRoot();
			return false;
		}
		TestEqual(TEXT("Decal attaches to the moving tree visual"), Mark->GetAttachParent(), static_cast<USceneComponent*>(Tree->FindComponentByClass<UStaticMeshComponent>()));
		TestTrue(TEXT("Decal is placed at the actual axe impact"), Mark->GetComponentLocation().Equals(MarkHit.ImpactPoint));
		TestTrue(TEXT("Decal projects into the trunk with outward-facing normals"), Mark->GetForwardVector().Equals(-FVector(MarkHit.ImpactNormal)));
		UMaterialInstanceDynamic* MarkMID = Cast<UMaterialInstanceDynamic>(Mark->GetDecalMaterial());
		if (!TestNotNull(TEXT("Chop mark has its own material instance"), MarkMID))
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
			GI->RemoveFromRoot();
			return false;
		}
		TestTrue(TEXT("First hit gives one third wound progress"), FMath::IsNearlyEqual(MarkMID->K2_GetScalarParameterValue(TEXT("MarkProgress")), 1.f / 3.f));
		const FTransform MarkLocal = Mark->GetRelativeTransform();
		const FVector MarkPosition = Mark->GetComponentLocation();
		Tree->Tick(0.05f);
		TestTrue(TEXT("Decal follows tree shake without sliding locally"), Mark->GetRelativeTransform().Equals(MarkLocal) && !Mark->GetComponentLocation().Equals(MarkPosition));
		TestFalse(TEXT("Successful chop shakes the visual"), Tree->FindComponentByClass<UStaticMeshComponent>()->GetRelativeRotation().IsNearlyZero());
		Tree->Tick(0.5f);
		TestTrue(TEXT("Shake returns to the original pose"), Tree->FindComponentByClass<UStaticMeshComponent>()->GetRelativeRotation().IsNearlyZero());
		Tree->TakeAxeHit(Axe);
		TestFalse(TEXT("Two hits do not fell a three-hit tree"), Tree->bFelled);
		TestEqual(TEXT("Two axe hits are counted independently of weapon damage"), Tree->HitsReceived, 2);
		TestEqual(TEXT("Repeated chopping reuses one decal instance"), Mark->GetDecalMaterial(), static_cast<UMaterialInterface*>(MarkMID));
		TestTrue(TEXT("Second hit deepens the wound"), FMath::IsNearlyEqual(MarkMID->K2_GetScalarParameterValue(TEXT("MarkProgress")), 2.f / 3.f));
		Tree->TakeAxeHit(Axe);
		TestTrue(TEXT("Third axe hit fells the tree"), Tree->bFelled);
		TestTrue(TEXT("Felling retains the fully developed wound"), Mark->IsVisible() && FMath::IsNearlyEqual(MarkMID->K2_GetScalarParameterValue(TEXT("MarkProgress")), 1.f));
		TestTrue(TEXT("Felling is recorded immediately"), GI->IsTreeFelled(Key));
		TestEqual(TEXT("Stump collision is low"), Tree->FindComponentByClass<UCapsuleComponent>()->GetUnscaledCapsuleHalfHeight(), 24.f);
		TestEqual(TEXT("Stumps do not obstruct the opened region"), Tree->FindComponentByClass<UCapsuleComponent>()->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
		auto CountWood = [&]()
		{
			int32 Count = 0;
			for (TActorIterator<AItemActor> It(World); It; ++It)
			{
				if (It->IsA(WoodClass))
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
		Regenerated->ChoppingConfig = Tree->ChoppingConfig;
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
		TestEqual(TEXT("New-game tree restores the hit count"), Tree->HitsReceived, 0);
		TestFalse(TEXT("Resetting progress clears the old wound"), Mark->IsVisible());
		ConfigRow.HitsRequired = 5;
		ConfigRow.Drops[0].Count = 1;
		ConfigTable->AddRow(TEXT("Tree"), ConfigRow);
		TestEqual(TEXT("Editing the table changes the required hit count"), Tree->GetRequiredHits(), 5);
		for (int32 Hit = 0; Hit < 4; ++Hit) Tree->TakeAxeHit(Axe);
		TestFalse(TEXT("Configured five-hit tree survives four chops"), Tree->bFelled);
		Tree->TakeAxeHit(Axe);
		TestTrue(TEXT("Configured fifth chop fells the tree"), Tree->bFelled);
		TestEqual(TEXT("Configured drop count produces one additional log"), CountWood(), 4);
		UStaticMeshComponent* Visual = Tree->FindComponentByClass<UStaticMeshComponent>();
		Tree->Tick(ConfigRow.FallDuration);
		TestTrue(TEXT("Fallen trunk remains visible before fade"), Visual->IsVisible());
		TestTrue(TEXT("Fall reaches ninety degrees"), FMath::IsNearlyEqual(Visual->GetRelativeRotation().Quaternion().GetAngle(), HALF_PI, 0.01f));
		Tree->Tick(ConfigRow.FallenHoldDuration + ConfigRow.FadeDuration + 0.1f);
		TestFalse(TEXT("Trunk disappears only after the fade duration"), Visual->IsVisible());
		TestFalse(TEXT("Chop decal disappears together with the trunk"), Mark->IsVisible());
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
	TestEqual(TEXT("Pickaxe does not fell trees"), RegionTree->HitsReceived, 0);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FChoppingModeTest, "Shoot.Gameplay.Chopping.RegionEquipmentAndSingleAttack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FChoppingModeTest::RunTest(const FString&)
{
	UWorld::InitializationValues Values;
	Values.AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false)
		.CreateAISystem(false).ShouldSimulatePhysics(false).CreateFXSystem(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("ChoppingModeAutomation"), nullptr, true, ERHIFeatureLevel::Num, &Values);
	UBaseGameInstance* GI = NewObject<UBaseGameInstance>(GEngine);
	GI->AddToRoot();
	GI->bUseTemporaryKitchenProgress = true;
	GI->curSaveGameData = NewObject<UMySaveGame>(GI);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.OwningGameInstance = GI;
	Context.SetCurrentWorld(World);
	World->SetGameInstance(GI);
	UClass* CharacterClass = LoadClass<AShootCharacter>(nullptr, TEXT("/Game/_Demo/Blueprints/Character/BP_RobotCharacter.BP_RobotCharacter_C"));
	AShootCharacter* Character = CharacterClass ? World->SpawnActor<AShootCharacter>(CharacterClass) : nullptr;
	if (TestNotNull(TEXT("Gameplay character exists"), Character))
	{
		AShootCharacter* OtherPlayer = World->SpawnActor<AShootCharacter>(CharacterClass);
		OtherPlayer->SetActorLocation(FVector(3000.f, 0.f, 96.f));
		APlayerController* Controller = World->SpawnActor<APlayerController>();
		Controller->SetPlayerState(World->SpawnActor<APlayerState>());
		Controller->Possess(Character);
		TestTrue(TEXT("Automatic entry fixture has a player identity"), Character->IsPlayerControlled());
		AWeapon* Original = World->SpawnActor<AWeapon>();
		Character->SetEqiuppedWeapon(Original);
		AKitchenGladeRegion* Region = World->SpawnActor<AKitchenGladeRegion>();
		UBoxComponent* Box = NewObject<UBoxComponent>(Region, TEXT("ScatterOrigin"));
		Region->SetRootComponent(Box);
		Box->SetBoxExtent(FVector(900.f, 900.f, 50.f));
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Box->RegisterComponent();
		Character->CharacterState = ECharacterState::ECS_Holding;
		Character->UpdateChoppingMode();
		TestFalse(TEXT("Entry waits until a held item is put down"), Character->bChoppingMode);
		Character->CharacterState = ECharacterState::ECS_Idle;
		Character->Tick(0.25f);
		AWeapon* Axe = Character->GetEqiuppedWeapon();
		TestTrue(TEXT("Entering the region activates chopping mode"), Character->bChoppingMode);
		if (TestNotNull(TEXT("Entry equips an axe"), Axe))
		{
			TestTrue(TEXT("Equipped tool can chop trees"), Axe->CanChopTrees());
			TestTrue(TEXT("Previous weapon is retained invisibly"), IsValid(Original) && Original->IsHidden());
			TestTrue(TEXT("Helmet is visible on the character head"), Character->ChoppingHelmet->IsVisible() && Character->ChoppingHelmet->GetAttachParent() == Character->RetargetMesh);
			Character->UpdateChoppingMode();
			TestEqual(TEXT("Remaining in the region reuses one axe"), Character->GetEqiuppedWeapon(), Axe);
			OtherPlayer->UpdateChoppingMode();
			TestFalse(TEXT("Another player outside the region stays unchanged"), OtherPlayer->bChoppingMode);
			Character->GetMesh()->InitAnim(true);
			UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance();
			if (TestNotNull(TEXT("Source animation instance exists"), Anim) && TestNotNull(TEXT("Axe attack montage exists"), Axe->ToolAttackMontage.Get()))
			{
				TGuardValue<uint64> FrameGuard(GFrameCounter, GFrameCounter + 1);
				World->GetTimerManager().Tick(0.f);
				Character->DoAttack();
				TestTrue(TEXT("A deliberate chop starts its montage"), Anim->Montage_IsPlaying(Axe->ToolAttackMontage));
				TestEqual(TEXT("The last montage section cannot loop"), Anim->Montage_GetNextSectionID(Axe->ToolAttackMontage, Axe->ToolAttackMontage->GetNumSections() - 1), INDEX_NONE);
				Anim->Montage_SetPosition(Axe->ToolAttackMontage, 0.25f);
				Character->DoAttack();
				TestEqual(TEXT("Repeated input does not restart an active chop"), Anim->Montage_GetPosition(Axe->ToolAttackMontage), 0.25f);
				++GFrameCounter;
				World->GetTimerManager().Tick(2.f);
				TestEqual(TEXT("One attack returns the character to idle"), Character->GetActionState(), ECharacterActionState::EAS_Unoccupied);
				TestFalse(TEXT("One attack stops the chopping montage"), Anim->Montage_IsPlaying(Axe->ToolAttackMontage));
				Character->DoAttack();
				TestEqual(TEXT("The next deliberate attack works"), Character->GetActionState(), ECharacterActionState::EAS_Attacking);
			}
			Character->SetActorLocation(FVector(3000.f, 0.f, 96.f));
			Character->UpdateChoppingMode();
			TestFalse(TEXT("Leaving the region exits chopping mode"), Character->bChoppingMode);
			TestFalse(TEXT("Leaving hides the helmet"), Character->ChoppingHelmet->IsVisible());
			TestEqual(TEXT("Leaving restores the previous weapon"), Character->GetEqiuppedWeapon(), Original);
			TestFalse(TEXT("Previous weapon visibility is restored"), Original->IsHidden());
			Character->SetActorLocation(FVector(0.f, 0.f, 96.f));
			Character->UpdateChoppingMode();
			TestEqual(TEXT("Reentering reuses the same axe"), Character->GetEqiuppedWeapon(), Axe);
			AWeapon* Pickaxe = World->SpawnActor<AWeapon>();
			Pickaxe->bCanMineRocks = true;
			Character->SetEqiuppedWeapon(Pickaxe);
			Character->UpdateChoppingMode();
			TestEqual(TEXT("Manual mining tool selection remains available inside the region"), Character->GetEqiuppedWeapon(), Pickaxe);
		}
	}
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	GI->RemoveFromRoot();
	return !HasAnyErrors();
}
#endif
