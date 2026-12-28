// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/TutorialGuideWidget.h"
#include "UI/ShopGrowthWidget.h"

#include "Game/TutorialTaskManager.h"
#include "Game/BaseLevelBP.h"
#include "NPC/ChairSeat.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Border.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "SceneView.h"
#include "UnrealClient.h"
#include "Styling/CoreStyle.h"
#include "UObject/ConstructorHelpers.h"
#include "Input/CommonUIActionRouterBase.h"

namespace
{
	/** 每日任务面板整局唯一：独立挂在玩家屏幕最上层（EWidgetZOrder::TaskList），分屏不按玩家复制 */
	TWeakObjectPtr<UTutorialGuideWidget> GSharedGuide;

	FLinearColor TutorialColor(const TCHAR* Hex)
	{
		return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
	}

	UBorder* TutorialPanel(UWidgetTree* Tree, FLinearColor Fill, float Radius,
		FLinearColor Outline = FLinearColor::Transparent, float OutlineWidth = 0.f)
	{
		UBorder* Border = Tree->ConstructWidget<UBorder>();
		Border->SetBrush(FSlateRoundedBoxBrush(Fill, Radius, Outline, OutlineWidth));
		Border->SetPadding(FMargin(0.f));
		Border->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		return Border;
	}

	USizeBox* TaskDot(UWidgetTree* Tree, float Diameter)
	{
		auto* Layers = Tree->ConstructWidget<UOverlay>();
		auto AddDisc = [&](float Size, const TCHAR* Hex)
		{
			auto* Disc = Tree->ConstructWidget<USizeBox>();
			Disc->SetWidthOverride(Size);
			Disc->SetHeightOverride(Size);
			Disc->SetContent(TutorialPanel(Tree,TutorialColor(Hex),Size * .5f));
			auto* DiscSlot = Layers->AddChildToOverlay(Disc);
			DiscSlot->SetHorizontalAlignment(HAlign_Center);
			DiscSlot->SetVerticalAlignment(VAlign_Center);
		};
		AddDisc(Diameter,TEXT("FFE87D"));
		AddDisc(Diameter * .575f,TEXT("494336"));
		AddDisc(Diameter * .175f,TEXT("FFF8DB"));
		auto* Dot = Tree->ConstructWidget<USizeBox>();
		Dot->SetContent(Layers);
		return Dot;
	}

	/** 有菜单 / 模态界面打开时，导航游标（HUD 层）必须让位，不能浮在窗口之上 */
	bool IsUIOpenForGuide(const APlayerController* PC, const UUserWidget& Context)
	{
		if (!PC) return true;
		if (PC->bShowMouseCursor) return true;
		if (const auto* Router = UCommonUIActionRouterBase::Get(Context);
			Router && Router->GetActiveInputMode() == ECommonInputMode::Menu)
		{
			return true;
		}
		return UShopGrowthWidget::IsOpenForPlayer(PC);
	}

}

void UTutorialGuideWidget::EnsureForPlayer(APlayerController* PC, ATutorialTaskManager* InManager)
{
	if (!IsValid(PC) || !PC->IsLocalController() || !PC->GetLocalPlayer() || !IsValid(InManager))
	{
		return;
	}

	// 已有实例时只更新绑定：分屏下第二个本地玩家不会复制出第二份每日任务 UI。
	if (UTutorialGuideWidget* Existing = GSharedGuide.Get())
	{
		if (Existing->GetWorld() == PC->GetWorld())
		{
			Existing->SetManager(InManager);
			return;
		}
		GSharedGuide.Reset();
	}

	UTutorialGuideWidget* Guide = CreateWidget<UTutorialGuideWidget>(PC, UTutorialGuideWidget::StaticClass());
	if (!Guide)
	{
		return;
	}
	Guide->SetManager(InManager);
	Guide->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	// 与商城 / 菜单同为 AddToViewport（SGameLayerManager 的 Viewport 层），
	// 用 TaskList(3000) 压在窗口 20/120/300 与照片剧情 2000 之上；
	// 若走 AddToPlayerScreen，即使 ZOrder=3000 也仍在 Player(100) 层被 Viewport(200) 层盖住。
	Guide->AddToViewport(static_cast<int32>(EWidgetZOrder::TaskList));
	if (Guide->IsInViewport())
	{
		GSharedGuide = Guide;
	}
}

void UTutorialGuideWidget::SetManager(ATutorialTaskManager* InManager)
{
	Manager = InManager;
	GSharedGuide = this;

	if (!OwnerController.IsValid())
	{
		if (APlayerController* PC = GetOwningPlayer())
		{
			OwnerController = PC;
		}
		else if (UWorld* World = GetWorld())
		{
			if (APlayerController* LocalPC = UGameplayStatics::GetPlayerController(World, 0))
			{
				OwnerController = LocalPC;
			}
		}
	}
}

TSharedRef<SWidget> UTutorialGuideWidget::RebuildWidget()
{
	auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;
	Root->SetVisibility(ESlateVisibility::HitTestInvisible);
	ChecklistSize = WidgetTree->ConstructWidget<USizeBox>();
	auto* TrackerSlot = Root->AddChildToCanvas(ChecklistSize);
	TrackerSlot->SetAutoSize(true);
	TrackerSlot->SetPosition(FVector2D(30,204));
	auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	ChecklistSize->SetContent(Column);
	auto MakeLine = [&](float FontSize,const TCHAR* Color)
	{
		auto* Line = WidgetTree->ConstructWidget<UTextBlock>();
		auto Font = FCoreStyle::GetDefaultFontStyle("Bold",FontSize);
		Font.OutlineSettings.OutlineSize = 1;
		Font.OutlineSettings.OutlineColor = FLinearColor(.07f,.05f,.025f,.82f);
		Line->SetFont(Font);
		Line->SetColorAndOpacity(TutorialColor(Color));
		Line->SetShadowOffset(FVector2D(1,2));
		Line->SetShadowColorAndOpacity(FLinearColor(0,0,0,.56f));
		Line->SetAutoWrapText(true);
		return Line;
	};
	auto* ObjectiveRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	Column->AddChildToVerticalBox(ObjectiveRow);
	auto* DotSlot = ObjectiveRow->AddChildToHorizontalBox(TaskDot(WidgetTree,28.f));
	DotSlot->SetVerticalAlignment(VAlign_Top);
	DotSlot->SetPadding(FMargin(0,2,8,0));
	ObjectiveText = MakeLine(19,TEXT("FFFAEB"));
	ObjectiveRow->AddChildToHorizontalBox(ObjectiveText)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	HintText = MakeLine(16,TEXT("FFE494"));
	Column->AddChildToVerticalBox(HintText)->SetPadding(FMargin(36,3,0,0));

	GuidePanel = WidgetTree->ConstructWidget<UBorder>();
	GuidePanel->SetBrush(FSlateRoundedBoxBrush(FLinearColor(.018f,.056f,.052f,.93f), 8.f));
	GuidePanel->SetPadding(FMargin(10,8));
	GuidePanel->SetVisibility(ESlateVisibility::Collapsed);
	Column->AddChildToVerticalBox(GuidePanel)->SetPadding(FMargin(0,9,0,0));
	auto* Conversation = WidgetTree->ConstructWidget<UHorizontalBox>();
	GuidePanel->SetContent(Conversation);
	GuidePortrait = WidgetTree->ConstructWidget<UImage>();
	GuidePortrait->SetDesiredSizeOverride(FVector2D(62,62));
	auto* FaceSlot = Conversation->AddChildToHorizontalBox(GuidePortrait);
	FaceSlot->SetVerticalAlignment(VAlign_Center);
	FaceSlot->SetPadding(FMargin(0,0,10,0));
	auto* Dialogue = WidgetTree->ConstructWidget<UVerticalBox>();
	Conversation->AddChildToHorizontalBox(Dialogue)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	GuideSpeaker = MakeLine(14,TEXT("FFCE78"));
	GuideSpeech = MakeLine(15,TEXT("FFF9E2"));
	Dialogue->AddChildToVerticalBox(GuideSpeaker);
	Dialogue->AddChildToVerticalBox(GuideSpeech)->SetPadding(FMargin(0,2,0,0));

	Waypoint = WidgetTree->ConstructWidget<UCanvasPanel>();
	Waypoint->SetVisibility(ESlateVisibility::Collapsed);
	auto* MarkerSlot = Root->AddChildToCanvas(Waypoint);
	MarkerSlot->SetSize(FVector2D(100,100));
	// Local (50,50) is the target's screen position for both marker states.
	auto AddLayer = [this](UWidget* Layer,FVector2D Center,FVector2D Size)
	{
		auto* LayerSlot = Waypoint->AddChildToCanvas(Layer);
		LayerSlot->SetAlignment(FVector2D(.5,.5));
		LayerSlot->SetPosition(Center);
		LayerSlot->SetSize(Size);
	};
	const auto TutorialGold = TutorialColor(TEXT("FFE87D"));
	AddLayer(TaskDot(WidgetTree,40.f),{50,50},{40,40});

	auto MakeLabel = [&](int32 Size,FLinearColor Color)
	{
		auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
		auto Font = FCoreStyle::GetDefaultFontStyle("Bold",Size);
		Font.OutlineSettings.OutlineSize = 1;
		Font.OutlineSettings.OutlineColor = FLinearColor(.12f,.10f,.07f,.8f);
		Label->SetFont(Font);
		Label->SetJustification(ETextJustify::Center);
		Label->SetColorAndOpacity(Color);
		return Label;
	};
	DistanceLabel = MakeLabel(18,TutorialColor(TEXT("FFF7D7")));
	AddLayer(DistanceLabel,{50,86},{110,28});
	DisplayedMeters = INDEX_NONE;
	DirectionTip = MakeLabel(20,TutorialGold);
	DirectionTip->SetText(FText::FromString(TEXT("▶")));
	AddLayer(DirectionTip,{50,50},{32,32});

	return Root->TakeWidget();
}

void UTutorialGuideWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	ATutorialTaskManager* M = Manager.Get();
	if (!ChecklistSize) return;
	if (!IsValid(M) || !M->bEnable)
	{
		ChecklistSize->SetVisibility(ESlateVisibility::Collapsed);
		Waypoint->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	const FVector2D LocalSize = MyGeometry.GetLocalSize();
	const float Width = FMath::Clamp(LocalSize.X * .29f, 220.f, 410.f);
	if (!FMath::IsNearlyEqual(Width, CachedChecklistWidth))
	{
		ChecklistSize->SetWidthOverride(Width);
		CachedChecklistWidth = Width;
	}
	// Task state updates on the manager's timer. The navigation arrow still updates every frame.
	TextRefreshRemaining -= InDeltaTime;
	if (TextRefreshRemaining <= 0.f)
	{
		TextRefreshRemaining = .2f;
		const auto Entries = M->GetChecklistEntries();
		const auto* Current = Entries.FindByPredicate([](const auto& E){ return !E.bNote && !E.bCompleted; });
		ChecklistSize->SetVisibility(Current ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (Current)
		{
			const FText& Objective = Current->Text;
			if (!Objective.EqualTo(ObjectiveText->GetText())) ObjectiveText->SetText(Objective);
			const FText Hint = M->GetFocusHint();
			if (!Hint.EqualTo(HintText->GetText())) HintText->SetText(Hint);
			HintText->SetVisibility(Hint.IsEmpty() || Hint.EqualTo(Current->Text) ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
			const FString& Speaker = M->GetGuideName();
			GuidePanel->SetVisibility(Speaker.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
			if (!Speaker.IsEmpty() && GuideSpeaker->GetText().ToString() != Speaker)
			{
				GuideSpeaker->SetText(FText::FromString(Speaker));
				const FString Path = FPaths::ProjectContentDir() / TEXT("PhotoStory") / (Speaker + TEXT(".png"));
				auto* Portrait = FImageUtils::ImportFileAsTexture2D(Path);
				GuidePortrait->SetBrushFromTexture(Portrait, false);
				GuidePortrait->SetVisibility(Portrait ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
			}
			if (GuideSpeech->GetText().ToString() != M->GetGuideLine())
				GuideSpeech->SetText(FText::FromString(M->GetGuideLine()));
		}
	}
	APlayerController* PC = OwnerController.Get();
	FVector TargetLocation;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn || IsUIOpenForGuide(PC, *this) || !M->GetFocusTargetLocation(TargetLocation))
	{
		Waypoint->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	FIntRect PlayerViewRect(0, 0, 0, 0);
	FIntPoint WindowSize(0, 0);
	if (ULocalPlayer* LP = PC->GetLocalPlayer())
	{
		if (UGameViewportClient* VC = LP->ViewportClient)
		{
			FSceneViewProjectionData ProjectionData;
			if (VC->Viewport && LP->GetProjectionData(VC->Viewport, ProjectionData))
			{
				PlayerViewRect = ProjectionData.GetConstrainedViewRect();
				WindowSize = VC->Viewport->GetSizeXY();
			}
		}
	}
	if (PlayerViewRect.Width() <= 1 || PlayerViewRect.Height() <= 1 || WindowSize.X <= 1 || WindowSize.Y <= 1)
	{
		Waypoint->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	// 面板挂在 WBP_HUD 内、铺满整个窗口；分屏时用该玩家自己的视口矩形换算，
	// 保证单屏和分屏下箭头都落在玩家自己的画面区域内。
	const FVector2D WindowScale(LocalSize.X / WindowSize.X, LocalSize.Y / WindowSize.Y);
	auto PlayerViewToLocal = [&](const FVector2D& InViewPos)
	{
		return FVector2D((PlayerViewRect.Min.X + InViewPos.X) * WindowScale.X,
			(PlayerViewRect.Min.Y + InViewPos.Y) * WindowScale.Y);
	};
	const FVector2D ViewMin = PlayerViewToLocal(FVector2D::ZeroVector);
	const FVector2D ViewMax = PlayerViewToLocal(FVector2D(PlayerViewRect.Width(), PlayerViewRect.Height()));
	const FVector2D ViewSize = ViewMax - ViewMin;
	const FVector2D ViewCenterLocal = (ViewMin + ViewMax) * 0.5f;

	FVector2D Projected;
	const AActor* FocusActor = M->GetFocusActor();
	const AChairSeat* Seat = FocusActor ? Cast<AChairSeat>(FocusActor->GetParentActor()) : nullptr;
	const bool bPointsAtTableMess = Seat && Seat->GetTableMessActor() == FocusActor;
	const FVector Anchor = TargetLocation + FVector(0.f, 0.f, bPointsAtTableMess ? 25.f : 145.f);
	const bool bInFront = UGameplayStatics::ProjectWorldToScreen(PC,Anchor,Projected,true);
	FVector2D Center = bInFront ? PlayerViewToLocal(Projected) : ViewCenterLocal;
	const FVector2D HalfBounds = (ViewSize * .5 - FVector2D(50,54)).ComponentMax(FVector2D(1,1));
	const FVector2D Delta = Center - ViewCenterLocal;
	const bool bOnScreen = bInFront && FMath::Abs(Delta.X) <= HalfBounds.X && FMath::Abs(Delta.Y) <= HalfBounds.Y;
	Waypoint->SetVisibility(ESlateVisibility::HitTestInvisible);
	DistanceLabel->SetVisibility(bOnScreen ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	DirectionTip->SetVisibility(bOnScreen ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	if (bOnScreen)
	{
		const int32 Meters = FMath::RoundToInt(FVector::Distance(Pawn->GetActorLocation(),TargetLocation) / 100.0);
		if (Meters != DisplayedMeters)
		{
			DistanceLabel->SetText(FText::Format(NSLOCTEXT("Tutorial","WaypointMeters","{0}米"),FText::AsNumber(Meters)));
			DisplayedMeters = Meters;
		}
	}
	else
	{
		FVector2D Direction = Delta.GetSafeNormal();
		if (!bInFront)
		{
			FVector Eye;
			FRotator Rotation;
			PC->GetPlayerViewPoint(Eye,Rotation);
			const FVector Relative = Rotation.UnrotateVector(Anchor - Eye);
			Direction = FVector2D(Relative.Y,-Relative.Z).GetSafeNormal();
			if (Direction.IsNearlyZero()) Direction = FVector2D(0,1);
		}
		const double Edge = FMath::Max(FMath::Abs(Direction.X)/HalfBounds.X,FMath::Abs(Direction.Y)/HalfBounds.Y);
		Center = ViewCenterLocal + Direction / FMath::Max(Edge,UE_DOUBLE_SMALL_NUMBER);
		const float Pulse = .5f - .5f * FMath::Cos(GetWorld()->GetTimeSeconds() * UE_TWO_PI / 1.05f);
		DirectionTip->SetRenderTranslation(Direction * (32.f + 6.f*Pulse));
		DirectionTip->SetRenderTransformAngle(FMath::RadiansToDegrees(FMath::Atan2(Direction.Y,Direction.X)));
		DirectionTip->SetColorAndOpacity(FMath::Lerp(TutorialColor(TEXT("FFF5CB")),TutorialColor(TEXT("FFDC60")),Pulse));
	}
	Waypoint->SetRenderTranslation(Center - FVector2D(50,50));
}

void UTutorialGuideWidget::NativeDestruct()
{
	if (GSharedGuide.Get() == this)
	{
		GSharedGuide.Reset();
	}
	Manager = nullptr;
	Super::NativeDestruct();
}
