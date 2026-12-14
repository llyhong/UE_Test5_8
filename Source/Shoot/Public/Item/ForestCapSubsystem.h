#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ForestCapSubsystem.generated.h"

// The web editor owns the placement markers. Only game worlds need the live plants.
UCLASS()
class SHOOT_API UForestCapSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
};
