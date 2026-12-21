#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Environment/GladeBuildingUnlockComponent.h"
#include "Environment/KitchenGladeRegion.h"
#include "HAL/IConsoleManager.h"
#include "Item/ChoppableTree.h"
#include "Item/ClearableRock.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PCGComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGladeBuildingUnlockTest, "Shoot.Gameplay.Glade.BuildingUnlock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGladeBuildingUnlockTest::RunTest(const FString&)
{
	UWorld::InitializationValues Values;
	Values.AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false)
		.CreateAISystem(false).ShouldSimulatePhysics(false).CreateFXSystem(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("BuildingUnlockAutomation"), nullptr, true, ERHIFeatureLevel::Num, &Values);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	AKitchenGladeRegion* Region = World->SpawnActor<AKitchenGladeRegion>();
	AKitchenGladeRegion* OtherRegion = World->SpawnActor<AKitchenGladeRegion>();
	UBoxComponent* RegionRoot = NewObject<UBoxComponent>(Region, TEXT("ScatterOrigin"));
	RegionRoot->SetBoxExtent(FVector(100.f));
	RegionRoot->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Region->SetRootComponent(RegionRoot);
	RegionRoot->RegisterComponent();
	AChoppableTree* Tree = World->SpawnActor<AChoppableTree>();
	Tree->AttachToActor(Region, FAttachmentTransformRules::KeepWorldTransform);
	AClearableRock* Rock = World->SpawnActor<AClearableRock>();
	Rock->AttachToActor(Region, FAttachmentTransformRules::KeepWorldTransform);
	AStaticMeshActor* Building = World->SpawnActor<AStaticMeshActor>();
	UStaticMeshComponent* Mesh = Building->GetStaticMeshComponent();
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	UMaterialInterface* Original = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/_Other/Model/Research/M_Research_Floor.M_Research_Floor"));
	UMaterialInterface* Reveal = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/_Other/Model/Research/Unlock/Reveal_M_Research_Floor.Reveal_M_Research_Floor"));
	UMaterialInterface* Locked = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/_Other/Model/Research/Unlock/M_ResearchLockedFresnel.M_ResearchLockedFresnel"));
	UMaterialInterface* Ring = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/_Other/Model/Research/Unlock/M_ResearchUnlockRing.M_ResearchUnlockRing"));
	const bool bAssetsReady = TestNotNull(TEXT("Original material exists"), Original) &&
		TestNotNull(TEXT("Reveal material exists"), Reveal) && TestNotNull(TEXT("Fresnel material exists"), Locked) &&
		TestNotNull(TEXT("Scan ring material exists"), Ring);
	if (bAssetsReady)
	{
		Mesh->SetMaterial(0, Original);
		Mesh->SetOverlayMaterial(Original);
		Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Mesh->SetCastShadow(true);
		const bool bOriginalNanite = Mesh->bDisallowNanite;
		UGladeBuildingUnlockComponent* Unlock = NewObject<UGladeBuildingUnlockComponent>(Building);
		Building->AddInstanceComponent(Unlock);
		Unlock->LinkedRegion = Region;
		Unlock->LockedMaterial = Locked;
		Unlock->RingMaterial = Ring;
		Unlock->RevealMaterials.Add(Original, Reveal);
		Unlock->RegisterComponent();
		Unlock->RefreshUnlockState();
		UMaterialInstanceDynamic* LockedMID = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
		if (TestNotNull(TEXT("Locked building uses only the Fresnel material"), LockedMID))
			TestEqual(TEXT("Locked material cannot sample the original colors"), LockedMID->Parent.Get(), Locked);
		TestNull(TEXT("Locked building does not layer the original material"), Mesh->GetOverlayMaterial());
		TestEqual(TEXT("Ghost does not obstruct resource clearing"), Mesh->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
		TestFalse(TEXT("Locked building casts no shadow"), Mesh->CastShadow);
		OtherRegion->RefreshDevelopmentProgress();
		Unlock->TickComponent(0.1f, LEVELTICK_All, nullptr);
		TestFalse(TEXT("Opening another region does not unlock this building"), Unlock->bUnlocking || Unlock->bUnlocked);
		Tree->bFelled = true;
		Region->RefreshDevelopmentProgress();
		TestFalse(TEXT("Remaining rocks prevent unlocking"), Unlock->bUnlocking || Unlock->bUnlocked);
		float InitialHeight = 0.f;
		if (LockedMID) LockedMID->GetScalarParameterValue(FMaterialParameterInfo(TEXT("ScanHeight")), InitialHeight);
		Rock->bCleared = true;
		Region->RefreshDevelopmentProgress();
		TestTrue(TEXT("Clearing the assigned region starts the transition"), Unlock->bUnlocking);
		UMaterialInstanceDynamic* RevealMID = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
		if (TestNotNull(TEXT("Original colors are introduced only during unlocking"), RevealMID))
			TestEqual(TEXT("Transition uses the reveal material"), RevealMID->Parent.Get(), Reveal);
		TestNotNull(TEXT("Transition restores the Fresnel overlay"), Mesh->GetOverlayMaterial());
		Unlock->TickComponent(2.f, LEVELTICK_All, nullptr);
		TestEqual(TEXT("Transition reaches its midpoint after two seconds"), Unlock->UnlockProgress, 0.5f);
		float MidHeight = InitialHeight;
		if (RevealMID) RevealMID->GetScalarParameterValue(FMaterialParameterInfo(TEXT("ScanHeight")), MidHeight);
		TestTrue(TEXT("Reveal boundary moves downwards"), MidHeight < InitialHeight);
		Unlock->TickComponent(2.f, LEVELTICK_All, nullptr);
		TestTrue(TEXT("Transition completes"), Unlock->bUnlocked && !Unlock->bUnlocking);
		TestEqual(TEXT("Exact original material is restored"), Mesh->GetMaterial(0), Original);
		TestEqual(TEXT("Exact original overlay is restored"), Mesh->GetOverlayMaterial(), Original);
		TestEqual(TEXT("Original collision is restored"), Mesh->GetCollisionEnabled(), ECollisionEnabled::QueryOnly);
		TestTrue(TEXT("Original shadows are restored"), Mesh->CastShadow);
		TestEqual(TEXT("Original Nanite policy is restored"), Mesh->bDisallowNanite, bOriginalNanite);
		UPCGComponent* PCG = NewObject<UPCGComponent>(Region);
		Region->AddInstanceComponent(PCG);
		PCG->RegisterComponent();
		PCG->bGenerated = false;
		Region->RefreshDevelopmentProgress();
		Unlock->TickComponent(0.1f, LEVELTICK_All, nullptr);
		TestTrue(TEXT("Temporary PCG cleanup does not relock an unlocked building"), Unlock->bUnlocked);
		PCG->bGenerated = true;
		Region->RefreshDevelopmentProgress();
		AStaticMeshActor* ReloadedBuilding = World->SpawnActor<AStaticMeshActor>();
		ReloadedBuilding->GetStaticMeshComponent()->SetStaticMesh(Mesh->GetStaticMesh());
		ReloadedBuilding->GetStaticMeshComponent()->SetMaterial(0, Original);
		UGladeBuildingUnlockComponent* Reloaded = NewObject<UGladeBuildingUnlockComponent>(ReloadedBuilding);
		ReloadedBuilding->AddInstanceComponent(Reloaded);
		Reloaded->LinkedRegion = Region;
		Reloaded->LockedMaterial = Locked;
		Reloaded->RevealMaterials.Add(Original, Reveal);
		Reloaded->RegisterComponent();
		Reloaded->RefreshUnlockState();
		TestTrue(TEXT("Previously opened region loads without replaying the transition"), Reloaded->bUnlocked && !Reloaded->bUnlocking);
		TestEqual(TEXT("Previously opened region keeps the original material"), ReloadedBuilding->GetStaticMeshComponent()->GetMaterial(0), Original);
		Tree->bFelled = false;
		Region->RefreshDevelopmentProgress();
		Unlock->TickComponent(0.1f, LEVELTICK_All, nullptr);
		TestFalse(TEXT("Resetting resource progress relocks the building"), Unlock->bUnlocked || Unlock->bUnlocking);
		Unlock->NotifyPowerConnected();
		TestTrue(TEXT("Power starts revealing a building in a closed region"), Unlock->bUnlocking);
		Unlock->TickComponent(2.f, LEVELTICK_All, nullptr);
		TestEqual(TEXT("Powered reveal reaches its midpoint"), Unlock->UnlockProgress, 0.5f);
		Unlock->RefreshUnlockState();
		TestTrue(TEXT("Refreshing a closed region does not interrupt powered reveal"), Unlock->bUnlocking);
		Unlock->TickComponent(2.f, LEVELTICK_All, nullptr);
		TestTrue(TEXT("Powered reveal completes"), Unlock->bUnlocked && !Unlock->bUnlocking);
		TestEqual(TEXT("Power restores the original building material"), Mesh->GetMaterial(0), Original);
		TestEqual(TEXT("Power restores the original overlay"), Mesh->GetOverlayMaterial(), Original);
		TestEqual(TEXT("Power restores the original collision"), Mesh->GetCollisionEnabled(), ECollisionEnabled::QueryOnly);
		Unlock->TickComponent(0.1f, LEVELTICK_All, nullptr);
		Unlock->RefreshUnlockState();
		TestTrue(TEXT("Closed resource progress does not relock a powered building"), Unlock->bUnlocked);
		TestFalse(TEXT("Power does not open the resource clearing region"), Region->IsRegionOpen());
		Unlock->NotifyPowerConnected();
		TestTrue(TEXT("Repeated power notification does not replay the reveal"), Unlock->bUnlocked && !Unlock->bUnlocking);
	}
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}

#if WITH_EDITOR
static FAutoConsoleCommand ValidateBuildingUnlockCommand(
	TEXT("Shoot.ValidateBuildingUnlock"), TEXT("Validate region and power building reveal."),
	FConsoleCommandDelegate::CreateLambda([]()
	{
		FAutomationTestFramework& Framework = FAutomationTestFramework::Get();
		if (Framework.GetCurrentTest()) return;
		Framework.StartTestByName(TEXT("FGladeBuildingUnlockTest"), 0, TEXT("Shoot.Gameplay.Glade.BuildingUnlock"));
		FAutomationTestExecutionInfo Info;
		const bool bSuccess = Framework.StopTest(Info);
		for (const FAutomationExecutionEntry& Entry : Info.GetEntries())
			UE_LOG(LogTemp, Display, TEXT("[BuildingUnlockValidation] %s"), *Entry.ToString());
		UE_LOG(LogTemp, Display, TEXT("[BuildingUnlockValidation] Success=%d Errors=%d"), bSuccess, Info.GetErrorTotal());
	}));
#endif
#endif
