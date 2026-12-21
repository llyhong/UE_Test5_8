#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PowerConnectionPoint.generated.h"

class APowerCable;
class APawn;
class UStaticMeshComponent;

UCLASS(Blueprintable)
class SHOOT_API APowerConnectionPoint : public AActor
{
	GENERATED_BODY()

public:
	APowerConnectionPoint();
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Power Connection")
	TObjectPtr<UStaticMeshComponent> SocketMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Power Connection")
	bool bSource = false;

	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Power Connection")
	TObjectPtr<AActor> Building;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Power Connection", meta=(ClampMin="25", Units="cm"))
	float InteractionRadius = 145.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Power Connection")
	TSubclassOf<APowerCable> CableClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Power Connection")
	TSubclassOf<AActor> PoleClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Power Connection")
	FVector PoleOffset = FVector(0.f, -75.f, -80.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Power Connection")
	FVector PoleWireOffset = FVector(0.f, 0.f, 430.f);

	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Power Connection")
	TObjectPtr<AActor> ConnectionPole;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Power Connection")
	FLinearColor WireColor = FLinearColor(0.12f, 0.8f, 1.f);

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Power Connection")
	TObjectPtr<APowerCable> ConnectedCable;

	UFUNCTION(BlueprintPure, Category="Power Connection")
	bool CanInteract(APawn* Player) const;

	UFUNCTION(BlueprintPure, Category="Power Connection")
	FString GetInteractionLabel(APawn* Player) const;

	UFUNCTION(BlueprintCallable, Category="Power Connection")
	bool Interact(APawn* Player);

	AActor* EnsurePole();

private:
	bool bSpawnedPole = false;
};
