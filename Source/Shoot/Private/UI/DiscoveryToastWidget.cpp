// Fill out your copyright notice in the Description page of Project Settings.

#include "UI/DiscoveryToastWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/DataTable.h"
#include "Engine/Font.h"
#include "Game/BaseGameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Styling/CoreStyle.h"
#include "UObject/StrongObjectPtr.h"
#include "WidgetBlueprint.h"
#include "Kismet2/KismetEditorUtilities.h"

namespace
{
	constexpr float ToastFadeInSeconds = 0.22f;
	constexpr float ToastHoldSeconds = 3.6f;
	constexpr float ToastFadeOutSeconds = 0.35f;
	constexpr int32 ToastZOrder = 90;

	// 采摘提示节奏对齐参考视频：右侧快速滑入(~0.26s) → 停留 3.2s → 向右滑出(~0.3s)
	constexpr float HarvestSlideInSeconds = 0.26f;
	constexpr float HarvestHoldSeconds = 3.2f;
	constexpr float HarvestSlideOutSeconds = 0.30f;
	constexpr float HarvestSlideDistance = 460.f;
	constexpr float HarvestHintSpacing = 154.f;
	constexpr float HarvestHintRightMargin = 28.f;
	const TCHAR* HintWidgetBlueprintPath = TEXT("/Game/_Demo/Blueprints/UI_2D/Tips/WBP_HarvestHintCard.WBP_HarvestHintCard_C");

	// ===== 食材获得卡（对齐参考视频右侧「图鉴解锁」样式）配色 =====
	// 暖奶油底 + 略深的表头带 + 深褐字 + 橙色小标签，整体半透明，压在场景之上
	const FLinearColor FoodCardColor(0.973f, 0.945f, 0.867f, 0.95f);
	const FLinearColor FoodHeaderColor(0.867f, 0.808f, 0.647f, 0.96f);
	const FLinearColor FoodInkColor(0.243f, 0.192f, 0.106f, 1.f);
	const FLinearColor FoodSubInkColor(0.361f, 0.302f, 0.149f, 1.f);
	const FLinearColor FoodAccentColor(0.847f, 0.561f, 0.157f, 1.f);
	const FLinearColor FoodDividerColor(0.784f, 0.667f, 0.404f, 0.45f);
	const FLinearColor FoodIconCircleColor(1.f, 0.988f, 0.949f, 1.f);

	/** 采摘提示音效直接复用金币拾取音（StackOBot 现成资源） */
	USoundBase* GetHarvestHintSound()
	{
		static TStrongObjectPtr<USoundBase> CachedSound(LoadObject<USoundBase>(nullptr, TEXT("/Game/StackOBot/Audio/SFX/Waves/SFX_Coin_Collect.SFX_Coin_Collect")));
		return CachedSound.Get();
	}

	UClass* GetHintWidgetClass()
	{
		static UClass* CachedClass = nullptr;
		if (!CachedClass)
		{
			CachedClass = LoadObject<UClass>(nullptr, HintWidgetBlueprintPath);
		}
		return CachedClass ? CachedClass : UDiscoveryToastWidget::StaticClass();
	}

	FSlateFontInfo MakeToastFont(const TCHAR* Typeface, int32 Size);

	/** 食材图鉴进度文案：已发现数 / 物品表总条目数（无物品表时只显示已发现数） */
	FString BuildFoodCodexCounter(APlayerController* PC)
	{
		UBaseGameInstance* GI = PC ? Cast<UBaseGameInstance>(PC->GetGameInstance()) : nullptr;
		if (!GI)
		{
			return FString();
		}
		const int32 Found = GI->DiscoveredItemKeys.Num();
		const int32 Total = GI->ItemInfoTable ? GI->ItemInfoTable->GetRowMap().Num() : 0;
		if (Total <= 0)
		{
			return FString::Printf(TEXT("%d"), Found);
		}
		return FString::Printf(TEXT("%d/%d"), FMath::Min(Found, Total), Total);
	}

	/** 纯 C++ 构建「食材获得」卡：表头（图鉴名 + 进度）/ 圆形图标 / 橙色小标 / 大字名称 / 细分隔线。
	 *  没有走 WBP 控件树，改完即时生效，不需要在 UMG 设计器里同步。 */
	void BuildFoodPickupCard(UWidgetTree* Tree, UBorder*& OutCard, FSlateBrush& OutCardBrush,
		USizeBox*& OutIconBox, UImage*& OutIcon, UTextBlock*& OutKicker, UTextBlock*& OutName)
	{
		if (!Tree)
		{
			return;
		}

		UCanvasPanel* Root = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
		Tree->RootWidget = Root;

		OutCardBrush = FSlateBrush();
		OutCardBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		OutCardBrush.OutlineSettings.CornerRadii = FVector4(18.f, 18.f, 18.f, 18.f);
		OutCardBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		OutCardBrush.OutlineSettings.Width = 0.f;
		OutCardBrush.OutlineSettings.Color = FSlateColor(FLinearColor(0.f, 0.f, 0.f, 0.f));

		OutCard = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Card"));
		OutCard->SetPadding(FMargin(0.f));
		OutCard->SetBrush(OutCardBrush);
		OutCard->SetBrushColor(FoodCardColor);
		if (UCanvasPanelSlot* CardSlot = Root->AddChildToCanvas(OutCard))
		{
			// 右侧偏上（参考视频约在屏幕高度 1/3 处），堆叠时向下排
			CardSlot->SetAnchors(FAnchors(1.f, 0.34f));
			CardSlot->SetAlignment(FVector2D(1.f, 0.5f));
			CardSlot->SetPosition(FVector2D(-HarvestHintRightMargin, 0.f));
			CardSlot->SetAutoSize(true);
		}

		USizeBox* CardSize = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("CardSize"));
		CardSize->SetWidthOverride(468.f);
		OutCard->SetContent(CardSize);

		UVerticalBox* Column = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Column"));
		CardSize->AddChild(Column);

		// ---- 表头带：左侧图鉴名，右侧进度 ----
		UBorder* Header = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Header"));
		Header->SetPadding(FMargin(18.f, 9.f, 18.f, 9.f));
		FSlateBrush HeaderBrush;
		HeaderBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		HeaderBrush.OutlineSettings.CornerRadii = FVector4(18.f, 18.f, 0.f, 0.f);
		HeaderBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		HeaderBrush.OutlineSettings.Width = 0.f;
		Header->SetBrush(HeaderBrush);
		Header->SetBrushColor(FoodHeaderColor);

		UHorizontalBox* HeaderRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("HeaderRow"));
		Header->SetContent(HeaderRow);

		UTextBlock* HeaderTitle = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HeaderTitle"));
		HeaderTitle->SetFont(MakeToastFont(TEXT("Bold"), 15));
		HeaderTitle->SetColorAndOpacity(FSlateColor(FoodSubInkColor));
		HeaderTitle->SetText(FText::FromString(TEXT("食材图鉴")));
		if (UHorizontalBoxSlot* TitleSlot = HeaderRow->AddChildToHorizontalBox(HeaderTitle))
		{
			TitleSlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
			TitleSlot->SetVerticalAlignment(VAlign_Center);
		}

		UTextBlock* HeaderCount = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("HeaderCount"));
		HeaderCount->SetFont(MakeToastFont(TEXT("Bold"), 15));
		HeaderCount->SetColorAndOpacity(FSlateColor(FoodSubInkColor));
		HeaderCount->SetText(FText::GetEmpty());
		if (UHorizontalBoxSlot* CountSlot = HeaderRow->AddChildToHorizontalBox(HeaderCount))
		{
			CountSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			CountSlot->SetHorizontalAlignment(HAlign_Right);
			CountSlot->SetVerticalAlignment(VAlign_Center);
		}

		if (UVerticalBoxSlot* HeaderSlot = Column->AddChildToVerticalBox(Header))
		{
			HeaderSlot->SetHorizontalAlignment(HAlign_Fill);
		}

		// ---- 内容行：圆形图标 + 文案 ----
		UBorder* Body = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Body"));
		Body->SetPadding(FMargin(18.f, 13.f, 20.f, 16.f));
		Body->SetBrushColor(FLinearColor(1.f, 1.f, 1.f, 0.f));
		if (UVerticalBoxSlot* BodySlot = Column->AddChildToVerticalBox(Body))
		{
			BodySlot->SetHorizontalAlignment(HAlign_Fill);
		}

		UHorizontalBox* BodyRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("BodyRow"));
		Body->SetContent(BodyRow);

		OutIconBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("IconBox"));
		OutIconBox->SetWidthOverride(76.f);
		OutIconBox->SetHeightOverride(76.f);
		if (UHorizontalBoxSlot* IconSlot = BodyRow->AddChildToHorizontalBox(OutIconBox))
		{
			IconSlot->SetPadding(FMargin(0.f, 0.f, 14.f, 0.f));
			IconSlot->SetVerticalAlignment(VAlign_Center);
		}

		UBorder* IconCircle = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("IconCircle"));
		IconCircle->SetPadding(FMargin(6.f));
		FSlateBrush CircleBrush;
		CircleBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		CircleBrush.OutlineSettings.CornerRadii = FVector4(38.f, 38.f, 38.f, 38.f);
		CircleBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		CircleBrush.OutlineSettings.Width = 0.f;
		IconCircle->SetBrush(CircleBrush);
		IconCircle->SetBrushColor(FoodIconCircleColor);
		OutIconBox->AddChild(IconCircle);

		OutIcon = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Icon"));
		OutIcon->SetColorAndOpacity(FLinearColor::White);
		IconCircle->SetContent(OutIcon);

		UVerticalBox* TextColumn = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TextColumn"));
		if (UHorizontalBoxSlot* TextSlot = BodyRow->AddChildToHorizontalBox(TextColumn))
		{
			TextSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			TextSlot->SetVerticalAlignment(VAlign_Center);
		}

		OutKicker = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Kicker"));
		OutKicker->SetFont(MakeToastFont(TEXT("Bold"), 14));
		OutKicker->SetColorAndOpacity(FSlateColor(FoodAccentColor));
		if (UVerticalBoxSlot* KickerSlot = TextColumn->AddChildToVerticalBox(OutKicker))
		{
			KickerSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 2.f));
		}

		OutName = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Name"));
		OutName->SetFont(MakeToastFont(TEXT("Bold"), 26));
		OutName->SetColorAndOpacity(FSlateColor(FoodInkColor));
		if (UVerticalBoxSlot* NameSlot = TextColumn->AddChildToVerticalBox(OutName))
		{
			NameSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 8.f));
		}

		// 名称下的细分隔线（跟随列宽拉满）
		USizeBox* DividerBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("DividerBox"));
		DividerBox->SetHeightOverride(2.f);
		if (UVerticalBoxSlot* DividerSlot = TextColumn->AddChildToVerticalBox(DividerBox))
		{
			DividerSlot->SetHorizontalAlignment(HAlign_Fill);
		}

		UBorder* Divider = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Divider"));
		Divider->SetPadding(FMargin(0.f));
		FSlateBrush DividerBrush;
		DividerBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		DividerBrush.OutlineSettings.CornerRadii = FVector4(1.f, 1.f, 1.f, 1.f);
		DividerBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		DividerBrush.OutlineSettings.Width = 0.f;
		Divider->SetBrush(DividerBrush);
		Divider->SetBrushColor(FoodDividerColor);
		DividerBox->AddChild(Divider);

	}

	/** FCoreStyle 默认复合字体在本卡里渲染 Bold 中文会变豆腐块，统一换成带中文回退的引擎字体资产 */
	FSlateFontInfo MakeToastFont(const TCHAR* Typeface, int32 Size)
	{
		static TStrongObjectPtr<UFont> CachedFont(LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto")));
		if (UFont* Font = CachedFont.Get())
		{
			return FSlateFontInfo(Font, static_cast<float>(Size), Typeface);
		}
		return FCoreStyle::GetDefaultFontStyle(Typeface, Size);
	}

	/** 普通弹窗每个本地玩家只保留一个容器，队列播放 */
	TMap<TWeakObjectPtr<APlayerController>, TWeakObjectPtr<UDiscoveryToastWidget>> ActiveToasts;
	/** 采摘提示每次独立一张卡，允许同时堆叠多条 */
	TMap<TWeakObjectPtr<APlayerController>, TArray<TWeakObjectPtr<UDiscoveryToastWidget>>> ActiveHarvestHints;

	enum class EToastStyle : uint8
	{
		Normal,
		HarvestRight,
	};

	TMap<TWeakObjectPtr<UDiscoveryToastWidget>, EToastStyle> WidgetStyles;

	EToastStyle GetToastStyle(UDiscoveryToastWidget* Widget)
	{
		if (const EToastStyle* Style = WidgetStyles.Find(TWeakObjectPtr<UDiscoveryToastWidget>(Widget)))
		{
			return *Style;
		}
		return EToastStyle::Normal;
	}

	void RefreshHarvestHintStack(APlayerController* PC)
	{
		if (!PC)
		{
			return;
		}
		TArray<TWeakObjectPtr<UDiscoveryToastWidget>>* Widgets = ActiveHarvestHints.Find(TWeakObjectPtr<APlayerController>(PC));
		if (!Widgets)
		{
			return;
		}
		// 数组末尾是最新的一条，从下往上重新排布，避免中间某条消失后留下空位
		int32 StackIndex = 0;
		for (int32 i = Widgets->Num() - 1; i >= 0; --i)
		{
			if (UDiscoveryToastWidget* Widget = (*Widgets)[i].Get())
			{
				Widget->SetHarvestHintStackIndex(StackIndex++);
			}
		}
	}

	void RemoveHarvestHint(APlayerController* PC, UDiscoveryToastWidget* Widget)
	{
		if (!PC || !Widget)
		{
			return;
		}
		const TWeakObjectPtr<APlayerController> PCKey(PC);
		if (TArray<TWeakObjectPtr<UDiscoveryToastWidget>>* Widgets = ActiveHarvestHints.Find(PCKey))
		{
			Widgets->Remove(TWeakObjectPtr<UDiscoveryToastWidget>(Widget));
			if (Widgets->IsEmpty())
			{
				ActiveHarvestHints.Remove(PCKey);
			}
			else
			{
				RefreshHarvestHintStack(PC);
			}
		}
	}
}

void UDiscoveryToastWidget::ShowForPlayer(APlayerController* PC, const FDiscoveryInfo& Info)
{
	// 「新发现」图鉴弹窗已按需求去掉：MarkItemDiscovered 仍会记录图鉴进度（表头 X/Y 计数用），
	// 但不再弹卡，避免和右侧「食材获得」卡抢同一个位置。
	(void)PC;
	(void)Info;
}

void UDiscoveryToastWidget::ShowMessage(APlayerController* PC, const FString& Title, const FString& Body, FLinearColor Accent)
{
	if (!PC)
	{
		return;
	}

	UDiscoveryToastWidget* Toast = nullptr;
	if (const TWeakObjectPtr<UDiscoveryToastWidget>* Found = ActiveToasts.Find(TWeakObjectPtr<APlayerController>(PC)))
	{
		Toast = Found->Get();
	}

	if (!IsValid(Toast))
	{
		Toast = CreateWidget<UDiscoveryToastWidget>(PC, GetHintWidgetClass());
		if (!Toast)
		{
			return;
		}
		Toast->OwnerController = PC;
		Toast->AddToViewport(ToastZOrder);
		ActiveToasts.Add(TWeakObjectPtr<APlayerController>(PC), Toast);
	}

	FDiscoveryToastEntry Entry;
	Entry.Info.DisplayName = Title;
	Entry.Info.Description = Body;
	Entry.Accent = Accent;
	Entry.bDiscovery = false;
	Toast->Enqueue(Entry);
}

void UDiscoveryToastWidget::ShowHarvestHint(APlayerController* PC, const FString& ItemName, UTexture2D* ItemIcon)
{
	if (!PC || ItemName.IsEmpty())
	{
		return;
	}

	const TWeakObjectPtr<APlayerController> PCKey(PC);
	TArray<TWeakObjectPtr<UDiscoveryToastWidget>>* Widgets = ActiveHarvestHints.Find(PCKey);
	if (!Widgets)
	{
		ActiveHarvestHints.Add(PCKey, TArray<TWeakObjectPtr<UDiscoveryToastWidget>>());
		Widgets = ActiveHarvestHints.Find(PCKey);
	}

	// 顺手清掉已经失效的旧引用（关卡切换 / 控件销毁）
	for (int32 i = Widgets->Num() - 1; i >= 0; --i)
	{
		if (!(*Widgets)[i].IsValid())
		{
			Widgets->RemoveAt(i);
		}
	}

	// 每次采摘都新建一张独立卡片，多条可同时堆叠，各自滑入后停留再从右侧收回
	UDiscoveryToastWidget* Toast = CreateWidget<UDiscoveryToastWidget>(PC, GetHintWidgetClass());
	if (!Toast)
	{
		return;
	}
	WidgetStyles.Add(TWeakObjectPtr<UDiscoveryToastWidget>(Toast), EToastStyle::HarvestRight);
	Toast->OwnerController = PC;
	Toast->AddToViewport(ToastZOrder);
	Widgets->Add(Toast);
	RefreshHarvestHintStack(PC);

	FDiscoveryToastEntry Entry;
	Entry.Info.DisplayName = ItemName;
	Entry.Info.Icon = ItemIcon;
	Entry.Accent = FLinearColor(0.55f, 0.86f, 0.55f, 1.f);
	Entry.bDiscovery = false;
	Toast->Enqueue(Entry);

	if (USoundBase* HintSound = GetHarvestHintSound())
	{
		UGameplayStatics::PlaySound2D(PC, HintSound, 0.7f);
		UE_LOG(LogTemp, Log, TEXT("[采摘] 提示卡弹出，播放提示音效 %s"), *HintSound->GetName());
	}
}

void UDiscoveryToastWidget::SetHarvestHintStackIndex(int32 Index)
{
	if (!CardBorder)
	{
		return;
	}
	if (UCanvasPanelSlot* CardSlot = Cast<UCanvasPanelSlot>(CardBorder->Slot))
	{
		CardSlot->SetPosition(FVector2D(-HarvestHintRightMargin, FMath::Max(Index, 0) * HarvestHintSpacing));
	}
}

void UDiscoveryToastWidget::BindNamedWidgets()
{
	if (!WidgetTree)
	{
		return;
	}
	CardBorder = WidgetTree->FindWidget<UBorder>(TEXT("Card"));
	IconBox = WidgetTree->FindWidget<USizeBox>(TEXT("IconBox"));
	IconImage = WidgetTree->FindWidget<UImage>(TEXT("Icon"));
	KickerText = WidgetTree->FindWidget<UTextBlock>(TEXT("Kicker"));
	NameText = WidgetTree->FindWidget<UTextBlock>(TEXT("Name"));
	DescText = WidgetTree->FindWidget<UTextBlock>(TEXT("Desc"));
	RewardText = WidgetTree->FindWidget<UTextBlock>(TEXT("Reward"));
	TextColumn = WidgetTree->FindWidget<UVerticalBox>(TEXT("TextColumn"));
	BagRow = WidgetTree->FindWidget<UHorizontalBox>(TEXT("BagRow"));
	BagKeyBorder = WidgetTree->FindWidget<UBorder>(TEXT("BagKey"));
	BagKeyText = WidgetTree->FindWidget<UTextBlock>(TEXT("BagKeyText"));
	BagText = WidgetTree->FindWidget<UTextBlock>(TEXT("BagHint"));
	IconSlot = IconBox ? Cast<UHorizontalBoxSlot>(IconBox->Slot) : nullptr;
	if (CardBorder)
	{
		// WBP 里画好的圆角/描边要保留，后续只改描边颜色
		CardBrush = CardBorder->Background;
	}
	// 覆盖 WBP 自带字体，避免中文缺字
	if (KickerText)
	{
		KickerText->SetFont(MakeToastFont(TEXT("Bold"), 12));
	}
	if (NameText)
	{
		NameText->SetFont(MakeToastFont(TEXT("Bold"), 22));
	}
	if (DescText)
	{
		DescText->SetFont(MakeToastFont(TEXT("Regular"), 13));
	}
	if (RewardText)
	{
		RewardText->SetFont(MakeToastFont(TEXT("Bold"), 12));
	}
	if (BagText)
	{
		BagText->SetFont(MakeToastFont(TEXT("Regular"), 12));
	}
	if (BagKeyText)
	{
		BagKeyText->SetFont(MakeToastFont(TEXT("Bold"), 11));
	}
	// 旧版 WBP 没有 BagRow 节点时，在构建阶段补出来
	EnsureBagHint();
}

void UDiscoveryToastWidget::EnsureBagHint()
{
	if (!WidgetTree)
	{
		return;
	}
	if (!TextColumn)
	{
		TextColumn = WidgetTree->FindWidget<UVerticalBox>(TEXT("TextColumn"));
	}
	if (!TextColumn)
	{
		return;
	}

	if (!BagRow)
	{
		BagRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("BagRow"));

		BagText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("BagHint"));
		BagText->SetFont(MakeToastFont(TEXT("Regular"), 12));
		BagText->SetColorAndOpacity(FSlateColor(FLinearColor(0.78f, 0.80f, 0.83f, 1.f)));
		BagText->SetText(FText::FromString(TEXT("打开背包")));
		if (UHorizontalBoxSlot* HintSlot = BagRow->AddChildToHorizontalBox(BagText))
		{
			HintSlot->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
			HintSlot->SetVerticalAlignment(VAlign_Center);
		}

		BagKeyBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BagKey"));
		FSlateBrush KeyBrush;
		KeyBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		KeyBrush.OutlineSettings.CornerRadii = FVector4(4.f, 4.f, 4.f, 4.f);
		KeyBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		BagKeyBorder->SetBrush(KeyBrush);
		BagKeyBorder->SetBrushColor(FLinearColor(0.93f, 0.93f, 0.90f, 0.96f));
		BagKeyBorder->SetPadding(FMargin(5.f, 1.f));

		BagKeyText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("BagKeyText"));
		BagKeyText->SetFont(MakeToastFont(TEXT("Bold"), 11));
		BagKeyText->SetColorAndOpacity(FSlateColor(FLinearColor(0.08f, 0.09f, 0.10f, 1.f)));
		BagKeyText->SetText(FText::FromString(TEXT("B")));
		BagKeyBorder->SetContent(BagKeyText);

		if (UHorizontalBoxSlot* KeySlot = BagRow->AddChildToHorizontalBox(BagKeyBorder))
		{
			KeySlot->SetVerticalAlignment(VAlign_Center);
		}

		if (UVerticalBoxSlot* BagRowSlot = TextColumn->AddChildToVerticalBox(BagRow))
		{
			BagRowSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
			BagRowSlot->SetHorizontalAlignment(HAlign_Right);
		}
	}
}

void UDiscoveryToastWidget::SetBagHintVisible(bool bVisible)
{
	EnsureBagHint();
	if (BagRow)
	{
		// 背包界面（B 键）已移除，这条按键指引不再显示
		BagRow->SetVisibility(ESlateVisibility::Collapsed);
	}
}

TSharedRef<SWidget> UDiscoveryToastWidget::RebuildWidget()
{
	const bool bFoodCard = GetToastStyle(this) == EToastStyle::HarvestRight;

	// 食材获得卡改走纯 C++ 控件树：奶油底 + 表头带 + 圆形图标 + 大字名称，不再用 WBP 的墨绿横幅
	if (bFoodCard)
	{
		SetIsFocusable(false);
		SetVisibility(ESlateVisibility::HitTestInvisible);
		BuildFoodPickupCard(WidgetTree, CardBorder, CardBrush, IconBox, IconImage, KickerText, NameText);
		if (CardBorder)
		{
			CardBorder->SetVisibility(ESlateVisibility::Collapsed);
		}
		return Super::RebuildWidget();
	}

	if (WidgetTree && WidgetTree->RootWidget)
	{
		// 蓝图子类已有可视化控件树：按名字绑定，后续逻辑完全复用
		BindNamedWidgets();
		if (CardBorder)
		{
			CardBorder->SetVisibility(ESlateVisibility::Collapsed);
			return Super::RebuildWidget();
		}
	}

	SetIsFocusable(false);
	SetVisibility(ESlateVisibility::HitTestInvisible);

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	CardBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Card"));
	CardBorder->SetPadding(FMargin(18.f, 14.f, 20.f, 14.f));
	CardBorder->SetBrushColor(FLinearColor(0.04f, 0.045f, 0.05f, 0.94f));

	CardBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	CardBrush.OutlineSettings.CornerRadii = FVector4(10.f, 10.f, 10.f, 10.f);
	CardBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	CardBrush.OutlineSettings.Width = 1.5f;
	CardBrush.OutlineSettings.Color = FSlateColor(FLinearColor(0.95f, 0.78f, 0.35f, 0.9f));
	CardBorder->SetBrush(CardBrush);

	if (UCanvasPanelSlot* CardSlot = Root->AddChildToCanvas(CardBorder))
	{
		if (GetToastStyle(this) == EToastStyle::HarvestRight)
		{
			// 采摘提示贴屏幕右侧中部，避开左上的任务卡与右下的缺货提示
			CardSlot->SetAnchors(FAnchors(1.f, 0.5f));
			CardSlot->SetAlignment(FVector2D(1.f, 0.5f));
			CardSlot->SetPosition(FVector2D(-28.f, 0.f));
		}
		else
		{
			CardSlot->SetAnchors(FAnchors(0.5f, 1.f));
			CardSlot->SetAlignment(FVector2D(0.5f, 1.f));
			CardSlot->SetPosition(FVector2D(0.f, -150.f));
		}
		CardSlot->SetAutoSize(true);
	}

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Row"));
	CardBorder->SetContent(Row);

	IconBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("IconBox"));
	IconBox->SetWidthOverride(64.f);
	IconBox->SetHeightOverride(64.f);

	IconImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Icon"));
	IconImage->SetColorAndOpacity(FLinearColor::White);
	IconBox->AddChild(IconImage);

	IconSlot = Row->AddChildToHorizontalBox(IconBox);
	if (IconSlot)
	{
		IconSlot->SetPadding(FMargin(0.f, 0.f, 14.f, 0.f));
		IconSlot->SetVerticalAlignment(VAlign_Center);
	}

	TextColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TextColumn"));
	if (UHorizontalBoxSlot* TextSlot = Row->AddChildToHorizontalBox(TextColumn))
	{
		TextSlot->SetVerticalAlignment(VAlign_Center);
	}

	KickerText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Kicker"));
	KickerText->SetFont(MakeToastFont(TEXT("Bold"), 12));
	KickerText->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.78f, 0.35f, 1.f)));
	if (UVerticalBoxSlot* KickerSlot = TextColumn->AddChildToVerticalBox(KickerText))
	{
		KickerSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 2.f));
	}

	NameText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Name"));
	NameText->SetFont(MakeToastFont(TEXT("Bold"), 22));
	NameText->SetColorAndOpacity(FSlateColor(FLinearColor(0.96f, 0.96f, 0.96f, 1.f)));
	if (UVerticalBoxSlot* NameSlot = TextColumn->AddChildToVerticalBox(NameText))
	{
		NameSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 4.f));
	}

	DescText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Desc"));
	DescText->SetFont(MakeToastFont(TEXT("Regular"), 13));
	DescText->SetColorAndOpacity(FSlateColor(FLinearColor(0.72f, 0.74f, 0.78f, 1.f)));
	DescText->SetAutoWrapText(true);
	DescText->SetWrapTextAt(380.f);
	if (UVerticalBoxSlot* DescSlot = TextColumn->AddChildToVerticalBox(DescText))
	{
		DescSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 6.f));
	}

	RewardText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("Reward"));
	RewardText->SetFont(MakeToastFont(TEXT("Bold"), 12));
	RewardText->SetColorAndOpacity(FSlateColor(FLinearColor(0.55f, 0.9f, 0.55f, 1.f)));
	TextColumn->AddChildToVerticalBox(RewardText);

	EnsureBagHint();

	CardBorder->SetVisibility(ESlateVisibility::Collapsed);

	return Super::RebuildWidget();
}

void UDiscoveryToastWidget::Enqueue(const FDiscoveryToastEntry& Entry)
{
	Queue.Add(Entry);
	if (!bShowing)
	{
		BeginNext();
	}
}

void UDiscoveryToastWidget::BeginNext()
{
	if (Queue.Num() == 0)
	{
		bShowing = false;
		if (CardBorder)
		{
			CardBorder->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}

	const FDiscoveryToastEntry Entry = Queue[0];
	Queue.RemoveAt(0);

	ApplyVisual(Entry);

	Elapsed = 0.f;
	bShowing = true;
	if (CardBorder)
	{
		CardBorder->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		CardBorder->SetRenderOpacity(0.f);
		if (GetToastStyle(this) == EToastStyle::HarvestRight)
		{
			// 采摘提示从屏幕右侧外滑入
			CardBorder->SetRenderTransform(FWidgetTransform(
				FVector2D(HarvestSlideDistance, 0.f),
				FVector2D(0.96f, 0.96f),
				FVector2D::ZeroVector,
				0.f));
		}
		else
		{
			CardBorder->SetRenderTranslation(FVector2D(0.f, 18.f));
		}
	}
}

void UDiscoveryToastWidget::ApplyVisual(const FDiscoveryToastEntry& Entry)
{
	if (!CardBorder)
	{
		return;
	}

	const bool bHarvestStyle = GetToastStyle(this) == EToastStyle::HarvestRight;

	// ---- 食材获得卡：表头进度 / 橙色小标 / 深褐名称 / 圆形图标 ----
	if (bHarvestStyle)
	{
		CardBorder->SetBrushColor(FoodCardColor);
		if (WidgetTree)
		{
			if (UTextBlock* HeaderCount = WidgetTree->FindWidget<UTextBlock>(TEXT("HeaderCount")))
			{
				const FString Counter = BuildFoodCodexCounter(OwnerController.Get());
				HeaderCount->SetText(FText::FromString(Counter));
				HeaderCount->SetVisibility(Counter.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
			}
		}
		if (KickerText)
		{
			KickerText->SetText(FText::FromString(TEXT("获得食材")));
			KickerText->SetColorAndOpacity(FSlateColor(FoodAccentColor));
			KickerText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
		if (NameText)
		{
			NameText->SetText(FText::FromString(Entry.Info.DisplayName));
			NameText->SetColorAndOpacity(FSlateColor(FoodInkColor));
			NameText->SetVisibility(Entry.Info.DisplayName.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
		}
		if (IconImage)
		{
			if (Entry.Info.Icon)
			{
				IconImage->SetBrushFromTexture(Entry.Info.Icon, false);
			}
			IconImage->SetColorAndOpacity(FLinearColor::White);
			IconImage->SetVisibility(Entry.Info.Icon ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden);
		}
		return;
	}

	// 卡片描边跟随本次提示的主色，让“新发现”和普通提示在视觉上可区分
	CardBrush.OutlineSettings.Color = FSlateColor(Entry.Accent);
	CardBorder->SetBrush(CardBrush);
	CardBorder->SetBrushColor(FLinearColor(0.04f, 0.045f, 0.05f, 0.94f));

	// “打开背包 B”指引已随背包界面移除，这里始终收起
	SetBagHintVisible(false);

	if (KickerText)
	{
		const FString Kicker = Entry.bDiscovery ? TEXT("新发现！") : FString();
		KickerText->SetText(FText::FromString(Kicker));
		KickerText->SetColorAndOpacity(FSlateColor(Entry.Accent));
		KickerText->SetVisibility(Kicker.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}

	if (NameText)
	{
		NameText->SetText(FText::FromString(Entry.Info.DisplayName));
		NameText->SetVisibility(Entry.Info.DisplayName.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}

	if (DescText)
	{
		DescText->SetText(FText::FromString(Entry.Info.Description));
		DescText->SetVisibility(Entry.Info.Description.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}

	if (RewardText)
	{
		TArray<FString> Parts;
		if (Entry.Info.RewardMoney > 0)
		{
			Parts.Add(FString::Printf(TEXT("金币 +%d"), Entry.Info.RewardMoney));
		}
		if (Entry.Info.RewardReputation > 0)
		{
			Parts.Add(FString::Printf(TEXT("声誉 +%d"), Entry.Info.RewardReputation));
		}
		const FString RewardLine = FString::Join(Parts, TEXT("  ·  "));
		RewardText->SetText(FText::FromString(RewardLine));
		RewardText->SetVisibility(RewardLine.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}

	// 没有图标时收起图标列，避免留下空白占位
	const bool bHasIcon = Entry.Info.Icon != nullptr;
	if (IconBox)
	{
		IconBox->SetVisibility(bHasIcon ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (IconSlot)
	{
		IconSlot->SetPadding(bHasIcon ? FMargin(0.f, 0.f, 14.f, 0.f) : FMargin(0.f));
	}
	if (IconImage && bHasIcon)
	{
		IconImage->SetBrushFromTexture(Entry.Info.Icon, false);
		IconImage->SetColorAndOpacity(FLinearColor::White);
	}
}

void UDiscoveryToastWidget::BuildVisualWidgetBlueprint(const FString& AssetPath)
{
#if WITH_EDITOR
	UWidgetBlueprint* BP = LoadObject<UWidgetBlueprint>(nullptr, *AssetPath);
	if (!BP)
	{
		return;
	}

	BP->Modify();
	UWidgetTree* Tree = BP->WidgetTree;
	if (!Tree)
	{
		Tree = NewObject<UWidgetTree>(BP, TEXT("WidgetTree"));
		BP->WidgetTree = Tree;
	}
	Tree->Modify();
	Tree->RootWidget = nullptr;

	UCanvasPanel* Root = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	Tree->RootWidget = Root;

	UBorder* Card = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("Card"));
	if (UCanvasPanelSlot* CardSlot = Root->AddChildToCanvas(Card))
	{
		CardSlot->SetAnchors(FAnchors(1.f, 0.5f));
		CardSlot->SetAlignment(FVector2D(1.f, 0.5f));
		CardSlot->SetPosition(FVector2D(-HarvestHintRightMargin, 0.f));
		CardSlot->SetAutoSize(true);
	}

	Card->SetPadding(FMargin(18.f, 14.f, 20.f, 14.f));
	Card->SetBrushColor(FLinearColor(0.04f, 0.045f, 0.05f, 0.94f));
	FSlateBrush Brush;
	Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
	Brush.OutlineSettings.CornerRadii = FVector4(10.f, 10.f, 10.f, 10.f);
	Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	Brush.OutlineSettings.Width = 1.5f;
	Brush.OutlineSettings.Color = FSlateColor(FLinearColor(0.95f, 0.78f, 0.35f, 0.9f));
	Card->SetBrush(Brush);

	UHorizontalBox* Row = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Row"));
	Card->SetContent(Row);

	USizeBox* IconBox = Tree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("IconBox"));
	IconBox->SetWidthOverride(64.f);
	IconBox->SetHeightOverride(64.f);
	if (UHorizontalBoxSlot* IconSlot = Row->AddChildToHorizontalBox(IconBox))
	{
		IconSlot->SetPadding(FMargin(0.f, 0.f, 14.f, 0.f));
		IconSlot->SetVerticalAlignment(VAlign_Center);
	}

	UImage* Icon = Tree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Icon"));
	IconBox->AddChild(Icon);

	UVerticalBox* TextColumn = Tree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("TextColumn"));
	if (UHorizontalBoxSlot* TextSlot = Row->AddChildToHorizontalBox(TextColumn))
	{
		TextSlot->SetVerticalAlignment(VAlign_Center);
	}

	auto AddText = [Tree, TextColumn](const TCHAR* Name, const TCHAR* FontStyle, int32 Size, FLinearColor Color)
	{
		UTextBlock* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		Text->SetFont(MakeToastFont(FontStyle, Size));
		Text->SetColorAndOpacity(FSlateColor(Color));
		Text->SetText(FText::GetEmpty());
		TextColumn->AddChildToVerticalBox(Text);
		return Text;
	};

	AddText(TEXT("Kicker"), TEXT("Bold"), 12, FLinearColor(0.95f, 0.78f, 0.35f, 1.f));
	AddText(TEXT("Name"), TEXT("Bold"), 22, FLinearColor(0.96f, 0.96f, 0.96f, 1.f));
	UTextBlock* Desc = AddText(TEXT("Desc"), TEXT("Regular"), 13, FLinearColor(0.72f, 0.74f, 0.78f, 1.f));
	Desc->SetAutoWrapText(true);
	Desc->SetWrapTextAt(380.f);
	AddText(TEXT("Reward"), TEXT("Bold"), 12, FLinearColor(0.55f, 0.9f, 0.55f, 1.f));

	// “打开背包 B”指引行：采摘提示右下角展示 B 键
	UHorizontalBox* BagRow = Tree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("BagRow"));
	UTextBlock* BagHint = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("BagHint"));
	BagHint->SetFont(MakeToastFont(TEXT("Regular"), 12));
	BagHint->SetColorAndOpacity(FSlateColor(FLinearColor(0.78f, 0.80f, 0.83f, 1.f)));
	BagHint->SetText(FText::FromString(TEXT("打开背包")));
	if (UHorizontalBoxSlot* HintSlot = BagRow->AddChildToHorizontalBox(BagHint))
	{
		HintSlot->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
		HintSlot->SetVerticalAlignment(VAlign_Center);
	}

	UBorder* BagKey = Tree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("BagKey"));
	FSlateBrush KeyBrush;
	KeyBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
	KeyBrush.OutlineSettings.CornerRadii = FVector4(4.f, 4.f, 4.f, 4.f);
	KeyBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
	BagKey->SetBrush(KeyBrush);
	BagKey->SetBrushColor(FLinearColor(0.93f, 0.93f, 0.90f, 0.96f));
	BagKey->SetPadding(FMargin(5.f, 1.f));

	UTextBlock* BagKeyText = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("BagKeyText"));
	BagKeyText->SetFont(MakeToastFont(TEXT("Bold"), 11));
	BagKeyText->SetColorAndOpacity(FSlateColor(FLinearColor(0.08f, 0.09f, 0.10f, 1.f)));
	BagKeyText->SetText(FText::FromString(TEXT("B")));
	BagKey->SetContent(BagKeyText);

	if (UHorizontalBoxSlot* KeySlot = BagRow->AddChildToHorizontalBox(BagKey))
	{
		KeySlot->SetVerticalAlignment(VAlign_Center);
	}

	if (UVerticalBoxSlot* BagRowSlot = TextColumn->AddChildToVerticalBox(BagRow))
	{
		BagRowSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 0.f));
		BagRowSlot->SetHorizontalAlignment(HAlign_Right);
	}

	FKismetEditorUtilities::CompileBlueprint(BP);
	BP->GetOutermost()->MarkPackageDirty();
#endif
}

void UDiscoveryToastWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!bShowing || !CardBorder)
	{
		return;
	}

	Elapsed += InDeltaTime;

	if (GetToastStyle(this) == EToastStyle::HarvestRight)
	{
		// 参考视频节奏：快速滑入 → 稳停 3.2 秒 → 向右滑出收回
		float Alpha = 1.f;
		float OffsetX = 0.f;
		float Scale = 1.f;
		if (Elapsed < HarvestSlideInSeconds)
		{
			const float T = FMath::Clamp(Elapsed / HarvestSlideInSeconds, 0.f, 1.f);
			const float Eased = 1.f - FMath::Pow(1.f - T, 3.f);
			OffsetX = (1.f - Eased) * HarvestSlideDistance;
			Alpha = FMath::Clamp(Elapsed / (HarvestSlideInSeconds * 0.6f), 0.f, 1.f);
			Scale = FMath::Lerp(0.96f, 1.f, Eased);
		}
		else if (Elapsed > HarvestHoldSeconds)
		{
			const float T = FMath::Clamp((Elapsed - HarvestHoldSeconds) / HarvestSlideOutSeconds, 0.f, 1.f);
			OffsetX = T * T * HarvestSlideDistance;
			Alpha = 1.f - T;
		}

		CardBorder->SetRenderOpacity(Alpha);
		CardBorder->SetRenderTransform(FWidgetTransform(
			FVector2D(OffsetX, 0.f),
			FVector2D(Scale, Scale),
			FVector2D::ZeroVector,
			0.f));

		if (Elapsed >= HarvestHoldSeconds + HarvestSlideOutSeconds)
		{
			bShowing = false;
			// 采摘提示用完即销毁整张卡，其它堆叠卡自动补位
			if (APlayerController* PC = OwnerController.Get())
			{
				RemoveHarvestHint(PC, this);
			}
			RemoveFromParent();
		}
		return;
	}

	float Alpha = 1.f;
	if (Elapsed < ToastFadeInSeconds)
	{
		Alpha = Elapsed / ToastFadeInSeconds;
	}
	else if (Elapsed > ToastHoldSeconds)
	{
		Alpha = 1.f - (Elapsed - ToastHoldSeconds) / ToastFadeOutSeconds;
	}
	Alpha = FMath::Clamp(Alpha, 0.f, 1.f);

	// 淡入淡出 + 轻微上浮，避免生硬出现
	CardBorder->SetRenderOpacity(Alpha);
	CardBorder->SetRenderTranslation(FVector2D(0.f, (1.f - Alpha) * 18.f));

	if (Elapsed >= ToastHoldSeconds + ToastFadeOutSeconds)
	{
		bShowing = false;
		BeginNext();
	}
}

void UDiscoveryToastWidget::NativeDestruct()
{
	const TWeakObjectPtr<UDiscoveryToastWidget> SelfKey(this);
	const EToastStyle Style = GetToastStyle(this);
	WidgetStyles.Remove(SelfKey);
	if (APlayerController* PC = OwnerController.Get())
	{
		const TWeakObjectPtr<APlayerController> PCKey(PC);
		if (Style == EToastStyle::HarvestRight)
		{
			RemoveHarvestHint(PC, this);
		}
		else
		{
			ActiveToasts.Remove(PCKey);
		}
	}
	Super::NativeDestruct();
}
