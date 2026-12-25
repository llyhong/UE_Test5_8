#include "UI/KitchenFridgeWidget.h"
#include "UI/ModalHudMask.h"
#include "UI/TutorialGuideWidget.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/Layout/SSpacer.h"

namespace
{
	// Only mask the viewport host. Gameplay remains free to change or remove its own widgets.
	struct FHiddenHost
	{
		explicit FHiddenHost(const TSharedRef<SWidget>& InHost)
			: Host(InHost), Previous(InHost->GetVisibility())
		{
			InHost->SetVisibility(EVisibility::Collapsed);
		}

		~FHiddenHost()
		{
			if (auto Widget = Host.Pin()) Widget->SetVisibility(Previous);
		}

		TWeakPtr<SWidget> Host;
		EVisibility Previous;
	};

	// A viewport-wide HUD is shared by local players. The last open fridge restores it.
	TSharedPtr<FHiddenHost> MaskSharedViewport(UGameViewportClient& Viewport)
	{
		static TArray<TWeakPtr<FHiddenHost>> Active;
		Active.RemoveAll([](const auto& Mask) { return !Mask.IsValid(); });
		const auto Marker = SNew(SSpacer);
		Viewport.AddViewportWidgetContent(Marker);
		auto Overlay = Marker->GetParentWidget();
		Viewport.RemoveViewportWidgetContent(Marker);
		if (!Overlay) return nullptr;
		for (const auto& Weak : Active)
			if (auto Mask = Weak.Pin(); Mask && Mask->Host.Pin() == Overlay) return Mask;
		auto Mask = MakeShared<FHiddenHost>(Overlay.ToSharedRef());
		Active.Add(Mask);
		return Mask;
	}
}

struct FFridgeHudMask
{
	TSharedPtr<FHiddenHost> SharedViewport;
	TWeakPtr<SWidget> FridgeHost;
	TArray<TUniquePtr<FHiddenHost>> PlayerHosts;
	TWeakObjectPtr<APlayerController> Viewer;
	TArray<TWeakObjectPtr<UPrimitiveComponent>> WorldLabels;

	~FFridgeHudMask()
	{
		if (auto* PC = Viewer.Get())
			for (const auto& Label : WorldLabels) PC->HiddenPrimitiveComponents.RemoveSingleSwap(Label);
	}
};

void UKitchenFridgeWidget::HideGameplayUI()
{
	HudMask = ModalHud::Hide(*this);
}
TSharedPtr<FFridgeHudMask> ModalHud::Hide(UUserWidget& Page)
{
	auto* PC = Page.GetOwningPlayer();
	auto* Viewport = Page.GetWorld()->GetGameViewport();
	auto SlateWidget = Page.GetCachedWidget();
	if (!PC || !Viewport || !Viewport->GetGameLayerManager() || !SlateWidget) return nullptr;
	auto HudMask = MakeShared<FFridgeHudMask>();
	HudMask->Viewer = PC;
	HudMask->SharedViewport = MaskSharedViewport(*Viewport);
	HudMask->FridgeHost = SlateWidget->GetParentWidget(); // AddToPlayerScreen's canvas
	ModalHud::Update(HudMask);
	for (TObjectIterator<UWidgetComponent> It; It; ++It)
	{
		if (It->GetWorld() != Page.GetWorld() || It->GetWidgetSpace() != EWidgetSpace::World) continue;
		if (!PC->HiddenPrimitiveComponents.Contains(*It))
		{
			PC->HiddenPrimitiveComponents.Add(*It);
			HudMask->WorldLabels.Add(*It);
		}
	}
	return HudMask;
}

void UKitchenFridgeWidget::UpdateGameplayUIMask()
{
	ModalHud::Update(HudMask);
}
void ModalHud::Update(const TSharedPtr<FFridgeHudMask>& HudMask)
{
	// New order notifications and the screen-space component layer may be attached mid-session.
	auto Host = HudMask ? HudMask->FridgeHost.Pin() : nullptr;
	auto PlayerLayer = Host ? Host->GetParentWidget() : nullptr;
	if (!PlayerLayer) return;

	// 每日任务清单挂 EWidgetZOrder::TaskList，任何界面打开时都要留在最上面；
	// 折叠其它视口层时跳过清单所在的层，否则菜谱册 / 冰箱界面会把它一起隐藏。
	TSharedPtr<SWidget> GuideSlate;
	for (TObjectIterator<UTutorialGuideWidget> It; It; ++It)
	{
		if (IsValid(*It) && It->IsInViewport())
		{
			GuideSlate = It->GetCachedWidget();
			break;
		}
	}
	const TSharedPtr<SWidget> GuideHost = GuideSlate.IsValid() ? GuideSlate->GetParentWidget() : nullptr;

	auto* Children = PlayerLayer->GetChildren();
	for (int32 I = 0; I < Children->Num(); ++I)
	{
		auto Child = Children->GetChildAt(I);
		if (Child == Host) continue;
		if (GuideSlate.IsValid() && (&Child.Get() == GuideSlate.Get()
			|| (GuideHost.IsValid() && &Child.Get() == GuideHost.Get()))) continue;
		if (Child->GetVisibility().IsVisible())
			HudMask->PlayerHosts.Add(MakeUnique<FHiddenHost>(Child));
	}
}
