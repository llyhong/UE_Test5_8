#pragma once

#include "Blueprint/UserWidget.h"
#include "ShopGrowthSign.generated.h"

class UBaseGameInstance;
class UBorder;
class UImage;
class UTextBlock;

UCLASS()
class UShopGrowthSign : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetDoor(int32 Rank, const FString& Name, bool bOpen);
	void SetMenu(const UBaseGameInstance& GI, int32 FoodID);
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
private:
	UPROPERTY()
	TObjectPtr<UBorder> Frame;
	UPROPERTY()
	TObjectPtr<UTextBlock> Title;
	UPROPERTY()
	TObjectPtr<UTextBlock> Caption;
	UPROPERTY()
	TObjectPtr<UImage> Illustration;
	FString DisplayKey;
};
