#include "UI/GladeDevelopmentWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "EngineUtils.h"
#include "Environment/KitchenGladeRegion.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"
#include "UI/DiscoveryToastWidget.h"

namespace
{
	TMap<TWeakObjectPtr<APlayerController>, TWeakObjectPtr<UGladeDevelopmentWidget>> GladeWidgets;
	const FLinearColor GladeInk(FColor::FromHex(TEXT("6B4A28")));
	const FLinearColor GladeGreen(FColor::FromHex(TEXT("5F7C33")));
	const FLinearColor GladeAmber(FColor::FromHex(TEXT("B0722A")));
}

void UGladeDevelopmentWidget::EnsureForPlayer(APlayerController* PC)
{
	if (!PC || !PC->IsLocalPlayerController()) return;
	if (GladeWidgets.FindRef(PC).IsValid()) return;
	auto* Widget = CreateWidget<UGladeDevelopmentWidget>(PC);
	if (Widget && Widget->AddToPlayerScreen(19)) GladeWidgets.Add(PC, Widget);
}

TSharedRef<SWidget> UGladeDevelopmentWidget::RebuildWidget()
{
	if (WidgetTree->RootWidget) return Super::RebuildWidget();
	SetVisibility(ESlateVisibility::HitTestInvisible);
	auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;
	Card = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("GladeCard"));
	Card->SetBrush(FSlateRoundedBoxBrush(FLinearColor(FColor::FromHex(TEXT("FFFAEE"))), 12.f,
		FLinearColor(FColor::FromHex(TEXT("D4AA60"))), 1.f));
	Card->SetPadding(FMargin(16.f, 12.f));
	auto* Width = WidgetTree->ConstructWidget<USizeBox>();
	Width->SetWidthOverride(324.f);
	Card->SetContent(Width);
	auto* Column = WidgetTree->ConstructWidget<UVerticalBox>();
	Width->SetContent(Column);
	auto AddText = [&](const TCHAR* Name, int32 Size, float TopPadding)
	{
		auto* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Text->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), Size));
		Text->SetColorAndOpacity(FSlateColor(GladeInk));
		Text->SetAutoWrapText(true);
		Column->AddChildToVerticalBox(Text)->SetPadding(FMargin(0.f, TopPadding, 0.f, 0.f));
		return Text;
	};
	Title = AddText(TEXT("GladeTitle"), 17, 0.f);
	Status = AddText(TEXT("GladeStatus"), 15, 5.f);
	ProgressBar = WidgetTree->ConstructWidget<UProgressBar>();
	ProgressBar->SetFillColorAndOpacity(GladeAmber);
	Column->AddChildToVerticalBox(ProgressBar)->SetPadding(FMargin(0.f, 8.f, 0.f, 3.f));
	Counts = AddText(TEXT("GladeCounts"), 14, 4.f);
	Hint = AddText(TEXT("GladeHint"), 12, 7.f);
	auto* CardSlot = Root->AddChildToCanvas(Card);
	CardSlot->SetAnchors(FAnchors(0.f, 1.f));
	CardSlot->SetAlignment(FVector2D(0.f, 1.f));
	CardSlot->SetPosition(FVector2D(22.f, -120.f));
	CardSlot->SetAutoSize(true);
	Card->SetVisibility(ESlateVisibility::Collapsed);
	return Super::RebuildWidget();
}

void UGladeDevelopmentWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	RefreshElapsed += InDeltaTime;
	if (RefreshElapsed >= 0.25f)
	{
		RefreshElapsed = 0.f;
		Refresh();
	}
}

void UGladeDevelopmentWidget::Refresh()
{
	if (!Card) return;
	const APlayerController* PC = GetOwningPlayer();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	AKitchenGladeRegion* Region = nullptr;
	if (Pawn)
	{
		const FVector Location = Pawn->GetActorLocation();
		Region = CurrentRegion.Get();
		if (!Region || !Region->ContainsLocation(Location, 40.f))
		{
			Region = nullptr;
			for (TActorIterator<AKitchenGladeRegion> It(GetWorld()); It; ++It)
			{
				if (It->ContainsLocation(Location) && (!Region || It->GetRegionSaveKey() < Region->GetRegionSaveKey())) Region = *It;
			}
		}
	}
	const bool bChanged = CurrentRegion.Get() != Region;
	CurrentRegion = Region;
	Card->SetVisibility(Region ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!Region) { bWasOpen = false; return; }
	Region->RefreshDevelopmentProgress();
	const auto& Progress = Region->DevelopmentProgress;
	if (!bChanged && !bWasOpen && Progress.bIsOpen)
	{
		UDiscoveryToastWidget::ShowMessage(GetOwningPlayer(), TEXT("区域已开放"),
			Region->RegionName.ToString() + TEXT("已清理完成，可以利用这片区域了"), GladeGreen);
	}
	bWasOpen = Progress.bIsOpen;
	Title->SetText(Region->RegionName);
	Status->SetText(FText::FromString(!Progress.bGenerationReady ? TEXT("正在生成区域资源…") :
		Progress.bIsOpen ? TEXT("已开放 · 可以利用这片区域") : FString::Printf(TEXT("开发进度  %d%%"), FMath::FloorToInt(Progress.Completion * 100.f))));
	Status->SetColorAndOpacity(FSlateColor(Progress.bIsOpen ? GladeGreen : GladeAmber));
	ProgressBar->SetPercent(Progress.Completion);
	ProgressBar->SetFillColorAndOpacity(Progress.bIsOpen ? GladeGreen : GladeAmber);
	Counts->SetText(FText::FromString(FString::Printf(TEXT("树木 %d/%d     石头 %d/%d"),
		Progress.FelledTrees, Progress.TotalTrees, Progress.ClearedRocks, Progress.TotalRocks)));
	Hint->SetText(FText::FromString(Progress.bIsOpen ? TEXT("树桩保留作景观，不阻挡区域使用") : TEXT("斧头砍树 · 镐头清石 · 清理全部资源后开放")));
}

void UGladeDevelopmentWidget::NativeDestruct()
{
	if (GladeWidgets.FindRef(GetOwningPlayer()).Get() == this) GladeWidgets.Remove(GetOwningPlayer());
	Super::NativeDestruct();
}
