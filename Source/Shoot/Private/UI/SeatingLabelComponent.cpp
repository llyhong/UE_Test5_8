#include "UI/SeatingLabelComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

USeatingLabelComponent::USeatingLabelComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickInterval = 0.5f;
}

void USeatingLabelComponent::SetContent(UWidgetComponent& View) const
{
	static const FSlateRoundedBoxBrush Bubble(FLinearColor(1.f, .94f, .79f), 13.f);
	static const FSlateRoundedBoxBrush Sign(FLinearColor(.055f, .23f, .18f), 7.f);
	auto Column = SNew(SVerticalBox).Visibility(EVisibility::HitTestInvisible);
	Column->AddSlot().AutoHeight().HAlign(HAlign_Center)
	[
		SNew(SBorder)
		.BorderImage(bSpeechBubble ? &Bubble : &Sign)
		.Padding(bSpeechBubble ? FMargin(12, 6) : FMargin(8, 3))
		[
			SNew(STextBlock).Text(Label)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", bSpeechBubble ? 16 : 13))
			.ColorAndOpacity(bSpeechBubble ? FLinearColor(.13f, .07f, .035f) : FLinearColor::White)
		]
	];
	if (bSpeechBubble)
	{
		Column->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, -5, 0, 0)
		[SNew(STextBlock).Text(FText::FromString(TEXT("▼")))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12)).ColorAndOpacity(FLinearColor(1.f, .94f, .79f))];
	}
	View.SetSlateWidget(Column);
}

void USeatingLabelComponent::SetLabel(const FText& Text, bool bSpeech)
{
	if (Text.EqualTo(Label) && bSpeech == bSpeechBubble) return;
	Label = Text;
	bSpeechBubble = bSpeech;
	SetVisibility(true, true);
	for (const auto& Entry : Views) SetContent(*Entry.Value);
	SyncPlayers();
	SetComponentTickEnabled(true);
}

void USeatingLabelComponent::ClearLabel()
{
	Label = FText::GetEmpty();
	SetVisibility(false, true);
	SetComponentTickEnabled(false);
}

void USeatingLabelComponent::SyncPlayers()
{
	UGameInstance* Game = GetWorld()->GetGameInstance();
	if (!Game) return;
	const auto& Players = Game->GetLocalPlayers();
	for (auto It = Views.CreateIterator(); It; ++It)
	{
		if (!Players.Contains(It.Key()))
		{
			It.Value()->DestroyComponent();
			It.RemoveCurrent();
		}
	}
	for (ULocalPlayer* Player : Players)
	{
		if (!Player || Views.Contains(Player)) continue;
		auto* View = NewObject<UWidgetComponent>(GetOwner());
		View->SetupAttachment(this);
		View->SetWidgetSpace(EWidgetSpace::Screen);
		View->SetOwnerPlayer(Player);
		View->SetDrawAtDesiredSize(true);
		View->SetPivot(FVector2D(.5, 1));
		View->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		View->SetGenerateOverlapEvents(false);
		View->SetCanEverAffectNavigation(false);
		View->RegisterComponent();
		SetContent(*View);
		Views.Add(Player, View);
	}
}

void USeatingLabelComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	SyncPlayers();
}
