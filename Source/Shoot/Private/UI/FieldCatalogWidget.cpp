#include "UI/FieldCatalogWidget.h"
#include "UI/RecipeBookWidget.h"
#include "UI/ShopScreenWidget.h"
#include "Game/BaseGameInstance.h"
#include "Game/FoodSystem.h"
#include "Game/MenuShopping.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/NativeWidgetHost.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Colors/SSimpleGradient.h"

namespace
{
	const FLinearColor Ink(FColor(65,59,44)), Muted(FColor(110,107,85)), Cream(FColor(255,249,220)), Sea(FColor(80,133,131));
	void Place(UCanvasPanel* Canvas, UWidget* Widget, float X, float Y, float W, float H)
	{
		auto* Slot = Canvas->AddChildToCanvas(Widget);
		Slot->SetPosition(FVector2D(X,Y));
		Slot->SetSize(FVector2D(W,H));
	}
	UTextBlock* Label(UWidgetTree* Tree, const FString& Value, int32 Size, FLinearColor Color = Ink)
	{
		auto* Text = Tree->ConstructWidget<UTextBlock>();
		Text->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"),Size));
		Text->SetText(FText::FromString(Value));
		Text->SetColorAndOpacity(Color);
		Text->SetVisibility(ESlateVisibility::HitTestInvisible);
		return Text;
	}
	URecipeChoiceButton* Button(UWidgetTree* Tree, FSimpleDelegate Action, FLinearColor Color, const FString& Caption = {})
	{
		auto* B = Tree->ConstructWidget<URecipeChoiceButton>();
		B->Bind(MoveTemp(Action));
		auto Style = B->GetStyle();
		Style.SetNormal(FSlateRoundedBoxBrush(Color,28.f));
		Style.SetHovered(FSlateRoundedBoxBrush(FMath::Lerp(Color,Cream,.22f),28.f,Sea,2.f));
		Style.SetPressed(FSlateRoundedBoxBrush(Color*.85f,28.f));
		Style.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(FColor(158,151,131)),28.f));
		Style.SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
		B->SetStyle(Style);
		if (!Caption.IsEmpty()) B->SetContent(Label(Tree,Caption,17,Cream));
		return B;
	}
	UWidget* Art(UWidgetTree* Tree, const FFieldCatalogEntry& Entry, float Size)
	{
		if (!Entry.Icon)
		{
			auto* Fallback = Label(Tree,Entry.bKnown ? Entry.Name.Left(1) : TEXT("?"),Size*.42f,Muted);
			Fallback->SetJustification(ETextJustify::Center);
			return Fallback;
		}
		auto* Image = Tree->ConstructWidget<UImage>();
		Image->SetBrushFromTexture(Entry.Icon);
		if (!Entry.bKnown) Image->SetColorAndOpacity(FLinearColor(.012f,.012f,.012f,.36f));
		return Image;
	}
}
UWidget* FieldCatalog::Paper(UWidgetTree* Tree)
{
	auto* Host = Tree->ConstructWidget<UNativeWidgetHost>();
	Host->SetContent(SNew(SSimpleGradient)
		.StartColor(FLinearColor(FColor(166,212,224)))
		.EndColor(FLinearColor(FColor(247,244,216))).Orientation(Orient_Horizontal));
	Host->SetVisibility(ESlateVisibility::HitTestInvisible);
	return Host;
}

TSharedRef<SWidget> UFieldCatalogWidget::RebuildWidget()
{
	if (!Canvas)
	{
		Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Canvas;
		Draw();
	}
	return Super::RebuildWidget();
}

void UFieldCatalogWidget::SetEntries(FString InTitle, TArray<FFieldCatalogEntry> InEntries, bool bKeepSelection)
{
	const int32 Previous = bKeepSelection && Entries.IsValidIndex(Selected) ? Entries[Selected].ID : INDEX_NONE;
	Title = MoveTemp(InTitle);
	Entries = MoveTemp(InEntries);
	Selected = Entries.IndexOfByPredicate([Previous](const auto& Entry){return Entry.ID == Previous;});
	if (bSidePreview && !Entries.IsEmpty() && Selected == INDEX_NONE) Selected = 0;
	if (bSidePreview && bKeepSelection && GridScroll) ListOffset = GridScroll->GetScrollOffset();
	if (!bKeepSelection) ListOffset = 0;
	Draw();
}

void UFieldCatalogWidget::LoadGuide(bool bRecipes)
{
	TArray<FFieldCatalogEntry> Rows;
	auto* GI = GetGameInstance<UBaseGameInstance>();
	auto* Foods = GI ? GI->foodSystem.Get() : nullptr;
	if (Foods && bRecipes)
	{
		for (int32 ID : Foods->GetAllFoodIDs())
		{
			const auto Recipe = Foods->GetMenuData(ID);
			if (!Recipe.CookedActorClass || Recipe.MenuItems.IsEmpty()) continue;
			auto& Row = Rows.AddDefaulted_GetRef();
			Row.ID = ID;
			Row.bKnown = GI->IsRecipeUnlocked(ID);
			Row.Icon = Recipe.MenuIcon;
			if (!Row.bKnown) continue;
			Row.Name = Recipe.FoodName;
			if (!Row.Icon) Row.Icon = Foods->GetFoodIcon(ID);
			Row.Section = FString::Printf(TEXT("售价   %d 金币"),Recipe.Price);
			TArray<int32> IDs;
			Recipe.MenuItems.GetKeys(IDs);
			IDs.Sort();
			TArray<FString> Parts;
			for (int32 Item : IDs)
				Parts.Add(FString::Printf(TEXT("%s × %d"),*Foods->GetItemDisplayName(Item),Recipe.MenuItems[Item]));
			Row.Description = FString::Join(Parts,TEXT("、"));
			const int32 Portions = MenuShopping::Portions(GetWorld(),Recipe.MenuItems);
			Row.Description += Portions == MAX_int32 ? TEXT("\n库存供应不限") : FString::Printf(TEXT("\n库存够卖 %d 份"),Portions);
		}
	}
	else if (Foods && Foods->ItemInfoTable)
	{
		for (const FName Key : Foods->ItemInfoTable->GetRowNames())
		{
			const auto* Info = Foods->ItemInfoTable->FindRow<FItemActorInfo>(Key,TEXT("Ingredient guide"));
			if (!Info) continue;
			const int32 ID = Info->ResolveItemID(Key);
			if (ID < 0) continue;
			auto& Row = Rows.AddDefaulted_GetRef();
			Row.ID = ID;
			Row.bKnown = GI->IsItemDiscovered(Key);
			Row.Icon = Info->Icon;
			if (!Row.bKnown) continue;
			Row.Name = Foods->GetItemDisplayName(ID);
			bool bSold = false;
			UShopScreenWidget::GetIngredientPrice(ID,bSold);
			Row.Section = Info->bWildOnly ? TEXT("野外采集") : bSold ? TEXT("商城供应") : TEXT("食材");
			if (ID == 0) Row.Section = TEXT("向阳坡采集 · 商城供应");
			if (ID == 10) Row.Section = TEXT("林边果树");
			if (ID == 11) Row.Section = TEXT("林下采集");
			Row.Description = Info->ItemDes != Row.Name ? Info->ItemDes : FString();
			if (ID == 10) Row.Description = TEXT("果肉清甜，加热后香味更浓。");
			if (ID == 11) Row.Description = TEXT("菌盖柔软，掰开时有股浓浓的鲜香。");
		}
		Rows.Sort([](const auto& A,const auto& B){return A.ID < B.ID;});
	}
	int32 Known = 0;
	for (const auto& Entry : Rows) if (Entry.bKnown) ++Known;
	const FString Heading = FString::Printf(TEXT("%s    %d / %d"),bRecipes ? TEXT("已学食谱") : TEXT("已发现食材"),Known,Rows.Num());
	SetEntries(Heading,MoveTemp(Rows));
}

void UFieldCatalogWidget::Select(int32 Index)
{
	if (!Entries.IsValidIndex(Index)) return;
	if (GridScroll) ListOffset = GridScroll->GetScrollOffset();
	Selected = Index;
	Draw();
}
void UFieldCatalogWidget::Back()
{
	Selected = INDEX_NONE;
	Draw();
}
void UFieldCatalogWidget::Move(int32 Direction)
{
	if (!Entries.IsEmpty()) Select((Selected+Direction+Entries.Num())%Entries.Num());
}
void UFieldCatalogWidget::Purchase()
{
	if (Entries.IsValidIndex(Selected) && Entries[Selected].bCanBuy) OnPurchase.ExecuteIfBound(Entries[Selected].ID);
}

void UFieldCatalogWidget::Draw()
{
	if (!Canvas) return;
	Canvas->ClearChildren();
	GridScroll = nullptr;
	auto* Tree = WidgetTree.Get();
	Place(Canvas,Label(Tree,Title,22,Sea),14,3,950,43);
	if (bSidePreview || !Entries.IsValidIndex(Selected))
	{
		if (Entries.IsEmpty()) { Place(Canvas,Label(Tree,TEXT("暂无条目"),20,Muted),18,95,450,50); return; }
		GridScroll = Tree->ConstructWidget<UScrollBox>();
		const int32 Columns = bSidePreview ? 4 : 6;
		Place(Canvas,GridScroll,0,52,bSidePreview ? 884 : 1316,422);
		auto* Grid = Tree->ConstructWidget<UUniformGridPanel>();
		GridScroll->AddChild(Grid);
		Grid->SetSlotPadding(FMargin(5,4));
		for (int32 Index=0; Index<Entries.Num(); ++Index)
		{
			const auto& E = Entries[Index];
			auto* Tile = Button(Tree,FSimpleDelegate::CreateUObject(this,&UFieldCatalogWidget::Select,Index),FLinearColor(1,1,.88f,.32f));
			if (bSidePreview && Index == Selected)
			{
				auto SelectedStyle = Tile->GetStyle();
				const auto Active = FSlateRoundedBoxBrush(Cream.CopyWithNewOpacity(.75f),28.f,Sea,3.f);
				SelectedStyle.SetNormal(Active).SetHovered(Active);
				Tile->SetStyle(SelectedStyle);
			}
			auto* Size = Tree->ConstructWidget<USizeBox>();
			Size->SetWidthOverride(201); Size->SetHeightOverride(145);
			auto* Face = Tree->ConstructWidget<UCanvasPanel>();
			Size->SetContent(Face); Tile->SetContent(Size);
			Place(Face,Art(Tree,E,90),56,6,90,90);
			if (!E.TileBadge.IsEmpty())
			{
				auto* Badge = Tree->ConstructWidget<UBorder>();
				Badge->SetBrush(FSlateRoundedBoxBrush(Sea,10.f));
				Badge->SetPadding(FMargin(0));
				Badge->SetHorizontalAlignment(HAlign_Center);
				Badge->SetVerticalAlignment(VAlign_Center);
				Badge->SetContent(Label(Tree,E.TileBadge,12,Cream));
				Place(Face,Badge,146,4,55,24);
			}
			auto* Name = Label(Tree,E.bKnown ? E.Name : TEXT("???"),17,E.bKnown ? Ink : Muted);
			Name->SetJustification(ETextJustify::Center);
			Place(Face,Name,3,105,195,36);
			Grid->AddChildToUniformGrid(Tile,Index/Columns,Index%Columns)->SetHorizontalAlignment(HAlign_Left);
		}
		GridScroll->SetScrollOffset(ListOffset);
		if (bSidePreview && Entries.IsValidIndex(Selected))
		{
			const auto& Dish = Entries[Selected];
			auto* Panel = Tree->ConstructWidget<UBorder>();
			Panel->SetBrush(FSlateRoundedBoxBrush(Cream.CopyWithNewOpacity(.76f),28.f));
			Place(Canvas,Panel,912,0,404,478);
			Place(Canvas,Art(Tree,Dish,216),1006,24,216,216);
			auto CenterLabel = [&](const FString& Value,int32 Size,FLinearColor Color,float Y,float Height)
			{
				auto* Text = Label(Tree,Value,Size,Color);
				Text->SetJustification(ETextJustify::Center);
				Text->SetAutoWrapText(true);
				Place(Canvas,Text,928,Y,372,Height);
			};
			CenterLabel(Dish.Name,28,Ink,251,48);
			CenterLabel(Dish.Section,18,Sea,305,34);
			CenterLabel(Dish.Description,16,Muted,349,60);
			auto* Action = Button(Tree,FSimpleDelegate::CreateUObject(this,&UFieldCatalogWidget::Purchase),Sea,Dish.Action);
			Action->SetIsEnabled(Dish.bCanBuy);
			Place(Canvas,Action,976,412,276,50);
		}
		return;
	}
	const auto& E = Entries[Selected];
	Place(Canvas,Art(Tree,E,290),161,85,290,290);
	Place(Canvas,Label(Tree,FString::Printf(TEXT("%03d"),E.ID),16,Muted),653,66,190,31);
	Place(Canvas,Label(Tree,E.bKnown ? E.Name : TEXT("???"),36),650,98,550,64);
	auto* Rule = Tree->ConstructWidget<UBorder>();
	Rule->SetBrush(FSlateRoundedBoxBrush(Sea.CopyWithNewOpacity(.45f),1.f));
	Place(Canvas,Rule,653,175,535,2);
	Place(Canvas,Label(Tree,E.bKnown ? E.Section : TEXT("尚未发现"),21),653,203,543,46);
	auto* Text = Label(Tree,E.bKnown ? E.Description : FString(),19,Muted);
	Text->SetAutoWrapText(true);
	Place(Canvas,Text,653,261,532,135);
	if (!E.Action.IsEmpty())
	{
		auto* Buy = Button(Tree,FSimpleDelegate::CreateUObject(this,&UFieldCatalogWidget::Purchase),Sea,E.Action);
		Buy->SetIsEnabled(E.bCanBuy);
		Place(Canvas,Buy,652,405,300,55);
	}
	Place(Canvas,Button(Tree,FSimpleDelegate::CreateUObject(this,&UFieldCatalogWidget::Back),Ink,TEXT("返回列表")),1150,0,154,46);
	Place(Canvas,Button(Tree,FSimpleDelegate::CreateUObject(this,&UFieldCatalogWidget::Move,-1),Ink,TEXT("‹")),5,221,52,52);
	Place(Canvas,Button(Tree,FSimpleDelegate::CreateUObject(this,&UFieldCatalogWidget::Move,1),Ink,TEXT("›")),1256,221,52,52);
}
