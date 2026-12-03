// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/OrderFeedbackWidget.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "UI/HUDWidget.h"
#include "UObject/ConstructorHelpers.h"

UOrderFeedbackWidget::UOrderFeedbackWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<USoundBase> SuccessFinder(
		TEXT("/Game/StackOBot/Audio/SFX/Waves/SFX_Coin_Collect.SFX_Coin_Collect"));
	if (SuccessFinder.Succeeded())
	{
		SuccessSound = SuccessFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<USoundBase> TipFinder(
		TEXT("/Game/StackOBot/Audio/SFX/Waves/SFX_Coin_Spawn.SFX_Coin_Spawn"));
	if (TipFinder.Succeeded())
	{
		TipSound = TipFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UTexture2D> CoinFinder(TEXT("/Game/_Demo/Textures/ICON/T_UI_Coin.T_UI_Coin"));
	if (CoinFinder.Succeeded())
	{
		CoinTexture = CoinFinder.Object;
	}
}

void UOrderFeedbackWidget::SetTargetHud(UHUDWidget* InHud)
{
	TargetHud = InHud;
}

TSharedRef<SWidget> UOrderFeedbackWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		FxCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("OrderFeedbackCanvas"));
		FxCanvas->SetVisibility(ESlateVisibility::HitTestInvisible);
		WidgetTree->RootWidget = FxCanvas;
	}
	SetVisibility(ESlateVisibility::HitTestInvisible);
	SetIsFocusable(false);
	return Super::RebuildWidget();
}

void UOrderFeedbackWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TipSoundTimer);
	}
	Items.Reset();
	Super::NativeDestruct();
}

FVector2D UOrderFeedbackWidget::WorldToLocal(const FVector& WorldLocation, bool& bOutOk) const
{
	bOutOk = false;
	APlayerController* PC = GetOwningPlayer();
	if (!PC || WorldLocation.IsNearlyZero())
	{
		return FVector2D::ZeroVector;
	}

	const FGeometry MyGeo = GetCachedGeometry();
	if (MyGeo.GetLocalSize().IsNearlyZero())
	{
		return FVector2D::ZeroVector;
	}

	FVector2D Screen;
	if (!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC, WorldLocation, Screen, true))
	{
		return FVector2D::ZeroVector;
	}

	const FGeometry PlayerGeo = UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(PC);
	bOutOk = true;
	return MyGeo.AbsoluteToLocal(PlayerGeo.LocalToAbsolute(Screen));
}

FVector2D UOrderFeedbackWidget::ResolveCoinTarget() const
{
	const FVector2D LocalSize = GetCachedGeometry().GetLocalSize();
	if (TargetHud && TargetHud->GetOwningPlayer() == GetOwningPlayer())
	{
		FVector2D Absolute;
		if (TargetHud->GetNamedWidgetCenter(TEXT("Icon_Coin"), Absolute))
		{
			return GetCachedGeometry().AbsoluteToLocal(Absolute);
		}
	}
	return LocalSize * CoinTargetAnchor;
}

void UOrderFeedbackWidget::PlaySettlement(int32 Gain, int32 Tip, int32 Streak, bool bOnTime, const FVector& WorldLocation, bool bHasWorldLocation, int32 WindowBonus)
{
	if (!FxCanvas)
	{
		return;
	}

	// 飘字起点：优先投影到桌上菜品位置；投影失败时落在屏幕中上部
	bool bProjected = false;
	FVector2D Start = FVector2D::ZeroVector;
	if (bHasWorldLocation)
	{
		Start = WorldToLocal(WorldLocation, bProjected);
	}
	if (!bProjected)
	{
		const FVector2D Size = GetCachedGeometry().GetLocalSize();
		Start = FVector2D(Size.X * 0.5f, Size.Y * 0.42f);
	}

	// 收益飘字：准时/连击分色，金额越大字越大
	const FLinearColor AmountColor = bOnTime
		? FLinearColor(1.f, 0.82f, 0.32f)
		: FLinearColor(1.f, 0.97f, 0.9f);
	const int32 AmountSize = 40 + (Gain >= 60 ? 6 : 0) + (Streak >= 3 ? 4 : 0);
	const FString AmountText = Streak >= 2
		? FString::Printf(TEXT("+¥%d  ×%d"), Gain, Streak)
		: FString::Printf(TEXT("+¥%d"), Gain);
	SpawnText(AmountText, AmountColor, AmountSize, Start, 0.f, 0.9f, 62.f);

	// 小费：金色小字，稍微错开避免重叠
	if (Tip > 0)
	{
		SpawnText(FString::Printf(TEXT("小费 +¥%d"), Tip),
			FLinearColor(1.f, 0.72f, 0.25f), 22, Start + FVector2D(0.f, 34.f), 0.14f, 0.9f, 46.f);
	}

	// 窗边满意奖励：单独一行、青色高亮，明确告诉玩家这笔钱来自“把客人安排到窗边”，
	// 与是否准时无关。让“安排座位”这个操作有看得见的正反馈。
	if (WindowBonus > 0)
	{
		const float WindowDelay = Tip > 0 ? 0.28f : 0.14f;
		SpawnText(FString::Printf(TEXT("窗边满意 +¥%d"), WindowBonus),
			FLinearColor(0.35f, 0.95f, 1.f), 24,
			Start + FVector2D(0.f, Tip > 0 ? 62.f : 34.f), WindowDelay, 1.1f, 52.f);
	}

	// 金币飞向 HUD 金币图标（找不到就飞到可配置锚点，终点在 SpawnCoin 内解析）
	const int32 CoinCount = FMath::Clamp(2 + Gain / 40, 2, 5);
	for (int32 Index = 0; Index < CoinCount; ++Index)
	{
		const FVector2D Jitter(FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(-12.f, 12.f));
		SpawnCoin(Start + Jitter, 0.03f * Index, 0.5f);
	}

	// 成功音效：连击越高音调越高，迟到单略降调
	if (SuccessSound)
	{
		const float Pitch = bOnTime ? 1.f + FMath::Min(Streak, 8) * 0.04f : 0.92f;
		UGameplayStatics::PlaySound2D(this, SuccessSound, 0.55f, Pitch);
	}
	if (Tip > 0 && TipSound)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(TipSoundTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
			{
				if (TipSound)
				{
					UGameplayStatics::PlaySound2D(this, TipSound, 0.5f, 1.02f);
				}
			}), 0.14f, false);
		}
	}
}

void UOrderFeedbackWidget::SpawnText(const FString& Text, const FLinearColor& Color, int32 FontSize, const FVector2D& Start, float Delay, float Duration, float Rise)
{
	if (!FxCanvas || !WidgetTree)
	{
		return;
	}

	UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Label->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), FontSize));
	Label->SetColorAndOpacity(FSlateColor(Color));
	Label->SetShadowOffset(FVector2D(1.5f, 1.5f));
	Label->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.55f));
	Label->SetText(FText::FromString(Text));
	Label->SetVisibility(ESlateVisibility::HitTestInvisible);
	Label->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));

	UCanvasPanelSlot* PanelSlot = FxCanvas->AddChildToCanvas(Label);
	PanelSlot->SetAutoSize(true);
	PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	PanelSlot->SetPosition(Start);
	PanelSlot->SetZOrder(40);

	FFxItem Item;
	Item.Widget = Label;
	Item.Slot = PanelSlot;
	Item.From = Start;
	Item.To = Start + FVector2D(0.f, -Rise);
	Item.Delay = Delay;
	Item.Duration = Duration;
	Item.StartScale = 1.35f;
	Item.EndScale = 1.f;
	Item.bFade = true;
	Item.bPop = true;
	Items.Add(Item);
}

void UOrderFeedbackWidget::SpawnCoin(const FVector2D& From, float Delay, float Duration)
{
	if (!FxCanvas || !WidgetTree)
	{
		return;
	}

	UImage* Coin = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	if (CoinTexture)
	{
		Coin->SetBrushFromTexture(CoinTexture, false);
	}
	Coin->SetVisibility(ESlateVisibility::HitTestInvisible);
	Coin->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));

	UCanvasPanelSlot* PanelSlot = FxCanvas->AddChildToCanvas(Coin);
	PanelSlot->SetAutoSize(false);
	PanelSlot->SetSize(FVector2D(26.f, 26.f));
	PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	PanelSlot->SetPosition(From);
	PanelSlot->SetZOrder(41);

	FFxItem Item;
	Item.Widget = Coin;
	Item.Slot = PanelSlot;
	Item.From = From;
	Item.To = ResolveCoinTarget();
	Item.Delay = Delay;
	Item.Duration = Duration;
	Item.StartScale = 1.15f;
	Item.EndScale = 0.7f;
	Item.ArcHeight = 46.f;
	Item.bFade = true;
	Item.bPop = false;
	Items.Add(Item);
}

void UOrderFeedbackWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	for (int32 Index = Items.Num() - 1; Index >= 0; --Index)
	{
		FFxItem& Item = Items[Index];
		if (!Item.Widget || !Item.Slot)
		{
			Items.RemoveAt(Index);
			continue;
		}
		if (Item.Delay > 0.f)
		{
			Item.Delay -= InDeltaTime;
			continue;
		}

		Item.Age += InDeltaTime;
		const float T = FMath::Clamp(Item.Age / Item.Duration, 0.f, 1.f);

		FVector2D Position = FMath::Lerp(Item.From, Item.To, T);
		if (Item.ArcHeight > 0.f)
		{
			Position.Y -= FMath::Sin(PI * T) * Item.ArcHeight;
		}

		// 跳出感：前 1/3 时间快速放大到起始值，再缓慢回落到结束值
		const float ScaleT = Item.bPop ? FMath::Clamp(T * 3.f, 0.f, 1.f) : T;
		const float Scale = FMath::Lerp(Item.StartScale, Item.EndScale, ScaleT);

		Item.Slot->SetPosition(Position);
		Item.Widget->SetRenderScale(FVector2D(Scale));
		if (Item.bFade)
		{
			Item.Widget->SetRenderOpacity(1.f - FMath::Clamp((T - 0.6f) / 0.4f, 0.f, 1.f));
		}

		if (T >= 1.f)
		{
			Item.Widget->RemoveFromParent();
			Items.RemoveAt(Index);
		}
	}
}
