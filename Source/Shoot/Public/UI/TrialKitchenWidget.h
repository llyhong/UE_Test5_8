#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TrialKitchenWidget.generated.h"

enum class ETrialMethod : uint8;
class AResearchStove;
class AStorageWarehouse;
class SVerticalBox;

class AShootCharacter;
namespace TrialKitchen
{
	struct FChoice { int32 ID; bool bBasket; };
	AStorageWarehouse* FindFridge(AResearchStove* Station);
	TMap<int32, int32> Stock(AShootCharacter* Player, AStorageWarehouse* Fridge, bool bBasket);
	bool Submit(AShootCharacter* Player, AResearchStove* Stove, AStorageWarehouse* Fridge,
		const TArray<FChoice>& Choices, ETrialMethod Method, FString& Notice);
}

UCLASS()
class SHOOT_API UTrialKitchenWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	static void Open(APlayerController* PC, AResearchStove* Station);
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual FReply NativeOnKeyDown(const FGeometry&, const FKeyEvent&) override;
	virtual void NativeDestruct() override;
private:
	TArray<TrialKitchen::FChoice> Choices;
	TWeakObjectPtr<AResearchStove> Stove;
	TWeakObjectPtr<AStorageWarehouse> Fridge;
	TSharedPtr<SVerticalBox> Rows;
	FString Notice;
	void Refresh();
	FReply Cook(ETrialMethod Method);
};
