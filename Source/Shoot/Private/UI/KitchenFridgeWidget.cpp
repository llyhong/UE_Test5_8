#include "UI/KitchenFridgeWidget.h"
#include "UI/RecipeCards.h"
#include "UI/MenuNavigation.h"
#include "ShootCharacter.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/BackgroundBlur.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "EngineUtils.h"
#include "Game/BaseGameInstance.h"
#include "Game/ShopGrowth.h"
#include "GameFramework/PlayerController.h"
#include "Machine/FridgeStock.h"
#include "Machine/StorageWarehouse.h"
namespace
{
	const FLinearColor FridgeInk = FColor::FromHex(TEXT("213F3AFF"));
	const FLinearColor Enamel = FColor::FromHex(TEXT("41796FFF"));
	const FLinearColor Liner = FColor::FromHex(TEXT("E5E7D5FF"));
	constexpr int32 ShelfColumns = 5;
	constexpr int32 VisibleShelves = 3;
	UBorder* Surface(UWidgetTree& Tree, FLinearColor Color, float Radius, FMargin Padding)
	{
		auto* Border = Tree.ConstructWidget<UBorder>();
		Border->SetBrush(FSlateRoundedBoxBrush(Color, Radius));
		Border->SetPadding(Padding);
		return Border;
	}
	void Place(UCanvasPanel* Canvas, UWidget* Child, FAnchors Anchors, FMargin Offsets = FMargin(0))
	{
		auto* Slot = Canvas->AddChildToCanvas(Child);
		Slot->SetAnchors(Anchors);
		Slot->SetOffsets(Offsets);
	}
	UTextBlock* Label(UWidgetTree& Tree, const FString& String, int32 Size)
	{
		auto* Text = Tree.ConstructWidget<UTextBlock>();
		Text->SetText(FText::FromString(String));
		auto Font = Text->GetFont();
		Font.Size = Size;
		Text->SetFont(Font);
		Text->SetColorAndOpacity(FridgeInk);
		Text->SetJustification(ETextJustify::Center);
		return Text;
	}
}

void UKitchenFridgeWidget::Open(AShootCharacter& Character)
{
	Player = &Character;
	auto* PC = GetOwningPlayer();
	bPreviousCursor = PC->bShowMouseCursor;
	Phase = EPhase::Approach;
	PrepareCamera(Character);
	SetIsFocusable(true);
	AddToPlayerScreen(80);
	HideGameplayUI();
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(TakeWidget());
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = false;
}

TSharedRef<SWidget> UKitchenFridgeWidget::RebuildWidget()
{
	auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;
	Place(Root, Surface(*WidgetTree, FLinearColor::Transparent, 0, FMargin(0)), FAnchors(0,0,1,1));
	Backdrop = WidgetTree->ConstructWidget<UBackgroundBlur>();
	Backdrop->SetBlurStrength(7.f);
	Backdrop->SetLowQualityFallbackBrush(FSlateRoundedBoxBrush(FLinearColor(.025f, .04f, .04f, .5f), 0.f));
	Backdrop->SetVisibility(ESlateVisibility::Collapsed);
	Place(Root, Backdrop, FAnchors(0,0,1,1));
	Panel = WidgetTree->ConstructWidget<UCanvasPanel>();
	Place(Root, Panel, FAnchors(.25f,.15f,.75f,.85f));
	Panel->SetVisibility(ESlateVisibility::Collapsed);
	auto* Shell = Surface(*WidgetTree, Enamel, 24, FMargin(9));
	Place(Panel, Shell, FAnchors(0,0,1,1));
	auto* Card = Surface(*WidgetTree, Liner, 17, FMargin(18,10));
	Shell->SetContent(Card);
	auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Card->SetContent(Column);
	Column->AddChild(Label(*WidgetTree, TEXT("冷藏室"), 23));
	Status = Label(*WidgetTree, TEXT("选择食材，取一份到手中"), 12);
	Column->AddChild(Status);
	ShelfScroll = WidgetTree->ConstructWidget<UScrollBox>();
	ShelfScroll->SetAllowOverscroll(false);
	ShelfScroll->SetScrollbarThickness(FVector2D(6, 6));
	Column->AddChildToVerticalBox(ShelfScroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	ShelfListSize = WidgetTree->ConstructWidget<USizeBox>();
	ShelfScroll->AddChild(ShelfListSize);
	Shelves = WidgetTree->ConstructWidget<UVerticalBox>();
	ShelfListSize->SetContent(Shelves);
	auto* Footer = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(Footer)->SetHorizontalAlignment(HAlign_Right);
	DepositButton = WidgetTree->ConstructWidget<UButton>();
	DepositButton->SetContent(Label(*WidgetTree, TEXT("存入背包里的物品"), 15));
	DepositButton->OnClicked.AddDynamic(this, &UKitchenFridgeWidget::Deposit);
	Footer->AddChild(DepositButton);
	auto* Done = WidgetTree->ConstructWidget<UButton>();
	MenuNavigation::Back(WidgetTree, Done);
	Done->OnClicked.AddDynamic(this, &UKitchenFridgeWidget::Close);
	Footer->AddChild(Done);
	DoorCover = Surface(*WidgetTree, Enamel, 22, FMargin(0));
	Place(Panel, DoorCover, FAnchors(0,0,1,1));
	DoorCover->SetRenderTransformPivot(FVector2D(1,.5));
	auto* DoorFace = WidgetTree->ConstructWidget<UCanvasPanel>();
	DoorCover->SetContent(DoorFace);
	Place(DoorFace, Surface(*WidgetTree, FColor::FromHex(TEXT("D5C8A3FF")), 8, FMargin(0)),
		FAnchors(.09f,.4f,.12f,.64f));
	Place(DoorFace, Surface(*WidgetTree, FridgeInk, 1, FMargin(0)), FAnchors(.01f,.26f,.99f,.265f));
	DoorCover->SetVisibility(ESlateVisibility::Collapsed);
	return Super::RebuildWidget();
}

void UKitchenFridgeWidget::Refresh()
{
	if (!Player.IsValid() || !Player->CanUseFridge()) return;
	auto& Fridge = *Player->ActiveFridge.Get();
	const auto* GI = Fridge.GetGameInstance<UBaseGameInstance>();
	TSet<int32> Needed;
	TSet<int32> OrderedDishes;
	if (GI && GI->foodSystem)
	{
		for (TActorIterator<AOrderSystem> It(GetWorld()); It; ++It)
			for (const UOrderHandle* Order : It->waitList)
				if (IsValid(Order) && !Order->IsExpired())
					for (int32 Dish : Order->GetOrderData().FoodIDs)
					{
						OrderedDishes.Add(Dish);
						Needed.Append(GI->foodSystem->GetFoodItemIDs(Dish));
					}
	}
	DepositButton->SetVisibility(!Fridge.IsLockedWhileOpen() && Player->GetInventoryCount() > 0
		? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	Shelves->ClearChildren();
	TArray<FFridgeIngredient> Stock;
	for (AItemActor* Meal : Fridge.ChilledMeals)
	{
		if (!IsValid(Meal)) continue;
		auto& Entry = Stock.AddDefaulted_GetRef();
		Entry.PreparedMeal = Meal;
		Entry.ItemID = Meal->FoodIdArray.IsEmpty() ? Meal->GetMenuFoodID() : Meal->FoodIdArray[0];
		TArray<FString> Names;
		if (GI)
		{
			for (int32 ID : Meal->FoodIdArray) Names.Add(ShopGrowth::DishName(*GI, ID));
			if (Names.IsEmpty()) Names.Add(ShopGrowth::DishName(*GI, Entry.ItemID));
		}
		Entry.Name = Names.IsEmpty() ? TEXT("冷藏成品") : FString::Join(Names, TEXT("、"));
		Entry.Quantity = 1; // Each tile represents a specific plate, including its quality.
	}
	Stock.Append(FridgeStock::Read(Fridge));
	const int32 RowCount = FMath::Max(VisibleShelves, FMath::DivideAndRoundUp(Stock.Num(), ShelfColumns));
	for (int32 RowIndex = 0; RowIndex < RowCount; ++RowIndex)
	{
		auto* Recess = Surface(*WidgetTree, FLinearColor::Transparent, 0, FMargin(0));
		auto* RecessSlot = Shelves->AddChildToVerticalBox(Recess);
		RecessSlot->SetPadding(FMargin(0, 4, 0, 0));
		RecessSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		Recess->SetContent(Row);
		for (int32 ColumnIndex = 0; ColumnIndex < ShelfColumns; ++ColumnIndex)
		{
			const int32 Index = RowIndex * ShelfColumns + ColumnIndex;
			auto* Cell = Surface(*WidgetTree, FLinearColor::Transparent, 0, FMargin(0));
			Cell->SetClipping(EWidgetClipping::ClipToBounds);
			auto* CellSlot = Row->AddChildToHorizontalBox(Cell);
			CellSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			CellSlot->SetPadding(FMargin(2, 1));
			if (!Stock.IsValidIndex(Index)) continue;
			auto* CardFit = WidgetTree->ConstructWidget<UScaleBox>();
			CardFit->SetStretch(EStretch::ScaleToFit);
			Cell->SetContent(CardFit);
			const auto& Entry = Stock[Index];
			if (AItemActor* Meal = Entry.PreparedMeal.Get())
			{
				bool bOrdered = OrderedDishes.Contains(Entry.ItemID);
				for (int32 ID : Meal->FoodIdArray) bOrdered |= OrderedDishes.Contains(ID);
				CardFit->SetContent(MakeIngredientCell(Entry, GI && GI->foodSystem ? GI->foodSystem->GetFoodIcon(Entry.ItemID) : nullptr, bOrdered));
				continue;
			}
			const auto* Info = Entry.Row.GetRow<FItemActorInfo>(TEXT("FridgeIcon"));
			UTexture2D* Icon = Info ? Info->Icon.Get() : nullptr;
			if (!Icon && GI && GI->foodSystem) Icon = GI->foodSystem->GetItemFoodIcon(Entry.ItemID);
			CardFit->SetContent(MakeIngredientCell(Entry, Icon, Needed.Contains(Entry.ItemID)));
		}
	}
	SizeShelfList();
	ShelfScroll->SetScrollBarVisibility(RowCount > VisibleShelves ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	Status->SetText(FText::FromString(Stock.IsEmpty() ? TEXT("冰箱里还没有可取的食材") :
		RowCount > VisibleShelves ? TEXT("向下滚动查看更多食材") : TEXT("选择食材，取一份到手中")));
}

void UKitchenFridgeWidget::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	if (Phase == EPhase::Select) SizeShelfList();
}

void UKitchenFridgeWidget::SizeShelfList()
{
	const float ViewHeight = ShelfScroll->GetCachedGeometry().GetLocalSize().Y;
	if (ViewHeight <= 0.f) return;
	const float Height = ViewHeight * Shelves->GetChildrenCount() / VisibleShelves;
	if (!FMath::IsNearlyEqual(Height, ShelfListSize->GetHeightOverride(), .05f))
		ShelfListSize->SetHeightOverride(Height);
}

UFridgeIngredientButton* UKitchenFridgeWidget::MakeIngredientCell(const FFridgeIngredient& Entry, UTexture2D* Icon, bool bNeeded)
{
	auto* Button = WidgetTree->ConstructWidget<UFridgeIngredientButton>();
	Button->Menu = this;
	Button->Ingredient = Entry.ItemClass;
	Button->PreparedMeal = Entry.PreparedMeal;
	Button->OnClicked.AddDynamic(Button, &UFridgeIngredientButton::SelectIngredient);
	Button->SetIsEnabled(Entry.Quantity != 0);
	Button->SetToolTipText(FText::FromString(bNeeded ? Entry.Name + TEXT(" · 订单需要") : Entry.Name));
	if (auto* Meal = Entry.PreparedMeal.Get())
		Button->SetToolTipText(FText::FromString(FString::Printf(TEXT("%s · 占用一只碟子\n已复热 %d 次，口感 %.0f%% · %s"), *Entry.Name, Meal->ReheatCount, Meal->GetTastePercent(),
			Meal->bNeedsReheating ? TEXT("取出后需复热") : TEXT("取出后可直接上桌"))));
	auto* Face = RecipeCards::Build(WidgetTree, Button, Entry.Name, Icon, true, false);
	auto Tag = [&](FString Caption, float X, float Y, float Width)
	{
		auto* Badge = Surface(*WidgetTree, FridgeInk, 8, FMargin(2,0));
		auto* Text = Label(*WidgetTree, Caption, 12);
		Text->SetColorAndOpacity(FLinearColor::White);
		Badge->SetContent(Text);
		Place(Face,Badge,FAnchors(0,0),FMargin(X,Y,Width,20));
	};
	Tag(Entry.Quantity < 0 ? TEXT("∞") : FString::Printf(TEXT("×%d"),Entry.Quantity),80,6,48);
	if (bNeeded) Tag(TEXT("订单"),5,6,40);
	if (auto* Meal = Entry.PreparedMeal.Get())
		Tag(Meal->bNeedsReheating ? TEXT("待加热") : TEXT("可直送"),7,85,56);
	return Button;
}

void UFridgeIngredientButton::SelectIngredient()
{
	if (!Menu.IsValid()) return;
	if (Ingredient) Menu->Select(Ingredient);
	else Menu->SelectMeal(PreparedMeal.Get());
}

void UKitchenFridgeWidget::SelectMeal(AItemActor* Meal)
{
	if (Phase != EPhase::Select) return;
	if (!Player.IsValid() || !Player->CanUseFridge()) { Close(); return; }
	if (Player->ActiveFridge->TakeMeal(*Player.Get(), Meal)) RequestClose();
	else Refresh();
}

void UKitchenFridgeWidget::Select(TSubclassOf<AItemActor> Ingredient)
{
	if (Phase != EPhase::Select) return;
	if (!Player.IsValid() || !Player->CanUseFridge()) { Close(); return; }
	if (!Player->TakeFridgeIngredient(Ingredient))
	{
		Refresh();
		Status->SetText(FText::FromString(TEXT("这份食材暂时取不到，请重新选择")));
	}
}

void UKitchenFridgeWidget::Deposit()
{
	if (Phase != EPhase::Select) return;
	if (!Player.IsValid() || !Player->CanUseFridge()) { Close(); return; }
	Player->ActiveFridge->DepositFromInventory(Player.Get());
	Refresh();
}

void UKitchenFridgeWidget::Close()
{
	if (Player.IsValid()) RequestClose();
	else RemoveFromParent();
}

FReply UKitchenFridgeWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Key)
{
	if (Key.GetKey() == EKeys::Escape || Key.GetKey() == EKeys::Gamepad_FaceButton_Right)
	{
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Key);
}

void UKitchenFridgeWidget::NativeDestruct()
{
	RestoreScene();
	Super::NativeDestruct();
}
