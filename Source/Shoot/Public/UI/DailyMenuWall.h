#pragma once

#include "Blueprint/UserWidget.h"
#include "GameFramework/Actor.h"
#include "DailyMenuWall.generated.h"

class AOrderSystem;
class UFieldCatalogWidget;
class UWidgetComponent;

UCLASS()
class SHOOT_API UDailyMenuPosters : public UUserWidget
{
	GENERATED_BODY()
public:
	UDailyMenuPosters(const FObjectInitializer& Initializer);
	void Draw(const TArray<int32>& Dishes, int32 Recommended);
protected:
	UPROPERTY() TObjectPtr<UTexture2D> ChefThumb;
	UPROPERTY() TObjectPtr<UTexture2D> PosterFrame;
	virtual TSharedRef<SWidget> RebuildWidget() override;
};

UCLASS(Blueprintable)
class SHOOT_API ADailyMenuWall : public AActor
{
	GENERATED_BODY()
public:
	ADailyMenuWall();
	bool InReach(const APawn& Pawn) const;
	FVector GetInteractionLocation() const;
	FVector GetPromptLocation() const;
	bool Open(APlayerController* Player);
protected:
	virtual void BeginPlay() override;
private:
	void BindOrders();
	void RefreshPosters();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Menu Wall", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UStaticMeshComponent> WallMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Menu Wall", meta=(AllowPrivateAccess="true"))
	TObjectPtr<class UBoxComponent> InteractionCollision;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Menu Wall", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UWidgetComponent> Posters;
	UPROPERTY() TWeakObjectPtr<AOrderSystem> Orders;
	FTimerHandle BindTimer;
	TArray<int32> Displayed;
	int32 DisplayedRecommendation = INDEX_NONE;
	bool bHasDrawn = false;
};

UCLASS()
class SHOOT_API UDailyMenuWallEditor : public UUserWidget
{
	GENERATED_BODY()
public:
	void Open(AOrderSystem* System);
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry&, const FKeyEvent&) override;
	virtual void NativeDestruct() override;
private:
	void Refresh();
	void ToggleDish(int32 ID);
	void Close();
	TWeakObjectPtr<AOrderSystem> Orders;
	UPROPERTY() TObjectPtr<UFieldCatalogWidget> Catalog;
	TSharedPtr<struct FFridgeHudMask> HudMask;
};
