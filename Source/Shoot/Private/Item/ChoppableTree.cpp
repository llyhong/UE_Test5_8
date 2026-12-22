#include "Item/ChoppableTree.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DecalComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/BaseGameInstance.h"
#include "Environment/KitchenGladeRegion.h"
#include "Item/ItemActor.h"
#include "Item/Weapon.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraFunctionLibrary.h"
#include "ShootCharacter.h"
#include "TimerManager.h"

AChoppableTree::AChoppableTree()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	TreeVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TreeVisual"));
	TreeVisual->SetupAttachment(RootComponent);
	TreeVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ChopMark = CreateDefaultSubobject<UDecalComponent>(TEXT("ChopMark"));
	ChopMark->SetupAttachment(TreeVisual);
	ChopMark->SetVisibility(false);
	ChopMark->SetFadeScreenSize(0.001f);
	StumpVisual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StumpVisual"));
	StumpVisual->SetupAttachment(RootComponent);
	StumpVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	TrunkCollision = CreateDefaultSubobject<UCapsuleComponent>(TEXT("TrunkCollision"));
	TrunkCollision->SetupAttachment(RootComponent);
	TrunkCollision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	TrunkCollision->SetCollisionObjectType(ECC_WorldDynamic);
	TrunkCollision->SetCollisionResponseToAllChannels(ECR_Ignore);
	TrunkCollision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	TrunkCollision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void AChoppableTree::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyTreeState();
}

void AChoppableTree::BeginPlay()
{
	Super::BeginPlay();
	// PCG attaches generated actors after BeginPlay, so resolve their identity on the next tick.
	GetWorldTimerManager().SetTimerForNextTick(this, &AChoppableTree::RestoreTreeState);
}

FString AChoppableTree::GetTreeSaveKey() const
{
	return AKitchenGladeRegion::BuildResourceSaveKey(*this, StandingMesh, GenerationSeed);
}

int32 AChoppableTree::GetRequiredHits() const
{
	const FTreeChoppingRow* Row = ChoppingConfig.DataTable ? ChoppingConfig.GetRow<FTreeChoppingRow>(TEXT("TreeChopping")) : nullptr;
	return FMath::Max(1, Row ? Row->HitsRequired : 3);
}

void AChoppableTree::LoadSettings()
{
	const FTreeChoppingRow* Row = ChoppingConfig.DataTable ? ChoppingConfig.GetRow<FTreeChoppingRow>(TEXT("TreeChopping")) : nullptr;
	Settings = Row ? *Row : FTreeChoppingRow();
	Settings.HitsRequired = FMath::Max(1, Settings.HitsRequired);
	Settings.ShakeDuration = FMath::Max(0.01f, Settings.ShakeDuration);
	Settings.FallDuration = FMath::Max(0.01f, Settings.FallDuration);
	Settings.FallenHoldDuration = FMath::Max(0.f, Settings.FallenHoldDuration);
	Settings.FadeDuration = FMath::Max(0.01f, Settings.FadeDuration);
}

void AChoppableTree::ApplyTreeState()
{
	LoadSettings();
	TreeVisual->SetStaticMesh(StandingMesh);
	StumpVisual->SetStaticMesh(StumpMesh);
	FadeMaterials.Reset();
	for (UStaticMeshComponent* Visual : {TreeVisual.Get(), StumpVisual.Get()})
	{
		Visual->EmptyOverrideMaterials();
		for (int32 Index = 0; Index < Settings.FadeMaterials.Num(); ++Index)
		{
			if (Settings.FadeMaterials[Index])
			{
				UMaterialInstanceDynamic* Material = Visual->CreateDynamicMaterialInstance(Index, Settings.FadeMaterials[Index]);
				Material->SetScalarParameterValue(TEXT("TreeFade"), 1.f);
				FadeMaterials.Add(Material);
			}
		}
	}
	TreeVisual->SetRelativeRotation(FRotator::ZeroRotator);
	TreeVisual->SetVisibility(!bFelled);
	if (HitsReceived == 0)
	{
		ChopMark->SetVisibility(false);
		ChopMarkInstance = nullptr;
	}
	StumpVisual->SetVisibility(bFelled);
	const float Radius = bFelled ? 24.f : 30.f;
	const float HalfHeight = bFelled ? 24.f : 110.f;
	TrunkCollision->SetCollisionEnabled(bFelled ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	TrunkCollision->SetCapsuleSize(Radius, HalfHeight);
	TrunkCollision->SetRelativeLocation(FVector(0.f, 0.f, HalfHeight));
	SetActorTickEnabled(false);
}

void AChoppableTree::ClearTreeVisuals()
{
	// Keep the resource identity in region totals and allow new-game restoration.
	for (UStaticMeshComponent* Visual : {TreeVisual.Get(), StumpVisual.Get()})
	{
		Visual->SetVisibility(false);
		Visual->SetStaticMesh(nullptr);
		Visual->EmptyOverrideMaterials();
	}
	ChopMark->SetVisibility(false);
	ChopMark->SetDecalMaterial(nullptr);
	ChopMarkInstance = nullptr;
	FadeMaterials.Reset();
	SetActorTickEnabled(false);
}

void AChoppableTree::RestoreTreeState()
{
	if (!GetWorld() || !GetWorld()->IsGameWorld()) return;
	if (const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
	{
		bFelled = GI->IsTreeFelled(GetTreeSaveKey());
		HitsReceived = bFelled ? GetRequiredHits() : 0;
		ApplyTreeState();
		if (bFelled) ClearTreeVisuals();
	}
}

void AChoppableTree::UpdateChopMark(const FHitResult& Hit, const AShootCharacter* Character)
{
	if (!Settings.ChopMarkMaterial) return;
	if (!ChopMarkInstance)
	{
		ChopMark->SetDecalMaterial(Settings.ChopMarkMaterial);
		ChopMarkInstance = ChopMark->CreateDynamicMaterialInstance();
		const FVector Outward = (Character->GetActorLocation() - GetActorLocation()).GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
		const FVector Position = Hit.bBlockingHit ? FVector(Hit.ImpactPoint) : GetActorLocation() + Outward * 30.f + FVector(0.f, 0.f, 76.f);
		const FVector Normal = Hit.bBlockingHit ? Hit.ImpactNormal.GetSafeNormal(UE_SMALL_NUMBER, Outward) : Outward;
		ChopMark->DecalSize = Settings.ChopMarkSize;
		ChopMark->SetWorldLocationAndRotation(Position, FRotationMatrix::MakeFromXZ(-Normal, FVector::UpVector).Rotator());
	}
	ChopMarkInstance->SetScalarParameterValue(TEXT("MarkProgress"), FMath::Clamp(static_cast<float>(HitsReceived) / Settings.HitsRequired, 0.f, 1.f));
	ChopMarkInstance->SetScalarParameterValue(TEXT("MarkDepthStrength"), Settings.ChopMarkDepthStrength);
	ChopMarkInstance->SetScalarParameterValue(TEXT("MarkOpacity"), 1.f);
	ChopMark->SetVisibility(true);
}

void AChoppableTree::TakeAxeHit(AWeapon* Weapon, const FHitResult& Hit)
{
	if (bFelled || !IsValid(Weapon) || !Weapon->CanChopTrees()) return;
	const AShootCharacter* Character = Cast<AShootCharacter>(Weapon->GetOwner());
	UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (!GI || !Character || Character->GetEqiuppedWeapon() != Weapon ||
		Character->GetActionState() != ECharacterActionState::EAS_Attacking) return;

	if (GI->IsTreeFelled(GetTreeSaveKey()))
	{
		RestoreTreeState();
		return;
	}
	LoadSettings();
	++HitsReceived;
	UpdateChopMark(Hit, Character);
	const FVector LeafLocation = TreeVisual->Bounds.Origin + FVector(0.f, 0.f, TreeVisual->Bounds.BoxExtent.Z * 0.35f);
	if (Settings.HitLeafEffect)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Settings.HitLeafEffect, LeafLocation);
	}
	if (HitsReceived < Settings.HitsRequired)
	{
		ShakeElapsed = 0.f;
		SetActorTickEnabled(true);
		return;
	}

	bFelled = true;
	const bool bFirstFelling = GI->RegisterFelledTree(GetTreeSaveKey());
	ApplyTreeState();
	if (!bFirstFelling) return;

	FVector Away = GetActorLocation() - Character->GetActorLocation();
	Away.Z = 0.f;
	Away = Away.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	FallAxis = GetActorQuat().UnrotateVector(FVector::CrossProduct(FVector::UpVector, Away).GetSafeNormal());
	FallElapsed = 0.f;
	TreeVisual->SetVisibility(true);
	SetActorTickEnabled(true);
	if (Settings.FellingEffect)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Settings.FellingEffect, LeafLocation);
	}
	DropItems(Away);
	if (AKitchenGladeRegion* Region = Cast<AKitchenGladeRegion>(GetAttachParentActor())) Region->RefreshDevelopmentProgress();
	GI->SaveGameData();
}

void AChoppableTree::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bFelled)
	{
		ShakeElapsed += DeltaSeconds;
		const float Envelope = FMath::Max(0.f, 1.f - ShakeElapsed / Settings.ShakeDuration);
		const float Angle = FMath::Sin(ShakeElapsed * 42.f) * Settings.ShakeAngle * Envelope;
		TreeVisual->SetRelativeRotation(FRotator(Angle, 0.f, -Angle * 0.6f));
		if (ShakeElapsed >= Settings.ShakeDuration)
		{
			TreeVisual->SetRelativeRotation(FRotator::ZeroRotator);
			SetActorTickEnabled(false);
		}
		return;
	}

	FallElapsed += DeltaSeconds;
	const float Alpha = FMath::Clamp(FallElapsed / Settings.FallDuration, 0.f, 1.f);
	TreeVisual->SetRelativeRotation(FQuat(FallAxis, Alpha * Alpha * HALF_PI));
	const float FadeStart = Settings.FallDuration + Settings.FallenHoldDuration;
	const float Fade = 1.f - FMath::Clamp((FallElapsed - FadeStart) / Settings.FadeDuration, 0.f, 1.f);
	for (UMaterialInstanceDynamic* Material : FadeMaterials) Material->SetScalarParameterValue(TEXT("TreeFade"), Fade);
	if (ChopMarkInstance) ChopMarkInstance->SetScalarParameterValue(TEXT("MarkOpacity"), Fade);
	if (Fade <= 0.f) ClearTreeVisuals();
}

void AChoppableTree::DropItems(const FVector& AwayDirection)
{
	FRandomStream Random(GenerationSeed);
	for (const FTreeChoppingDrop& Drop : Settings.Drops)
	{
		if (!Drop.ItemClass) continue;
		for (int32 Index = 0; Index < Drop.Count; ++Index)
		{
			const float Angle = 2.f * PI * Index / Drop.Count;
			const FVector Spread(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
			const FVector Location = GetActorLocation() + Spread * 70.f + FVector(0.f, 0.f, 65.f);
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (AItemActor* Item = GetWorld()->SpawnActor<AItemActor>(Drop.ItemClass, Location, FRotator(0.f, Random.FRandRange(-180.f, 180.f), 0.f), Params))
			{
				Item->EnablePhysicsDrop();
				Item->ItemMesh->AddImpulse((Spread + AwayDirection) * 80.f + FVector(0.f, 0.f, 110.f), NAME_None, true);
			}
		}
	}
}
