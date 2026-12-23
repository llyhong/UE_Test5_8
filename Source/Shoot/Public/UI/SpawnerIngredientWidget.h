#pragma once
#include "CommonActivatableWidget.h"
#include "Components/Button.h"
#include "SpawnerIngredientWidget.generated.h"

class AFoodSpawner;
class AShootCharacter;
class USpawnerIngredientWidget;

UCLASS()
class SHOOT_API USpawnerIngredientButton : public UButton
{
	GENERATED_BODY()
public:
	TWeakObjectPtr<USpawnerIngredientWidget> Menu;
	int32 ItemID = INDEX_NONE;
	UFUNCTION() void Choose();
};

/** A small, clickable ingredient picker projected above its crate for the owning player. */
UCLASS()
class SHOOT_API USpawnerIngredientWidget : public UCommonActivatableWidget
{
	GENERATED_BODY()
public:
	void Open(AFoodSpawner& Target, AShootCharacter& Character);
	void Select(int32 ItemID);
	UFUNCTION() void Close();
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual void NativeDestruct() override;
private:
	friend class FSpawnerSelectionFlowTest;
	void Refresh();
	void RestoreInput();
	TWeakObjectPtr<AFoodSpawner> Spawner;
	TWeakObjectPtr<AShootCharacter> Player;
	UPROPERTY() TObjectPtr<class UBorder> Panel;
	UPROPERTY() TObjectPtr<class UUniformGridPanel> Grid;
	UPROPERTY() TObjectPtr<class UTextBlock> Status;
	FString LastSignature;
	float RefreshElapsed = 0.f;
	bool bInputCaptured = false;
	bool bPreviousCursor = false;
};
