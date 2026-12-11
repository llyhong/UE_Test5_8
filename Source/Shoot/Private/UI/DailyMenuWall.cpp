#include "UI/DailyMenuWall.h"
#include "UI/FieldCatalogWidget.h"
#include "UI/RecipeBookWidget.h"
#include "UI/ModalHudMask.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/WidgetComponent.h"
#include "Game/BaseGameInstance.h"
#include "Game/BaseLevelBP.h"
#include "Game/FoodSystem.h"
#include "Game/OrderSystem.h"
#include "Game/ShopGrowth.h"
#include "Game/TutorialTaskManager.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

namespace
{
	const FLinearColor Ink(FColor(59,57,47)), Paper(FColor(255,242,211)), Teal(FColor(58,112,105));
	void Place(UCanvasPanel* Parent, UWidget* Child, float X, float Y, float W, float H)
	{
		auto* Position = Parent->AddChildToCanvas(Child);
		Position->SetPosition({X,Y});
		Position->SetSize({W,H});
	}

	UTextBlock* Caption(UWidgetTree* Tree, const FString& Value, float Size, FLinearColor Color)
	{
		auto* Text = Tree->ConstructWidget<UTextBlock>();
		Text->SetText(FText::FromString(Value));
		Text->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"),Size));
		Text->SetColorAndOpacity(Color);
		Text->SetJustification(ETextJustify::Center);
		return Text;
	}

	UBorder* PaperCard(UWidgetTree* Tree, FLinearColor Color, float Radius)
	{
		auto* Card = Tree->ConstructWidget<UBorder>();
		Card->SetBrush(FSlateRoundedBoxBrush(Color,Radius));
		Card->SetPadding(FMargin(0));
		Card->SetVerticalAlignment(VAlign_Center);
		Card->SetHorizontalAlignment(HAlign_Center);
		return Card;
	}
}

UDailyMenuPosters::UDailyMenuPosters(const FObjectInitializer& Initializer) : Super(Initializer)
{
	static ConstructorHelpers::FObjectFinder<UTexture2D> Stamp(TEXT("/Game/_Demo/UI/T_ChefThumb"));
	ChefThumb = Stamp.Object;
	static ConstructorHelpers::FObjectFinder<UTexture2D> Frame(TEXT("/Game/_Demo/UI/T_MenuPosterFrame"));
	PosterFrame = Frame.Object;
}

TSharedRef<SWidget> UDailyMenuPosters::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
		WidgetTree->RootWidget = WidgetTree->ConstructWidget<UCanvasPanel>();
	return Super::RebuildWidget();
}

void UDailyMenuPosters::Draw(const TArray<int32>& Dishes, int32 Recommended)
{
	auto* Canvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (!Canvas) return;
	Canvas->ClearChildren();
	auto* Heading = PaperCard(WidgetTree,Teal,10);
	Heading->SetContent(Caption(WidgetTree,TEXT("今日菜单"),53,Paper));
	Place(Canvas,Heading,298,16,428,88);
	auto* GI = GetGameInstance<UBaseGameInstance>();
	if (!GI || !GI->foodSystem) return;
	const float Width = FMath::Min(226.f, 946.f / FMath::Max(1,Dishes.Num()) - 12.f);
	const float Total = (Width + 12.f) * Dishes.Num() - 12.f;
	for (int32 I=0; I<Dishes.Num(); ++I)
	{
		const auto Dish = GI->foodSystem->GetMenuData(Dishes[I]);
		auto* Sheet = WidgetTree->ConstructWidget<UCanvasPanel>();
		const float X = (1024.f - Total)*.5f + I*(Width+12.f);
		Place(Canvas,Sheet,X,126,Width,270);
		Sheet->SetRenderTransformAngle(I%2 ? 1.5f : -1.5f);
		auto* Art = WidgetTree->ConstructWidget<UImage>();
		Art->SetBrushFromTexture(GI->foodSystem->GetFoodIcon(Dishes[I]));
		// The paper has a circular cutout for the dish illustration.
		Place(Sheet,Art,Width*.22f,53,Width*.56f,125);
		auto* Frame = WidgetTree->ConstructWidget<UImage>();
		Frame->SetBrushFromTexture(PosterFrame);
		Place(Sheet,Frame,0,0,Width,270);
		if (Dishes[I] == Recommended)
		{
			auto* Stamp = WidgetTree->ConstructWidget<UImage>();
			Stamp->SetBrushFromTexture(ChefThumb);
			Place(Sheet,Stamp,Width-62,0,64,64);
			auto* Ribbon = PaperCard(WidgetTree,FLinearColor(FColor(171,45,37)),5);
			Ribbon->SetContent(Caption(WidgetTree,TEXT("主厨推荐"),14,Paper));
			Place(Sheet,Ribbon,Width-84,57,83,26);
		}
		Place(Sheet,Caption(WidgetTree,Dish.FoodName,22,Ink),5,190,Width-10,36);
	}
}

ADailyMenuWall::ADailyMenuWall()
{
	WallMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WallMesh"));
	SetRootComponent(WallMesh);
	WallMesh->SetMobility(EComponentMobility::Static);
	WallMesh->SetCollisionProfileName(TEXT("BlockAll"));
	InteractionCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionCollision"));
	InteractionCollision->SetupAttachment(WallMesh);
	InteractionCollision->SetRelativeLocation(FVector(610,-83,122));
	InteractionCollision->SetBoxExtent(FVector(149,74,94));
	InteractionCollision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionCollision->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionCollision->SetCollisionResponseToChannel(ECC_Pawn,ECR_Overlap);
	InteractionCollision->SetGenerateOverlapEvents(true);
	InteractionCollision->SetCanEverAffectNavigation(false);
	Posters = CreateDefaultSubobject<UWidgetComponent>(TEXT("MenuPosters"));
	Posters->SetupAttachment(RootComponent);
	Posters->SetRelativeLocation(FVector(610,-8,171));
	Posters->SetRelativeRotation(FRotator(0,-90,0));
	Posters->SetWidgetClass(UDailyMenuPosters::StaticClass());
	Posters->SetDrawSize({1024,416});
	Posters->SetBlendMode(EWidgetBlendMode::Transparent);
	Posters->SetRelativeScale3D(FVector(.28));
	Posters->SetCastShadow(false);
	Posters->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Posters->SetCanEverAffectNavigation(false);
	Posters->SetManuallyRedraw(true);
}

void ADailyMenuWall::BeginPlay()
{
	Super::BeginPlay();
	GetWorldTimerManager().SetTimer(BindTimer,this,&ADailyMenuWall::BindOrders,.25f,true);
	BindOrders();
}

void ADailyMenuWall::BindOrders()
{
	auto* GI = GetGameInstance<UBaseGameInstance>();
	auto* System = GI && GI->curLevelBP ? GI->curLevelBP->orderSystem.Get() : nullptr;
	if (!System || !System->orderCfg) return;
	GetWorldTimerManager().ClearTimer(BindTimer);
	Orders = System;
	System->OnDailyMenuRefreshed.AddUObject(this,&ADailyMenuWall::RefreshPosters);
	RefreshPosters();
}

void ADailyMenuWall::RefreshPosters()
{
	if (!Orders.IsValid()) return;
	const auto Menu = Orders->GetDailyMenu();
	const auto* Growth = ShopGrowth::Read(this);
	const int32* Signature = Menu.FindByPredicate([Growth](int32 ID){ return Growth && Growth->IsSignature(ID); });
	const int32 Recommended = Signature ? *Signature : Menu.IsEmpty() ? INDEX_NONE : Menu[0];
	if (bHasDrawn && Displayed == Menu && Recommended == DisplayedRecommendation) return;
	Posters->InitWidget();
	if (auto* Sheet = Cast<UDailyMenuPosters>(Posters->GetUserWidgetObject()))
	{
		Sheet->TakeWidget();
		Sheet->Draw(Menu,Recommended);
		Displayed = Menu;
		DisplayedRecommendation = Recommended;
		bHasDrawn = true;
		Posters->RequestRedraw();
	}
}

FVector ADailyMenuWall::GetInteractionLocation() const
{
	return InteractionCollision->GetComponentLocation();
}

bool ADailyMenuWall::InReach(const APawn& Pawn) const
{
	return InteractionCollision->IsOverlappingComponent(Cast<UPrimitiveComponent>(Pawn.GetRootComponent()));
}

FVector ADailyMenuWall::GetPromptLocation() const
{
	// Keep the player's prompt above the posters as the blueprint moves or scales them.
	return Posters->GetComponentTransform().TransformPosition(FVector(10,0,Posters->GetDrawSize().Y * Posters->GetPivot().Y + 12));
}

bool ADailyMenuWall::Open(APlayerController* Player)
{
	if (!Player || !Player->IsLocalController() || !Player->GetPawn() || !InReach(*Player->GetPawn()) || !Orders.IsValid()) return false;
	auto* Editor = CreateWidget<UDailyMenuWallEditor>(Player);
	if (!Editor) return false;
	Editor->Open(Orders.Get());
	return true;
}

TSharedRef<SWidget> UDailyMenuWallEditor::RebuildWidget()
{
	if (WidgetTree->RootWidget) return Super::RebuildWidget();
	auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;
	auto* Background = Root->AddChildToCanvas(FieldCatalog::Paper(WidgetTree));
	Background->SetAnchors(FAnchors(0,0,1,1));
	Background->SetOffsets(FMargin(0));
	auto* Scale = WidgetTree->ConstructWidget<UScaleBox>();
	auto* Fit = Root->AddChildToCanvas(Scale);
	Fit->SetAnchors(FAnchors(0,0,1,1));
	Fit->SetOffsets(FMargin(0));
	Scale->SetStretch(EStretch::ScaleToFit);
	auto* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(FieldCatalog::PageSize.X);
	Size->SetHeightOverride(FieldCatalog::PageSize.Y);
	Scale->SetContent(Size);
	auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	Size->SetContent(Canvas);
	const FLinearColor Gold(FColor(246,199,78)), GoldEdge(FColor(255,240,172)), Brown(FColor(141,88,23));
	auto* Title = PaperCard(WidgetTree,Gold,22);
	Title->SetBrush(FSlateRoundedBoxBrush(Gold,22.f,GoldEdge,3.f));
	Title->SetContent(Caption(WidgetTree,TEXT("今日菜单"),26,Brown));
	Place(Canvas,Title,692,20,216,66);
	Place(Canvas,Caption(WidgetTree,TEXT("选择菜谱调整上架菜品 · E / Esc 关闭"),16,Brown),400,94,800,32);
	Catalog = CreateWidget<UFieldCatalogWidget>(GetOwningPlayer());
	Catalog->UseSidePreview();
	Catalog->OnPurchase.BindUObject(this,&UDailyMenuWallEditor::ToggleDish);
	Place(Canvas,Catalog,FieldCatalog::ContentOrigin.X,FieldCatalog::ContentOrigin.Y,
		FieldCatalog::ContentSize.X,FieldCatalog::ContentSize.Y);
	auto* Done = WidgetTree->ConstructWidget<URecipeChoiceButton>();
	auto DoneStyle = Done->GetStyle();
	DoneStyle.SetNormal(FSlateRoundedBoxBrush(Gold,22.f,GoldEdge,3.f));
	DoneStyle.SetHovered(FSlateRoundedBoxBrush(GoldEdge,22.f,Gold,3.f));
	DoneStyle.SetPressed(FSlateRoundedBoxBrush(Gold*.9f,22.f,GoldEdge,3.f));
	Done->SetStyle(DoneStyle);
	Done->SetContent(Caption(WidgetTree,TEXT("完成"),22,Brown));
	Done->Bind(FSimpleDelegate::CreateUObject(this,&UDailyMenuWallEditor::Close));
	Place(Canvas,Done,1440,20,122,62);
	return Super::RebuildWidget();
}

void UDailyMenuWallEditor::Open(AOrderSystem* System)
{
	Orders = System;
	SetIsFocusable(true);
	if (!AddToPlayerScreen(300)) return;
	ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::ViewDailyMenu, -1);
	HudMask = ModalHud::Hide(*this);
	System->OnDailyMenuRefreshed.AddUObject(this,&UDailyMenuWallEditor::Refresh);
	Refresh();
	FInputModeUIOnly Input;
	Input.SetWidgetToFocus(TakeWidget());
	GetOwningPlayer()->SetInputMode(Input);
	GetOwningPlayer()->bShowMouseCursor = true;
}

void UDailyMenuWallEditor::Refresh()
{
	auto* GI = GetGameInstance<UBaseGameInstance>();
	if (!Catalog || !Orders.IsValid() || !GI || !GI->foodSystem) return;
	const auto Listed = Orders->GetDailyMenu();
	const auto Available = Orders->GetAvailableDailyDishes();
	TArray<FFieldCatalogEntry> Rows;
	for (int32 ID : GI->foodSystem->GetAllFoodIDs())
	{
		const auto Dish = GI->foodSystem->GetMenuData(ID);
		if (!GI->IsRecipeUnlocked(ID) || !Dish.CookedActorClass || Dish.MenuItems.IsEmpty()) continue;
		const bool bListed = Listed.Contains(ID);
		auto& Row = Rows.AddDefaulted_GetRef();
		Row.ID = ID;
		Row.Icon = GI->foodSystem->GetFoodIcon(ID);
		Row.Name = Dish.FoodName;
		Row.Section = bListed ? TEXT("已上架") : TEXT("未上架");
		if (bListed) Row.TileBadge = Row.Section;
		Row.Action = bListed ? TEXT("下架") : TEXT("上架");
		if (!Orders->CanEditDish(ID)) Row.Description = TEXT("当前菜单已锁定");
		else if (bListed && Listed.Num() <= 1) Row.Description = TEXT("至少保留一道菜");
		else if (!bListed)
		{
			Row.Description = Orders->PreparationIssue(ID);
			if (Row.Description.IsEmpty() && !Available.Contains(ID)) Row.Description = TEXT("今日无法供应");
			if (Row.Description.IsEmpty() && Listed.Num() >= Orders->orderCfg->DailyMenuCapacity) Row.Description = TEXT("菜单已满，请先下架一道菜");
		}
		Row.bCanBuy = Row.Description.IsEmpty();
	}
	Rows.Sort([&Listed](const auto& A,const auto& B){
		if (Listed.Contains(A.ID) != Listed.Contains(B.ID)) return Listed.Contains(A.ID);
		return A.ID < B.ID;
	});
	Catalog->SetEntries(FString::Printf(TEXT("已上架 %d / %d"),Listed.Num(),Orders->orderCfg->DailyMenuCapacity),MoveTemp(Rows),true);
}

void UDailyMenuWallEditor::ToggleDish(int32 ID)
{
	if (Orders.IsValid() && !Orders->ToggleDailyMenuDish(ID)) Refresh();
}

void UDailyMenuWallEditor::Close() { RemoveFromParent(); }

FReply UDailyMenuWallEditor::NativeOnKeyDown(const FGeometry& Geometry,const FKeyEvent& Key)
{
	if (Key.GetKey() == EKeys::Escape || Key.GetKey() == EKeys::E)
	{
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(Geometry,Key);
}

void UDailyMenuWallEditor::NativeDestruct()
{
	if (Orders.IsValid()) Orders->OnDailyMenuRefreshed.RemoveAll(this);
	HudMask.Reset();
	if (auto* PC = GetOwningPlayer())
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->bShowMouseCursor = false;
	}
	Super::NativeDestruct();
}
