// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/SeasonDailyCardWidget.h"

#include "UI/MenuNavigation.h"
#include "UI/StarSettlementData.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/DataTable.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Game/BaseGameInstance.h"
#include "Game/ShopGrowth.h"
#include "Game/EconomySystem.h"
#include "MySaveGame.h"
#include "Game/BaseLevelBP.h"
#include "Game/OrderSystem.h"
#include "Game/BusinessSimulation.h"
#include "Game/BusinessTime.h"
#include "GameFramework/PlayerController.h"
#include "Blueprint/GameViewportSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectIterator.h"

namespace
{
	constexpr float CardFadeInSeconds = 0.25f;
	constexpr float CardHoldSeconds = 7.f;
	constexpr float CardFadeOutSeconds = 0.4f;
	constexpr float HudSuppressInterval = 0.25f;

	/** 星级演出时间轴：Banner 弹入 → 五星依次弹出 → 达标星点亮 → 定性文案 → 理由 */
	constexpr float RevealBannerAt = 0.02f;
	constexpr float RevealBannerDur = 0.30f;
	constexpr float RevealStarIntroStart = 0.18f;
	constexpr float RevealStarIntroStep = 0.07f;
	constexpr float RevealStarIntroDur = 0.34f;
	constexpr float RevealStarLightStart = 0.80f;
	constexpr float RevealStarLightStep = 0.17f;
	constexpr float RevealStarBounceDur = 0.30f;
	constexpr float RevealPhraseAt = 1.55f;
	constexpr float RevealReasonStart = 1.75f;
	constexpr float RevealReasonStep = 0.16f;
	constexpr float RevealDoneAt = 2.60f;

	constexpr float CardWidthCentered = 880.f;
	constexpr float CardWidthSide = 720.f;
	constexpr float StarArtSize = 112.f;

	/** 回弹缓动：0 → 1 的过程中会先冲过 1 再落回 */
	float EaseOutBack(float T)
	{
		constexpr float C1 = 1.70158f;
		constexpr float C3 = C1 + 1.f;
		const float U = T - 1.f;
		return 1.f + C3 * U * U * U + C1 * U * U;
	}

	float EaseOutCubic(float T)
	{
		const float U = 1.f - T;
		return 1.f - U * U * U;
	}

	const TCHAR* StarTierTablePath = TEXT("/Game/_Demo/Data/DT_StarTiers.DT_StarTiers");
	const TCHAR* StarReasonTablePath = TEXT("/Game/_Demo/Data/DT_StarReasons.DT_StarReasons");

	TMap<TWeakObjectPtr<APlayerController>, TWeakObjectPtr<USeasonDailyCardWidget>> ActiveCards;
	TMap<TWeakObjectPtr<UUserWidget>, ESlateVisibility> SuppressedHudWidgets;

	void SuppressOtherHud(UWorld* World)
	{
		UGameViewportSubsystem* ViewportSubsystem = UGameViewportSubsystem::Get();
		if (!World || !ViewportSubsystem)
		{
			return;
		}
		for (TObjectIterator<UUserWidget> It; It; ++It)
		{
			UUserWidget* Widget = *It;
			if (!IsValid(Widget) || Widget->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)
				|| Widget->IsA<USeasonDailyCardWidget>() || Widget->GetWorld() != World
				|| !ViewportSubsystem->IsWidgetAdded(Widget))
			{
				continue;
			}
			const ESlateVisibility Current = Widget->GetVisibility();
			if (Current == ESlateVisibility::Collapsed || Current == ESlateVisibility::Hidden)
			{
				continue;
			}
			if (!SuppressedHudWidgets.Contains(Widget))
			{
				SuppressedHudWidgets.Add(Widget, Current);
			}
			Widget->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	void RestoreOtherHud()
	{
		for (const TPair<TWeakObjectPtr<UUserWidget>, ESlateVisibility>& Pair : SuppressedHudWidgets)
		{
			UUserWidget* Widget = Pair.Key.Get();
			if (IsValid(Widget) && Widget->GetVisibility() == ESlateVisibility::Collapsed)
			{
				Widget->SetVisibility(Pair.Value);
			}
		}
		SuppressedHudWidgets.Reset();
	}

	bool AnyInteractiveCardShowing()
	{
		for (const TPair<TWeakObjectPtr<APlayerController>, TWeakObjectPtr<USeasonDailyCardWidget>>& Pair : ActiveCards)
		{
			const USeasonDailyCardWidget* Card = Pair.Value.Get();
			if (IsValid(Card) && Card->IsAwaitingNextDay())
			{
				return true;
			}
		}
		return false;
	}

	FLinearColor DailyCardColor(const TCHAR* Hex)
	{
		return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
	}

	FLinearColor ParseAccent(const FString& Hex, const TCHAR* Fallback)
	{
		const FString Clean = Hex.StartsWith(TEXT("#")) ? Hex.RightChop(1) : Hex;
		return Clean.Len() == 6 ? DailyCardColor(*Clean) : DailyCardColor(Fallback);
	}

	UBorder* Panel(UWidgetTree* Tree, FName Name, const TCHAR* Fill, const TCHAR* Rim, float Radius)
	{
		UBorder* Border = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), Name);
		Border->SetBrush(FSlateRoundedBoxBrush(DailyCardColor(Fill), Radius, DailyCardColor(Rim), 2.f));
		Border->SetPadding(FMargin(18.f, 12.f));
		Border->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		return Border;
	}

	UTextBlock* Text(UWidgetTree* Tree, FName Name, const FText& Value, int32 FontSize, const TCHAR* ColorHex)
	{
		UTextBlock* Block = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Block->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), FontSize));
		Block->SetText(Value);
		Block->SetColorAndOpacity(FSlateColor(DailyCardColor(ColorHex)));
		Block->SetVisibility(ESlateVisibility::HitTestInvisible);
		return Block;
	}

	/** 把 {0} {1} 换成实际值 / 阈值 */
	FString FormatReason(const FString& Template, const FString& Actual, const FString& Target)
	{
		TArray<FStringFormatArg> Args;
		Args.Add(Actual);
		Args.Add(Target);
		return FString::Format(*Template, Args);
	}

	FString NumberText(float Value, bool bOneDecimal)
	{
		return bOneDecimal ? FString::Printf(TEXT("%.1f"), Value)
			: FText::AsNumber(FMath::RoundToInt(Value)).ToString();
	}

	/** 理由行已自带 ✓ / ! 图标，去掉数据表文案里的字符前缀 */
	FString StripReasonGlyph(const FString& In)
	{
		FString Out = In.TrimStartAndEnd();
		if (Out.StartsWith(TEXT("✓")) || Out.StartsWith(TEXT("○")) || Out.StartsWith(TEXT("✗")))
		{
			Out = Out.RightChop(1).TrimStartAndEnd();
		}
		return Out;
	}

	/** 内置兜底档位（数据表缺失 / 缺行时仍能用） */
	struct FBuiltinTier
	{
		int32 Stars;
		int32 MinScore;
		const TCHAR* Name;
		const TCHAR* Phrase;
		const TCHAR* Accent;
	};

	const FBuiltinTier BuiltinTiers[] = {
		{5, 90, TEXT("完美"), TEXT("大丰收！"),      TEXT("F0B93F")},
		{4, 75, TEXT("出色"), TEXT("干得漂亮！"),    TEXT("527D32")},
		{3, 60, TEXT("合格"), TEXT("稳步前进"),      TEXT("28657F")},
		{2, 45, TEXT("勉强"), TEXT("还有提升空间"),  TEXT("A96B2D")},
		{1, 0,  TEXT("失利"), TEXT("明日再战"),      TEXT("A54351")},
	};

	/** 按评级分找星级：优先数据表，缺表则用内置阈值 */
	int32 ResolveStarCount(const USeasonSystem* Season)
	{
		return ShopGrowth::DailyStars(Season ? Season->LastGradeScore : 0);
	}

	FString GrowthGoal(const USeasonSystem* Season, const FString& Fallback)
	{
		const auto* GI = Season ? Season->GetTypedOuter<UBaseGameInstance>() : nullptr;
		const FShopGrowth* Growth = ShopGrowth::Read(GI);
		FString Goal = Growth && Growth->LastRatedDay == ShopGrowth::CurrentDay(*GI) ? ShopGrowth::NextGoal(*GI, true) : Fallback;
		if (GI && GI->economySystem && ShopGrowth::CurrentDay(*GI) >= 3)
		{
			const auto* Economy = GI->economySystem.Get();
			if (!Economy->GetOwnedItemCount(EconomyShopItemIDs::Juicer))
			{
				const int32 Gap = EconomyShopItemIDs::JuicerPrice - Economy->GetMoney();
				Goal += Gap > 0 ? FString::Printf(TEXT("  ·  离榨汁机还差 %d 金币"), Gap) : TEXT("  ·  已攒够一台榨汁机");
			}
		}
		return Goal;
	}

	/** 取某档星的配置：数据表优先，缺行回退内置 */
	void ResolveTier(int32 Stars, int32 Score, FString& OutName, FString& OutPhrase,
		FString& OutGap, FLinearColor& OutAccent)
	{
		OutName = TEXT("");
		OutPhrase = TEXT("");
		OutGap = TEXT("");
		OutAccent = DailyCardColor(TEXT("A76513"));

		FStarTierRow* Matched = nullptr;
		int32 NextMin = MAX_int32;
		FString NextName;
		if (UDataTable* Table = LoadObject<UDataTable>(nullptr, StarTierTablePath))
		{
			for (const FName& RowName : Table->GetRowNames())
			{
				FStarTierRow* Row = Table->FindRow<FStarTierRow>(RowName, TEXT("StarTier"));
				if (!Row)
				{
					continue;
				}
				if (Row->Stars == Stars)
				{
					Matched = Row;
				}
				else if (Row->Stars == Stars + 1)
				{
					NextMin = Row->MinScore;
					NextName = Row->TierName;
				}
			}
		}

		if (Matched)
		{
			OutName = Matched->TierName;
			OutPhrase = Matched->Phrase;
			OutAccent = ParseAccent(Matched->AccentHex, TEXT("F0B93F"));
			if (Stars >= 5)
			{
				OutGap = Matched->MaxPhrase;
			}
			else if (NextMin != MAX_int32)
			{
				TArray<FStringFormatArg> Args;
				Args.Add(FString::FromInt(FMath::Max(0, NextMin - Score)));
				Args.Add(FString::FromInt(Stars + 1));
				Args.Add(NextName);
				OutGap = FString::Format(*Matched->GapFormat, Args);
			}
		}
		else
		{
			for (const FBuiltinTier& Tier : BuiltinTiers)
			{
				if (Tier.Stars == Stars)
				{
					OutName = Tier.Name;
					OutPhrase = Tier.Phrase;
					OutAccent = DailyCardColor(Tier.Accent);
					break;
				}
			}
			if (Stars >= 5)
			{
				OutGap = TEXT("已是最高评价，保持住！");
			}
			else
			{
				const FBuiltinTier* Next = nullptr;
				for (const FBuiltinTier& Tier : BuiltinTiers)
				{
					if (Tier.Stars == Stars + 1)
					{
						Next = &Tier;
						break;
					}
				}
				if (Next)
				{
					TArray<FStringFormatArg> Args;
					Args.Add(FString::FromInt(FMath::Max(0, Next->MinScore - Score)));
					Args.Add(FString::FromInt(Stars + 1));
					Args.Add(FString(Next->Name));
					OutGap = FString::Format(TEXT("再得 {0} 分升到 {1} 星 · {2}"), Args);
				}
			}
		}
	}

	struct FReasonLine
	{
		FString Text;
		bool bPassed = false;
	};

	/** 生成最多 3 条理由（数据表优先，缺表用内置三条） */
	TArray<FReasonLine> ResolveReasons(const USeasonSystem* Season, int32 Revenue, int32 Profit)
	{
		TArray<FReasonLine> Result;
		UDataTable* Table = LoadObject<UDataTable>(nullptr, StarReasonTablePath);
		TArray<FStarReasonRow> Rows;
		if (Table)
		{
			for (const FName& RowName : Table->GetRowNames())
			{
				if (const FStarReasonRow* Row = Table->FindRow<FStarReasonRow>(RowName, TEXT("StarReason")))
				{
					Rows.Add(*Row);
				}
			}
			Rows.Sort([](const FStarReasonRow& A, const FStarReasonRow& B) { return A.SortOrder < B.SortOrder; });
		}

		if (Rows.Num() > 0)
		{
			for (const FStarReasonRow& Row : Rows)
			{
				if (Result.Num() >= 3)
				{
					break;
				}
				float Actual = 0.f;
				switch (Row.Stat)
				{
				case EStarReasonStat::Served:      Actual = Season ? Season->LastServed : 0; break;
				case EStarReasonStat::Failed:      Actual = Season ? Season->LastFailed : 0; break;
				case EStarReasonStat::Timeouts:    Actual = Season ? Season->LastTimeouts : 0; break;
				case EStarReasonStat::AvgWait:     Actual = Season ? Season->LastAvgWait : 0.f; break;
				case EStarReasonStat::WildServed:  Actual = Season ? Season->LastWildServed : 0; break;
				case EStarReasonStat::Profit:      Actual = static_cast<float>(Profit); break;
				case EStarReasonStat::Revenue:     Actual = static_cast<float>(Revenue); break;
				case EStarReasonStat::Reputation:  Actual = Season ? Season->LastReputation : 0; break;
				}
				const bool bPassed = Row.Compare == EStarReasonCompare::AtLeast
					? Actual >= Row.Threshold : Actual <= Row.Threshold;
				// 勾选“只在达标时显示”的行，未达标时跳过；默认 false = 达标/未达标都显示
				// （PassText / FailText 各自带 ✓ / ○ 图标，一眼看出哪项拖后腿）
				if (Row.bOnlyShowWhenPassed && !bPassed)
				{
					continue;
				}
				const bool bDecimal = Row.Stat == EStarReasonStat::AvgWait;
				const FString ActualText = NumberText(Actual, bDecimal);
				const FString TargetText = NumberText(Row.Threshold, bDecimal);
				const FString Template = bPassed ? Row.PassText : Row.FailText;
				if (Template.IsEmpty())
				{
					continue;
				}
				FReasonLine Line;
				Line.bPassed = bPassed;
				Line.Text = FormatReason(Template, ActualText, TargetText);
				Result.Add(Line);
			}
			return Result;
		}

		// 内置兜底：服务 / 超时 / 平均等待
		if (Season)
		{
			FReasonLine A;
			A.bPassed = Season->LastServed >= 5;
			A.Text = A.bPassed
				? FString::Printf(TEXT("✓ 服务 %d 位客人，招待到位"), Season->LastServed)
				: FString::Printf(TEXT("○ 仅服务 %d 位客人（目标 5）"), Season->LastServed);
			Result.Add(A);

			FReasonLine B;
			B.bPassed = Season->LastTimeouts == 0;
			B.Text = B.bPassed ? TEXT("✓ 无超时订单")
				: FString::Printf(TEXT("○ 超时 %d 单，拖了后腿"), Season->LastTimeouts);
			Result.Add(B);

			FReasonLine C;
			C.bPassed = Season->LastAvgWait <= 25.f && Season->LastServed > 0;
			C.Text = C.bPassed
				? FString::Printf(TEXT("✓ 平均等待 %.1fs，节奏不错"), Season->LastAvgWait)
				: FString::Printf(TEXT("○ 平均等待 %.1fs，客人等得有点久"), Season->LastAvgWait);
			Result.Add(C);
		}
		return Result;
	}
}

USeasonDailyCardWidget::USeasonDailyCardWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<USoundBase> TickFinder(TEXT("/Game/StackOBot/Audio/SFX/Waves/SFX_Coin_Collect.SFX_Coin_Collect"));
	static ConstructorHelpers::FObjectFinder<USoundBase> WinFinder(TEXT("/Game/Audio/MUSIC/Waves/MUS_Crop_Win_Long_All.MUS_Crop_Win_Long_All"));
	RowTickSound = TickFinder.Object;
	WinSound = WinFinder.Object;

	static ConstructorHelpers::FObjectFinder<UTexture2D> GoldStar(TEXT("/Game/_Demo/Textures/UI/T_YellowStar.T_YellowStar"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> GreyStar(TEXT("/Game/_Demo/Textures/UI/T_GreyStar.T_GreyStar"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> Coin(TEXT("/Game/_Demo/Textures/ICON/T_UI_Coin.T_UI_Coin"));
	static ConstructorHelpers::FObjectFinder<UTexture2D> Warning(TEXT("/Game/_Demo/Textures/ICON/T_Event_Warning.T_Event_Warning"));
	GoldStarTexture = GoldStar.Object;
	GreyStarTexture = GreyStar.Object;
	CoinTexture = Coin.Object;
	WarningTexture = Warning.Object;
}

const TCHAR* USeasonDailyCardWidget::BlueprintCardPath()
{
	return TEXT("/Game/_Demo/UI/WBP_SeasonDailyCard.WBP_SeasonDailyCard_C");
}

UClass* USeasonDailyCardWidget::ResolveCardClass()
{
	if (UClass* BlueprintClass = LoadClass<USeasonDailyCardWidget>(nullptr, BlueprintCardPath()))
	{
		return BlueprintClass;
	}
	return USeasonDailyCardWidget::StaticClass();
}

void USeasonDailyCardWidget::ShowForPlayer(APlayerController* PC, const USeasonSystem* Season, bool bAwaitNextDay)
{
	if (!PC || !PC->IsLocalController() || !Season)
	{
		return;
	}

	USeasonDailyCardWidget* Card = nullptr;
	if (const TWeakObjectPtr<USeasonDailyCardWidget>* Found = ActiveCards.Find(TWeakObjectPtr<APlayerController>(PC)))
	{
		Card = Found->Get();
	}
	if (!IsValid(Card))
	{
		Card = CreateWidget<USeasonDailyCardWidget>(PC, ResolveCardClass());
		if (!Card)
		{
			return;
		}
		Card->OwnerController = PC;
		ActiveCards.Add(TWeakObjectPtr<APlayerController>(PC), Card);
	}
	if (!Card->IsInViewport() && !Card->AddToPlayerScreen(static_cast<int32>(EWidgetZOrder::SeasonCard)))
	{
		ActiveCards.Remove(TWeakObjectPtr<APlayerController>(PC));
		return;
	}

	Card->bInteractive = bAwaitNextDay;
	Card->bRevealFinished = false;
	Card->bRevealActive = false;
	Card->Apply(Season);
	if (bAwaitNextDay && ShopGrowth::IsKitchen(Card) && ShopGrowth::CurrentDay(*CastChecked<UBaseGameInstance>(PC->GetGameInstance())) == 1 && Card->GapText)
		Card->GapText->SetText(FText::FromString(TEXT("林边的苹果熟了。按 Esc / 手柄 B 可以先去看看，回来在大门休息。")));
	Card->Elapsed = 0.f;
	Card->HudSuppressAccum = 0.f;
	Card->bShowing = true;

	Card->SetVisibility(bAwaitNextDay ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::HitTestInvisible);
	if (Card->NextDayButton)
	{
		Card->NextDayButton->SetVisibility(bAwaitNextDay ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (Card->CardBorder)
	{
		Card->CardBorder->SetVisibility(bAwaitNextDay ? ESlateVisibility::Visible : ESlateVisibility::SelfHitTestInvisible);
		Card->ApplyLayout(bAwaitNextDay);
		Card->CardBorder->SetRenderOpacity(0.f);
		Card->CardBorder->SetRenderTranslation(Card->GetSlideOffset(0.f));
	}
	if (bAwaitNextDay)
	{
		SuppressOtherHud(PC->GetWorld());
	}
	Card->SetUIInputEnabled(bAwaitNextDay);
}

void USeasonDailyCardWidget::ApplyLayout(bool bCentered)
{
	if (!CardBorder)
	{
		return;
	}
	if (UCanvasPanelSlot* CardSlot = Cast<UCanvasPanelSlot>(CardBorder->Slot))
	{
		if (bCentered)
		{
			CardSlot->SetAnchors(FAnchors(0.5f, 0.5f));
			CardSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			CardSlot->SetPosition(FVector2D::ZeroVector);
		}
		else
		{
			CardSlot->SetAnchors(FAnchors(1.f, 0.5f));
			CardSlot->SetAlignment(FVector2D(1.f, 0.5f));
			CardSlot->SetPosition(FVector2D(-40.f, 60.f));
		}
		CardSlot->SetAutoSize(true);
	}

	const float Width = bCentered ? CardWidthCentered : CardWidthSide;
	if (USizeBox* CardWidthBox = Cast<USizeBox>(WidgetTree->FindWidget(TEXT("CardWidth"))))
	{
		CardWidthBox->SetWidthOverride(Width);
	}
	if (ScoreBadgeBox)
	{
		ScoreBadgeBox->SetVisibility(bCentered ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	for (UTextBlock* Block : {DayText, PhraseText, GapText, RevenueText, ProfitText})
	{
		if (Block)
		{
			Block->SetWrapTextAt(Width - 96.f);
		}
	}
	for (UTextBlock* Reason : ReasonTexts)
	{
		if (Reason)
		{
			Reason->SetWrapTextAt(Width - 140.f);
		}
	}
	if (UWidget* Backdrop = WidgetTree->FindWidget(TEXT("BackdropBlur")))
	{
		Backdrop->SetVisibility(bCentered ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}

	ForceLayoutPrepass();
	FVector2D ViewportSize = GetCachedGeometry().GetLocalSize();
	if (ViewportSize.X <= 1.f || ViewportSize.Y <= 1.f)
	{
		ViewportSize = UWidgetLayoutLibrary::GetViewportSize(this) / UWidgetLayoutLibrary::GetViewportScale(this);
		if (const APlayerController* PC = OwnerController.Get())
		{
			if (const ULocalPlayer* Player = PC->GetLocalPlayer())
			{
				ViewportSize *= FVector2D(Player->Size);
			}
		}
	}
	LastLayoutSize = ViewportSize;
	const FVector2D CardSize = CardBorder->GetDesiredSize();
	const double Scale = bCentered
		? FMath::Min(ViewportSize.X * 0.86 / FMath::Max(1.0, CardSize.X), ViewportSize.Y * 0.90 / FMath::Max(1.0, CardSize.Y))
		: FMath::Min3(1.0, FMath::Max(1.0, ViewportSize.X - 80.0) / FMath::Max(1.0, CardSize.X),
			FMath::Max(1.0, ViewportSize.Y - 160.0) / FMath::Max(1.0, CardSize.Y));
	CardBorder->SetRenderTransformPivot(bCentered ? FVector2D(0.5f, 0.5f) : FVector2D(1.f, 0.5f));
	CardBorder->SetRenderScale(FVector2D(Scale));
}

FVector2D USeasonDailyCardWidget::GetSlideOffset(float Alpha) const
{
	const float Offset = (1.f - FMath::Clamp(Alpha, 0.f, 1.f)) * 36.f;
	return bInteractive ? FVector2D(0.f, Offset) : FVector2D(Offset, 0.f);
}

void USeasonDailyCardWidget::DismissAll()
{
	for (const TPair<TWeakObjectPtr<APlayerController>, TWeakObjectPtr<USeasonDailyCardWidget>>& Pair : ActiveCards)
	{
		if (USeasonDailyCardWidget* Card = Pair.Value.Get())
		{
			Card->Dismiss();
		}
	}
	RestoreOtherHud();
}

void USeasonDailyCardWidget::Dismiss()
{
	bShowing = false;
	bInteractive = false;
	bRevealActive = false;
	bRevealFinished = false;
	Elapsed = 0.f;
	SetUIInputEnabled(false);
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (CardBorder)
	{
		CardBorder->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (UWidget* Backdrop = WidgetTree->FindWidget(TEXT("BackdropBlur")))
	{
		Backdrop->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void USeasonDailyCardWidget::HandleNextDayClicked()
{
	if (!IsAwaitingNextDay())
	{
		return;
	}
	if (bRevealActive)
	{
		FinishReveal();
		return;
	}
	if (APlayerController* PC = OwnerController.Get())
	{
		if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(PC->GetGameInstance()))
		{
			if (GI->businessSimulation && GI->businessSimulation->TimeSystem)
			{
				GI->businessSimulation->TimeSystem->BeginNextBusinessDay();
			}
		}
	}
	DismissAll();
}

void USeasonDailyCardWidget::SetUIInputEnabled(bool bEnabled)
{
	APlayerController* PC = OwnerController.Get();
	if (!PC)
	{
		return;
	}
	if (bEnabled && NextDayButton)
	{
		ActivateWidget();
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(NextDayButton->TakeWidget());
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(Mode);
		NextDayButton->SetUserFocus(PC);
		PC->bShowMouseCursor = true;
	}
	else if (IsActivated())
	{
		MenuNavigation::RestoreGameInput(*this, false);
		if (const ULocalPlayer* Player = PC->GetLocalPlayer())
		{
			FSlateApplication::Get().SetUserFocusToGameViewport(Player->GetControllerId());
		}
	}
}

UWidget* USeasonDailyCardWidget::NativeGetDesiredFocusTarget() const
{
	return NextDayButton ? NextDayButton : Super::NativeGetDesiredFocusTarget();
}

FReply USeasonDailyCardWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (!IsAwaitingNextDay())
	{
		return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	const EUINavigationAction Action = Slate.GetNavigationActionFromKey(InKeyEvent);
	if ((Action == EUINavigationAction::Back || InKeyEvent.GetKey() == EKeys::Escape) && ShopGrowth::IsKitchen(this))
	{
		const auto* GI = GetGameInstance<UBaseGameInstance>();
		if (GI && ShopGrowth::CurrentDay(*GI) == 1)
		{
			DismissAll();
			return FReply::Handled();
		}
	}
	if (Action == EUINavigationAction::Accept || InKeyEvent.GetKey() == EKeys::SpaceBar)
	{
		if (!InKeyEvent.IsRepeat())
		{
			if (bRevealActive)
			{
				FinishReveal();
			}
			else
			{
				HandleNextDayClicked();
			}
		}
		return FReply::Handled();
	}
	if (Action == EUINavigationAction::Back || InKeyEvent.GetKey() == EKeys::BackSpace
		|| Slate.GetNavigationDirectionFromKey(InKeyEvent) != EUINavigation::Invalid)
	{
		if (NextDayButton)
		{
			NextDayButton->SetUserFocus(OwnerController.Get());
		}
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply USeasonDailyCardWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (IsAwaitingNextDay())
	{
		if (bRevealActive)
		{
			FinishReveal();
		}
		if (NextDayButton)
		{
			return FReply::Handled().SetUserFocus(NextDayButton->TakeWidget(), EFocusCause::Mouse);
		}
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

TSharedRef<SWidget> USeasonDailyCardWidget::RebuildWidget()
{
	if (WidgetTree->RootWidget)
	{
		BindDesignerWidgets();
		return Super::RebuildWidget();
	}
	BuildDefaultLayout();
	return Super::RebuildWidget();
}

void USeasonDailyCardWidget::BuildDefaultLayout()
{
	SetIsFocusable(true);
	SetVisibility(ESlateVisibility::HitTestInvisible);

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	UBackgroundBlur* BackdropBlur = WidgetTree->ConstructWidget<UBackgroundBlur>(UBackgroundBlur::StaticClass(), TEXT("BackdropBlur"));
	BackdropBlur->SetBlurStrength(12.f);
	BackdropBlur->SetApplyAlphaToBlur(false);
	BackdropBlur->SetPadding(FMargin(0.f));
	BackdropBlur->SetHorizontalAlignment(HAlign_Fill);
	BackdropBlur->SetVerticalAlignment(VAlign_Fill);
	BackdropBlur->SetVisibility(ESlateVisibility::Collapsed);
	UCanvasPanelSlot* BlurSlot = Root->AddChildToCanvas(BackdropBlur);
	BlurSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	BlurSlot->SetOffsets(FMargin(0.f));

	CardBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Card"));
	CardBorder->SetPadding(FMargin(9.f));
	CardBrush = FSlateRoundedBoxBrush(DailyCardColor(TEXT("FFF9E7")), 29.f, DailyCardColor(TEXT("D4AA60")), 3.f);
	CardBorder->SetBrush(CardBrush);
	UCanvasPanelSlot* CardSlot = Root->AddChildToCanvas(CardBorder);
	CardSlot->SetAnchors(FAnchors(0.5f, 0.5f));
	CardSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	CardSlot->SetPosition(FVector2D::ZeroVector);
	CardSlot->SetAutoSize(true);

	USizeBox* CardWidthBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("CardWidth"));
	CardWidthBox->SetWidthOverride(CardWidthCentered);
	CardBorder->SetContent(CardWidthBox);
	UBorder* Inset = Panel(WidgetTree, TEXT("CardInset"), TEXT("FFF6E5"), TEXT("E4C68A"), 22.f);
	Inset->SetPadding(FMargin(26.f, 20.f));
	CardWidthBox->SetContent(Inset);
	UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Column"));
	Inset->SetContent(Column);

	// 标题 Banner：厚金边 + 金色填充 + 内缘高光，和星星贴纸同一套塑料质感
	USizeBox* BannerBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("BannerBox"));
	BannerBox->SetWidthOverride(520.f);
	BannerBox->SetHeightOverride(112.f);
	Column->AddChildToVerticalBox(BannerBox)->SetHorizontalAlignment(HAlign_Center);
	UCanvasPanel* BannerCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("BannerCanvas"));
	BannerBox->SetContent(BannerCanvas);

	auto AddLeaf = [this, BannerCanvas](FVector2D Position, float Angle)
	{
		UImage* Leaf = WidgetTree->ConstructWidget<UImage>();
		FSlateRoundedBoxBrush LeafBrush(DailyCardColor(TEXT("A4BD49")), FVector4(2.f, 18.f, 2.f, 18.f));
		LeafBrush.ImageSize = FVector2D(22.f, 46.f);
		Leaf->SetBrush(LeafBrush);
		Leaf->SetRenderTransformAngle(Angle);
		Leaf->SetVisibility(ESlateVisibility::HitTestInvisible);
		UCanvasPanelSlot* LeafSlot = BannerCanvas->AddChildToCanvas(Leaf);
		LeafSlot->SetPosition(Position);
		LeafSlot->SetSize(FVector2D(22.f, 46.f));
	};
	AddLeaf(FVector2D(8.f, 22.f), -40.f);
	AddLeaf(FVector2D(18.f, 42.f), -74.f);
	AddLeaf(FVector2D(490.f, 22.f), 40.f);
	AddLeaf(FVector2D(482.f, 42.f), 74.f);

	BannerBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Banner"));
	BannerBorder->SetBrush(FSlateRoundedBoxBrush(DailyCardColor(TEXT("C6862A")), 27.f));
	BannerBorder->SetPadding(FMargin(6.f));
	UCanvasPanelSlot* BannerSlot = BannerCanvas->AddChildToCanvas(BannerBorder);
	BannerSlot->SetPosition(FVector2D(26.f, 4.f));
	BannerSlot->SetSize(FVector2D(468.f, 96.f));

	UBorder* BannerFill = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BannerFill"));
	BannerFill->SetBrush(FSlateRoundedBoxBrush(DailyCardColor(TEXT("F6C347")), 22.f));
	BannerFill->SetPadding(FMargin(3.f));
	BannerBorder->SetContent(BannerFill);

	UBorder* BannerShine = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BannerShine"));
	BannerShine->SetBrush(FSlateRoundedBoxBrush(FLinearColor::Transparent, 18.f,
		DailyCardColor(TEXT("FFFFFF")).CopyWithNewOpacity(0.37f), 3.f));
	BannerShine->SetPadding(FMargin(0.f));
	BannerShine->SetHorizontalAlignment(HAlign_Center);
	BannerShine->SetVerticalAlignment(VAlign_Center);
	BannerFill->SetContent(BannerShine);

	UTextBlock* Title = Text(WidgetTree, TEXT("Title"), FText::FromString(TEXT("今日评价")), 41, TEXT("7A4A16"));
	Title->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 41));
	Title->SetJustification(ETextJustify::Center);
	BannerShine->SetContent(Title);

	DayText = Text(WidgetTree, TEXT("Day"), FText(), 20, TEXT("966C43"));
	DayText->SetJustification(ETextJustify::Center);
	Column->AddChildToVerticalBox(DayText)->SetPadding(FMargin(0.f, 10.f, 0.f, 10.f));

	// 星级托盘 + 综合评分徽章
	UHorizontalBox* MidRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("MidRow"));
	UVerticalBoxSlot* MidRowSlot = Column->AddChildToVerticalBox(MidRow);
	MidRowSlot->SetPadding(FMargin(0.f, 2.f, 0.f, 8.f));
	MidRowSlot->SetHorizontalAlignment(HAlign_Center);

	UBorder* StarPlate = Panel(WidgetTree, TEXT("StarPlate"), TEXT("FFF7E3"), TEXT("F0DAB3"), 20.f);
	StarPlate->SetPadding(FMargin(14.f, 12.f));
	StarPlate->SetVerticalAlignment(VAlign_Center);
	MidRow->AddChildToHorizontalBox(StarPlate);
	UHorizontalBox* StarRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("StarRow"));
	StarPlate->SetContent(StarRow);
	StarIcons.Reset();
	for (int32 Index = 0; Index < 5; ++Index)
	{
		USizeBox* StarBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(),
			*FString::Printf(TEXT("StarBox%d"), Index));
		StarBox->SetWidthOverride(StarArtSize);
		StarBox->SetHeightOverride(StarArtSize);
		UImage* Star = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(),
			*FString::Printf(TEXT("Star%d"), Index));
		FSlateBrush StarBrush;
		StarBrush.SetResourceObject(GreyStarTexture);
		StarBrush.DrawAs = ESlateBrushDrawType::Image;
		StarBrush.ImageSize = FVector2D(StarArtSize, StarArtSize);
		Star->SetBrush(StarBrush);
		Star->SetVisibility(ESlateVisibility::HitTestInvisible);
		Star->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		StarBox->SetContent(Star);
		UHorizontalBoxSlot* StarSlot = StarRow->AddChildToHorizontalBox(StarBox);
		StarSlot->SetPadding(FMargin(3.f, 0.f));
		StarIcons.Add(Star);
	}

	// 综合评分徽章：外环 + 档位色细环 + 奶油内盘
	ScoreBadgeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ScoreBadge"));
	ScoreBadgeBox->SetWidthOverride(156.f);
	ScoreBadgeBox->SetHeightOverride(156.f);
	UHorizontalBoxSlot* BadgeSlot = MidRow->AddChildToHorizontalBox(ScoreBadgeBox);
	BadgeSlot->SetPadding(FMargin(26.f, 0.f, 0.f, 0.f));
	BadgeSlot->SetVerticalAlignment(VAlign_Center);
	UOverlay* BadgeLayers = WidgetTree->ConstructWidget<UOverlay>();
	ScoreBadgeBox->SetContent(BadgeLayers);

	UBorder* Track = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ScoreTrack"));
	Track->SetBrush(FSlateRoundedBoxBrush(DailyCardColor(TEXT("EBDCBE")), 78.f));
	Track->SetPadding(FMargin(0.f));
	Track->SetVisibility(ESlateVisibility::HitTestInvisible);
	UOverlaySlot* TrackSlot = BadgeLayers->AddChildToOverlay(Track);
	TrackSlot->SetHorizontalAlignment(HAlign_Fill);
	TrackSlot->SetVerticalAlignment(VAlign_Fill);

	UBorder* AccentRing = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ScoreRing"));
	AccentRing->SetBrush(FSlateRoundedBoxBrush(FLinearColor::Transparent, 72.f, DailyCardColor(TEXT("527D32")), 4.f));
	AccentRing->SetPadding(FMargin(0.f));
	AccentRing->SetVisibility(ESlateVisibility::HitTestInvisible);
	UOverlaySlot* RingSlot = BadgeLayers->AddChildToOverlay(AccentRing);
	RingSlot->SetHorizontalAlignment(HAlign_Fill);
	RingSlot->SetVerticalAlignment(VAlign_Fill);
	RingSlot->SetPadding(FMargin(6.f));

	UBorder* Disc = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ScoreDisc"));
	Disc->SetBrush(FSlateRoundedBoxBrush(DailyCardColor(TEXT("FFFAEE")), 63.f, DailyCardColor(TEXT("F0E2C7")), 1.f));
	Disc->SetPadding(FMargin(0.f));
	Disc->SetHorizontalAlignment(HAlign_Center);
	Disc->SetVerticalAlignment(VAlign_Center);
	Disc->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	UOverlaySlot* DiscSlot = BadgeLayers->AddChildToOverlay(Disc);
	DiscSlot->SetHorizontalAlignment(HAlign_Fill);
	DiscSlot->SetVerticalAlignment(VAlign_Fill);
	DiscSlot->SetPadding(FMargin(14.f));

	UVerticalBox* ScoreColumn = WidgetTree->ConstructWidget<UVerticalBox>();
	Disc->SetContent(ScoreColumn);
	ScoreText = Text(WidgetTree, TEXT("ScoreText"), FText::FromString(TEXT("0")), 54, TEXT("527D32"));
	ScoreText->SetJustification(ETextJustify::Center);
	ScoreColumn->AddChildToVerticalBox(ScoreText)->SetHorizontalAlignment(HAlign_Center);
	UTextBlock* ScoreLabel = Text(WidgetTree, NAME_None, FText::FromString(TEXT("综合评分")), 15, TEXT("966C43"));
	ScoreLabel->SetJustification(ETextJustify::Center);
	ScoreColumn->AddChildToVerticalBox(ScoreLabel)->SetHorizontalAlignment(HAlign_Center);

	// 定性文案 + 差距提示
	PhraseText = Text(WidgetTree, TEXT("Phrase"), FText(), 34, TEXT("A76513"));
	PhraseText->SetJustification(ETextJustify::Center);
	PhraseText->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	Column->AddChildToVerticalBox(PhraseText)->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));

	GapText = Text(WidgetTree, TEXT("Gap"), FText(), 18, TEXT("966C43"));
	GapText->SetJustification(ETextJustify::Center);
	GapText->SetAutoWrapText(true);
	Column->AddChildToVerticalBox(GapText)->SetPadding(FMargin(0.f, 0.f, 0.f, 14.f));

	// 只保留营收 / 利润两个数（Widget 名保持兼容）
	UHorizontalBox* Metrics = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("FinancialHeader"));
	Column->AddChildToVerticalBox(Metrics)->SetPadding(FMargin(0.f, 0.f, 0.f, 14.f));
	const TCHAR* MetricLabels[] = {TEXT("今日营收"), TEXT("营业利润")};
	const TCHAR* MetricFills[] = {TEXT("E8F0D8"), TEXT("E5F0E7")};
	const TCHAR* MetricRims[] = {TEXT("ADBF83"), TEXT("A9BEA1")};
	UTextBlock** MetricValues[] = {&RevenueText, &ProfitText};
	for (int32 Index = 0; Index < 2; ++Index)
	{
		UBorder* Tile = Panel(WidgetTree, *FString::Printf(TEXT("Metric%d"), Index), MetricFills[Index], MetricRims[Index], 18.f);
		Tile->SetPadding(FMargin(18.f, 10.f));
		UHorizontalBoxSlot* TileSlot = Metrics->AddChildToHorizontalBox(Tile);
		TileSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		TileSlot->SetPadding(FMargin(Index == 0 ? 0.f : 8.f, 0.f, Index == 1 ? 0.f : 8.f, 0.f));

		UHorizontalBox* TileRow = WidgetTree->ConstructWidget<UHorizontalBox>();
		Tile->SetContent(TileRow);
		USizeBox* IconBox = WidgetTree->ConstructWidget<USizeBox>();
		IconBox->SetWidthOverride(46.f);
		IconBox->SetHeightOverride(46.f);
		UImage* Icon = WidgetTree->ConstructWidget<UImage>();
		FSlateBrush IconBrush;
		IconBrush.SetResourceObject(CoinTexture);
		IconBrush.DrawAs = ESlateBrushDrawType::Image;
		IconBrush.ImageSize = FVector2D(46.f, 46.f);
		Icon->SetBrush(IconBrush);
		Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
		IconBox->SetContent(Icon);
		UHorizontalBoxSlot* IconSlot = TileRow->AddChildToHorizontalBox(IconBox);
		IconSlot->SetVerticalAlignment(VAlign_Center);
		IconSlot->SetPadding(FMargin(0.f, 0.f, 12.f, 0.f));

		UVerticalBox* TileColumn = WidgetTree->ConstructWidget<UVerticalBox>();
		UHorizontalBoxSlot* ColumnSlot = TileRow->AddChildToHorizontalBox(TileColumn);
		ColumnSlot->SetVerticalAlignment(VAlign_Center);
		TileColumn->AddChildToVerticalBox(Text(WidgetTree, NAME_None, FText::FromString(MetricLabels[Index]), 19, TEXT("75512C")))
			->SetHorizontalAlignment(HAlign_Left);
		*MetricValues[Index] = Text(WidgetTree, *FString::Printf(TEXT("MetricValue%d"), Index == 0 ? 0 : 2),
			FText(), 34, TEXT("527D32"));
		(*MetricValues[Index])->SetJustification(ETextJustify::Left);
		TileColumn->AddChildToVerticalBox(*MetricValues[Index])->SetPadding(FMargin(0.f, 2.f, 0.f, 0.f));
	}

	// 理由列表：圆角行 + 勾徽章 / 感叹号图标
	UVerticalBox* ReasonBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ReasonBox"));
	Column->AddChildToVerticalBox(ReasonBox)->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));
	ReasonTexts.Reset();
	ReasonRows.Reset();
	ReasonPassChips.Reset();
	ReasonFailIcons.Reset();
	for (int32 Index = 0; Index < 3; ++Index)
	{
		UBorder* Row = Panel(WidgetTree, *FString::Printf(TEXT("ReasonRow%d"), Index),
			TEXT("FFFAEE"), TEXT("EAD9BA"), 13.f);
		Row->SetPadding(FMargin(12.f, 7.f));
		Row->SetRenderTransformPivot(FVector2D(0.f, 0.5f));
		ReasonBox->AddChildToVerticalBox(Row)->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));

		UHorizontalBox* RowContent = WidgetTree->ConstructWidget<UHorizontalBox>();
		Row->SetContent(RowContent);

		USizeBox* ReasonBadgeBox = WidgetTree->ConstructWidget<USizeBox>();
		ReasonBadgeBox->SetWidthOverride(28.f);
		ReasonBadgeBox->SetHeightOverride(28.f);
		UOverlay* ReasonBadgeLayers = WidgetTree->ConstructWidget<UOverlay>();
		ReasonBadgeBox->SetContent(ReasonBadgeLayers);
		UHorizontalBoxSlot* ReasonBadgeSlot = RowContent->AddChildToHorizontalBox(ReasonBadgeBox);
		ReasonBadgeSlot->SetVerticalAlignment(VAlign_Center);
		ReasonBadgeSlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));

		UBorder* PassChip = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(),
			*FString::Printf(TEXT("ReasonPass%d"), Index));
		PassChip->SetBrush(FSlateRoundedBoxBrush(DailyCardColor(TEXT("E4EFD9")), 14.f,
			DailyCardColor(TEXT("A9C48C")), 2.f));
		PassChip->SetPadding(FMargin(0.f));
		PassChip->SetHorizontalAlignment(HAlign_Center);
		PassChip->SetVerticalAlignment(VAlign_Center);
		PassChip->SetVisibility(ESlateVisibility::HitTestInvisible);
		UTextBlock* Check = Text(WidgetTree, NAME_None, FText::FromString(TEXT("✓")), 15, TEXT("4E7A2E"));
		Check->SetJustification(ETextJustify::Center);
		PassChip->SetContent(Check);
		UOverlaySlot* PassSlot = ReasonBadgeLayers->AddChildToOverlay(PassChip);
		PassSlot->SetHorizontalAlignment(HAlign_Fill);
		PassSlot->SetVerticalAlignment(VAlign_Fill);

		UImage* FailIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(),
			*FString::Printf(TEXT("ReasonFail%d"), Index));
		FSlateBrush WarnBrush;
		WarnBrush.SetResourceObject(WarningTexture);
		WarnBrush.DrawAs = ESlateBrushDrawType::Image;
		WarnBrush.ImageSize = FVector2D(30.f, 30.f);
		FailIcon->SetBrush(WarnBrush);
		FailIcon->SetVisibility(ESlateVisibility::Collapsed);
		UOverlaySlot* FailSlot = ReasonBadgeLayers->AddChildToOverlay(FailIcon);
		FailSlot->SetHorizontalAlignment(HAlign_Center);
		FailSlot->SetVerticalAlignment(VAlign_Center);

		UTextBlock* Reason = Text(WidgetTree, *FString::Printf(TEXT("Reason%d"), Index), FText(), 20, TEXT("6B4A28"));
		Reason->SetRenderTransformPivot(FVector2D(0.f, 0.5f));
		Reason->SetAutoWrapText(true);
		Reason->SetWrapTextAt(CardWidthCentered - 140.f);
		UHorizontalBoxSlot* ReasonSlot = RowContent->AddChildToHorizontalBox(Reason);
		ReasonSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ReasonSlot->SetVerticalAlignment(VAlign_Center);

		ReasonTexts.Add(Reason);
		ReasonRows.Add(Row);
		ReasonPassChips.Add(PassChip);
		ReasonFailIcons.Add(FailIcon);
	}

	// 进入下一天 + 右下角爪印
	USizeBox* FooterBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("Footer"));
	FooterBox->SetHeightOverride(92.f);
	Column->AddChildToVerticalBox(FooterBox)->SetPadding(FMargin(0.f, 12.f, 0.f, 0.f));
	UCanvasPanel* Footer = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("FooterCanvas"));
	FooterBox->SetContent(Footer);

	NextDayButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("NextDayButton"));
	FButtonStyle ButtonStyle;
	ButtonStyle.SetNormal(FSlateRoundedBoxBrush(DailyCardColor(TEXT("F6C74E")), 28.f, DailyCardColor(TEXT("FFF0AC")), 3.f));
	ButtonStyle.SetHovered(FSlateRoundedBoxBrush(DailyCardColor(TEXT("FFDD75")), 28.f, DailyCardColor(TEXT("FFF8DC")), 4.f));
	ButtonStyle.SetPressed(FSlateRoundedBoxBrush(DailyCardColor(TEXT("E5B947")), 28.f, DailyCardColor(TEXT("FFF0AC")), 3.f));
	ButtonStyle.SetNormalPadding(FMargin(4.f));
	ButtonStyle.SetPressedPadding(FMargin(8.f, 10.f, 8.f, 6.f));
	NextDayButton->SetStyle(ButtonStyle);
	for (const EUINavigation Direction : {EUINavigation::Left, EUINavigation::Right, EUINavigation::Up,
		EUINavigation::Down, EUINavigation::Next, EUINavigation::Previous})
	{
		NextDayButton->SetNavigationRuleBase(Direction, EUINavigationRule::Stop);
	}
	NextDayButton->SetVisibility(ESlateVisibility::Collapsed);
	UCanvasPanelSlot* ButtonSlot = Footer->AddChildToCanvas(NextDayButton);
	ButtonSlot->SetAnchors(FAnchors(0.5f, 0.5f));
	ButtonSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	ButtonSlot->SetPosition(FVector2D::ZeroVector);
	ButtonSlot->SetSize(FVector2D(340.f, 78.f));

	UBorder* ButtonInset = Panel(WidgetTree, TEXT("ButtonInset"), TEXT("FFDD75"), TEXT("FFEAA2"), 21.f);
	ButtonInset->SetPadding(FMargin(14.f, 4.f));
	ButtonInset->SetHorizontalAlignment(HAlign_Center);
	ButtonInset->SetVerticalAlignment(VAlign_Center);
	UVerticalBox* ButtonColumn = WidgetTree->ConstructWidget<UVerticalBox>();
	ButtonInset->SetContent(ButtonColumn);
	NextDayButtonText = Text(WidgetTree, TEXT("NextDayLabel"), FText::FromString(TEXT("进入下一天")), 28, TEXT("8D5817"));
	NextDayButtonText->SetJustification(ETextJustify::Center);
	ButtonColumn->AddChildToVerticalBox(NextDayButtonText)->SetHorizontalAlignment(HAlign_Center);
	UTextBlock* Hint = Text(WidgetTree, NAME_None, FText::FromString(TEXT("A / 回车 / 空格")), 12, TEXT("A06C2D"));
	Hint->SetJustification(ETextJustify::Center);
	ButtonColumn->AddChildToVerticalBox(Hint)->SetHorizontalAlignment(HAlign_Center);
	NextDayButton->SetContent(ButtonInset);

	const FLinearColor PawColor = DailyCardColor(TEXT("EEC998")).CopyWithNewOpacity(0.45f);
	auto AddPawBlob = [this, Footer, PawColor](FVector2D Position, FVector2D Size, float Radius)
	{
		UBorder* Blob = WidgetTree->ConstructWidget<UBorder>();
		Blob->SetBrush(FSlateRoundedBoxBrush(PawColor, Radius));
		Blob->SetPadding(FMargin(0.f));
		Blob->SetVisibility(ESlateVisibility::HitTestInvisible);
		UCanvasPanelSlot* BlobSlot = Footer->AddChildToCanvas(Blob);
		BlobSlot->SetAnchors(FAnchors(1.f, 0.5f));
		BlobSlot->SetAlignment(FVector2D(1.f, 0.5f));
		BlobSlot->SetPosition(Position);
		BlobSlot->SetSize(Size);
		return Blob;
	};
	AddPawBlob(FVector2D(-36.f, 10.f), FVector2D(48.f, 42.f), 24.f)->SetRenderTransformAngle(-25.f);
	AddPawBlob(FVector2D(-84.f, -16.f), FVector2D(19.f, 22.f), 11.f);
	AddPawBlob(FVector2D(-54.f, -28.f), FVector2D(19.f, 23.f), 11.f);
	AddPawBlob(FVector2D(-26.f, -16.f), FVector2D(19.f, 22.f), 11.f);

	BindNextDayButton();
	CardBorder->SetVisibility(ESlateVisibility::Collapsed);
}

void USeasonDailyCardWidget::BindNextDayButton()
{
	if (!NextDayButton)
	{
		return;
	}
	NextDayButton->OnClicked.RemoveDynamic(this, &USeasonDailyCardWidget::HandleNextDayClicked);
	NextDayButton->OnClicked.AddDynamic(this, &USeasonDailyCardWidget::HandleNextDayClicked);
}

void USeasonDailyCardWidget::BindDesignerWidgets()
{
	auto FindWidget = [this](const TCHAR* Name) { return WidgetTree->FindWidget(Name); };
	CardBorder = Cast<UBorder>(FindWidget(TEXT("Card")));
	BannerBorder = Cast<UBorder>(FindWidget(TEXT("Banner")));
	DayText = Cast<UTextBlock>(FindWidget(TEXT("Day")));
	ScoreText = Cast<UTextBlock>(FindWidget(TEXT("ScoreText")));
	ScoreBadgeBox = Cast<USizeBox>(FindWidget(TEXT("ScoreBadge")));
	PhraseText = Cast<UTextBlock>(FindWidget(TEXT("Phrase")));
	GapText = Cast<UTextBlock>(FindWidget(TEXT("Gap")));
	RevenueText = Cast<UTextBlock>(FindWidget(TEXT("MetricValue0")));
	ProfitText = Cast<UTextBlock>(FindWidget(TEXT("MetricValue2")));
	NextDayButton = Cast<UButton>(FindWidget(TEXT("NextDayButton")));
	NextDayButtonText = Cast<UTextBlock>(FindWidget(TEXT("NextDayLabel")));

	StarIcons.Reset();
	for (int32 Index = 0; Index < 5; ++Index)
	{
		StarIcons.Add(Cast<UImage>(FindWidget(*FString::Printf(TEXT("Star%d"), Index))));
	}
	ReasonTexts.Reset();
	ReasonRows.Reset();
	ReasonPassChips.Reset();
	ReasonFailIcons.Reset();
	for (int32 Index = 0; Index < 3; ++Index)
	{
		ReasonTexts.Add(Cast<UTextBlock>(FindWidget(*FString::Printf(TEXT("Reason%d"), Index))));
		ReasonRows.Add(Cast<UBorder>(FindWidget(*FString::Printf(TEXT("ReasonRow%d"), Index))));
		ReasonPassChips.Add(Cast<UBorder>(FindWidget(*FString::Printf(TEXT("ReasonPass%d"), Index))));
		ReasonFailIcons.Add(Cast<UImage>(FindWidget(*FString::Printf(TEXT("ReasonFail%d"), Index))));
	}
	BindNextDayButton();
}

void USeasonDailyCardWidget::Apply(const USeasonSystem* Season)
{
	if (!Season || !CardBorder)
	{
		return;
	}

	const int32 StarCount = ResolveStarCount(Season);
	FString TierName, Phrase, Gap;
	FLinearColor Accent;
	ResolveTier(StarCount, Season->LastGradeScore, TierName, Phrase, Gap, Accent);

	const FDailyFinancialRecord* Record = Season->DailyFinancialHistory.IsEmpty() ? nullptr : &Season->DailyFinancialHistory.Last();
	const int32 ReportDay = Record ? Record->Day : Season->SeasonDay;
	const int32 Revenue = Record ? Record->Revenue : 0;
	const int32 Profit = Record ? Record->Revenue - Record->OperatingExpense : Season->LastDailyNet;
	const FLinearColor ProfitInk = DailyCardColor(Profit >= 0 ? TEXT("527D32") : TEXT("A54351"));

	if (DayText)
	{
		DayText->SetText(FText::Format(NSLOCTEXT("DailySettlement", "BusinessDay", "第 {0} 天"), FText::AsNumber(ReportDay)));
	}
	if (PhraseText)
	{
		PhraseText->SetText(FText::FromString(TierName.IsEmpty() ? Phrase : TierName + TEXT(" · ") + Phrase));
		PhraseText->SetColorAndOpacity(FSlateColor(Accent));
	}
	if (GapText)
	{
		GapText->SetText(FText::FromString(GrowthGoal(Season, Gap)));
	}
	if (RevenueText)
	{
		RevenueText->SetText(Record ? FText::AsNumber(Revenue) : FText::FromString(TEXT("暂无记录")));
		RevenueText->SetColorAndOpacity(FSlateColor(DailyCardColor(TEXT("527D32"))));
	}
	if (ProfitText)
	{
		ProfitText->SetText(FText::FromString(Record
			? (Profit > 0 ? FString(TEXT("+")) + FText::AsNumber(Profit).ToString() : FText::AsNumber(Profit).ToString())
			: (Profit > 0 ? FString(TEXT("+")) + FText::AsNumber(Profit).ToString() : FText::AsNumber(Profit).ToString())));
		ProfitText->SetColorAndOpacity(FSlateColor(ProfitInk));
	}
	if (ScoreText)
	{
		ScoreText->SetText(FText::FromString(FString::FromInt(FMath::Clamp(Season->LastGradeScore, 0, 100))));
		ScoreText->SetColorAndOpacity(FSlateColor(Accent));
	}
	if (UBorder* Ring = Cast<UBorder>(WidgetTree->FindWidget(TEXT("ScoreRing"))))
	{
		Ring->SetBrush(FSlateRoundedBoxBrush(FLinearColor::Transparent, 72.f, Accent, 4.f));
	}

	// 理由与星星的最终值先算好，演出时逐条亮出；数字保持静态（测试与阅读都稳定）
	RevealSeason = const_cast<USeasonSystem*>(Season);
	RevealStarCount = StarCount;

	if (bInteractive && !bRevealFinished)
	{
		StartReveal(Season);
	}
	else
	{
		ApplyFinalVisual(Season);
	}
}

void USeasonDailyCardWidget::SetStarLit(int32 Index, bool bLit)
{
	if (!StarIcons.IsValidIndex(Index) || !StarIcons[Index])
	{
		return;
	}
	FSlateBrush Brush;
	Brush.SetResourceObject(bLit ? GoldStarTexture : GreyStarTexture);
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Brush.ImageSize = FVector2D(StarArtSize, StarArtSize);
	StarIcons[Index]->SetBrush(Brush);
}

void USeasonDailyCardWidget::ApplyStarPose(int32 Index, float Scale, float AngleDegrees)
{
	if (!StarIcons.IsValidIndex(Index) || !StarIcons[Index])
	{
		return;
	}
	StarIcons[Index]->SetRenderScale(FVector2D(Scale));
	StarIcons[Index]->SetRenderTransformAngle(AngleDegrees);
}

void USeasonDailyCardWidget::ApplyReasonRow(int32 Index, bool bPassed, const FText& Text)
{
	if (UTextBlock* Reason = ReasonTexts.IsValidIndex(Index) ? ReasonTexts[Index].Get() : nullptr)
	{
		Reason->SetText(Text);
		Reason->SetColorAndOpacity(FSlateColor(DailyCardColor(bPassed ? TEXT("6B4A28") : TEXT("8B5E4C"))));
	}
	if (UBorder* PassChip = ReasonPassChips.IsValidIndex(Index) ? ReasonPassChips[Index].Get() : nullptr)
	{
		PassChip->SetVisibility(bPassed ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (UImage* FailIcon = ReasonFailIcons.IsValidIndex(Index) ? ReasonFailIcons[Index].Get() : nullptr)
	{
		FailIcon->SetVisibility(bPassed ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

void USeasonDailyCardWidget::ApplyFinalVisual(const USeasonSystem* Season)
{
	if (!Season)
	{
		return;
	}
	FString TierName, Phrase, Gap;
	FLinearColor Accent;
	ResolveTier(RevealStarCount, Season->LastGradeScore, TierName, Phrase, Gap, Accent);

	for (int32 Index = 0; Index < StarIcons.Num(); ++Index)
	{
		SetStarLit(Index, Index < RevealStarCount);
		ApplyStarPose(Index, 1.f, 0.f);
		if (StarIcons[Index])
		{
			StarIcons[Index]->SetRenderOpacity(1.f);
		}
	}
	if (BannerBorder)
	{
		BannerBorder->SetRenderScale(FVector2D(1.f));
		BannerBorder->SetRenderOpacity(1.f);
	}
	if (PhraseText)
	{
		PhraseText->SetText(FText::FromString(TierName.IsEmpty() ? Phrase : TierName + TEXT(" · ") + Phrase));
		PhraseText->SetColorAndOpacity(FSlateColor(Accent));
		PhraseText->SetRenderScale(FVector2D(1.f));
		PhraseText->SetRenderTranslation(FVector2D::ZeroVector);
	}
	if (GapText)
	{
		GapText->SetText(FText::FromString(GrowthGoal(Season, Gap)));
		GapText->SetRenderTranslation(FVector2D::ZeroVector);
	}

	const FDailyFinancialRecord* Record = Season->DailyFinancialHistory.IsEmpty() ? nullptr : &Season->DailyFinancialHistory.Last();
	const int32 Revenue = Record ? Record->Revenue : 0;
	const int32 Profit = Record ? Record->Revenue - Record->OperatingExpense : Season->LastDailyNet;
	const TArray<FReasonLine> Lines = ResolveReasons(Season, Revenue, Profit);
	for (int32 Index = 0; Index < ReasonTexts.Num(); ++Index)
	{
		UBorder* Row = ReasonRows.IsValidIndex(Index) ? ReasonRows[Index].Get() : nullptr;
		if (Row)
		{
			Row->SetRenderOpacity(1.f);
			Row->SetRenderTranslation(FVector2D::ZeroVector);
			Row->SetVisibility(Index < Lines.Num() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
		if (UTextBlock* Reason = ReasonTexts[Index].Get())
		{
			if (Index < Lines.Num())
			{
				ApplyReasonRow(Index, Lines[Index].bPassed,
					FText::FromString(StripReasonGlyph(Lines[Index].Text)));
				Reason->SetVisibility(ESlateVisibility::HitTestInvisible);
				Reason->SetRenderOpacity(1.f);
				Reason->SetRenderTranslation(FVector2D::ZeroVector);
			}
			else
			{
				ApplyReasonRow(Index, true, FText::GetEmpty());
				Reason->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
	}
	if (PhraseText)
	{
		PhraseText->SetRenderOpacity(1.f);
	}
	if (GapText)
	{
		GapText->SetRenderOpacity(1.f);
	}
}

void USeasonDailyCardWidget::PlayRevealCue(USoundBase* Sound, float Volume, float Pitch) const
{
	if (Sound)
	{
		UGameplayStatics::PlaySound2D(this, Sound, Volume, Pitch);
	}
}

void USeasonDailyCardWidget::StartReveal(const USeasonSystem* Season)
{
	if (!Season)
	{
		return;
	}
	bRevealActive = true;
	RevealTime = 0.f;
	RevealStarsShown = 0;
	RevealReasonsShown = 0;

	for (int32 Index = 0; Index < StarIcons.Num(); ++Index)
	{
		SetStarLit(Index, false);
		ApplyStarPose(Index, 0.2f, -24.f);
		if (StarIcons[Index])
		{
			StarIcons[Index]->SetRenderOpacity(0.f);
		}
	}
	if (BannerBorder)
	{
		BannerBorder->SetRenderScale(FVector2D(0.86f));
		BannerBorder->SetRenderOpacity(0.f);
	}
	if (PhraseText)
	{
		PhraseText->SetText(FText::FromString(TEXT("结算中…")));
		PhraseText->SetRenderOpacity(0.f);
		PhraseText->SetRenderTranslation(FVector2D(0.f, 10.f));
	}
	if (GapText)
	{
		GapText->SetText(FText::GetEmpty());
		GapText->SetRenderOpacity(0.f);
		GapText->SetRenderTranslation(FVector2D(0.f, 10.f));
	}
	const FDailyFinancialRecord* RevealRecord = Season->DailyFinancialHistory.IsEmpty() ? nullptr : &Season->DailyFinancialHistory.Last();
	const int32 RevealRevenue = RevealRecord ? RevealRecord->Revenue : 0;
	const int32 RevealProfit = RevealRecord ? RevealRecord->Revenue - RevealRecord->OperatingExpense : Season->LastDailyNet;
	const int32 RevealLineCount = ResolveReasons(Season, RevealRevenue, RevealProfit).Num();
	for (int32 Index = 0; Index < ReasonTexts.Num(); ++Index)
	{
		if (UTextBlock* Reason = ReasonTexts[Index].Get())
		{
			Reason->SetText(FText::GetEmpty());
			Reason->SetRenderOpacity(1.f);
			Reason->SetRenderTranslation(FVector2D::ZeroVector);
			Reason->SetVisibility(Index < RevealLineCount ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
		if (UBorder* Row = ReasonRows.IsValidIndex(Index) ? ReasonRows[Index].Get() : nullptr)
		{
			Row->SetRenderOpacity(0.f);
			Row->SetRenderTranslation(FVector2D(-26.f, 0.f));
			Row->SetVisibility(Index < RevealLineCount ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
	}
}

void USeasonDailyCardWidget::UpdateReveal(float DeltaTime)
{
	if (!bRevealActive)
	{
		return;
	}
	RevealTime += DeltaTime;

	// Banner 弹入
	if (BannerBorder)
	{
		const float T = FMath::Clamp((RevealTime - RevealBannerAt) / RevealBannerDur, 0.f, 1.f);
		BannerBorder->SetRenderScale(FVector2D(FMath::Lerp(0.86f, 1.f, EaseOutBack(T))));
		BannerBorder->SetRenderOpacity(FMath::Clamp(T * 2.4f, 0.f, 1.f));
	}

	const USeasonSystem* Season = RevealSeason.Get();
	if (!Season)
	{
		FinishReveal();
		return;
	}

	// 五星依次弹出；点亮的星再补一次弹跳
	for (int32 Index = 0; Index < StarIcons.Num() && StarIcons[Index]; ++Index)
	{
		const float IntroStart = RevealStarIntroStart + Index * RevealStarIntroStep;
		const float IntroT = FMath::Clamp((RevealTime - IntroStart) / RevealStarIntroDur, 0.f, 1.f);
		if (IntroT <= 0.f)
		{
			continue;
		}
		float Scale = FMath::Lerp(0.2f, 1.f, EaseOutBack(IntroT));
		float Angle = -24.f * (1.f - EaseOutCubic(IntroT));
		if (Index < RevealStarsShown)
		{
			const float LightStart = RevealStarLightStart + Index * RevealStarLightStep;
			const float BounceT = FMath::Clamp((RevealTime - LightStart) / RevealStarBounceDur, 0.f, 1.f);
			const float Kick = FMath::Sin(PI * BounceT) * FMath::Pow(1.f - BounceT, 0.4f);
			Scale *= 1.f + 0.5f * Kick;
			Angle += 10.f * Kick;
		}
		ApplyStarPose(Index, Scale, Angle);
		StarIcons[Index]->SetRenderOpacity(FMath::Clamp(IntroT * 2.6f, 0.f, 1.f));
	}

	// 达标星依次点亮
	for (int32 Index = RevealStarsShown; Index < RevealStarCount && Index < StarIcons.Num(); ++Index)
	{
		const float LightStart = RevealStarLightStart + Index * RevealStarLightStep;
		if (RevealTime < LightStart)
		{
			break;
		}
		SetStarLit(Index, true);
		PlayRevealCue(RowTickSound, 0.42f, 0.94f + 0.07f * Index);
		++RevealStarsShown;
	}

	// 定性文案 + 差距提示
	if (RevealTime >= RevealPhraseAt)
	{
		FString TierName, Phrase, Gap;
		FLinearColor Accent;
		ResolveTier(RevealStarCount, Season->LastGradeScore, TierName, Phrase, Gap, Accent);
		if (PhraseText && PhraseText->GetText().ToString() == TEXT("结算中…"))
		{
			PhraseText->SetText(FText::FromString(TierName.IsEmpty() ? Phrase : TierName + TEXT(" · ") + Phrase));
			PhraseText->SetColorAndOpacity(FSlateColor(Accent));
			PlayRevealCue(RowTickSound, 0.6f, 1.2f);
		}
		if (PhraseText)
		{
			const float T = FMath::Clamp((RevealTime - RevealPhraseAt) / 0.35f, 0.f, 1.f);
			PhraseText->SetRenderOpacity(T);
			PhraseText->SetRenderTranslation(FVector2D(0.f, 10.f * (1.f - EaseOutCubic(T))));
		}
		if (GapText)
		{
			GapText->SetText(FText::FromString(GrowthGoal(Season, Gap)));
			const float T = FMath::Clamp((RevealTime - RevealPhraseAt - 0.12f) / 0.35f, 0.f, 1.f);
			GapText->SetRenderOpacity(T);
			GapText->SetRenderTranslation(FVector2D(0.f, 10.f * (1.f - EaseOutCubic(T))));
		}
	}

	// 理由整行滑入
	const FDailyFinancialRecord* Record = Season->DailyFinancialHistory.IsEmpty() ? nullptr : &Season->DailyFinancialHistory.Last();
	const int32 Revenue = Record ? Record->Revenue : 0;
	const int32 Profit = Record ? Record->Revenue - Record->OperatingExpense : Season->LastDailyNet;
	const TArray<FReasonLine> Lines = ResolveReasons(Season, Revenue, Profit);
	for (int32 Index = 0; Index < ReasonTexts.Num(); ++Index)
	{
		if (Index >= Lines.Num())
		{
			break;
		}
		const float Start = RevealReasonStart + Index * RevealReasonStep;
		if (RevealTime < Start)
		{
			continue;
		}
		if (Index >= RevealReasonsShown)
		{
			if (UTextBlock* Reason = ReasonTexts[Index].Get())
			{
				ApplyReasonRow(Index, Lines[Index].bPassed, FText::FromString(StripReasonGlyph(Lines[Index].Text)));
				Reason->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
			RevealReasonsShown = Index + 1;
			PlayRevealCue(RowTickSound, 0.3f, 1.05f + 0.05f * Index);
		}
		const float T = FMath::Clamp((RevealTime - Start) / 0.3f, 0.f, 1.f);
		if (UBorder* Row = ReasonRows.IsValidIndex(Index) ? ReasonRows[Index].Get() : nullptr)
		{
			Row->SetRenderOpacity(T);
			Row->SetRenderTranslation(FVector2D(-26.f * (1.f - EaseOutCubic(T)), 0.f));
		}
	}

	// 高星在最后点亮的星星落下后给一声庆祝
	if (RevealStarCount >= 4 && RevealStarsShown == RevealStarCount)
	{
		const float CelebrateAt = RevealStarLightStart + (RevealStarCount - 1) * RevealStarLightStep + 0.2f;
		if (RevealTime - DeltaTime < CelebrateAt && RevealTime >= CelebrateAt)
		{
			PlayRevealCue(WinSound, 0.45f);
		}
	}

	if (RevealTime >= RevealDoneAt)
	{
		FinishReveal();
	}
}

void USeasonDailyCardWidget::FinishReveal()
{
	if (!bRevealActive)
	{
		return;
	}
	bRevealActive = false;
	bRevealFinished = true;
	if (const USeasonSystem* Season = RevealSeason.Get())
	{
		ApplyFinalVisual(Season);
	}
}

void USeasonDailyCardWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!bShowing || !CardBorder)
	{
		return;
	}
	if (!LastLayoutSize.Equals(MyGeometry.GetLocalSize(), 1.f))
	{
		ApplyLayout(bInteractive);
	}
	Elapsed += InDeltaTime;
	UpdateReveal(InDeltaTime);

	if (bInteractive)
	{
		HudSuppressAccum += InDeltaTime;
		if (HudSuppressAccum >= HudSuppressInterval)
		{
			HudSuppressAccum = 0.f;
			SuppressOtherHud(GetWorld());
		}
	}

	float Alpha = 1.f;
	if (Elapsed < CardFadeInSeconds)
	{
		Alpha = Elapsed / CardFadeInSeconds;
	}
	else if (!bInteractive && Elapsed > CardHoldSeconds)
	{
		Alpha = 1.f - (Elapsed - CardHoldSeconds) / CardFadeOutSeconds;
	}
	Alpha = FMath::Clamp(Alpha, 0.f, 1.f);
	CardBorder->SetRenderOpacity(Alpha);
	CardBorder->SetRenderTranslation(GetSlideOffset(Alpha));

	if (!bInteractive && Elapsed >= CardHoldSeconds + CardFadeOutSeconds)
	{
		bShowing = false;
		CardBorder->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void USeasonDailyCardWidget::NativeDestruct()
{
	const bool bWasAwaiting = IsAwaitingNextDay();
	if (bInteractive)
	{
		SetUIInputEnabled(false);
	}
	bShowing = false;
	bInteractive = false;
	bRevealActive = false;
	if (APlayerController* PC = OwnerController.Get())
	{
		ActiveCards.Remove(TWeakObjectPtr<APlayerController>(PC));
	}
	if (bWasAwaiting && !AnyInteractiveCardShowing())
	{
		RestoreOtherHud();
	}
	Super::NativeDestruct();
}
