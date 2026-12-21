#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PowerCable.generated.h"

class USplineComponent;
class USplineMeshComponent;
class UStaticMesh;
class UMaterialInterface;
class UMaterialInstanceDynamic;

UCLASS(Blueprintable)
class SHOOT_API APowerCable : public AActor
{
	GENERATED_BODY()

public:
	APowerCable();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Power Cable")
	TObjectPtr<USplineComponent> CablePath;

	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Power Cable|Connections")
	TObjectPtr<AActor> StartActor;

	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Power Cable|Connections")
	TObjectPtr<AActor> EndActor;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power Cable|Connections", meta = (ToolTip = "Connection position in the start actor's local space"))
	FVector StartOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power Cable|Connections", meta = (ToolTip = "Connection position in the end actor's local space"))
	FVector EndOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power Cable|Appearance")
	TObjectPtr<UStaticMesh> TubeMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power Cable|Appearance")
	TObjectPtr<UMaterialInterface> CableMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power Cable|Appearance", meta = (ClampMin = "0.5", ClampMax = "30.0", Units = "cm"))
	float CableRadius = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power Cable|Appearance", meta = (ClampMin = "25.0", Units = "cm"))
	float SegmentLength = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power Cable|Power")
	bool bPowered = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power Cable|Power")
	FLinearColor PowerColor = FLinearColor(0.12f, 0.8f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power Cable|Power", meta = (ClampMin = "0.0", Units = "cm/s"))
	float FlowSpeed = 220.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power Cable|Power", meta = (ClampMin = "25.0", Units = "cm"))
	float PulseSpacing = 240.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power Cable|Power", meta = (ClampMin = "0.0", ClampMax = "20.0"))
	float GlowStrength = 4.f;

	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Power Cable")
	void RefreshCable();

	UFUNCTION(BlueprintCallable, Category = "Power Cable")
	void SetPowered(bool bInPowered);

	UFUNCTION(BlueprintCallable, Category = "Power Cable")
	void SetEnergizedDistance(float Distance);

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category = "Power Cable|Power")
	float EnergizedDistance = TNumericLimits<float>::Max();

private:
	bool UpdateConnections();
	void RebuildMeshes();
	void UpdatePowerMaterials();

	UPROPERTY(Transient)
	TArray<TObjectPtr<USplineMeshComponent>> CableSegments;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> CableMaterials;
};
