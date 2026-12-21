#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PowerRoutingComponent.generated.h"

class APowerCable;
class APowerConnectionPoint;
class ACameraActor;
class APlayerController;

UCLASS(ClassGroup=(Shoot), meta=(BlueprintSpawnableComponent))
class SHOOT_API UPowerRoutingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPowerRoutingComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Power Routing")
	TObjectPtr<APowerCable> ActiveCable;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Power Routing")
	TObjectPtr<APowerConnectionPoint> SourcePoint;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Transient, Category="Power Routing")
	bool bPlayingConnectionShot = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Power Routing", meta=(ClampMin="100", Units="cm"))
	float MaxCableLength = 10000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Power Routing", meta=(ClampMin="1.5", ClampMax="10", Units="s"))
	float ConnectionShotSeconds = 4.f;

	UFUNCTION(BlueprintCallable, Category="Power Routing")
	bool BeginRouting(APowerConnectionPoint* Source);

	UFUNCTION(BlueprintCallable, Category="Power Routing")
	bool CompleteRouting(APowerConnectionPoint* Target);

	UFUNCTION(BlueprintCallable, Category="Power Routing")
	void CancelRouting();

	UFUNCTION(BlueprintCallable, Category="Power Routing")
	void FinishConnectionShot();

private:
	void UpdateDraggedCable();
	void BeginConnectionShot(APowerCable* Cable);
	void AdvanceConnectionShot(float DeltaTime);

	TArray<FVector> Trail;
	float RouteUpdateTime = 0.f;
	float ShotElapsed = 0.f;
	FTransform ShotStartView;
	FTransform ShotReturnView;

	UPROPERTY(Transient) TObjectPtr<APowerCable> ShotCable;
	UPROPERTY(Transient) TObjectPtr<ACameraActor> ShotCamera;
	TWeakObjectPtr<APlayerController> ShotController;
	TWeakObjectPtr<AActor> PreviousViewTarget;
	bool bLockedShotInput = false;
};
