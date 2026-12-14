#include "Item/ForestCapSubsystem.h"
#include "Item/Plant.h"
#include "Data/PlantInfo.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"

void UForestCapSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!InWorld.IsGameWorld())
	{
		return;
	}
	UDataTable* Plants = nullptr;
	for (TActorIterator<AStaticMeshActor> It(&InWorld); It; ++It)
	{
		AStaticMeshActor* Marker = *It;
		if (!Marker->ActorHasTag(TEXT("WebPlacementResource:mushroom")))
		{
			continue;
		}
		FString PointId;
		for (const FName& Tag : Marker->Tags)
		{
			FString Value = Tag.ToString();
			if (Value.RemoveFromStart(TEXT("WebPlacementId:")))
			{
				PointId = Value;
				break;
			}
		}
		if (PointId.IsEmpty())
		{
			continue;
		}
		if (!Plants)
		{
			Plants = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/Plants/DT_PlantInfo.DT_PlantInfo"));
			if (!Plants || !Plants->FindRow<FPlantInfo>(TEXT("forest_caps"), TEXT("ForestCap")))
			{
				return;
			}
		}
		const FTransform Pose(Marker->GetActorRotation(), Marker->GetActorLocation());
		APlant* Cap = InWorld.SpawnActorDeferred<APlant>(APlant::StaticClass(), Pose, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Cap)
		{
			Cap->PlantInfoRow.DataTable = Plants;
			Cap->PlantInfoRow.RowName = TEXT("forest_caps");
			Cap->PlantKeyOverride = FName(*(TEXT("web_") + PointId));
			Cap->FinishSpawning(Pose);
			Marker->SetActorHiddenInGame(true);
			Marker->SetActorEnableCollision(false);
		}
	}
}
