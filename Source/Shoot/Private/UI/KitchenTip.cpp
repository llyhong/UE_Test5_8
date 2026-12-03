#include "UI/HUDWidget.h"
#include "Data/KitchenTipData.h"
#include "Game/BusinessTime.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"

bool UHUDWidget::ShowKitchenTip(const FText& Message)
{
	if (!KitchenTipCard)
	{
		UCanvasPanel* Canvas = WidgetTree ? Cast<UCanvasPanel>(WidgetTree->RootWidget) : nullptr;
		if (!Canvas) return false;
		KitchenTipCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("KitchenTipCard"));
		KitchenTipCard->SetBrush(FSlateRoundedBoxBrush(FLinearColor(0.10f, 0.075f, 0.045f, 0.95f), 10.f,
			FLinearColor(0.66f, 0.52f, 0.32f), 1.f));
		KitchenTipCard->SetPadding(FMargin(16.f, 10.f));
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
		Label->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 17));
		Label->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 0.91f, 0.71f)));
		Label->SetWrapTextAt(300.f);
		KitchenTipCard->SetContent(Label);
		UCanvasPanelSlot* CardSlot = Canvas->AddChildToCanvas(KitchenTipCard);
		CardSlot->SetAnchors(FAnchors(1.f, 1.f));
		CardSlot->SetAlignment(FVector2D(1.f, 1.f));
		CardSlot->SetPosition(FVector2D(-22.f, -66.f));
		CardSlot->SetAutoSize(true);
		CardSlot->SetZOrder(21);
	}
	CastChecked<UTextBlock>(KitchenTipCard->GetContent())->SetText(Message);
	KitchenTipCard->SetVisibility(ESlateVisibility::HitTestInvisible);
	return true;
}

void UHUDWidget::RefreshKitchenTip(const UDataTable* Table, const UTimeSystem& Clock, bool bPlaying, int32 CleanPlates)
{
	const int32 Day = Clock.GetBusinessDayNumber();
	const double Now = GetWorld()->GetTimeSeconds();
	if (Day != TipDay)
	{
		TipDay = Day;
		TipHistory.Reset();
		PreviousCleanPlates = INDEX_NONE;
		bUsedPlate = false;
		ActiveTip = NAME_None;
		LastTipEnded = -1.e9;
		if (KitchenTipCard) KitchenTipCard->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (!bPlaying || CleanPlates < 0 || CleanPlates > PreviousCleanPlates)
		bUsedPlate = false;
	else if (CleanPlates < PreviousCleanPlates)
		bUsedPlate = true;
	PreviousCleanPlates = CleanPlates;

	const bool bCanShow = bPlaying && !Clock.IsEndOfDayReached() && Table && Table->GetRowStruct() == FKitchenTipRow::StaticStruct();
	FName Candidate;
	const FKitchenTipRow* Best = nullptr;
	bool bActiveStillRelevant = false;
	if (bCanShow)
	{
		Table->ForeachRow<FKitchenTipRow>(TEXT("Kitchen tips"), [&](FName Name, const FKitchenTipRow& Row)
		{
			FTipHistory& State = TipHistory.FindOrAdd(Name);
			bool bMatches = false;
			switch (Row.Trigger)
			{
			case EKitchenTipWhen::FrozenPreparation:
				bMatches = Clock.IsFrozenPreparation();
				break;
			case EKitchenTipWhen::PlateUsed:
				bMatches = bUsedPlate && CleanPlates >= Row.PlateThreshold;
				break;
			case EKitchenTipWhen::PlateBalance:
				bMatches = CleanPlates >= 0 && CleanPlates == Row.PlateThreshold;
				break;
			}
			if (!Row.bEnabled || Row.Message.IsEmpty() || Day < Row.FirstDay || (Row.LastDay > 0 && Day > Row.LastDay) || !bMatches)
			{
				State.EligibleSince = -1.;
				State.bShownThisOccurrence = false;
				return;
			}
			if (Name == ActiveTip) bActiveStillRelevant = true;
			if (State.EligibleSince < 0.) State.EligibleSince = Now;
			if (State.bShownThisOccurrence || State.Shows >= Row.MaxPerDay || Now < State.EligibleSince + Row.DelaySeconds
				|| Now < State.LastShown + Row.RepeatCooldownSeconds)
				return;
			if (!Best || Row.Priority > Best->Priority || (Row.Priority == Best->Priority && Name.LexicalLess(Candidate)))
			{
				Candidate = Name;
				Best = &Row;
			}
		});
	}
	else
	{
		for (auto& Pair : TipHistory) Pair.Value.EligibleSince = -1.;
	}
	if (!ActiveTip.IsNone() && (!bActiveStillRelevant || Now >= HideTipAt))
	{
		KitchenTipCard->SetVisibility(ESlateVisibility::Collapsed);
		ActiveTip = NAME_None;
		LastTipEnded = Now;
	}
	if (!Best || !ActiveTip.IsNone() || Now < LastTipEnded + Best->QuietSeconds || !ShowKitchenTip(Best->Message)) return;
	FTipHistory& State = TipHistory.FindChecked(Candidate);
	State.bShownThisOccurrence = true;
	State.LastShown = Now;
	++State.Shows;
	ActiveTip = Candidate;
	HideTipAt = Now + Best->DurationSeconds;
	UE_LOG(LogTemp, Verbose, TEXT("[KitchenTip] Day %d: %s"), Day, *Candidate.ToString());
}
