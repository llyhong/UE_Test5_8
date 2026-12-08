#pragma once

#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "KitchenFridgeWidget.generated.h"

class AItemActor;
class AShootCharacter;
class UKitchenFridgeWidget;

UCLASS()
class UFridgeIngredientButton : public UButton
{
	GENERATED_BODY()
public:
	TWeakObjectPtr<UKitchenFridgeWidget> Menu;
	UPROPERTY()
	TSubclassOf<AItemActor> Ingredient;
	TWeakObjectPtr<AItemActor> PreparedMeal;
	UFUNCTION()
	void SelectIngredient();
};

UCLASS()
class UKitchenFridgeWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	UKitchenFridgeWidget(const FObjectInitializer& Initializer);
	void Open(AShootCharacter& Character);
	void Select(TSubclassOf<AItemActor> Ingredient);
	void SelectMeal(AItemActor* Meal);
	void RequestClose();
	void AdvancePresentation(float DeltaTime);
	void RestoreScene();
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Key) override;
	virtual void NativeDestruct() override;
private:
	void Refresh();
	void SizeShelfList();
	UFridgeIngredientButton* MakeIngredientCell(const struct FFridgeIngredient& Entry, UTexture2D* Icon, bool bNeeded);
	UFUNCTION()
	void Deposit();
	UFUNCTION()
	void Close();
	TWeakObjectPtr<AShootCharacter> Player;
	UPROPERTY()
	TObjectPtr<class UVerticalBox> Shelves;
	UPROPERTY()
	TObjectPtr<class UScrollBox> ShelfScroll;
	UPROPERTY()
	TObjectPtr<class USizeBox> ShelfListSize;
	UPROPERTY()
	TObjectPtr<UTexture2D> ShelfLiner;
	UPROPERTY()
	TObjectPtr<class UCanvasPanel> Panel;
	UPROPERTY()
	TObjectPtr<class UBackgroundBlur> Backdrop;
	TSharedPtr<struct FFridgeHudMask> HudMask;
	UPROPERTY()
	TObjectPtr<class UBorder> DoorCover;
	UPROPERTY()
	TObjectPtr<class UTextBlock> Status;
	UPROPERTY()
	TObjectPtr<UButton> DepositButton;
	bool bPreviousCursor = false;
	enum class EPhase : uint8 { Approach, Select, Shutting, Return, Done };
	EPhase Phase = EPhase::Done;
	float Elapsed = 0.f;
	TWeakObjectPtr<class ACameraActor> Camera;
	TWeakObjectPtr<AActor> PreviousTarget;
	TWeakObjectPtr<class UStaticMeshComponent> SwingDoor;
	TWeakObjectPtr<class UStaticMeshComponent> CasePreview;
	FTransform StartView, NearView, ReturnStart, ModelTransform;
	TArray<TWeakObjectPtr<AActor>> HiddenForFridge;
	void HideForViewer(AActor* Actor);
	void RevealModels();
	void BeginReturn();
	void PrepareCamera(AShootCharacter& Character);
	void HideGameplayUI();
	void UpdateGameplayUIMask();
};
