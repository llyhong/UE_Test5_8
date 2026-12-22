#pragma once

#include "Blueprint/UserWidget.h"
#include "FieldCatalogWidget.generated.h"

class UCanvasPanel;
class UScrollBox;
class UWidgetTree;
class UTexture2D;

USTRUCT()
struct FFieldCatalogEntry
{
	GENERATED_BODY()
	int32 ID = INDEX_NONE;
	FString Name;
	FString Section;
	FString Description;
	FString SupplySummary;
	FString TileInfo;
	FString Action;
	FString SecondaryAction;
	FString TileBadge;
	bool bKnown = true;
	bool bCanBuy = false;
	UPROPERTY() TObjectPtr<UTexture2D> Icon;
};

namespace FieldCatalog
{
	inline const FVector2D PageSize(1600,900);
	inline const FVector2D ContentOrigin(142,196);
	inline const FVector2D ContentSize(1316,490);
	inline const FVector2D ShopPanelOrigin(100,162);
	inline const FVector2D ShopContentOrigin(142,281);
	inline const FVector2D ShopContentSize(1316,480);
	UWidget* Paper(UWidgetTree* Tree);
}

UCLASS()
class SHOOT_API UFieldCatalogWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetEntries(FString InTitle, TArray<FFieldCatalogEntry> InEntries, bool bKeepSelection = false);
	void LoadGuide(bool bRecipes);
	void Select(int32 Index);
	void UseShopGrid() { Columns = 6; }
	TDelegate<void(int32)> OnPurchase;
	TDelegate<void(int32)> OnSecondaryAction;
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
private:
	void Draw();
	void Purchase();
	UPROPERTY() TObjectPtr<UCanvasPanel> Canvas;
	UPROPERTY() TObjectPtr<UScrollBox> GridScroll;
	UPROPERTY() TArray<FFieldCatalogEntry> Entries;
	FString Title;
	int32 Selected = INDEX_NONE;
	float ListOffset = 0;
	int32 Columns = 4;
};
