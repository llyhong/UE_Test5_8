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
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Colors/SSimpleGradient.h"

namespace
{
	const FLinearColor CatalogInk(FColor(65,59,44)), CatalogMuted(FColor(110,107,85)), CatalogCream(FColor(255,249,220)), Sea(FColor(80,133,131));
	void Place(UCanvasPanel* Canvas, UWidget* Widget, float X, float Y, float W, float H)
	{
		auto* Slot = Canvas->AddChildToCanvas(Widget);
		Slot->SetPosition(FVector2D(X,Y));
		Slot->SetSize(FVector2D(W,H));
	}
	UTextBlock* Label(UWidgetTree* Tree, const FString& Value, int32 Size, FLinearColor Color = CatalogInk)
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
		Style.SetHovered(FSlateRoundedBoxBrush(FMath::Lerp(Color,CatalogCream,.22f),28.f,Sea,2.f));
		Style.SetPressed(FSlateRoundedBoxBrush(Color*.85f,28.f));
		Style.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(FColor(158,151,131)),28.f));
		Style.SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
		B->SetStyle(Style);
		if (!Caption.IsEmpty()) B->SetContent(Label(Tree,Caption,17,CatalogCream));
		return B;
	}
	UWidget* Art(UWidgetTree* Tree, const FFieldCatalogEntry& Entry, float Size)
	{
		if (!Entry.Icon)
		{
			auto* Fallback = Label(Tree,Entry.bKnown ? Entry.Name.Left(1) : TEXT("?"),Size*.42f,CatalogMuted);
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

UFieldCatalogWidget::UFieldCatalogWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bSupportsActivationFocus = false;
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
	if (bKeepSelection && Title == InTitle && Entries.Num() == InEntries.Num())
	{
		bool bSame = true;
		for (int32 I = 0; I < Entries.Num(); ++I)
		{
			const auto& A = Entries[I];
			const auto& B = InEntries[I];
			bSame &= A.ID == B.ID && A.Name == B.Name && A.Section == B.Section && A.Description == B.Description
				&& A.SupplySummary == B.SupplySummary && A.TileInfo == B.TileInfo && A.Action == B.Action
				&& A.SecondaryAction == B.SecondaryAction && A.TileBadge == B.TileBadge
				&& A.bKnown == B.bKnown && A.bCanBuy == B.bCanBuy && A.Icon == B.Icon;
		}
		if (bSame) return;
	}
	const int32 Previous = bKeepSelection && Entries.IsValidIndex(Selected) ? Entries[Selected].ID : INDEX_NONE;
	Title = MoveTemp(InTitle);
	Entries = MoveTemp(InEntries);
	Selected = Entries.IndexOfByPredicate([Previous](const auto& Entry){return Entry.ID == Previous;});
	if (!Entries.IsEmpty() && Selected == INDEX_NONE) Selected = 0;
	if (bKeepSelection && GridScroll) ListOffset = GridScroll->GetScrollOffset();
	if (!bKeepSelection) ListOffset = 0;
	Draw();
}

void UFieldCatalogWidget::LoadGuide(bool bRecipes)
{
	UseShopGrid();
	OnPurchase.Unbind();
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

void UFieldCatalogWidget::LoadRoles(bool bKeepSelection)
{
	Columns = 4;
	OnPurchase.BindUObject(this, &UFieldCatalogWidget::EquipRole);
	TArray<FFieldCatalogEntry> Rows;
	int32 ActiveRoleIndex = INDEX_NONE;
	if (const auto* GI = GetGameInstance<UBaseGameInstance>())
	{
		for (int32 RoleID : GI->GetSelectableRoleIDs())
		{
			FRoleInfo Role;
			if (!GI->FindRoleInfo(RoleID, Role)) continue;
			const FText LockedReason = GI->GetRoleLockedReason(RoleID);
			const bool bEquipped = GI->SelectedRoleID == RoleID;
			if (bEquipped) ActiveRoleIndex = Rows.Num();
			auto& Row = Rows.AddDefaulted_GetRef();
			Row.ID = RoleID;
			Row.Name = Role.DisplayName.IsEmpty() ? Role.Title : Role.DisplayName.ToString();
			Row.Icon = Role.UIIcon;
			Row.Section = bEquipped ? TEXT("当前角色") : (LockedReason.IsEmpty() ? TEXT("已解锁") : TEXT("未解锁"));
			Row.TileInfo = Row.Section;
			Row.Description = LockedReason.IsEmpty() ? Role.Description.ToString() : LockedReason.ToString();
			Row.Action = bEquipped ? TEXT("使用中") : (LockedReason.IsEmpty() ? TEXT("切换角色") : FString());
			Row.bCanBuy = LockedReason.IsEmpty() && !bEquipped;
		}
	}
	SetEntries(TEXT("角色"), MoveTemp(Rows), bKeepSelection);
	if (!bKeepSelection && ActiveRoleIndex > 0) Select(ActiveRoleIndex);
}

void UFieldCatalogWidget::EquipRole(int32 RoleID)
{
	if (auto* GI = GetGameInstance<UBaseGameInstance>(); GI && GI->TrySelectRole(RoleID))
		LoadRoles(true);
}

void UFieldCatalogWidget::Select(int32 Index)
{
	if (!Entries.IsValidIndex(Index)) return;
	if (GridScroll) ListOffset = GridScroll->GetScrollOffset();
	Selected = Index;
	Draw();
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
	if (Entries.IsEmpty()) { Place(Canvas,Label(Tree,TEXT("暂无条目"),20,CatalogMuted),18,95,450,50); return; }
	GridScroll = Tree->ConstructWidget<UScrollBox>();
	const float TileWidth = Columns == 6 ? 122.f : 201.f;
	Place(Canvas,GridScroll,0,52,884,422);
	auto* Grid = Tree->ConstructWidget<UUniformGridPanel>();
	auto* GridSlot = CastChecked<UScrollBoxSlot>(GridScroll->AddChild(Grid));
	GridSlot->SetHorizontalAlignment(HAlign_Left);
	Grid->SetSlotPadding(FMargin(5,4));
	for (int32 Index=0; Index<Entries.Num(); ++Index)
	{
		const auto& E = Entries[Index];
		auto* Tile = Button(Tree,FSimpleDelegate::CreateUObject(this,&UFieldCatalogWidget::Select,Index),FLinearColor(1,1,.88f,.32f));
		if (Index == Selected)
		{
			auto SelectedStyle = Tile->GetStyle();
			const auto Active = FSlateRoundedBoxBrush(CatalogCream.CopyWithNewOpacity(.75f),28.f,Sea,3.f);
			SelectedStyle.SetNormal(Active).SetHovered(Active);
			Tile->SetStyle(SelectedStyle);
		}
		auto* Size = Tree->ConstructWidget<USizeBox>();
		Size->SetWidthOverride(TileWidth); Size->SetHeightOverride(E.TileInfo.IsEmpty() ? 145 : 180);
		auto* Face = Tree->ConstructWidget<UCanvasPanel>();
		Size->SetContent(Face); Tile->SetContent(Size);
		Place(Face,Art(Tree,E,90),(TileWidth-90)/2,6,90,90);
		if (!E.TileBadge.IsEmpty())
		{
			auto* Badge = Tree->ConstructWidget<UBorder>();
			Badge->SetBrush(FSlateRoundedBoxBrush(Sea,10.f));
			Badge->SetPadding(FMargin(0));
			Badge->SetHorizontalAlignment(HAlign_Center);
			Badge->SetVerticalAlignment(VAlign_Center);
			Badge->SetContent(Label(Tree,E.TileBadge,12,CatalogCream));
			const float BadgeWidth = FMath::Max(55.f, 12.f + 16.f * E.TileBadge.Len());
			Place(Face,Badge,TileWidth-BadgeWidth,4,BadgeWidth,24);
		}
		auto* Name = Label(Tree,E.bKnown ? E.Name : TEXT("???"),17,E.bKnown ? CatalogInk : CatalogMuted);
		Name->SetJustification(ETextJustify::Center);
		Place(Face,Name,3,105,TileWidth-6,36);
		if (!E.TileInfo.IsEmpty())
		{
			auto* Info = Label(Tree,E.TileInfo,13,Sea);
			Info->SetJustification(ETextJustify::Center);
			Place(Face,Info,3,139,TileWidth-6,38);
		}
		Grid->AddChildToUniformGrid(Tile,Index/Columns,Index%Columns)->SetHorizontalAlignment(HAlign_Left);
	}
	GridScroll->SetScrollOffset(ListOffset);
	if (Entries.IsValidIndex(Selected))
	{
		const auto& Dish = Entries[Selected];
		auto* Panel = Tree->ConstructWidget<UBorder>();
		Panel->SetBrush(FSlateRoundedBoxBrush(CatalogCream.CopyWithNewOpacity(.76f),28.f));
		Place(Canvas,Panel,912,0,404,478);
		const bool bSupply = !Dish.SupplySummary.IsEmpty();
		Place(Canvas,Art(Tree,Dish,bSupply ? 128 : 216),bSupply ? 1050 : 1006,24,bSupply ? 128 : 216,bSupply ? 128 : 216);
		auto CenterLabel = [&](const FString& Value,int32 Size,FLinearColor Color,float Y,float Height)
		{
			auto* Text = Label(Tree,Value,Size,Color);
			Text->SetJustification(ETextJustify::Center);
			Text->SetAutoWrapText(true);
			Place(Canvas,Text,928,Y,372,Height);
		};
		CenterLabel(Dish.bKnown ? Dish.Name : TEXT("???"),28,CatalogInk,bSupply ? 158 : 251,48);
		CenterLabel(Dish.bKnown ? Dish.Section : TEXT("尚未发现"),18,Sea,bSupply ? 204 : 305,34);
		if (bSupply)
		{
			CenterLabel(Dish.SupplySummary,19,Sea,238,30);
			auto* Details = Tree->ConstructWidget<UScrollBox>();
			Details->SetAllowOverscroll(false);
			Place(Canvas,Details,932,274,368,130);
			auto* Text = Label(Tree,Dish.Description,14,CatalogMuted);
			Text->SetAutoWrapText(true);
			Text->SetWrapTextAt(346.f);
			Details->AddChild(Text);
		}
		else CenterLabel(Dish.bKnown ? Dish.Description : FString(),16,CatalogMuted,342,Dish.Action.IsEmpty() ? 126 : 68);
		if (Dish.Action.IsEmpty()) return;
		auto* Action = Button(Tree,FSimpleDelegate::CreateUObject(this,&UFieldCatalogWidget::Purchase),Sea,Dish.Action);
		Action->SetIsEnabled(Dish.bCanBuy);
		if (Dish.SecondaryAction.IsEmpty())
			Place(Canvas,Action,976,412,276,50);
		else
		{
			Place(Canvas,Action,933,412,115,50);
			auto* Secondary = Button(Tree, FSimpleDelegate::CreateWeakLambda(this, [this, ID = Dish.ID]()
			{
				OnSecondaryAction.ExecuteIfBound(ID);
			}), Sea, Dish.SecondaryAction);
			Place(Canvas,Secondary,1060,412,234,50);
		}
	}
}
