// Fill out your copyright notice in the Description page of Project Settings.
#include "UI/RecipeBookWidget.h"
#include "UI/RecipeCards.h"
#include "UI/MenuNavigation.h"
#include "UI/MenuNavigationLibrary.h"

#include "SDishSparkles.h"
#include "Components/NativeWidgetHost.h"
#include "UI/TrialKitchenWidget.h"
#include "UI/ModalHudMask.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/StaticMeshComponent.h"
#include "Machine/ResearchStove.h"
#include "Machine/ResearchCartVisual.h"
#include "Materials/MaterialInterface.h"
#include "Machine/StorageWarehouse.h"
#include "ShootCharacter.h"
#include "EngineUtils.h"
#include "Brushes/SlateRoundedBoxBrush.h"

#include "Components/ScaleBox.h"
#include "Components/ProgressBar.h"
#include "Components/UniformGridPanel.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/GameViewportSubsystem.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/LocalPlayer.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Data/MenuData.h"
#include "Game/BaseGameInstance.h"
#include "Game/EconomySystem.h"
#include "Game/BusinessSimulation.h"
#include "Game/BusinessTime.h"
#include "Game/FoodSystem.h"
#include "Game/MenuShopping.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Styling/CoreStyle.h"

namespace
{
	constexpr int32 RecipeBookZOrder = 300;
	constexpr float ResultFocusDistance = 100.f;

	// This camera is private to the book. Release its lens overrides when the result closes.
	void SetResultFocus(ACameraActor& Camera, bool bActive)
	{
		auto& Lens = Camera.GetCameraComponent()->PostProcessSettings;
		Lens.bOverride_DepthOfFieldEnabled = bActive;
		Lens.bOverride_DepthOfFieldFocalDistance = bActive;
		Lens.bOverride_DepthOfFieldSensorWidth = bActive;
		Lens.bOverride_DepthOfFieldFstop = bActive;
		Lens.bOverride_VignetteIntensity = bActive;
		if (bActive)
		{
			Lens.DepthOfFieldEnabled = true;
			Lens.DepthOfFieldFocalDistance = ResultFocusDistance;
			Lens.DepthOfFieldSensorWidth = 96.f;
			Lens.DepthOfFieldFstop = 1.2f;
			Lens.VignetteIntensity = .64f;
		}
	}

	const FLinearColor RecipeCream(FColor(255,247,214)), RecipePaper(FColor(250,242,213)), RecipeInk(FColor(77,53,35));
	const FLinearColor RecipeMuted(FColor(116,92,64)), Honey(FColor(250,198,80)), RecipeAmber(FColor(185,121,41));
	const FLinearColor Aqua(FColor(143,196,195)), Teal(FColor(51,124,124)), Dark(FColor(60,50,40));
	TMap<TWeakObjectPtr<APlayerController>, TWeakObjectPtr<URecipeBookWidget>> ActiveBooks;

	UTextBlock* RecipeLabel(UWidgetTree* Tree, const FString& Text, int32 Size, FLinearColor Color = RecipeInk)
	{
		auto* W = Tree->ConstructWidget<UTextBlock>();
		W->SetText(FText::FromString(Text));
		W->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), Size));
		W->SetColorAndOpacity(Color);
		W->SetJustification(ETextJustify::Center);
		return W;
	}

	UBorder* RecipePanel(UWidgetTree* Tree, FLinearColor Color, float Radius)
	{
		auto* W = Tree->ConstructWidget<UBorder>();
		W->SetBrush(FSlateRoundedBoxBrush(Color, Radius));
		W->SetPadding(FMargin(0));
		W->SetHorizontalAlignment(HAlign_Center);
		W->SetVerticalAlignment(VAlign_Center);
		return W;
	}

	void RecipePlace(UCanvasPanel* Canvas, UWidget* W, float X, float Y, float Width, float Height)
	{
		auto* S = Canvas->AddChildToCanvas(W);
		S->SetPosition(FVector2D(X,Y));
		S->SetSize(FVector2D(Width,Height));
	}

	void Style(UButton* Button, FLinearColor Fill, float Radius, FLinearColor Edge, float Stroke = 0)
	{
		FButtonStyle S = Button->GetStyle();
		S.SetNormal(FSlateRoundedBoxBrush(Fill, Radius, Edge, Stroke));
		S.SetHovered(FSlateRoundedBoxBrush(FMath::Lerp(Fill, RecipeCream, .18f), Radius, Honey, FMath::Max(2.f,Stroke)));
		S.SetPressed(FSlateRoundedBoxBrush(Fill * .86f, Radius, RecipeAmber, FMath::Max(2.f,Stroke)));
		S.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(FColor(196,183,155)), Radius));
		S.SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0,1,0,0));
		Button->SetStyle(S);
	}

	UButton* ButtonLabel(UWidgetTree* Tree, const FString& Caption, FLinearColor Fill, FLinearColor TextColor, int32 Size = 16)
	{
		auto* B = Tree->ConstructWidget<UButton>();
		Style(B,Fill,20,Fill);
		B->SetContent(RecipeLabel(Tree,Caption,Size,TextColor));
		return B;
	}

	UWidget* Medallion(UWidgetTree* Tree, UTexture2D* Tex, float Diameter, const FString& Fallback)
	{
		auto* Disc = RecipePanel(Tree,RecipeCream,Diameter/2);
		if (!Tex)
		{
			Disc->SetContent(RecipeLabel(Tree,Fallback,Diameter*.4f,Teal));
			return Disc;
		}
		auto* Art = Tree->ConstructWidget<UImage>();
		Art->SetBrushFromTexture(Tex);
		auto* Box = Tree->ConstructWidget<USizeBox>();
		Box->SetWidthOverride(Diameter*.80f);
		Box->SetHeightOverride(Diameter*.80f);
		Box->SetContent(Art);
		Disc->SetContent(Box);
		return Disc;
	}

	// 菜谱册的「已学会」需与玩法可用状态一致：除研究解锁外，未到开放日或缺少专用设备的菜也保持待探索
	FString RecipeBookLockReason(const UBaseGameInstance* GI, int32 FoodID)
	{
		if (!GI) return TEXT("尚未解锁菜谱");
		if (!GI->IsRecipeUnlocked(FoodID)) return TEXT("尚未研究出这道菜");
		const FMenuData Recipe = GI->foodSystem ? GI->foodSystem->GetMenuData(FoodID) : FMenuData();
		const UTimeSystem* TS = GI->businessSimulation ? GI->businessSimulation->TimeSystem.Get() : nullptr;
		if (TS && Recipe.UnlockDay > TS->GetBusinessDayNumber())
			return FString::Printf(TEXT("第 %d 天开放"), Recipe.UnlockDay);
		if (Recipe.MachineID == EconomyShopItemIDs::Juicer
			&& (!GI->economySystem || !GI->economySystem->GetOwnedItemCount(EconomyShopItemIDs::Juicer)))
			return TEXT("需要榨汁机");
		return FString();
	}
}

UCanvasPanel* RecipeCards::Build(UWidgetTree* WidgetTree, UButton* Tile, const FString& Name, UTexture2D* Icon, bool bKnown, bool bCurrent)
{
	Style(Tile,bKnown ? Aqua : FLinearColor(FColor(127,162,162)),15,bCurrent ? Honey : RecipeCream,bCurrent ? 6 : 3);
	auto* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(135);
	Size->SetHeightOverride(156);
	auto* Face = WidgetTree->ConstructWidget<UCanvasPanel>();
	Size->SetContent(Face);
	Tile->SetContent(Size);
	auto* Stamp = RecipePanel(WidgetTree,bKnown ? FLinearColor(FColor(193,221,211)) : FLinearColor(FColor(157,187,179)),45);
	RecipePlace(Face,Stamp,23,10,90,90);
	auto* Preview = Medallion(WidgetTree,Icon,74,bKnown ? Name.Left(1) : TEXT("?"));
	Preview->SetRenderOpacity(bKnown ? 1.f : .55f);
	RecipePlace(Face,Preview,31,18,74,74);
	auto* Ribbon = RecipePanel(WidgetTree,bKnown ? FLinearColor(FColor(221,238,224)) : Teal,9);
	auto* Caption = RecipeLabel(WidgetTree,Name,16,bKnown ? RecipeInk : RecipeCream);
	Caption->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	Ribbon->SetHorizontalAlignment(HAlign_Fill);
	Ribbon->SetClipping(EWidgetClipping::ClipToBounds);
	Ribbon->SetContent(Caption);
	RecipePlace(Face,Ribbon,7,111,121,34);
	for (int32 Corner = 0; Corner < 2; ++Corner)
	{
		RecipePlace(Face,RecipePanel(WidgetTree,FLinearColor(1,1,1,.15f),3),9+Corner*103,82,13,13);
		RecipePlace(Face,RecipePanel(WidgetTree,FLinearColor(1,1,1,.15f),3),20+Corner*81,94,10,10);
	}
	return Face;
}

URecipeBookWidget::URecipeBookWidget(const FObjectInitializer& Initializer) : Super(Initializer)
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CharredDish(TEXT("/Game/_Demo/ResearchCart/SM_CharredDish"));
	CharredDishMesh = CharredDish.Object;
}

URecipeChoiceButton::URecipeChoiceButton()
{
	InitIsFocusable(false);
}

void URecipeChoiceButton::Bind(FSimpleDelegate InAction)
{
	Action = MoveTemp(InAction);
	OnClicked.AddDynamic(this,&URecipeChoiceButton::Activate);
}

void URecipeChoiceButton::Activate()
{
	Action.ExecuteIfBound();
}

void URecipeTileButton::Configure(URecipeBookWidget* OwnerBook, int32 ID)
{
	Book = OwnerBook;
	FoodID = ID;
	OnClicked.AddDynamic(this,&URecipeTileButton::Select);
}

void URecipeTileButton::Select()
{
	if (Book.IsValid()) Book->SelectDish(FoodID);
}

void URecipeBookWidget::ToggleForPlayer(APlayerController* PC)
{
	if (!PC)
	{
		return;
	}

	URecipeBookWidget* Book = nullptr;
	if (const TWeakObjectPtr<URecipeBookWidget>* Found = ActiveBooks.Find(TWeakObjectPtr<APlayerController>(PC)))
	{
		Book = Found->Get();
	}

	// 已经打开：再按一次关闭
	if (IsValid(Book) && Book->IsInViewport())
	{
		Book->CloseSelf();
		return;
	}

	if (!IsValid(Book))
	{
		Book = CreateWidget<URecipeBookWidget>(PC, URecipeBookWidget::StaticClass());
		if (!Book)
		{
			return;
		}
		Book->OwnerController = PC;
		ActiveBooks.Add(TWeakObjectPtr<APlayerController>(PC), Book);
	}

	Book->SetIsFocusable(true);
	if (!Book->AddToPlayerScreen(RecipeBookZOrder)) return;
	Book->HudMask = ModalHud::Hide(*Book);
	Book->FrameStation();
	Book->Refresh();
	Book->ActivateWidget();
	Book->SetUIInputEnabled(true);
}

TSharedRef<SWidget> URecipeBookWidget::RebuildWidget()
{
	if (WidgetTree->RootWidget) return Super::RebuildWidget();
	// Keep the composition and touch targets in proportion in the owning player's viewport.
	auto* Scale = WidgetTree->ConstructWidget<UScaleBox>();
	Scale->SetStretch(EStretch::ScaleToFit);
	Scale->SetClipping(EWidgetClipping::ClipToBounds);
	WidgetTree->RootWidget = Scale;
	auto* Page = WidgetTree->ConstructWidget<USizeBox>();
	Page->SetWidthOverride(1440);
	Page->SetHeightOverride(810);
	Scale->SetContent(Page);
	auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	auto* Pages = WidgetTree->ConstructWidget<UCanvasPanel>();
	Page->SetContent(Pages);
	Catalog = Canvas;
	RecipePlace(Pages,Catalog,0,0,1440,810);
	Exploration = WidgetTree->ConstructWidget<UCanvasPanel>();
	RecipePlace(Pages,Exploration,0,0,1440,810);
	Exploration->SetVisibility(ESlateVisibility::Collapsed);
	RecipePlace(Canvas,RecipePanel(WidgetTree,FLinearColor(.12f,.085f,.05f,.62f),18),25,76,465,686);
	ScrollBox = WidgetTree->ConstructWidget<UScrollBox>();
	ScrollBox->SetConsumeMouseWheel(EConsumeMouseWheel::Always);
	ScrollBox->SetScrollbarThickness(FVector2D(7,7));
	RecipePlace(Canvas,ScrollBox,33,98,454,651);
	Grid = WidgetTree->ConstructWidget<UUniformGridPanel>();
	Grid->SetSlotPadding(FMargin(4));
	ScrollBox->AddChild(Grid);

	DetailLayer = WidgetTree->ConstructWidget<UCanvasPanel>();
	RecipePlace(Canvas,DetailLayer,0,0,1440,810);
	DetailLayer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	RecipePlace(Canvas,RecipePanel(WidgetTree,RecipeAmber,8),7,31,488,62);
	auto* Heading = RecipeLabel(WidgetTree,TEXT("菜谱册"),25,RecipeCream);
	RecipePlace(Canvas,Heading,33,36,146,52);

	RecipePlace(Canvas,RecipePanel(WidgetTree,Dark,32),1090,17,231,61);
	auto* Seal = RecipePanel(WidgetTree,Honey,34);
	Seal->SetContent(RecipeLabel(WidgetTree,TEXT("谱"),24));
	RecipePlace(Canvas,Seal,1083,12,69,69);
	ProgressText = RecipeLabel(WidgetTree,TEXT("菜谱收集"),16,RecipeCream);
	RecipePlace(Canvas,ProgressText,1154,24,150,30);
	MasteryBar = WidgetTree->ConstructWidget<UProgressBar>();
	MasteryBar->SetFillColorAndOpacity(Honey);
	RecipePlace(Canvas,MasteryBar,1165,58,128,8);
	auto* Close = WidgetTree->ConstructWidget<UButton>();
	MenuNavigation::Back(WidgetTree, Close, FText::FromString(TEXT("关闭菜谱册（Esc）")));
	Close->OnClicked.AddDynamic(this,&URecipeBookWidget::HandleCloseButtonClicked);
	RecipePlace(Canvas,Close,1346,20,62,55);
	return Super::RebuildWidget();
}

void URecipeBookWidget::SelectDish(int32 ID)
{
	SelectedID = ID;
	bExploring = false;
	Feedback.Reset();
	Refresh();
}

void URecipeBookWidget::ShowRecipes()
{
	bExploring = false;
	Tray.Reset();
	Feedback.Reset();
	Refresh();
}

void URecipeBookWidget::Refresh()
{
	if (!Grid || !DetailLayer) return;
	if (Presentation != EPresentation::Browse) { DrawPresentation(); return; }
	if (PreviewCart)
	{
		TArray<int32> Items;
		if (bExploring) { Items=LoadedTray; for (auto Pick : Tray) Items.Add(Pick.ID); }
		PreviewCart->Display(Method,Items);
	}
	Catalog->SetVisibility(bExploring ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	Exploration->SetVisibility(bExploring ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	Exploration->ClearChildren();
	if (bExploring) { DrawExploration(); return; }
	auto* GI = GetGameInstance<UBaseGameInstance>();
	auto* FS = GI ? GI->foodSystem.Get() : nullptr;
	Grid->ClearChildren();
	DetailLayer->ClearChildren();
	if (!FS) return;
	TArray<int32> Known, Unknown;
	for (int32 ID : FS->GetAllFoodIDs())
	{
		const auto Recipe = FS->GetMenuData(ID);
		if (Recipe.MenuItems.IsEmpty() || Recipe.FoodID < 0 || !Recipe.CookedActorClass) continue;
		(RecipeBookLockReason(GI, ID).IsEmpty() ? Known : Unknown).Add(ID);
	}
	TArray<int32> IDs = Known;
	IDs.Append(Unknown);
	if (!IDs.Contains(SelectedID)) SelectedID = IDs.IsEmpty() ? INDEX_NONE : IDs[0];
	ProgressText->SetText(FText::FromString(FString::Printf(TEXT("已学会  %d / %d"),Known.Num(),IDs.Num())));
	MasteryBar->SetPercent(IDs.IsEmpty() ? 0.f : float(Known.Num()) / IDs.Num());
	for (int32 Index = 0; Index < IDs.Num(); ++Index)
	{
		const int32 ID = IDs[Index];
		const bool bKnown = Index < Known.Num();
		const bool bCurrent = SelectedID == ID;
		auto* Tile = WidgetTree->ConstructWidget<URecipeTileButton>();
		Tile->Configure(this,ID);
		RecipeCards::Build(WidgetTree, Tile, bKnown ? FS->GetMenuData(ID).FoodName : FString(TEXT("待探索")), FS->GetMenuData(ID).MenuIcon, bKnown, bCurrent);
		Grid->AddChildToUniformGrid(Tile,Index/3,Index%3);
	}
	RefreshDetail();
}

void URecipeBookWidget::RefreshDetail()
{
	auto* GI = GetGameInstance<UBaseGameInstance>();
	auto* FS = GI->foodSystem.Get();
	auto* Layer = DetailLayer.Get();
	RecipePlace(Layer,RecipePanel(WidgetTree,RecipePaper,23),503,115,269,403);
	RecipePlace(Layer,RecipePanel(WidgetTree,FLinearColor(FColor(232,218,180)),15),513,126,249,56);
	const FString LockReason = RecipeBookLockReason(GI, SelectedID);
	const bool bKnown = SelectedID != INDEX_NONE && LockReason.IsEmpty();
	auto* Rim = RecipePanel(WidgetTree,Aqua,53);
	RecipePlace(Layer,Rim,585,74,106,106);
	auto* Preview = Medallion(WidgetTree,bKnown ? FS->GetFoodIcon(SelectedID) : FS->GetMenuData(SelectedID).MenuIcon.Get(),90,TEXT("?"));
	Preview->SetRenderOpacity(bKnown ? 1.f : .6f);
	RecipePlace(Layer,Preview,593,82,90,90);
	if (!bKnown)
	{
		const bool bResearchLocked = GI && !GI->IsRecipeUnlocked(SelectedID);
		RecipePlace(Layer,RecipeLabel(WidgetTree,TEXT("待探索的菜"),24),516,210,243,46);
		auto* Hint = RecipeLabel(WidgetTree,LockReason.IsEmpty()
			? TEXT("根据食材的香气和口感，\n选一种做法试试。") : LockReason,16,RecipeMuted);
		Hint->SetAutoWrapText(true);
		RecipePlace(Layer,Hint,516,283,243,80);
		for (int32 I = 0; I < 2; ++I)
			RecipePlace(Layer,Medallion(WidgetTree,nullptr,70,TEXT("?")),1312,321+I*98,70,70);
		auto* Explore = ButtonLabel(WidgetTree,TEXT("探索菜肴"),Aqua,RecipeInk,21);
		Explore->OnClicked.AddDynamic(this,&URecipeBookWidget::OpenExploration);
		Explore->SetIsEnabled(bResearchLocked && SelectedID != INDEX_NONE);
		RecipePlace(Layer,RecipeLabel(WidgetTree,TEXT("尚未掌握"),17,RecipeCream),875,728,180,50);
		RecipePlace(Layer,Explore,1150,724,250,57);
		return;
	}
	const auto Menu = FS->GetMenuData(SelectedID);
	RecipePlace(Layer,RecipeLabel(WidgetTree,Menu.FoodName,24),514,199,247,43);
	const TCHAR* MethodName = SelectedID == MenuShopping::RoastApple ? TEXT("烤") : Menu.MachineID == 1002 ? TEXT("煮")
		: Menu.MachineID == 1004 ? TEXT("切配") : Menu.MachineID == 2005 ? TEXT("榨汁") : TEXT("煎烤");
	auto* MethodBand = RecipePanel(WidgetTree,FLinearColor(FColor(234,223,192)),17);
	MethodBand->SetContent(RecipeLabel(WidgetTree,MethodName,15));
	RecipePlace(Layer,MethodBand,582,250,112,32);
	auto* Details = WidgetTree->ConstructWidget<UScrollBox>();
	RecipePlace(Layer,Details,519,299,237,201);
	TArray<int32> Ingredients;
	Menu.MenuItems.GetKeys(Ingredients);
	Ingredients.Sort();
	for (int32 I = 0; I < Ingredients.Num(); ++I)
	{
		const int32 ID = Ingredients[I];
		const FString Name = FS->GetItemDisplayName(ID);
		auto* Ingredient = RecipeLabel(WidgetTree,FString::Printf(TEXT("%s × %d"),*Name,Menu.MenuItems[ID]),16);
		Ingredient->SetAutoWrapText(true);
		CastChecked<UScrollBoxSlot>(Details->AddChild(Ingredient))->SetPadding(FMargin(0,3));
		if (I < 4)
		{
			auto* Icon = Medallion(WidgetTree,FS->GetItemIcon(ID),66,Name.Left(1));
			Icon->SetToolTipText(FText::FromString(Name));
			RecipePlace(Layer,Icon,1314,306+I*94,66,66);
			auto* Count = RecipePanel(WidgetTree,Dark,10);
			Count->SetContent(RecipeLabel(WidgetTree,FString::Printf(TEXT("×%d"),Menu.MenuItems[ID]),12,RecipeCream));
			RecipePlace(Layer,Count,1360,352+I*94,30,22);
		}
	}
}

namespace
{
	AResearchStove* NearbyKitchen(AShootCharacter* Player)
	{
		auto* Entry = Player ? Player->GetOverlappingResearchStove() : nullptr;
		if (!Entry) return nullptr;
		if (!Entry->IsJournal()) return Entry;
		AResearchStove* Found = nullptr;
		float Best = 350.f;
		for (TActorIterator<AResearchStove> It(Entry->GetWorld()); It; ++It)
		{
			const float Distance = It->GetDistanceTo(Entry);
			if (!It->IsJournal() && It->ActorHasTag(TEXT("ForestTrial")) && Distance < Best)
			{ Best = Distance; Found = *It; }
		}
		// 食谱册已并入厨房研究炉：找不到独立 ForestTrial 炉时，用本机（Journal 即研究炉）。
		return Found ? Found : Entry;
	}

	int32 Remaining(const TArray<TrialKitchen::FChoice>& Tray, int32 ID, int32 Stock, bool bBasket)
	{
		if (Stock < 0) return MAX_int32;
		for (const auto& Choice : Tray)
			if (Choice.ID == ID && Choice.bBasket == bBasket) --Stock;
		return FMath::Max(0, Stock);
	}
}

void URecipeBookWidget::FrameStation()
{
	auto* Player = Cast<AShootCharacter>(GetOwningPlayerPawn());
	auto* Stove = NearbyKitchen(Player);
	auto* PC = GetOwningPlayer();
	if (!Stove || !PC || ResearchCamera.IsValid()) return;
	const FTransform Frame = Stove->GetActorTransform();
	// Look past the counter over the cook's shoulder line, leaving the left half for the book.
	const FVector Eye = Frame.TransformPositionNoScale(FVector(145,292,207));
	FActorSpawnParameters Params;
	Params.Owner = Player;
	Params.ObjectFlags |= RF_Transient;
	auto* Camera = GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(),Eye,FRotator::ZeroRotator,Params);
	if (!Camera) return;
	ResearchCamera = Camera;
	PreviousView = PC->GetViewTarget();
	Camera->GetCameraComponent()->SetFieldOfView(53.f);
	Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	// UE camera right is +Y when looking along +X. Aim left of the subject in screen space.
	const FVector Center = Frame.TransformPositionNoScale(FVector(0,0,101));
	const FVector Toward = (Center-Eye).GetSafeNormal();
	const FVector ScreenRight = FVector::CrossProduct(FVector::UpVector,Toward).GetSafeNormal();
	Camera->SetActorRotation((Center - ScreenRight*77.f - Eye).Rotation());
	Player->GetCharacterMovement()->StopMovementImmediately();
	const FVector Feet = Frame.TransformPositionNoScale(FVector(-18,-70,29));
	FRotator Facing = (Eye-Feet).Rotation();
	Facing.Pitch = Facing.Roll = 0.f;
	const FTransform Stage(Facing,Feet+FVector::UpVector*Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(),Player->GetActorScale3D());
	TInlineComponentArray<USkeletalMeshComponent*> Parts(Player);
	bool bHasCook = false;
	for (auto* Part : Parts)
	{
		if (!Part->GetSkeletalMeshAsset() || !Part->IsVisible() || Part->bHiddenInGame) continue;
		auto* Display = NewObject<USkeletalMeshComponent>(Camera);
		Display->SetSkeletalMeshAsset(Part->GetSkeletalMeshAsset());
		for (int32 M=0; M<Part->GetNumMaterials(); ++M) Display->SetMaterial(M,Part->GetMaterial(M));
		Display->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Display->SetCanEverAffectNavigation(false);
		Display->SetOnlyOwnerSee(true);
		Display->SetLeaderPoseComponent(Part);
		Camera->AddInstanceComponent(Display);
		Display->SetWorldTransform(Part->GetComponentTransform().GetRelativeTransform(Player->GetActorTransform()) * Stage);
		Display->RegisterComponent();
		bHasCook = true;
	}
	if (bHasCook)
	{
		TArray<AActor*> Attached;
		Player->GetAttachedActors(Attached,true,true);
		Attached.Add(Player);
		for (auto* Actor : Attached)
			if (IsValid(Actor) && !PC->HiddenActors.Contains(Actor))
			{ PC->HiddenActors.Add(Actor); HiddenForResearch.Add(Actor); }
	}
	if (Stove->ActorHasTag(TEXT("ForestTrial")))
	{
		// The open-sided laboratory is one mesh. Its near posts can cut straight through this shot.
		for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
		{
			const UStaticMesh* Mesh = It->GetStaticMeshComponent()->GetStaticMesh();
			if (Mesh && Mesh->GetFName() == TEXT("SM_ResearchShelter") && It->GetDistanceTo(Stove) < 400.f && !PC->HiddenActors.Contains(*It))
			{ PC->HiddenActors.Add(*It); HiddenForResearch.Add(*It); }
		}
		if (!PC->HiddenActors.Contains(Stove))
		{ PC->HiddenActors.Add(Stove); HiddenForResearch.Add(Stove); }
		PreviewCart = NewObject<UResearchCartVisual>(Camera);
		PreviewCart->Setup(Camera,Frame,true);
	}
	BrowseView = Camera->GetActorTransform();
	if (auto* Focus = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/_Demo/ResearchCart/M_ResearchFocus")))
		Camera->GetCameraComponent()->AddOrUpdateBlendable(Focus,1.f);
	PC->SetViewTarget(Camera);
}

void URecipeBookWidget::RestoreView()
{
	if (auto* PC = GetOwningPlayer())
	{
		for (const auto& Actor : HiddenForResearch) PC->HiddenActors.Remove(Actor.Get());
		if (ResearchCamera.IsValid() && PC->GetViewTarget() == ResearchCamera.Get())
			PC->SetViewTarget(PreviousView.IsValid() ? PreviousView.Get() : PC->GetPawn());
	}
	HiddenForResearch.Reset();
	if (ResearchCamera.IsValid()) ResearchCamera->Destroy();
	ResearchCamera.Reset();
}

void URecipeBookWidget::OpenAtStove(APlayerController* PC)
{
	ToggleForPlayer(PC);
	if (auto Book = ActiveBooks.FindRef(PC); Book.IsValid() && Book->IsInViewport())
		Book->OpenExploration();
}

void URecipeBookWidget::OpenExploration()
{
	auto* Player = Cast<AShootCharacter>(GetOwningPlayerPawn());
	Station = NearbyKitchen(Player);
	LoadedTray.Reset();
	if (Station.IsValid() && Player->GetOverlappingResearchStove() == Station.Get())
		LoadedTray = Station->StoredItemIDs;
	Fridge = TrialKitchen::FindFridge(Station.Get());
	FocusItem = INDEX_NONE;
	Tray.Reset();
	Feedback.Reset();
	SourceFilter = 0;
	Method = ETrialMethod::Roast;
	bExploring = true;
	Refresh();
}

void URecipeBookWidget::SwitchMethod()
{
	Method = Method == ETrialMethod::Roast ? ETrialMethod::Boil : Method == ETrialMethod::Boil ? ETrialMethod::Fry : ETrialMethod::Roast;
	Refresh();
}

void URecipeBookWidget::FilterIngredients(int32 Source)
{
	SourceFilter = Source;
	Refresh();
}

void URecipeBookWidget::ChooseIngredient(int32 ID)
{
	FocusItem = ID;
	Feedback.Reset();
	auto* Player = Cast<AShootCharacter>(GetOwningPlayerPawn());
	if (LoadedTray.Num() + Tray.Num() < AResearchStove::TrayCapacity)
	{
		for (bool bBasket : {true, false})
		{
			if ((bBasket && SourceFilter == 2) || (!bBasket && SourceFilter == 1)) continue;
			const int32 Count = TrialKitchen::Stock(Player,Fridge.Get(),bBasket).FindRef(ID);
			if (Remaining(Tray,ID,Count,bBasket) > 0)
			{
				Tray.Add({ID,bBasket});
				break;
			}
		}
	}
	else Feedback = TEXT("锅里已满，先移除一份食材。");
	Refresh();
}

void URecipeBookWidget::RemoveIngredient(int32 Index)
{
	if (!Tray.IsValidIndex(Index)) return;
	Tray.RemoveAt(Index);
	FocusItem = Tray.IsEmpty() ? INDEX_NONE : Tray.Last().ID;
	Feedback.Reset();
	Refresh();
}

void URecipeBookWidget::StartCooking()
{
	if (Presentation != EPresentation::Browse) return;
	auto* Player = Cast<AShootCharacter>(GetOwningPlayerPawn());
	if (!Station.IsValid() || Station.Get() != NearbyKitchen(Player))
		Feedback = TEXT("请到研究所的菜谱册旁试菜。");
	else if (Station->bResearching || Station->StoredItemIDs != LoadedTray)
		Feedback = TEXT("试菜台已被占用，请先到台前查看。");
	else if (TrialKitchen::Submit(Player,Station.Get(),Fridge.Get(),Tray,Method,Feedback))
	{
		Station->TrialResult.AddUObject(this,&URecipeBookWidget::OnTrialResult);
		Presentation = EPresentation::Cooking;
		DrawPresentation();
		return;
	}
	else { Tray.Reset(); FocusItem = INDEX_NONE; }
	Refresh();
}

void URecipeBookWidget::DrawPresentation()
{
	Catalog->SetVisibility(ESlateVisibility::Collapsed);
	Exploration->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Exploration->ClearChildren();
	if (Presentation == EPresentation::Cooking) return;
	const bool Success = ResultDish != INDEX_NONE;
	auto* GI = GetGameInstance<UBaseGameInstance>();
	auto* FS = GI ? GI->foodSystem.Get() : nullptr;
	auto* Layer = Exploration.Get();
	auto* Back = WidgetTree->ConstructWidget<UButton>();
	MenuNavigation::Back(WidgetTree, Back);
	Back->OnClicked.AddDynamic(this,&URecipeBookWidget::DismissResult);
	auto* Effects = WidgetTree->ConstructWidget<UNativeWidgetHost>();
	Effects->SetContent(SNew(SDishSparkles).Burnt(!Success));
	Effects->SetVisibility(ESlateVisibility::HitTestInvisible);
	RecipePlace(Layer,Effects,440,240,560,330);

	auto* Heading = RecipePanel(WidgetTree,Success ? Aqua : Honey,29);
	Heading->SetContent(RecipeLabel(WidgetTree,Success ? TEXT("研究成功") : TEXT("研究失败"),30));
	RecipePlace(Layer,Heading,572,174,296,58);
	if (Success && !ResultModel && FS)
		RecipePlace(Layer,Medallion(WidgetTree,FS->GetFoodIcon(ResultDish),188,TEXT("?")),626,311,188,188);

	auto* CaptionPanel = RecipePanel(WidgetTree,RecipePaper,24);
	const FString Caption = Success && FS ? FS->GetMenuData(ResultDish).FoodName : Feedback;
	const float Width = Success ? 304.f : FMath::Clamp(66.f + Caption.Len() * 28.f, 420.f, 800.f);
	CaptionPanel->SetContent(RecipeLabel(WidgetTree,Caption,Success ? 26 : 20));
	RecipePlace(Layer,CaptionPanel,720.f - Width * .5f,670,Width,50);
	if (Success)
	{
		const auto* Time = GI && GI->businessSimulation ? GI->businessSimulation->TimeSystem.Get() : nullptr;
		const bool bNeedsStock = FS && MenuShopping::Portions(GetWorld(), FS->GetMenuData(ResultDish).MenuItems) == 0;
		const TCHAR* Next = bNeedsStock
			? TEXT("下一步：先补齐这道菜的食材，再到门口上架。")
			: Time && Time->IsBusinessOpen()
				? TEXT("下一步：打烊后到门口上架新菜，下次营业时按单上菜。")
				: TEXT("下一步：到门口把新菜挂上今日菜单，再开门招待客人。");
		auto* Details = WidgetTree->ConstructWidget<UVerticalBox>();
		if (!Feedback.IsEmpty()) Details->AddChildToVerticalBox(RecipeLabel(WidgetTree,Feedback,17));
		Details->AddChildToVerticalBox(RecipeLabel(WidgetTree,Next,16));
		auto* Hint = RecipePanel(WidgetTree,RecipePaper,16);
		Hint->SetContent(Details);
		RecipePlace(Layer,Hint,300,728,840,62);
	}
	RecipePlace(Layer,Back,1345,724,55,55);
}
void URecipeBookWidget::ShowResultModel()
{
	auto* Camera = ResearchCamera.Get();
	auto* GI = GetGameInstance<UBaseGameInstance>();
	if (!Camera) return;
	Camera->SetActorTransform(BrowseView);
	SetResultFocus(*Camera,true);
	const UStaticMeshComponent* Source = nullptr;
	UStaticMesh* Mesh = CharredDishMesh;
	if (ResultDish != INDEX_NONE)
	{
		if (!GI || !GI->foodSystem) return;
		const auto DishClass = GI->foodSystem->GetMenuData(ResultDish).CookedActorClass;
		Source = DishClass ? DishClass.GetDefaultObject()->FindComponentByClass<UStaticMeshComponent>() : nullptr;
		Mesh = Source ? Source->GetStaticMesh() : nullptr;
	}
	if (!Mesh) return;

	ResultModel = NewObject<UStaticMeshComponent>(Camera, NAME_None, RF_Transient);
	ResultModel->SetStaticMesh(Mesh);
	if (Source)
		for (int32 Index = 0; Index < Source->GetNumMaterials(); ++Index)
			ResultModel->SetMaterial(Index, Source->GetMaterial(Index));
	ResultModel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ResultModel->SetCanEverAffectNavigation(false);
	ResultModel->SetCastShadow(false);
	ResultModel->SetOnlyOwnerSee(true);
	Camera->AddInstanceComponent(ResultModel);

	const FVector Extent = Mesh->GetBounds().BoxExtent;
	const FVector AuthoredScale = Source ? Source->GetRelativeScale3D() : FVector::OneVector;
	const double HalfWidth = (Extent * AuthoredScale).GetAbsMax();
	ResultModel->SetWorldScale3D(AuthoredScale * (9.0 / FMath::Max(HalfWidth, 0.01)));
	ResultModel->SetWorldRotation(FRotator(0.f, Camera->GetActorRotation().Yaw + 150.f, 0.f).Quaternion() * (Source ? Source->GetRelativeRotation().Quaternion() : FQuat::Identity));
	PositionResultModel(0.f);
	ResultModel->RegisterComponent();
}

void URecipeBookWidget::PositionResultModel(float DeltaTime)
{
	const auto* Camera = ResearchCamera.Get();
	if (!Camera || !ResultModel) return;

	const FVector Center = Camera->GetActorLocation() + Camera->GetActorForwardVector() * ResultFocusDistance;
	const FQuat Turn(FVector::UpVector, FMath::DegreesToRadians(12.0 * DeltaTime));
	const FQuat Rotation = (Turn * ResultModel->GetComponentQuat()).GetNormalized();
	const FVector MeshCenter = ResultModel->GetStaticMesh()->GetBounds().Origin * ResultModel->GetComponentScale();
	ResultModel->SetWorldLocationAndRotation(Center - Rotation.RotateVector(MeshCenter), Rotation);
}

void URecipeBookWidget::ClearResultModel()
{
	if (auto* Camera = ResearchCamera.Get()) SetResultFocus(*Camera,false);
	if (ResultModel) ResultModel->DestroyComponent();
	ResultModel = nullptr;
}

void URecipeBookWidget::OnTrialResult(int32 Dish,const FString& Detail)
{
	if (Presentation != EPresentation::Cooking) return;
	if (Station.IsValid()) Station->TrialResult.RemoveAll(this);
	ResultDish=Dish;
	Feedback = Detail;
	Presentation=EPresentation::Result;
	if (PreviewCart) PreviewCart->Display(Method,{});
	ShowResultModel();
	DrawPresentation();
}
void URecipeBookWidget::DismissResult()
{
	if (Presentation != EPresentation::Result) return;
	ClearResultModel();
	if (Station.IsValid()) Station->TrialResult.RemoveAll(this);
	if (ResearchCamera.IsValid()) ResearchCamera->SetActorTransform(BrowseView);
	Presentation=EPresentation::Browse;
	if (ResultDish != INDEX_NONE) SelectedID=ResultDish;
	LoadedTray.Reset();
	ShowRecipes();
}

void URecipeBookWidget::DrawExploration()
{
	auto* GI = GetGameInstance<UBaseGameInstance>();
	auto* FS = GI ? GI->foodSystem.Get() : nullptr;
	if (!FS) return;
	auto* Layer = Exploration.Get();
	auto* Player = Cast<AShootCharacter>(GetOwningPlayerPawn());
	const auto BasketStock = TrialKitchen::Stock(Player,Fridge.Get(),true);
	const auto ColdStock = TrialKitchen::Stock(Player,Fridge.Get(),false);
	const auto Milk = FLinearColor(FColor(248,238,209));
	auto Badge = [&](const FString& Caption, FLinearColor Fill, FLinearColor Font, int32 Size, float Radius)
	{
		auto* B = RecipePanel(WidgetTree,Fill,Radius);
		B->SetContent(RecipeLabel(WidgetTree,Caption,Size,Font));
		return B;
	};
	auto Choice = [&](FSimpleDelegate Action, FLinearColor Fill, float Radius)
	{
		auto* B = WidgetTree->ConstructWidget<URecipeChoiceButton>();
		B->Bind(MoveTemp(Action));
		Style(B,Fill,Radius,Fill);
		return B;
	};
	RecipePlace(Layer,RecipePanel(WidgetTree,RecipePaper,32),28,40,438,754);
	RecipePlace(Layer,RecipePanel(WidgetTree,Aqua,10),16,15,472,76);
	RecipePlace(Layer,Medallion(WidgetTree,FS->GetMenuData(SelectedID).MenuIcon,70,TEXT("?")),28,16,70,70);
	RecipePlace(Layer,RecipeLabel(WidgetTree,TEXT("菜谱册  /  试菜台"),14,Teal),108,21,230,26);
	RecipePlace(Layer,RecipeLabel(WidgetTree,TEXT("探索未知菜肴"),24),108,43,230,40);
	RecipePlace(Layer,Badge(TEXT("?    ???"),Milk,RecipeMuted,19,16),47,103,173,45);
	RecipePlace(Layer,Badge(TEXT("?    ???"),Milk,RecipeMuted,19,16),239,103,173,45);
	RecipePlace(Layer,RecipePanel(WidgetTree,Aqua,2),47,162,391,3);
	const TCHAR* Filters[] = {TEXT("全部"),TEXT("篮子"),TEXT("冰箱")};
	for (int32 I = 0; I < 3; ++I)
	{
		auto* B = Choice(FSimpleDelegate::CreateUObject(this,&URecipeBookWidget::FilterIngredients,I),SourceFilter == I ? Teal : Milk,20);
		B->SetContent(RecipeLabel(WidgetTree,Filters[I],14,SourceFilter == I ? RecipeCream : RecipeInk));
		RecipePlace(Layer,B,39,208+I*67,60,50);
	}
	RecipePlace(Layer,RecipeLabel(WidgetTree,Filters[SourceFilter],17,RecipeMuted),108,177,309,34);
	TArray<int32> IDs;
	if (SourceFilter != 2) BasketStock.GetKeys(IDs);
	if (SourceFilter != 1) for (auto Pair : ColdStock) IDs.AddUnique(Pair.Key);
	IDs.Sort();
	auto* Scroll = WidgetTree->ConstructWidget<UScrollBox>();
	RecipePlace(Layer,Scroll,104,219,346,541);
	auto* Ingredients = WidgetTree->ConstructWidget<UUniformGridPanel>();
	Ingredients->SetSlotPadding(FMargin(4));
	Scroll->AddChild(Ingredients);
	for (int32 I = 0; I < IDs.Num(); ++I)
	{
		const int32 ID = IDs[I];
		const FString Name = FS->GetItemDisplayName(ID);
		int64 Left = 0;
		if (SourceFilter != 2) Left += Remaining(Tray,ID,BasketStock.FindRef(ID),true);
		if (SourceFilter != 1) Left += Remaining(Tray,ID,ColdStock.FindRef(ID),false);
		int32 Last = INDEX_NONE, Count = 0;
		for (int32 SlotIndex = 0; SlotIndex < Tray.Num(); ++SlotIndex)
			if (Tray[SlotIndex].ID == ID) { Last = SlotIndex; ++Count; }
		auto* Box = WidgetTree->ConstructWidget<USizeBox>();
		Box->SetWidthOverride(73); Box->SetHeightOverride(95);
		auto* Face = WidgetTree->ConstructWidget<UCanvasPanel>(); Box->SetContent(Face);
		auto* B = Choice(FSimpleDelegate::CreateUObject(this,&URecipeBookWidget::ChooseIngredient,ID),Milk,36);
		B->SetToolTipText(FText::FromString(Name));
		Style(B,Milk,36,Count ? Honey : Aqua,Count ? 4 : 2);
		B->SetContent(Medallion(WidgetTree,FS->GetItemIcon(ID),58,Name.Left(1)));
		RecipePlace(Face,B,0,7,72,72);
		auto* Amount = RecipeLabel(WidgetTree,Left >= MAX_int32 ? TEXT("不限") : FString::Printf(TEXT("×%lld"),Left),13,RecipeMuted);
		RecipePlace(Face,Amount,5,76,62,19);
		if (Count)
		{
			auto* Minus = Choice(FSimpleDelegate::CreateUObject(this,&URecipeBookWidget::RemoveIngredient,Last),Dark,12);
			Minus->SetContent(RecipeLabel(WidgetTree,FString::Printf(TEXT("− %d"),Count),11,RecipeCream));
			RecipePlace(Face,Minus,35,0,38,23);
		}
		Ingredients->AddChildToUniformGrid(Box,I/4,I%4);
	}
	if (IDs.IsEmpty()) RecipePlace(Layer,RecipeLabel(WidgetTree,TEXT("这里还没有食材"),17,RecipeMuted),112,265,310,48);

	RecipePlace(Layer,RecipePanel(WidgetTree,RecipePaper,35),476,142,291,325);
	const bool HasItem = FocusItem != INDEX_NONE;
	const FString Name = HasItem ? FS->GetItemDisplayName(FocusItem) : FString(TEXT("待选食材"));
	RecipePlace(Layer,Medallion(WidgetTree,HasItem ? FS->GetItemIcon(FocusItem) : nullptr,104,HasItem ? Name.Left(1) : FString(TEXT("?"))),569,119,104,104);
	RecipePlace(Layer,RecipeLabel(WidgetTree,Name,24),490,238,263,50);
	RecipePlace(Layer,RecipePanel(WidgetTree,Aqua,2),519,295,205,3);
	const auto* Info = HasItem ? FS->GetItemDetails(FocusItem) : nullptr;
	auto* Hint = RecipeLabel(WidgetTree,HasItem ? (Info && !Info->ItemDes.IsEmpty() ? Info->ItemDes : FString(TEXT("可用于试菜"))) : FString(TEXT("点选食材放入锅中")),16,RecipeMuted);
	Hint->SetAutoWrapText(true);
	RecipePlace(Layer,Hint,498,308,246,92);
	if (HasItem) RecipePlace(Layer,RecipeLabel(WidgetTree,Info && Info->bWildOnly ? TEXT("野外特产") : TEXT("食材"),14,Teal),503,414,235,28);

	for (int32 I = 0; I < FMath::Max(2,LoadedTray.Num()+Tray.Num()); ++I)
	{
		const float Y = 302 + I*90;
		if (LoadedTray.IsValidIndex(I))
		{
			const int32 ID = LoadedTray[I];
			auto* Fixed = Medallion(WidgetTree,FS->GetItemIcon(ID),76,FS->GetItemDisplayName(ID).Left(1));
			Fixed->SetToolTipText(FText::FromString(TEXT("已在炉中")));
			RecipePlace(Layer,Fixed,1323,Y,76,76);
			continue;
		}
		const int32 Pick = I-LoadedTray.Num();
		if (!Tray.IsValidIndex(Pick)) { RecipePlace(Layer,Badge(TEXT("?"),Teal,RecipeCream,31,39),1323,Y,76,76); continue; }
		const int32 ID = Tray[Pick].ID;
		auto* Remove = Choice(FSimpleDelegate::CreateUObject(this,&URecipeBookWidget::RemoveIngredient,Pick),RecipeCream,39);
		Remove->SetContent(Medallion(WidgetTree,FS->GetItemIcon(ID),66,FS->GetItemDisplayName(ID).Left(1)));
		RecipePlace(Layer,Remove,1323,Y,76,76);
		auto* Minus = Badge(TEXT("−"),RecipeAmber,RecipeCream,15,12);
		Minus->SetVisibility(ESlateVisibility::HitTestInvisible);
		RecipePlace(Layer,Minus,1381,Y-2,23,23);
	}
	auto* Back = WidgetTree->ConstructWidget<UButton>();
	MenuNavigation::Back(WidgetTree, Back, FText::FromString(TEXT("返回菜谱册")));
	Back->OnClicked.AddDynamic(this,&URecipeBookWidget::ShowRecipes);
	RecipePlace(Layer,Back,1346,20,62,55);
	auto* MethodButton = ButtonLabel(WidgetTree,Method == ETrialMethod::Boil ? TEXT("⇄   煮锅 · 煮") : Method == ETrialMethod::Fry ? TEXT("⇄   煎锅 · 煎") : TEXT("⇄   烧烤炉 · 烤"),Teal,RecipeCream,18);
	MethodButton->OnClicked.AddDynamic(this,&URecipeBookWidget::SwitchMethod);
	RecipePlace(Layer,MethodButton,849,722,210,58);
	const bool bEmpty = Tray.IsEmpty() && LoadedTray.IsEmpty();
	auto* Cook = ButtonLabel(WidgetTree,bEmpty ? TEXT("请选择食材") : TEXT("开始烹饪"),Honey,RecipeInk,21);
	Cook->SetIsEnabled(!bEmpty);
	Cook->OnClicked.AddDynamic(this,&URecipeBookWidget::StartCooking);
	RecipePlace(Layer,Cook,1150,722,250,58);
	const FString Message = !Feedback.IsEmpty() ? Feedback : !Station.IsValid() ? FString(TEXT("在研究所的菜谱册旁可以试菜。")) : FString();
	if (!Message.IsEmpty()) RecipePlace(Layer,Badge(Message,Dark,RecipeCream,15,16),831,657,569,45);
}

FReply URecipeBookWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();

	// 打开状态下 E / Esc / 手柄B 关闭：图鉴是模态界面，关闭由自己处理，避免 E 又被世界交互拿走
	if (Key == EKeys::E || Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right)
	{
		if (Presentation == EPresentation::Result) DismissResult();
		else if (Presentation == EPresentation::Browse) { if (bExploring) ShowRecipes(); else CloseSelf(); }
		return FReply::Handled();
	}

	if (!bExploring && ScrollBox)
	{
		// 键盘方向键保持原“滚动列表”行为；手柄十字键不在这里消费，
		// 交给 Slate 原生焦点导航在食谱卡片间移动（ScrollBox 会自动跟随焦点滚动），
		// 这样手柄 A 才有可以确认的目标。
		float Delta = 0.f;
		if (Key == EKeys::Up) Delta = -120.f;
		else if (Key == EKeys::Down) Delta = 120.f;
		else if (Key == EKeys::PageUp) Delta = -560.f;
		else if (Key == EKeys::PageDown) Delta = 560.f;

		if (Delta != 0.f)
		{
			ScrollBox->SetScrollOffset(FMath::Max(0.f, ScrollBox->GetScrollOffset() + Delta));
			return FReply::Handled();
		}
	}

	// 手柄 A：普通 SButton 不响应手柄确认键，这里手动触发当前焦点按钮
	if (Key == EKeys::Gamepad_FaceButton_Bottom
		&& UMenuNavigationLibrary::PressFocusedButton(this))
	{
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void URecipeBookWidget::HandleCloseButtonClicked()
{
	CloseSelf();
}

void URecipeBookWidget::CloseSelf()
{
	SetUIInputEnabled(false);
	RemoveFromParent();
}

void URecipeBookWidget::SetUIInputEnabled(bool bEnabled)
{
	APlayerController* PC = OwnerController.Get();
	if (!PC)
	{
		return;
	}

	if (bEnabled)
	{
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(TakeWidget());
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		PC->bShowMouseCursor = true;
	}
	else
	{
		MenuNavigation::RestoreGameInput(*this, false);
	}
}

void URecipeBookWidget::NativeTick(const FGeometry& Geometry,float DeltaTime)
{
	Super::NativeTick(Geometry,DeltaTime);
	ModalHud::Update(HudMask);
	if (ResultModel) PositionResultModel(DeltaTime);
	if (Presentation == EPresentation::Cooking)
	{
		if (!Station.IsValid() || !Station->bResearching) { CloseSelf(); return; }
		const float Progress = 1.f-Station->ResearchRemainTime/FMath::Max(.01f,Station->ResearchTotalTime);
		if (PreviewCart) PreviewCart->Animate(Progress);
		if (ResearchCamera.IsValid())
		{
			const auto& Frame = Station->GetActorTransform();
			const FVector Eye = Frame.TransformPositionNoScale(FVector(18,270,158));
			const FVector Look = Frame.TransformPositionNoScale(FVector(0,0,110));
			FTransform View;
			View.Blend(BrowseView,FTransform((Look-Eye).Rotation(),Eye),FMath::SmoothStep(.05f,.55f,Progress));
			ResearchCamera->SetActorTransform(View);
		}
	}
}

void URecipeBookWidget::NativeDestruct()
{
	ClearResultModel();
	if (Station.IsValid()) Station->TrialResult.RemoveAll(this);
	PreviewCart = nullptr;
	Presentation = EPresentation::Browse;
	HudMask.Reset();
	RestoreView();
	if (APlayerController* PC = OwnerController.Get())
	{
		ActiveBooks.Remove(TWeakObjectPtr<APlayerController>(PC));
		if (IsActivated()) MenuNavigation::RestoreGameInput(*this, false);
	}
	Super::NativeDestruct();
}
