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

	/** 每日任务清单的 Slate 控件：折叠 HUD 时必须跳过，保证它永远在最上面 */
	TSharedPtr<SWidget> FindGuideSlate()
	{
		for (TObjectIterator<UTutorialGuideWidget> It; It; ++It)
		{
			if (IsValid(*It) && It->IsInViewport())
			{
				return It->GetCachedWidget();
			}
		}
		return nullptr;
	}

	/** AddToViewport 会为控件包一层 SConstraintCanvas 后挂到视口层，折叠时要跳过的是这一层 */
	bool IsGuideViewportChild(const TSharedRef<SWidget>& Child, const TSharedPtr<SWidget>& GuideSlate,
		const TSharedPtr<SWidget>& GuideHost)
	{
		if (GuideSlate.IsValid() && &Child.Get() == GuideSlate.Get()) return true;
		return GuideHost.IsValid() && &Child.Get() == GuideHost.Get();
	}

	/** 取 AddToViewport 所在的 Viewport 层 SOverlay */
	TSharedPtr<SWidget> GetViewportOverlay(UGameViewportClient& Viewport)
	{
		const auto Marker = SNew(SSpacer);
		Viewport.AddViewportWidgetContent(Marker);
		auto Overlay = Marker->GetParentWidget();
		Viewport.RemoveViewportWidgetContent(Marker);
		return Overlay;
	}
}

struct FFridgeHudMask
{
	TArray<TSharedPtr<FHiddenHost>> ViewportHosts;
	TWeakPtr<SWidget> ViewportOverlay;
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

namespace
{
	// A viewport-wide HUD is shared by local players. Collapse each AddToViewport child
	// individually so the daily task checklist (AddToViewport(TaskList)) stays visible.
	void MaskSharedViewport(UGameViewportClient& Viewport, const TSharedPtr<SWidget>& GuideSlate, FFridgeHudMask& HudMask)
	{
		static TArray<TWeakPtr<FHiddenHost>> Active;
		Active.RemoveAll([](const auto& Mask) { return !Mask.IsValid(); });
		auto Overlay = GetViewportOverlay(Viewport);
		if (!Overlay) return;

		HudMask.ViewportOverlay = Overlay;
		const TSharedPtr<SWidget> GuideHost = GuideSlate.IsValid() ? GuideSlate->GetParentWidget() : nullptr;
		auto* Children = Overlay->GetChildren();
		for (int32 I = 0; I < Children->Num(); ++I)
		{
			auto Child = Children->GetChildAt(I);
			if (IsGuideViewportChild(Child, GuideSlate, GuideHost)) continue;
			TSharedPtr<FHiddenHost> Mask;
			for (const auto& Weak : Active)
				if (auto Existing = Weak.Pin(); Existing && Existing->Host.Pin() == Child) { Mask = Existing; break; }
			if (!Mask)
			{
				Mask = MakeShared<FHiddenHost>(Child);
				Active.Add(Mask);
			}
			HudMask.ViewportHosts.Add(Mask);
		}
	}
}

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
	MaskSharedViewport(*Viewport, FindGuideSlate(), *HudMask);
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

	// 每日任务清单独立挂 EWidgetZOrder::TaskList，任何界面打开时都要留在最上面；
	// 折叠视口层 / 玩家层时都跳过清单所在的控件，否则菜谱册 / 冰箱界面会把它一起隐藏。
	const TSharedPtr<SWidget> GuideSlate = FindGuideSlate();

	if (auto ViewportLayer = HudMask->ViewportOverlay.Pin())
	{
		const TSharedPtr<SWidget> GuideHost = GuideSlate.IsValid() ? GuideSlate->GetParentWidget() : nullptr;
		auto* ViewportChildren = ViewportLayer->GetChildren();
		for (int32 I = 0; I < ViewportChildren->Num(); ++I)
		{
			auto Child = ViewportChildren->GetChildAt(I);
			if (IsGuideViewportChild(Child, GuideSlate, GuideHost)) continue;
			if (!Child->GetVisibility().IsVisible()) continue;
			bool bMasked = false;
			for (const auto& Existing : HudMask->ViewportHosts)
			{
				if (auto ExistingHost = Existing ? Existing->Host.Pin() : nullptr;
					ExistingHost.IsValid() && ExistingHost.Get() == &Child.Get())
				{
					bMasked = true;
					break;
				}
			}
			if (!bMasked) HudMask->ViewportHosts.Add(MakeShared<FHiddenHost>(Child));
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
