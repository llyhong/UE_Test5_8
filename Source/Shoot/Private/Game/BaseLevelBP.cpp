// Fill out your copyright notice in the Description page of Project Settings.


#include "Game/BaseLevelBP.h"
#include "Game/ShopGrowth.h"
#include "UI/ShopGrowthWidget.h"
#include "UI/ShopGrowthSign.h"
#include "Components/WidgetComponent.h"
#include "Machine/GateCounter.h"
#include "Machine/ResearchStove.h"
#include "UI/RecipeBookWidget.h"
#include "UI/FieldCatalogWidget.h"
#include "Camera/CameraActor.h"
#include "Components/TextBlock.h"
#include "MySaveGame.h"
#include "Game/TutorialTaskManager.h"

#include "Game/BaseGameInstance.h"
#include "NPC/GuestManager.h"
#include "NPC/ChairSeat.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Blueprint/UserWidget.h"
#include "UI/OrderWidget.h"
#include "UI/HUDWidget.h"
#include "UI/OrderFeedbackWidget.h"
#include "Camera/OrderKickCameraModifier.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "NPC/GuestCharacter.h"
#include "UI/DiscoveryToastWidget.h"
#include "UI/SeasonDailyCardWidget.h"
#include "UI/PhotoStoryWidget.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/PlayerMenuWidget.h"
#include "ShootCharacter.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"
#include "Containers/Ticker.h"
#include "Blueprint/WidgetTree.h"
#include "Game/BusinessTime.h"
#include "Game/BusinessSimulation.h"
#include "Engine/DirectionalLight.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Item/Plant.h"
#include "UObject/ConstructorHelpers.h"
#include "Machine/Dishwasher.h"

// Sets default values
ABaseLevelBP::ABaseLevelBP()
{
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;
	static ConstructorHelpers::FObjectFinderOptional<UDataTable> Tips(TEXT("/Game/_Demo/Data/Tutorial/DT_KitchenTips.DT_KitchenTips"));
	KitchenTipTable = Tips.Get();

	// HUD 类回退默认值：若关卡实例未显式配置 HUDWidgetClass，则使用项目内置的 WBP_HUD，
	// 避免“启动后 HUD 不显示”。关卡蓝图中若显式指定了其它 HUD 类，会覆盖此默认值。
	static ConstructorHelpers::FClassFinder<UHUDWidget> HUDClassFinder(
		TEXT("/Game/_Demo/Blueprints/UI_2D/WBP_HUD.WBP_HUD_C"));
	if (HUDClassFinder.Succeeded())
	{
		HUDWidgetClass = HUDClassFinder.Class;
	}
}

// Called when the game starts or when spawned
void ABaseLevelBP::BeginPlay()
{
    Cast<UBaseGameInstance>(GetGameInstance())->curLevelBP = this;
	Super::BeginPlay();
	// 调试：命令行带 -AutoUIShot 时自动开合统一界面并截图（不依赖角色，关卡蓝图一定存在）
	if (FString(FCommandLine::Get()).Contains(TEXT("AutoUIShot")))
	{
		// 选角界面挂在 ZOrder 200，会盖住统一界面，截图模式下直接关掉选角流程
		if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
		{
			GI->bEnableCharacterSelect = false;
			UE_LOG(LogTemp, Log, TEXT("[AutoUIShot] 已关闭选角流程"));
			ScheduleAutoUIShots();
		}
		else
		{
			ScheduleAutoUIShots();
		}
	}
	if (ShopGrowth::IsKitchen(this))
	{
		GetWorldTimerManager().SetTimer(GrowthRefreshTimer, this, &ABaseLevelBP::RefreshShopGrowth, 0.25f, true);
		if (!FString(FCommandLine::Get()).Contains(TEXT("AutoUIShot")) && !IsRunningDedicatedServer())
		{
			const auto* Tutorial = Cast<ATutorialTaskManager>(UGameplayStatics::GetActorOfClass(this, ATutorialTaskManager::StaticClass()));
			// Closing progress and the daily card also check whether StoryTimer is active.
			if (Tutorial && Tutorial->bEnableStory)
			{
				GetWorldTimerManager().SetTimer(StoryTimer, this, &ABaseLevelBP::CheckPhotoStory, .2f, true, .5f);
				if (auto* PC = UGameplayStatics::GetPlayerController(this, 0))
				{
					EnableInput(PC);
					InputComponent->BindKey(EKeys::K, IE_Pressed, this, &ABaseLevelBP::OpenPhotoAlbum);
				}
			}
#if WITH_EDITOR
			if (FParse::Param(FCommandLine::Get(), TEXT("PhotoStoryPreview")) && !GIsEditor)
			{
				FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,
					[this, Step = 0, GuideStep = 0, bCapture = true, CapturedWidget = TWeakObjectPtr<UPhotoStoryWidget>()](float) mutable
				{
					auto* GI = Cast<UBaseGameInstance>(GetGameInstance());
					if (!GI || !GI->bUseTemporaryKitchenProgress || !GI->curSaveGameData) return false;
					auto& Progress = GI->curSaveGameData->PhotoStory;
					const bool bStoryActive = GetWorldTimerManager().IsTimerActive(StoryTimer);
					if (++Step > (bStoryActive ? 170 : 10) || Progress.Next == EPhotoScene::Complete)
					{
						UE_LOG(LogTemp, Display, TEXT("[PhotoStoryPreview] Final scene %d, paused %d"), int32(Progress.Next), GetWorld()->IsPaused());
						FPlatformMisc::RequestExit(false);
						return false;
					}
					if (GI->CharacterSelectWidget)
					{
						const auto Roles = GI->GetSelectableRoleIDs();
						if (Roles.Num()) GI->ConfirmRoleSelection(Roles[0]);
					}
					else if (!bStoryActive)
					{
						if (Step == 9)
							FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Screenshots/StoryDisabled.png"), true, false);
					}
					else if (StoryWidget && StoryWidget->IsInViewport())
					{
						if (CapturedWidget.Get() != StoryWidget)
						{
							CapturedWidget = StoryWidget;
							bCapture = true;
						}
						if (bCapture)
						{
							FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Screenshots") /
								FString::Printf(TEXT("Story_%02d_%03d.png"), int32(Progress.Next), Step), true, false);
						}
						else
						{
							auto Key = [](FKey K)
							{
								FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0));
							};
							if (FParse::Param(FCommandLine::Get(), TEXT("SkipStoryShots"))
								&& (Progress.Next != EPhotoScene::Home || Step >= 9))
							{
								Key(Progress.Next == EPhotoScene::Li ? EKeys::Gamepad_FaceButton_Top : EKeys::F);
							}
							else
							{
								if (Progress.Next == EPhotoScene::Meat || Progress.Next == EPhotoScene::Egg) Key(EKeys::Right);
								Key(EKeys::Enter);
							}
						}
						bCapture = !bCapture;
					}
					else if (Progress.Next == EPhotoScene::Yang && GuideStep < 19 && GI->businessSimulation
						&& GI->businessSimulation->TimeSystem && FParse::Param(FCommandLine::Get(), TEXT("GuideShots")))
					{
						auto* Time = GI->businessSimulation->TimeSystem.Get();
						if (GuideStep == 8)
						{
							for (TActorIterator<AGuestManager> It(GetWorld()); It; ++It)
								if (It->IsShowingBusinessSign()) return true;
						}
						++GuideStep;
						if (GuideStep == 4) ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::ViewDailyMenu, -1);
						if (GuideStep == 7) Time->OpenBusiness();
						if (GuideStep == 11) ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::AcceptOrder, -1);
						if (GuideStep == 15) Time->Day = 2; // Preview only: no real checkout or settlement.
						if (GuideStep == 3 || GuideStep == 6 || GuideStep == 8 || GuideStep == 14 || GuideStep == 19)
							FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Screenshots") /
								FString::Printf(TEXT("Guide_%02d.png"), GuideStep), true, false);
					}
					else if (!Progress.IsReady())
					{
						Progress.RecordClosing(Progress.LastStoryDay + 1, 3, true, true);
					}
					return true;
				}), .35f);
			}
#endif
		}
	}

	// 自动创建订单系统：若关卡蓝图尚未调用 InitOrderSystem（orderSystem 仍为空），
	// 则按本关卡的 LevelID 选择订单配置自动创建并启动，避免客人/上菜时因订单系统未就绪而失败。
	if (!orderSystem)
	{
		// 优先按 LevelID 取专属配置，找不到再回退到 DefaultOrderConfig
		ULevelOrderCfg* Cfg = DefaultOrderConfig;
		if (const TObjectPtr<ULevelOrderCfg>* Found = LevelOrderConfigs.Find(LevelID))
		{
			Cfg = *Found;
		}

		if (Cfg)
		{
			InitOrderSystem(Cfg);
			UE_LOG(LogTemp, Log, TEXT("[BaseLevelBP] 已自动创建订单系统（LevelID=%d）"), LevelID);
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("[BaseLevelBP] 自动创建订单系统失败：订单配置为空（LevelID=%d），请检查 LevelOrderConfigs / DefaultOrderConfig 或手动调用 InitOrderSystem"), LevelID);
		}
	}

	// 自动创建盘子系统：若关卡蓝图尚未调用 InitPlateSystem（PlateSystem 仍为空），
	// 则用 DefaultPlateCount 自动创建，并按场景里洗碗机配置的 TotalPlates 补满可用碟子。
	// 否则烹饪机在 SpawnCookedActor 里找不到盘子系统，会判定"没有空闲碟子"而永远不出成品。
	if (!PlateSystem)
	{
		InitPlateSystem(DefaultPlateCount, PlateSpawnTime);
		UE_LOG(LogTemp, Log, TEXT("[BaseLevelBP] 已自动创建盘子系统（默认 %d 个碟子）"), DefaultPlateCount);
	}
	else
	{
		// 已由蓝图创建：仍要应用洗碗机配置（蓝图里的 InitPlateSystem 可能先于洗碗机 BeginPlay 执行）
		ApplyDishwasherPlateConfig();
	}

	// 与空碟玩法总开关对接：不收空碟（bUseDirtyPlateFlow=false）时碟子无限，无需回收环节；
	// 收空碟（true）时恢复有限（数量由 TotalCount 决定，仍需玩家回收）
	if (PlateSystem)
	{
		if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
		{
			PlateSystem->SetInfinite(!GI->bUseDirtyPlateFlow);
		}
	}

	// 创建订单 UI（与订单系统同生命周期）：立即绑定，无需轮询
	if (orderSystem && OrderWidgetClass)
	{
		// CreateWidget 的 OwningObject 仅接受具体支持类型（APlayerController / UWorld 等），不能用 UObject* 或混合类型的三元
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0))
		{
			OrderWidget = CreateWidget<UOrderWidget>(PC, OrderWidgetClass);
		}
		else
		{
			OrderWidget = CreateWidget<UOrderWidget>(GetWorld(), OrderWidgetClass);
		}
		if (OrderWidget)
		{
			OrderWidget->AddToViewport(static_cast<int32>(EWidgetZOrder::Order));
			OrderWidget->BindOrderSystem(orderSystem);
			if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
			{
				OrderWidget->BindEconomy(GI->economySystem);
			}
		}
	}

	// 绑定客人管理器的“打烊收尾完成”事件：
	// 已点菜客人全部处理完（玩家上完菜 / 客人等待超时离场）后才真正打烊、结束这一天。
	{
		TArray<AActor*> GuestManagers;
		UGameplayStatics::GetAllActorsOfClass(GetWorld(), AGuestManager::StaticClass(), GuestManagers);
		for (AActor* Actor : GuestManagers)
		{
			if (AGuestManager* GM = Cast<AGuestManager>(Actor))
			{
				GM->OnClosingFinished.AddDynamic(this, &ABaseLevelBP::HandleClosingFinished);
			}
		}
	}

// 关卡目标：先解析本关通过条件并订阅经济变化，确保 HUD 绑定（BindLevel）触发首次 RefreshHUD 时目标数据已就绪
if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
{
	ResolveLevelGoal();
	if (GI->economySystem)
	{
		GI->economySystem->OnMoneyChanged.AddDynamic(this, &ABaseLevelBP::OnEconomyMoneyChanged);
		GI->economySystem->OnReputationChanged.AddDynamic(this, &ABaseLevelBP::OnEconomyReputationChanged);
	}
	// 启动时也检查一次（例如存档已满足目标）
	CheckLevelGoal();
}

// 创建常驻 HUD（显示声誉/金钱/时钟），绑定经济系统自动刷新（与关卡同生命周期）
if (HUDWidgetClass)
{
		// CreateWidget 的 OwningObject 仅接受具体支持类型（APlayerController / UWorld 等），故分支创建
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(GetWorld(), 0))
		{
			HUDWidget = CreateWidget<UHUDWidget>(PC, HUDWidgetClass);
		}
		else
		{
			HUDWidget = CreateWidget<UHUDWidget>(GetWorld(), HUDWidgetClass);
		}
		if (HUDWidget)
		{
			// 先加入视口，确保控件 Construct（子控件实例化）完成，
			// 否则下方 BindEconomy/BindLevel 触发的首次 RefreshHUD 会因控件尚未就绪而丢数据。
			HUDWidget->AddToViewport(static_cast<int32>(EWidgetZOrder::HUD));
			if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
			{
				HUDWidget->BindEconomy(GI->economySystem);
			}
			// 绑定本关卡，使 HUD 自动刷新关卡目标 UI（描述/进度/明细/达成）
			HUDWidget->BindLevel(this);
		}
		else
		{
			// 类已配置但创建失败：通常是该蓝图（如 WBP_HUD）存在编译错误，需在编辑器里重新编译
			UE_LOG(LogTemp, Error,
				TEXT("[BaseLevelBP] HUD 创建失败：HUDWidgetClass=%s 可能未编译或存在蓝图错误，请在编辑器重新编译该 HUD 蓝图。"),
				*HUDWidgetClass->GetPathName());
		}
}
else
{
		UE_LOG(LogTemp, Error,
			TEXT("[BaseLevelBP] HUDWidgetClass 为空，HUD 未创建。请在关卡 BaseLevelBP 实例的 \"UI|HUD\" 分类下指定 HUD 类（如 WBP_HUD）。"));
}

	// 订单结算即时反馈层（飘字 / 金币飞行 / 音效 / 相机轻推）：按本地玩家各一份，分屏不串屏
	OrderFeedbackWidgets.Reset();
	if (UWorld* World = GetWorld())
	{
		const int32 NumLocalPlayers = UGameplayStatics::GetNumLocalPlayerControllers(World);
		for (int32 Index = 0; Index < NumLocalPlayers; ++Index)
		{
			APlayerController* PC = UGameplayStatics::GetPlayerController(World, Index);
			if (!PC)
			{
				continue;
			}
			UOrderFeedbackWidget* Feedback = CreateWidget<UOrderFeedbackWidget>(PC, UOrderFeedbackWidget::StaticClass());
			if (!Feedback)
			{
				continue;
			}
			if (Index == 0 && HUDWidget)
			{
				Feedback->SetTargetHud(HUDWidget);
			}
			Feedback->AddToPlayerScreen(35);
			OrderFeedbackWidgets.Add(Feedback);
		}
	}

	// Show daily settlement to local players.
	if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
	{
		if (USeasonSystem* Season = GI->seasonSystem)
		{
			Season->OnDailyGrade.RemoveDynamic(this, &ABaseLevelBP::HandleSeasonDailyGrade);
			Season->OnDailyGrade.AddDynamic(this, &ABaseLevelBP::HandleSeasonDailyGrade);
		}
	}

	// 启动时钟刷新：每秒把当前时间与营业状态推给 HUD（白天/傍晚/打烊一目了然）
	if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
	{
		// 若关卡指定了 BusinessSimulation 蓝图子类，则确保 GameInstance 使用的是该类的实例。
		// 仅在类不匹配时重建（避免每次进关都重置）；重建后从存档恢复日期 / 员工名册。
		if (GI->businessSimulation && BusinessSimulationClass && !GI->businessSimulation->IsA(BusinessSimulationClass))
		{
			// 旧实例的时钟是独立的 FTickableGameObject，不退役会和新时钟各自推进一天，
			// 日结算 / 开门打烊都会双份触发（玩家看到约 2 倍速的一天）。
			if (UBusinessSimulation* OldSim = GI->businessSimulation)
			{
				OldSim->Shutdown();
			}

			UBusinessSimulation* NewSim = NewObject<UBusinessSimulation>(GI, BusinessSimulationClass.Get());
			if (GI->economySystem)
			{
				NewSim->Init(GI->economySystem);
			}
			// 替换实例后必须补挂赛季系统：Load 里的 RecomputeStars 会读它取星级阈值，
			// 漏挂会退回旧的声誉阈值，日结算也不再上报赛季
			if (GI->seasonSystem)
			{
				NewSim->SeasonSystem = GI->seasonSystem;
			}
			NewSim->Load();
			// Load 在无存档数据时会提前返回，星级会停留在新实例的默认值，这里显式重算一次
			NewSim->RefreshStars();
			GI->businessSimulation = NewSim;
		}

		if (GI->businessSimulation && GI->businessSimulation->TimeSystem)
		{
			UTimeSystem* TS = GI->businessSimulation->TimeSystem;
			// 诊断：确认实际生效的 TimeSystem 类与开关状态（排查“一进游戏就营业”）
			UE_LOG(LogTemp, Log,
				TEXT("[BaseLevelBP] 生效 TimeSystem=%s | bAutoOpenBusiness=%d | OpenHour=%.1f CloseHour=%.1f | DayStart=%.1f DayEnd=%.1f | DayProgress=%.3f | 当前小时=%.2f | bIsBusinessOpen=%d | BusinessSim=%s"),
				*TS->GetClass()->GetName(), TS->bAutoOpenBusiness,
				TS->OpenHour, TS->CloseHour, TS->DayStartHour, TS->DayEndHour,
				TS->DayProgress, TS->GetCurrentHour(), TS->bIsBusinessOpen,
				*GI->businessSimulation->GetClass()->GetName());
			RefreshKitchenPlateFlow(*TS);
			GetWorld()->GetTimerManager().SetTimer(ClockTimerHandle, this, &ABaseLevelBP::RefreshClock, 1.f, true);

			// 自动绑定太阳：若 TimeSystem 未指定 SunLight，则按标签"Sun"优先、否则首个 DirectionalLight 绑定，并立即应用一次
			if (TS->bDriveSun && !TS->StylizedSkyActor && TS->SunLight == nullptr)
			{
				ADirectionalLight* FoundSun = nullptr;
				for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
				{
					if (It->ActorHasTag(FName("Sun")))
					{
						FoundSun = *It;
						break;
					}
				}
				if (!FoundSun)
				{
					for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
					{
						FoundSun = *It;
						break;
					}
				}
				TS->SunLight = FoundSun;
			}
			TS->UpdateSun();
		}
	}
}

void ABaseLevelBP::ScheduleAutoUIShots()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[AutoUIShot] 调度开始（World paused=%d）"), World->IsPaused() ? 1 : 0);

	auto Shot = [](const TCHAR* Name)
	{
		const FString Dir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Screenshots"));
		IFileManager::Get().MakeDirectory(*Dir, true);
		FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir, FString(Name)), true, false);
		UE_LOG(LogTemp, Log, TEXT("[AutoUIShot] %s"), Name);
	};

	auto OpenMenu = [this](int32 Tab)
	{
		for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (APlayerController* PC = It->Get(); PC && PC->IsLocalController())
			{
				UPlayerMenuWidget::ToggleForPlayer(PC, Cast<AShootCharacter>(PC->GetPawn()), Tab);
				break;
			}
		}
	};

	auto CloseMenu = [this]()
	{
		for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (APlayerController* PC = It->Get(); PC && PC->IsLocalController())
			{
				UPlayerMenuWidget::CloseForPlayer(PC);
				break;
			}
		}
	};

	// 关卡开始可能处于暂停 / 等待状态，Game 计时器不会推进，这里用真实时间的 Core Ticker
	TWeakObjectPtr<ABaseLevelBP> WeakThis(this);
	TSharedPtr<float> Elapsed = MakeShared<float>(0.f);
	TSharedPtr<int32> Step = MakeShared<int32>(0);
	TSharedPtr<bool> bSelectSkipped = MakeShared<bool>(false);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
		[WeakThis, Elapsed, Step, bSelectSkipped, Shot, OpenMenu, CloseMenu](float Delta) -> bool
	{
		if (!WeakThis.IsValid())
		{
			return false;
		}
		*Elapsed += Delta;

		// 兜底：万一选角界面还是弹出来了，直接按第一个可选角色确认掉
		if (!*bSelectSkipped && *Elapsed >= 2.f)
		{
			*bSelectSkipped = true;
			if (ABaseLevelBP* Self = WeakThis.Get())
			{
				if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(Self->GetGameInstance()))
				{
					if (GI->CharacterSelectWidget)
					{
						const TArray<int32> IDs = GI->GetSelectableRoleIDs();
						GI->ConfirmRoleSelection(IDs.Num() > 0 ? IDs[0] : GI->SelectedRoleID);
						UE_LOG(LogTemp, Log, TEXT("[AutoUIShot] 兜底确认选角"));
					}
				}
			}
		}

		if (FParse::Param(FCommandLine::Get(),TEXT("GateMenuShot")))
		{
			auto* PC = WeakThis->GetWorld()->GetFirstPlayerController();
			auto* Cook = PC ? Cast<AShootCharacter>(PC->GetPawn()) : nullptr;
			TActorIterator<AGateCounter> Gate(WeakThis->GetWorld());
			if (!Cook || !Gate || *Elapsed < 4.f + *Step) return *Elapsed < 30.f;
			auto* Clock = WeakThis->GetGameInstance<UBaseGameInstance>()->businessSimulation->TimeSystem.Get();
			auto Click = [PC](const TCHAR* Name)
			{
				for (TObjectIterator<UGateMenuWidget> It; It; ++It)
				{
					if (It->GetOwningPlayer() != PC || !It->IsInViewport()) continue;
					UButton* Match = nullptr;
					auto Find = [&](UWidget* W) {
						auto* B = Cast<UButton>(W);
						const auto* T = B ? Cast<UTextBlock>(B->GetContent()) : nullptr;
						if (T && B->GetIsEnabled() && T->GetText().ToString() == Name) Match = B;
					};
					It->WidgetTree->ForEachWidgetAndDescendants(Find);
					if (Match) Match->OnClicked.Broadcast();
					return;
				}
			};
			switch ((*Step)++)
			{
			case 0:
				Clock->Day = 4;
				WeakThis->orderSystem->RebuildOrderPool();
				Cook->SetActorLocation(Gate->GetActorLocation()+FVector(0,0,90));
				break;
			case 1: Cook->AIPartnerDoInteract(); break;
			case 2: Click(TEXT("下架")); break;
			case 3: Shot(TEXT("Gate_Menu.png")); break;
			case 4: Click(TEXT("上架")); break;
			case 5: Click(TEXT("营业")); break;
			case 6: Cook->AIPartnerDoInteract(); break;
			case 7: Shot(TEXT("Gate_Trading.png")); break;
			case 8: Click(TEXT("打烊")); break;
			default: PC->ConsoleCommand(TEXT("quit")); return false;
			}
			return true;
		}
		if (FParse::Param(FCommandLine::Get(),TEXT("ResearchUIShot")) && *Step >= 5)
		{
			auto* PC = WeakThis->GetWorld()->GetFirstPlayerController();
			auto* Cook = PC ? Cast<AShootCharacter>(PC->GetPawn()) : nullptr;
			if (!Cook) return false;
			if (*Step == 5 && *Elapsed >= 9.f) { ++*Step; OpenMenu(static_cast<int32>(EPlayerMenuTab::Ingredients)); }
			else if (*Step == 6 && *Elapsed >= 10.f) { ++*Step; Shot(TEXT("Menu_Ingredients.png")); }
			else if (*Step == 7 && *Elapsed >= 11.f) { ++*Step; OpenMenu(static_cast<int32>(EPlayerMenuTab::Recipes)); }
			else if (*Step == 8 && *Elapsed >= 12.f) { ++*Step; Shot(TEXT("Menu_Recipes.png")); }
			else if (*Step == 9 && *Elapsed >= 13.f)
			{
				++*Step;
				CloseMenu();
				AResearchStove* Journal = nullptr;
				for (TActorIterator<AResearchStove> It(Cook->GetWorld()); It; ++It)
				{
					if (It->IsJournal()) { Journal = *It; break; }
					if (!Journal && !It->IsJournalOnly()) Journal = *It; // 无 Tag 回退：食谱册已并入研究炉
				}
				if (Journal)
				{
					Cook->SetActorLocation(Journal->GetActorLocation()+FVector(0,-78,95),false,nullptr,ETeleportType::TeleportPhysics);
					Cook->SetOverlappingResearchStove(Journal);
					Journal->OpenStation(Cook);
				}
			}
			else if (*Step == 10 && *Elapsed >= 17.f) { ++*Step; Shot(TEXT("Research_Station.png")); }
			else if (FParse::Param(FCommandLine::Get(),TEXT("CartResultShot")) && *Step >= 11)
			{
				const bool bSuccessShot = FParse::Param(FCommandLine::Get(), TEXT("CartSuccessShot"));
				auto Click = [PC](const FString& Text)
				{
					for (TObjectIterator<URecipeBookWidget> It; It; ++It)
						if (It->GetOwningPlayer() == PC && It->IsInViewport())
						{
							UButton* Found=nullptr;
							It->WidgetTree->ForEachWidget([&](UWidget* W){
								auto* B=Cast<UButton>(W);
								const auto* L=B ? Cast<UTextBlock>(B->GetContent()) : nullptr;
								if (B && ((L && L->GetText().ToString()==Text) || B->GetToolTipText().ToString()==Text)) Found=B;
							});
							if (Found) Found->OnClicked.Broadcast();
							return;
						}
				};
				if (*Step == 11 && *Elapsed>=18.f)
				{
					++*Step;
					URecipeBookWidget::ToggleForPlayer(PC);
					for (TActorIterator<AResearchStove> It(Cook->GetWorld()); It; ++It)
						if (It->ActorHasTag(TEXT("ForestTrial")))
						{
							Cook->SetOverlappingResearchStove(*It);
							It->StoredItemIDs={10};
							URecipeBookWidget::OpenAtStove(PC);
							break;
						}
				}
				else if (*Step==12 && *Elapsed>=19.f) { ++*Step; Shot(TEXT("Cart_Grill.png")); }
				else if (*Step==13 && *Elapsed>=20.f) { ++*Step; if (!bSuccessShot) Click(TEXT("⇄   烧烤炉 · 烤")); }
				else if (*Step==14 && *Elapsed>=21.f) { ++*Step; Shot(TEXT("Cart_Soup.png")); }
				else if (*Step==15 && *Elapsed>=22.f) { ++*Step; if (!bSuccessShot) Click(TEXT("⇄   煮锅 · 煮")); }
				else if (*Step==16 && *Elapsed>=23.f) { ++*Step; Shot(TEXT("Cart_Pan.png")); }
				else if (*Step==17 && *Elapsed>=24.f) { ++*Step; Click(TEXT("开始烹饪")); }
				else if (*Step==18 && *Elapsed>=25.8f) { ++*Step; Shot(TEXT("Cart_Cooking.png")); }
				else if (*Step==19 && *Elapsed>=28.3f) { ++*Step; Shot(TEXT("Cart_Result.png")); }
				else if (*Step==20 && *Elapsed>=31.f) { ++*Step; Shot(TEXT("Cart_ResultHeld.png")); }
				else if (*Step==21 && *Elapsed>=32.f) { ++*Step; Click(TEXT("返回")); }
				else if (*Step==22 && *Elapsed>=33.f) { ++*Step; Shot(TEXT("Cart_ResultDismissed.png")); }
				else if (*Step==23 && *Elapsed>=34.f) { PC->ConsoleCommand(TEXT("quit")); return false; }
			}
			else if (*Step == 11 && *Elapsed >= 20.f)
			{
				URecipeBookWidget::ToggleForPlayer(PC);
				PC->ConsoleCommand(TEXT("quit"));
				return false;
			}
			return true;
		}

		if (*Step == 0 && *Elapsed >= 3.f)
		{
			*Step = 1;
			// 诊断：界面未打开时，成长簿各背景层必须都是 Collapsed(1)
			if (ABaseLevelBP* Self = WeakThis.Get())
			{
				if (APlayerController* PC = Self->GetWorld()->GetFirstPlayerController())
				{
					if (UShopGrowthWidget* Book = UShopGrowthWidget::FindForPlayer(PC))
					{
						auto Vis = [](UWidget* W) { return W ? static_cast<int32>(W->GetVisibility()) : -1; };
						UWidgetTree* Tree = Book->WidgetTree;
						UE_LOG(LogTemp, Log, TEXT("[AutoUIShot] Growth widget=%d Blur=%d Shadow=%d Backdrop=%d"),
							static_cast<int32>(Book->GetVisibility()),
							Vis(Tree ? Tree->FindWidget(TEXT("GrowthBackdropBlur")) : nullptr),
							Vis(Tree ? Tree->FindWidget(TEXT("GrowthPanelShadow")) : nullptr),
							-1);
					}
					else
					{
						UE_LOG(LogTemp, Log, TEXT("[AutoUIShot] 未找到成长簿控件"));
					}
				}
			}
			Shot(TEXT("Menu_Closed.png"));
		}
		else if (*Step == 1 && *Elapsed >= 4.f)
		{
			*Step = 2;
			OpenMenu(static_cast<int32>(EPlayerMenuTab::Shop));
		}
		else if (*Step == 2 && *Elapsed >= 5.5f)
		{
			*Step = 3;
			Shot(TEXT("Menu_Shop.png"));
		}
		else if (*Step == 3 && *Elapsed >= 6.5f)
		{
			*Step = 4;
			OpenMenu(static_cast<int32>(EPlayerMenuTab::Growth));
		}
		else if (*Step == 4 && *Elapsed >= 8.f)
		{
			*Step = 5;
			Shot(TEXT("Menu_Growth.png"));
		}
		else if (*Step == 5 && *Elapsed >= 9.f)
		{
			*Step = 6;
			CloseMenu();
		}
		else if (*Step == 6 && *Elapsed >= 10.f)
		{
			*Step = 7;
			Shot(TEXT("Menu_ClosedAfter.png"));
		}
		else if (*Step == 7 && *Elapsed >= 10.5f)
		{
			*Step = 8;
			// 验证植被名牌：把本地玩家挪到最近一株植被旁边并转向它
			if (ABaseLevelBP* Self = WeakThis.Get())
			{
				UWorld* World = Self->GetWorld();
				TArray<AActor*> Plants;
				UGameplayStatics::GetAllActorsOfClass(World, APlant::StaticClass(), Plants);
				APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
				APawn* Pawn = PC ? PC->GetPawn() : nullptr;
				APlant* Best = nullptr;
				float BestDist = TNumericLimits<float>::Max();
				for (AActor* Actor : Plants)
				{
					APlant* Plant = Cast<APlant>(Actor);
					if (!IsValid(Plant) || !Pawn)
					{
						continue;
					}
					// 优先挑能解析出果实物品名的植株（这样名牌能显示中文名，验证才有效）
					if (Plant->GetFruitItemID() < 0)
					{
						continue;
					}
					const float Dist = FVector::DistSquared(Plant->GetActorLocation(), Pawn->GetActorLocation());
					if (Dist < BestDist)
					{
						BestDist = Dist;
						Best = Plant;
					}
				}
				UE_LOG(LogTemp, Log, TEXT("[AutoUIShot] 场景植被数量=%d，选中=%s"),
					Plants.Num(), Best ? *Best->GetName() : TEXT("无"));
				if (Best && Pawn)
				{
					// 从玩家当前所在的一侧靠近植株，避免传送到围栏/箱子里
					const FVector PlantLoc = Best->GetActorLocation();
					FVector Dir = Pawn->GetActorLocation() - PlantLoc;
					Dir.Z = 0.f;
					Dir = Dir.GetSafeNormal();
					if (Dir.IsNearlyZero())
					{
						Dir = FVector(-1.f, 0.f, 0.f);
					}
					// 植被交互球只有 64cm 半径，站太远不会触发重叠，这里贴到 50cm
					const FVector Dest = PlantLoc + Dir * 50.f + FVector(0.f, 0.f, 90.f);
					Pawn->SetActorLocation(Dest, false, nullptr, ETeleportType::TeleportPhysics);
					FRotator Look = (PlantLoc + FVector(0.f, 0.f, 30.f) - Dest).Rotation();
					Look.Pitch = FMath::Clamp(Look.Pitch, -25.f, 5.f);
					PC->SetControlRotation(Look);
					Pawn->SetActorRotation(FRotator(0.f, Look.Yaw, 0.f));
				}
			}
		}
		else if (*Step == 8 && *Elapsed >= 13.f)
		{
			*Step = 9;
			// 采掉当前这株，验证“重新长成”时的倒计时名牌（此时角色已在范围内，InteractingCharacter 才有效）
			if (ABaseLevelBP* Self = WeakThis.Get())
			{
				APlayerController* PC = Self->GetWorld() ? Self->GetWorld()->GetFirstPlayerController() : nullptr;
				AShootCharacter* Character = PC ? Cast<AShootCharacter>(PC->GetPawn()) : nullptr;
				APlant* Overlapping = Character ? Character->GetOverlappingPlant() : nullptr;
				const bool bHarvested = Overlapping ? Overlapping->HarvestForCharacter(Character) : false;
				UE_LOG(LogTemp, Log, TEXT("[AutoUIShot] 重叠植被=%s 采摘=%d 剩余恢复=%.1f 秒"),
					Overlapping ? *Overlapping->GetName() : TEXT("无"), bHarvested ? 1 : 0,
					Overlapping ? Overlapping->GetWildRegrowRemaining() : 0.f);
			}
		}
		else if (*Step == 9 && *Elapsed >= 14.6f)
		{
			*Step = 10;
			// 采下果实后自然弹出的右侧「食材获得」卡（打烊期间直接到手，会走提示）
			Shot(TEXT("Food_Toast.png"));
		}
		else if (*Step == 10 && *Elapsed >= 16.5f)
		{
			*Step = 12;
			Shot(TEXT("Plant_Tag.png"));
		}
		return *Step < 12;
	}));
}

void ABaseLevelBP::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(StoryTimer);
	if (StoryWidget) StoryWidget->Stop();
	GetWorldTimerManager().ClearTimer(GrowthRefreshTimer);
	for (UShopGrowthWidget* Book : GrowthBooks) if (Book) Book->RemoveFromParent();
	GrowthBooks.Reset();
	// 关卡结束时先取消延迟弹卡，避免结算卡跨关卡弹出
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DailyCardTimerHandle);
	}
	// 关卡结束时移除订单 UI（其 NativeDestruct 会自行解绑订单系统），避免残留 widget 跨关卡滞留
	if (OrderWidget)
	{
		OrderWidget->RemoveFromParent();
		OrderWidget = nullptr;
	}
	// 一并移除常驻 HUD，避免跨关卡残留（其 BindEconomy 委托在 NativeDestruct 中解绑）
	if (HUDWidget)
	{
		HUDWidget->RemoveFromParent();
		HUDWidget = nullptr;
	}
	Super::EndPlay(EndPlayReason);
	if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
	{
		// 解除赛季 UI 事件订阅：关卡销毁后回调对象已失效，避免悬空委托
		if (GI->seasonSystem)
		{
			GI->seasonSystem->OnDailyGrade.RemoveDynamic(this, &ABaseLevelBP::HandleSeasonDailyGrade);
		}
		// 退出关卡时统一落盘：箱内剩余数量等已在内存中更新，这里一次性写入存档（避免每次摘取都写盘）
		GI->SaveGameData();
		if (UGameplayStatics::GetCurrentLevelName(this) == TEXT("Kitchen_New"))
		{
			GI->SetDirtyPlateFlow(false);
		}
		GI->curLevelBP = nullptr;
		// 解除太阳引用，避免关卡卸载后悬空指针跨关残留
		if (GI->businessSimulation && GI->businessSimulation->TimeSystem)
		{
			GI->businessSimulation->TimeSystem->SunLight = nullptr;
			GI->businessSimulation->TimeSystem->StylizedSkyActor = nullptr;
		}
	}
}

UBusinessSimulation* ABaseLevelBP::GetBusinessSimulation() const
{
	if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
	{
		return GI->businessSimulation;
	}
	return nullptr;
}

void ABaseLevelBP::RefreshKitchenPlateFlow(const UTimeSystem& TimeSystem)
{
	if (!PlateSystem || UGameplayStatics::GetCurrentLevelName(this) != TEXT("Kitchen_New"))
	{
		return;
	}

	UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (!GI)
	{
		return;
	}

	ADishwasher* Washer = Cast<ADishwasher>(UGameplayStatics::GetActorOfClass(this, ADishwasher::StaticClass()));
	const bool bUseLimitedSupply = Washer != nullptr;
	// 方案1：空碟玩法默认开启。World Partition 关卡在 BeginPlay 时外部 Actor 可能尚未加载，
	// GetActorOfClass 会低估为"没有洗碗机"；若照旧 SetDirtyPlateFlow(false)，会把默认值(true=留空碟)
	// 覆盖，导致客人吃完直接清桌。这里无条件开启，退出关卡时由 EndPlay 统一关闭。
	// A/B 对比可在运行时用切换命令临时关闭，不受 BeginPlay 影响。
	GI->SetDirtyPlateFlow(true);
	if (bUseLimitedSupply)
	{
		if (PlateSystem->IsInfinitePlates())
		{
			PlateSystem->SetTotalCount(5);
		}
		PlateSystem->bAutoRegenPlates = false;
	}
	if (PlateSystem->IsInfinitePlates() == bUseLimitedSupply)
	{
		PlateSystem->SetInfinite(!bUseLimitedSupply);
	}
	if (Washer && TimeSystem.GetBusinessDayNumber() >= 4 && Washer->UnlockCollectionTray())
	{
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			UDiscoveryToastWidget::ShowMessage(PC, TEXT("收碟托盘已解锁"),
				TEXT("在洗碗机旁按 E 拿取，一趟可收 3 只盘子。"), FLinearColor(0.95f, 0.7f, 0.3f));
		}
	}
}

void ABaseLevelBP::RefreshClock()
{
	if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
	{
		if (GI->businessSimulation && GI->businessSimulation->TimeSystem && HUDWidget)
		{
			UTimeSystem* TS = GI->businessSimulation->TimeSystem;
			HUDWidget->SetClock(TS->GetCurrentHour(), TS->IsBusinessOpen());
			HUDWidget->SetKitchenShiftText(orderSystem && !TS->IsEndOfDayReached()
				? orderSystem->GetKitchenShiftProgress().Format(false, !TS->IsBusinessOpen()) : FText::GetEmpty());
			const bool bShowPlateSupply = PlateSystem && !PlateSystem->IsInfinitePlates() && TS->IsBusinessOpen();
			HUDWidget->SetKitchenPlateHint(bShowPlateSupply ? PlateSystem->GetAvailablePlates() : INDEX_NONE,
				PlateSystem ? PlateSystem->TotalCount : 0);
			if (ShopGrowth::IsKitchen(this))
			{
				const APlayerController* PC = HUDWidget->GetOwningPlayer();
				const bool bPlaying = PC && !PC->bShowMouseCursor && (!GI->bEnableCharacterSelect || GI->bRoleSelectedThisSession);
				HUDWidget->RefreshKitchenTip(KitchenTipTable, *TS, bPlaying, bShowPlateSupply ? PlateSystem->GetAvailablePlates() : INDEX_NONE);
			}
		}
	}
}

void ABaseLevelBP::ResolveLevelGoal()
{
	bGoalConfigured = false;
	ResolvedGoal = FLevelGoalRow();

	UDataTable* Table = LevelGoalTable;
	if (!Table)
	{
		if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
		{
			Table = GI->LevelGoalTable;
		}
	}
	if (!Table)
	{
		UE_LOG(LogTemp, Log, TEXT("[BaseLevelBP] 未配置关卡目标表，本关无通过条件（LevelID=%d）"), LevelID);
		return;
	}

	// 优先按行名 = LevelID 字符串查找；找不到再遍历匹配 LevelID 字段
	FLevelGoalRow* Row = Table->FindRow<FLevelGoalRow>(FName(*FString::FromInt(LevelID)), TEXT("LevelGoal"));
	if (!Row)
	{
		for (const TPair<FName, uint8*>& Pair : Table->GetRowMap())
		{
			if (FLevelGoalRow* R = reinterpret_cast<FLevelGoalRow*>(Pair.Value))
			{
				if (R->LevelID == LevelID)
				{
					Row = R;
					break;
				}
			}
		}
	}

	if (Row)
	{
		ResolvedGoal = *Row;
		bGoalConfigured = true;
		UE_LOG(LogTemp, Log, TEXT("[BaseLevelBP] 已解析关卡目标（LevelID=%d）：分=%d 钱=%d 客人=%d 声誉=%d 解锁食材=%d 项"),
			LevelID, ResolvedGoal.TargetScore, ResolvedGoal.TargetMoneyEarned,
			ResolvedGoal.TargetGuestsServed, ResolvedGoal.TargetReputation, ResolvedGoal.UnlockIngredientIDs.Num());
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[BaseLevelBP] 关卡目标表中找不到 LevelID=%d 的行，本关无通过条件"), LevelID);
	}
}

void ABaseLevelBP::CheckLevelGoal()
{
	if (bGoalAchieved || !bGoalConfigured)
	{
		return;
	}

	const int32 CurReputation = (Cast<UBaseGameInstance>(GetGameInstance()) && Cast<UBaseGameInstance>(GetGameInstance())->economySystem)
		? Cast<UBaseGameInstance>(GetGameInstance())->economySystem->GetReputation() : 0;

	bool bOk = true;
	if (ResolvedGoal.TargetScore > 0 && Score < ResolvedGoal.TargetScore) bOk = false;
	if (ResolvedGoal.TargetMoneyEarned > 0 && MoneyEarnedThisLevel < ResolvedGoal.TargetMoneyEarned) bOk = false;
	if (ResolvedGoal.TargetGuestsServed > 0 && GuestsServedThisLevel < ResolvedGoal.TargetGuestsServed) bOk = false;
	if (ResolvedGoal.TargetReputation > 0 && CurReputation < ResolvedGoal.TargetReputation) bOk = false;

	if (bOk)
	{
		AchieveLevelGoal();
	}
}

void ABaseLevelBP::AchieveLevelGoal()
{
	if (bGoalAchieved)
	{
		return;
	}
	bGoalAchieved = true;

	// 解锁目标配置中列出的食材（场景上预先放置的食材，如玉米田里的玉米）
	if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
	{
		GI->UnlockIngredients(ResolvedGoal.UnlockIngredientIDs);
	}

	UE_LOG(LogTemp, Warning, TEXT("[BaseLevelBP] 关卡目标达成！（LevelID=%d）解锁食材 %d 项，结束关卡=%s"),
		LevelID, ResolvedGoal.UnlockIngredientIDs.Num(), bFinishLevelOnGoalAchieved ? TEXT("是") : TEXT("否"));

	// 蓝图庆祝 / 解锁提示
	OnLevelGoalAchieved();

	// 广播通关统计（携带本关最终数据），供 HUD 显示通关结算面板
	int32 CurReputation = 0;
	if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
	{
		if (GI->economySystem)
		{
			CurReputation = GI->economySystem->GetReputation();
		}
	}
	OnLevelGoalCompleted.Broadcast(GuestsServedThisLevel, MoneyEarnedThisLevel, Score, CurReputation);

	if (bFinishLevelOnGoalAchieved)
	{
		IsPlaying = false;
		LevelFinish();
	}
}

void ABaseLevelBP::OnEconomyMoneyChanged(int32 NewValue, int32 Delta, EMoneySource Source)
{
	// 仅“订单完成 / 小费”来源的金钱才计入本关目标（每日被动收入、年末奖金、商店消费、维护/工资支出等均不计入）
	if ((Source == EMoneySource::OrderComplete || Source == EMoneySource::Tip) && Delta > 0)
	{
		MoneyEarnedThisLevel += Delta;
		UE_LOG(LogTemp, Log, TEXT("[BaseLevelBP] 订单收入 +%d，本关累计 %d"), Delta, MoneyEarnedThisLevel);
	}
	CheckLevelGoal();
}

void ABaseLevelBP::OnEconomyReputationChanged(int32 NewValue, int32 Delta)
{
	CheckLevelGoal();
}

FString ABaseLevelBP::GetGoalProgressText()
{
	if (!bGoalConfigured)
	{
		return FString();
	}

	const int32 CurReputation = (Cast<UBaseGameInstance>(GetGameInstance()) && Cast<UBaseGameInstance>(GetGameInstance())->economySystem)
		? Cast<UBaseGameInstance>(GetGameInstance())->economySystem->GetReputation() : 0;

	TArray<FString> Parts;
	if (ResolvedGoal.TargetScore > 0)
	{
		Parts.Add(FString::Printf(TEXT("分数 %d/%d"), Score, ResolvedGoal.TargetScore));
	}
	if (ResolvedGoal.TargetMoneyEarned > 0)
	{
		Parts.Add(FString::Printf(TEXT("金钱 %d/%d"), MoneyEarnedThisLevel, ResolvedGoal.TargetMoneyEarned));
	}
	if (ResolvedGoal.TargetGuestsServed > 0)
	{
		Parts.Add(FString::Printf(TEXT("客人 %d/%d"), GuestsServedThisLevel, ResolvedGoal.TargetGuestsServed));
	}
	if (ResolvedGoal.TargetReputation > 0)
	{
		Parts.Add(FString::Printf(TEXT("声誉 %d/%d"), CurReputation, ResolvedGoal.TargetReputation));
	}

	return FString::Join(Parts, TEXT(" · "));
}

float ABaseLevelBP::GetGoalProgressRatio()
{
	if (!bGoalConfigured)
	{
		return 1.0f;
	}

	const int32 CurReputation = (Cast<UBaseGameInstance>(GetGameInstance()) && Cast<UBaseGameInstance>(GetGameInstance())->economySystem)
		? Cast<UBaseGameInstance>(GetGameInstance())->economySystem->GetReputation() : 0;

	// 整体完成度 = 所有已配置目标完成比例的最小值（任一未达标则整体未达标）
	float MinRatio = 1.0f;
	auto Update = [&](int32 Current, int32 Target)
	{
		if (Target > 0)
		{
			const float Ratio = FMath::Clamp(static_cast<float>(Current) / static_cast<float>(Target), 0.f, 1.f);
			MinRatio = FMath::Min(MinRatio, Ratio);
		}
	};

	Update(Score, ResolvedGoal.TargetScore);
	Update(MoneyEarnedThisLevel, ResolvedGoal.TargetMoneyEarned);
	Update(GuestsServedThisLevel, ResolvedGoal.TargetGuestsServed);
	Update(CurReputation, ResolvedGoal.TargetReputation);

	return MinRatio;
}

FText ABaseLevelBP::GetGoalDescriptionText() const
{
	if (!bGoalConfigured)
	{
		return FText::GetEmpty();
	}
	return ResolvedGoal.GoalDescription;
}

// Called every frame
void ABaseLevelBP::Tick(float DeltaTime)
{
	if (IsPlaying)
	{
		StartTime += DeltaTime;
		if (StartTime > EndTime)
		{
			IsPlaying =	false;
			LevelFinish();
		}
	}
	Super::Tick(DeltaTime);

}

void ABaseLevelBP::RefreshShopGrowth()
{
	const FShopGrowth* Growth = ShopGrowth::Read(this);
	auto* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (!Growth || !GI) return;
	ShopGrowth::InitializeLegacy(*GI);
	GrowthBooks.RemoveAll([](UShopGrowthWidget* Book)
	{
		if (!IsValid(Book)) return true;
		if (IsValid(Book->GetOwningPlayer()) && Book->GetOwningLocalPlayer()) return false;
		Book->RemoveFromParent();
		return true;
	});
	const bool bFullViewport = GI->GetNumLocalPlayers() == 1;
	if (bGrowthBookFullViewport != bFullViewport)
	{
		for (UShopGrowthWidget* Book : GrowthBooks)
		{
			UShopGrowthWidget::CloseForPlayer(Book->GetOwningPlayer());
			Book->RemoveFromParent();
		}
		GrowthBooks.Reset();
		bGrowthBookFullViewport = bFullViewport;
	}
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Player = It->Get();
		if (!Player || !Player->IsLocalController() || !Player->GetPawn() || !Player->GetLocalPlayer()) continue;
		if (GrowthBooks.ContainsByPredicate([Player](const UShopGrowthWidget* Book) { return Book->GetOwningPlayer() == Player; })) continue;
		if (auto* Book = CreateWidget<UShopGrowthWidget>(Player))
		{
			if (bFullViewport)
			{
				Book->AddToViewport(100);
				GrowthBooks.Add(Book);
			}
			else if (Book->AddToPlayerScreen(70))
			{
				GrowthBooks.Add(Book);
			}
		}
	}
	if (Growth->ChapterDays.IsEmpty()) return;

	auto Mount = [this](const TCHAR* ComponentName, FVector Location, FRotator Rotation, FVector2D DrawSize, float Scale)
	{
		auto* Component = NewObject<UWidgetComponent>(this, FName(ComponentName));
		Component->SetWidgetClass(UShopGrowthSign::StaticClass());
		Component->SetDrawSize(DrawSize);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetGenerateOverlapEvents(false);
		Component->SetCanEverAffectNavigation(false);
		Component->SetCastShadow(false);
		Component->SetWorldTransform(FTransform(Rotation, Location, FVector(Scale)));
		Component->RegisterComponent();
		return Component;
	};
	const int32 Rank = Growth->ChapterDays.Num() - 1;
	if (!GrowthSign)
	{
		for (TActorIterator<AGateCounter> Gate(GetWorld()); Gate; ++Gate)
		{
			GrowthSign = Mount(TEXT("ShopGrowthDoorSign"), Gate->GetActorLocation() + FVector(-12, 0, 163),
				FRotator(28, 180, 0), FVector2D(440, 166), 0.33f);
			break;
		}
	}
	if (GrowthSign)
	{
		const bool bOpen = GI->businessSimulation && GI->businessSimulation->TimeSystem && GI->businessSimulation->TimeSystem->IsBusinessOpen();
		if (auto* Sign = Cast<UShopGrowthSign>(GrowthSign->GetWidget()))
			Sign->SetDoor(Rank, Growth->ShopName, bOpen);
	}
	if (Rank < 1 || Growth->FirstResearchSale == INDEX_NONE) return;
	if (!GrowthMenuSign)
	{
		for (TActorIterator<AResearchStove> Stove(GetWorld()); Stove; ++Stove)
		{
			GrowthMenuSign = Mount(TEXT("ShopGrowthWallMenu"), Stove->GetActorLocation() + FVector(-75, -160, 120),
				FRotator(35, 180, 0), FVector2D(370, 238), 0.34f);
			break;
		}
	}
	if (GrowthMenuSign)
		if (auto* Sign = Cast<UShopGrowthSign>(GrowthMenuSign->GetWidget())) Sign->SetMenu(*GI, Growth->FirstResearchSale);
}

void ABaseLevelBP::InitOrderSystem(UDataAsset* MenuDataTable)
{
	// 防重复创建：订单系统已存在则不再 SpawnActor，避免自动创建后又被手动调用导致生成多个实例
	if (orderSystem)
	{
		UE_LOG(LogTemp, Warning, TEXT("[BaseLevelBP] InitOrderSystem 被调用但订单系统已存在，跳过重复创建"));
		return;
	}

	ULevelOrderCfg * Cfg = Cast<ULevelOrderCfg>(MenuDataTable);

	if (!Cfg)
	{
		UE_LOG(LogTemp, Error, TEXT("[BaseLevelBP] InitOrderSystem 失败：MenuDataTable 不是 ULevelOrderCfg（订单系统未创建）"));
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 8.0f, FColor::Red,
				TEXT("[Level] InitOrderSystem 失败：订单配置(MenuDataTable) 未指定或类型不对"));
		}
		return;
	}

	orderSystem = GetWorld()->SpawnActor<AOrderSystem>();// NewObject<AOrderSystem>();
	if (!orderSystem)
	{
		UE_LOG(LogTemp, Error, TEXT("[BaseLevelBP] InitOrderSystem 失败：SpawnActor<AOrderSystem> 返回空"));
		return;
	}

	orderSystem->InitCfg(Cfg);

	// 创建后默认立即启动：否则 IsStarted=false 会让 RequestOrderForGuest / PushFoods 全部静默失败
	if (bAutoStartOrderSystem)
	{
		orderSystem->StartSystem();
	}

	// 把订单完成/失败事件接到经济系统（声誉/金钱）
	orderSystem->OnFinishOrder.AddDynamic(this, &ABaseLevelBP::HandleOrderFinished);
	orderSystem->OnFailOrder.AddDynamic(this, &ABaseLevelBP::HandleOrderFailed);
}

void ABaseLevelBP::InitPlateSystem(int PlateCount,float SpawnPlateTime)
{
	// 已存在则复用，避免重复 Spawn 出多个盘子系统（否则烹饪机 / 洗碗机可能操作到不同实例）
	if (PlateSystem)
	{
		PlateSystem->InitParam(PlateCount, SpawnPlateTime);
	}
	else
	{
		PlateSystem = GetWorld()->SpawnActor<APlateSystem>();// NewObject<AOrderSystem>();
		PlateSystem->InitParam(PlateCount,SpawnPlateTime);
	}
	PlateSystem->bAutoRegenPlates = bAutoRegenPlates;
	// 用洗碗机上配置的碟子总数覆盖，并把可用碟子补满（开局所有碟子都是干净的）
	ApplyDishwasherPlateConfig();
}

void ABaseLevelBP::ApplyDishwasherPlateConfig()
{
	if (!PlateSystem)
	{
		return;
	}

	TArray<AActor*> Dishwashers;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), ADishwasher::StaticClass(), Dishwashers);

	int32 MaxTotal = 0;
	for (AActor* Actor : Dishwashers)
	{
		if (const ADishwasher* DW = Cast<ADishwasher>(Actor))
		{
			if (DW->TotalPlates > MaxTotal)
			{
				MaxTotal = DW->TotalPlates;
			}
		}
	}

	if (MaxTotal > 0)
	{
		// 补满：开局可用碟子 = 洗碗机配置的碟子总数
		PlateSystem->SetTotalCount(MaxTotal, true);
		UE_LOG(LogTemp, Log, TEXT("[BaseLevelBP] 盘子系统已就绪：可用碟子 %d / 总数 %d（来自洗碗机配置）"),
			PlateSystem->GetAvailablePlates(), PlateSystem->TotalCount);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("[BaseLevelBP] 盘子系统已就绪：可用碟子 %d / 总数 %d（未配置洗碗机 TotalPlates）"),
			PlateSystem->GetAvailablePlates(), PlateSystem->TotalCount);
	}
}

void ABaseLevelBP::AdvanceToLevel(int32 NewLevelID)
{
	// 进入下一关改为“打烊过渡”：先清场打烊，倒计时后再正式切换，避免上一关订单/客人残留。
	BeginLevelTransition(NewLevelID);
}

void ABaseLevelBP::AdvanceToNextLevel()
{
	AdvanceToLevel(LevelID + 1);
}

void ABaseLevelBP::DebugAdvanceToNextLevel()
{
	UE_LOG(LogTemp, Warning, TEXT("[BaseLevelBP] [DEBUG] 强制触发打烊过渡（LevelID %d -> %d）"), LevelID, LevelID + 1);
	AdvanceToNextLevel();
}

void ABaseLevelBP::BeginLevelTransition(int32 NewLevelID)
{
	if (bInLevelTransition)
	{
		UE_LOG(LogTemp, Warning, TEXT("[BaseLevelBP] 已进入打烊过渡中，忽略重复进入下一关请求"));
		return;
	}
	if (NewLevelID == LevelID)
	{
		UE_LOG(LogTemp, Warning, TEXT("[BaseLevelBP] 忽略：目标 LevelID 与当前相同 (%d)"), NewLevelID);
		return;
	}

	bInLevelTransition = true;
	PendingLevelID = NewLevelID;

	UE_LOG(LogTemp, Log, TEXT("[BaseLevelBP] 打烊过渡开始：准备从 LevelID %d 进入 %d（%.1fs 后正式切换）"), LevelID, NewLevelID, LevelTransitionDuration);

	// 1) 停止订单系统，不再接受新订单
	if (orderSystem)
	{
		orderSystem->StopSystem();
		// 清空上一关已接受的订单（静默清空，不打超时罚分）
		orderSystem->ClearAllOrders();
	}

	// 2) 同步清空订单 UI 显示
	if (OrderWidget)
	{
		OrderWidget->ClearAllOrdersUI();
	}

	// 3) 清空在场客人（已接受订单随客人离场而取消），让客人离场
	TArray<AActor*> GuestManagers;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), AGuestManager::StaticClass(), GuestManagers);
	for (AActor* Actor : GuestManagers)
	{
		if (AGuestManager* GM = Cast<AGuestManager>(Actor))
		{
			// 先暂停自动生成，避免清场后倒计时内又冒出新客人重新占座
			GM->PauseSpawning();
			GM->ClearAllGuests();
		}
	}

	// 3.5) 防御性兜底：强制释放场景上仍被标记的座位（客户引用丢失等异常情况下避免“幽灵占用”残留）
	TArray<AActor*> SeatActors;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), AChairSeat::StaticClass(), SeatActors);
	for (AActor* Actor : SeatActors)
	{
		if (AChairSeat* Seat = Cast<AChairSeat>(Actor))
		{
			if (Seat->bIsOccupied)
			{
				// 强制释放：收尾时桌面上残留的碟子（含未收走的空碟）也一并清掉，避免带到下一关
				Seat->ForceRelease();
			}
		}
	}

	// 4) 广播打烊提示（HUD 显示“打烊”横幅 + 倒计时）
	OnLevelClosing.Broadcast(LevelTransitionDuration);

	// 5) 倒计时后正式进入下一关
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(ClosingTimerHandle, this, &ABaseLevelBP::CommitLevelTransition, LevelTransitionDuration, false);
	}
	else
	{
		// 无世界（极端情况）直接提交
		CommitLevelTransition();
	}
}

void ABaseLevelBP::HandleClosingFinished()
{
	UE_LOG(LogTemp, Log, TEXT("[BaseLevelBP] 收到“打烊收尾完成”：已点菜客人全部处理完（bAutoEndDayOnClosingFinished=%d）"),
		bAutoEndDayOnClosingFinished);

	if (!bAutoEndDayOnClosingFinished)
	{
		// 保持原有流程：由升级 NPC 对话触发进入下一关
		return;
	}

	// 已上完菜 / 客人等待超时 → 真正结束这一天，进入下一天（下一关）
	AdvanceToNextLevel();
}

void ABaseLevelBP::CommitLevelTransition()
{
	const int32 NewLevelID = PendingLevelID;
	bInLevelTransition = false;
	PendingLevelID = INDEX_NONE;

	if (NewLevelID == INDEX_NONE || NewLevelID == LevelID)
	{
		UE_LOG(LogTemp, Warning, TEXT("[BaseLevelBP] CommitLevelTransition 跳过：无效或相同 LevelID (%d)"), NewLevelID);
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[BaseLevelBP] 正式进入下一关：LevelID %d -> %d（同一张大地图，不切换地图）"), LevelID, NewLevelID);
	LevelID = NewLevelID;

	// 重置本关进度（保留经济系统的金钱/声誉，关卡目标从零开始）
	bGoalAchieved = false;
	bLevelFinished = false;
	MoneyEarnedThisLevel = 0;
	GuestsServedThisLevel = 0;
	Score = 0;
	StartTime = 0;
	IsPlaying = true;

	// 重新解析本关目标（按新 LevelID 从数据表取对应行）
	ResolveLevelGoal();

	// 触发 HUD 刷新新关卡目标（HUD 仅在分数/经济变化时刷新，这里主动推一次）
	LevelUpdateScore.Broadcast(Score);

	// 切换订单配置并重启订单系统（关卡目标与订单均对应新关卡）
	RebuildOrderSystem();

	// 恢复客人自动生成（打烊期间被 PauseSpawning 暂停）
	TArray<AActor*> GuestManagers;
	UGameplayStatics::GetAllActorsOfClass(GetWorld(), AGuestManager::StaticClass(), GuestManagers);
	for (AActor* Actor : GuestManagers)
	{
		if (AGuestManager* GM = Cast<AGuestManager>(Actor))
		{
			GM->ResumeSpawning();
		}
	}

	// 广播关卡切换，供 UI / NPC 重置自身状态（如奖励已领取标记）
	OnLevelChanged.Broadcast(LevelID);
}

void ABaseLevelBP::RebuildOrderSystem()
{
	// 优先按 LevelID 取专属配置，找不到再回退到 DefaultOrderConfig
	ULevelOrderCfg* Cfg = DefaultOrderConfig;
	if (const TObjectPtr<ULevelOrderCfg>* Found = LevelOrderConfigs.Find(LevelID))
	{
		Cfg = *Found;
	}
	if (!Cfg)
	{
		UE_LOG(LogTemp, Error, TEXT("[BaseLevelBP] RebuildOrderSystem 失败：找不到 LevelID=%d 的订单配置，请检查 LevelOrderConfigs / DefaultOrderConfig"), LevelID);
		return;
	}

	if (orderSystem)
	{
		// 复用同一订单系统 Actor：停掉旧订单，载入新配置并重启（避免重新 Spawn 导致委托重复绑定）
		orderSystem->StopSystem();
		orderSystem->InitCfg(Cfg);
		if (bAutoStartOrderSystem)
		{
			orderSystem->StartSystem();
		}
	}
	else
	{
		InitOrderSystem(Cfg);
	}

	// 订单 UI 重新绑定（先解绑再绑定，强制刷新等待列表并保持一致委托，避免残留旧关卡订单）
	if (OrderWidget)
	{
		OrderWidget->UnbindOrderSystem();
		OrderWidget->BindOrderSystem(orderSystem);
	}
}

void ABaseLevelBP::Play()
{
	StartTime = 0;
	Score = 0;
	IsPlaying = true;
}

float ABaseLevelBP::GetRemainTime()
{
	return EndTime - StartTime;
}

void ABaseLevelBP::LevelFinish()
{
	if (bLevelFinished)
	{
		return;
	}
	bLevelFinished = true;
	SaveGame();
	OnLevelFinish();
}

void ABaseLevelBP::AddScore(AActor* actor,int detal)
{
	auto level = Cast<UBaseGameInstance>(actor->GetGameInstance())->curLevelBP;
	if (level != nullptr)
	{
		level->Score += detal;
		level->LevelGetScore.Broadcast(detal);
		level->LevelUpdateScore.Broadcast(level->Score);
		level->CheckLevelGoal();
	}
}

int ABaseLevelBP::GetScore(AActor* actor)
{
	auto level = Cast<UBaseGameInstance>(actor->GetGameInstance())->curLevelBP;
	if (level != nullptr)
	{
		return level->Score;
	}
	return -1;
}

void ABaseLevelBP::SaveGame()
{
	auto GameInstance = Cast<UBaseGameInstance>(this->GetGameInstance());
	auto saveData = Cast<UBaseGameInstance>(this->GetGameInstance())->curSaveGameData;
	if (saveData != nullptr)
	{
		auto hasKey = saveData->LevelMaxScore.Contains(this->LevelID);
		if (hasKey)
		{
			int oldMaxSorce = saveData->LevelMaxScore[this->LevelID];
			if (this->Score > oldMaxSorce)
			{
				saveData->LevelMaxScore[this->LevelID] = this->Score;
			}
		}
		else
		{
			saveData->LevelMaxScore.Add(this->LevelID,this->Score);
		}
		GameInstance->SaveGameData();
	}
}

int ABaseLevelBP::GetHistoryMaxScore()
{
	auto saveData = Cast<UBaseGameInstance>(this->GetGameInstance())->curSaveGameData;
	if (saveData != nullptr)
	{
		auto hasKey = saveData->LevelMaxScore.Contains(this->LevelID);
		if (hasKey)
		{
			int oldMaxSorce = saveData->LevelMaxScore[this->LevelID];
			return oldMaxSorce;
		}
	}
	return 0;
}

void ABaseLevelBP::HandleOrderFinished(const UOrderHandle* Handle, const FOrderData& Order)
{
	const int32 Streak = orderSystem ? orderSystem->OnTimeStreak : 0;
	const bool bPayAtRegister = Handle && Handle->Guest && ShopGrowth::IsKitchen(this)
		&& Handle->Guest->OpenTableBill(Handle, Streak);
	if (auto* GI = Cast<UBaseGameInstance>(GetGameInstance()))
	{
		ShopGrowth::RecordKitchenService(*GI);
		if (GI->seasonSystem)
			GI->seasonSystem->NotifyOrderServed(Handle ? Handle->waitTime : 0.f,
				Handle && Handle->IsWildOrder(), Handle ? Handle->GetOrderSettlementPrice() : 0);
	}
	// 每完成一单视为服务了一位客人，累计用于关卡目标判定
	GuestsServedThisLevel++;
	if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
		if (GI->businessSimulation && GI->businessSimulation->TimeSystem && GI->businessSimulation->TimeSystem->Day > 1)
			ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::ServeGuests, -1);
	CheckLevelGoal();
	if (!bPayAtRegister) SettleTableOrder(Handle, Order, Streak);
}

void ABaseLevelBP::SettleTableOrder(const UOrderHandle* Handle, const FOrderData& Order, int32 Streak)
{
	const bool bOnTime = Handle && !Handle->IsLate();

	if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
	{
		const bool bWild = Handle ? Handle->IsWildOrder() : false;
		const int32 Price = Handle ? Handle->GetOrderSettlementPrice() : 0;

		int32 Gain = Price;
		int32 Tip = 0;
		int32 WindowBonus = 0;
		if (GI->economySystem)
		{
			const int32 SalesBefore = GI->businessSimulation ? GI->businessSimulation->TodaySales : 0;
			const bool bOverReheated = Handle && Handle->bOverReheated;
			Gain = GI->economySystem->SettleDishes(Price, bWild, bOverReheated, Order.FoodIDs);
			ShopGrowth::RecordSale(*GI, Order, GI->businessSimulation && GI->businessSimulation->TodaySales > SalesBefore);

			// 准时完成给小费：单独入账，让“手快”直接变成可见收益
			if (!bOverReheated && bOnTime && TipRateOnTime > 0.f && Price > 0)
			{
				const float Satisfaction = IsValid(Handle->Guest) ? Handle->Guest->Satisfaction : 1.f;
				const float BaseTip = Price * FMath::Clamp(TipRateOnTime, 0.f, 1.f);
				Tip = FMath::RoundToInt(BaseTip * Satisfaction);
				if (Satisfaction > 1.f)
				{
					// Even a low-price meal should show the guest's thanks after rounding.
					Tip = FMath::Max(Tip, FMath::RoundToInt(BaseTip) + 1);
				}
				if (Tip > 0)
				{
					GI->economySystem->AddMoney(Tip, EMoneySource::Tip);
				}
			}

			// 窗边满意奖励：独立于“准时”，只要把想坐窗边的客人安排到窗边座位就发放。
			// 单独入账并单独飘字，玩家能明确看到“安排窗边 = 多赚钱”，安排与否不再无所谓。
			if (!bOverReheated && Handle && Handle->Guest && Handle->Guest->IsWindowRequestFulfilled()
				&& WindowSeatBonusRate > 0.f && Price > 0)
			{
				WindowBonus = FMath::Max(1, FMath::RoundToInt(Price * FMath::Clamp(WindowSeatBonusRate, 0.f, 1.f)));
				GI->economySystem->AddMoney(WindowBonus, EMoneySource::Tip);
			}
		}
		if (Handle && Handle->Guest)
		{
			Handle->Guest->QueueSettlementFeedback(Gain, Tip, Streak, bOnTime, WindowBonus);
		}
	}
}

void ABaseLevelBP::PlayOrderSettlementFeedback(int32 Gain, int32 Tip, int32 Streak, bool bOnTime, const FVector& WorldLocation, int32 WindowBonus)
{
	for (UOrderFeedbackWidget* Feedback : OrderFeedbackWidgets)
	{
		if (Feedback && Feedback->IsInViewport())
		{
			Feedback->PlaySettlement(Gain, Tip, Streak, bOnTime, WorldLocation, true, WindowBonus);
		}
	}

	if (HUDWidget)
	{
		HUDWidget->OnOrderSettlementPulse(Gain, Tip, Streak, bOnTime);
	}

	// 相机轻推：连击越高越有分量，但仍只是手感提示（幅度极小、快速衰减）
	if (UWorld* World = GetWorld())
	{
		const float Strength = 1.f + FMath::Min(Streak, 6) * 0.08f;
		const int32 NumLocalPlayers = UGameplayStatics::GetNumLocalPlayerControllers(World);
		for (int32 Index = 0; Index < NumLocalPlayers; ++Index)
		{
			if (APlayerController* PC = UGameplayStatics::GetPlayerController(World, Index))
			{
				if (PC->PlayerCameraManager)
				{
					if (UOrderKickCameraModifier* Mod = Cast<UOrderKickCameraModifier>(
						PC->PlayerCameraManager->AddNewCameraModifier(UOrderKickCameraModifier::StaticClass())))
					{
						Mod->Trigger(Strength);
					}
				}
			}
		}
	}
}

void ABaseLevelBP::HandleOrderFailed(const UOrderHandle* Handle, const FOrderData& Order)
{
	if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
	{
		if (GI->economySystem)
		{
			GI->economySystem->OnOrderFailed();
		}
		if (GI->seasonSystem)
		{
			GI->seasonSystem->NotifyOrderFailed();
		}
	}
}

void ABaseLevelBP::HandleSeasonDailyGrade(ESeasonGrade Grade, int32 GradeScore, int32 Served, int32 Failed)
{
	UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (!GI || !GI->seasonSystem || !GetWorld())
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[SeasonUI] 日结卡：评级 %s（%d 分，服务 %d / 失败 %d）"),
		*GI->seasonSystem->GetGradeName(Grade), GradeScore, Served, Failed);

	// 营业结束触发的日结卡要停留等“进入下一天”；其它来源仍按原样自动淡出
	const bool bAwaitNextDay = GI->businessSimulation && GI->businessSimulation->TimeSystem
		&& GI->businessSimulation->TimeSystem->IsEndOfDayReached();

	// 打烊演出：先让玩家看到打烊后的夜色场景与打烊时刻，停留 EndOfDayCardDelay 秒后再弹结算卡
	if (bAwaitNextDay)
	{
		if (auto* Save = GI->curSaveGameData.Get(); Save && GetWorldTimerManager().IsTimerActive(StoryTimer))
		{
			const int32 Day = GI->businessSimulation->TimeSystem->GetBusinessDayNumber();
			const bool bFirstLessonDone = Save->bFirstServiceTutorialComplete && orderSystem
				&& Save->FirstDayOrdersServed >= orderSystem->GetFirstDayServiceTarget();
			const bool bTasted = Save->bServedDiscoveryDish || Save->ShopGrowth.FirstResearchSale != INDEX_NONE;
			if (Save->PhotoStory.RecordClosing(Day, Served, bFirstLessonDone, bTasted)) GI->SaveGameData();
		}
		RefreshClock();
		if (EndOfDayCardDelay > 0.f && GetWorld()
			&& !GetWorldTimerManager().IsTimerActive(DailyCardTimerHandle))
		{
			GetWorldTimerManager().SetTimer(DailyCardTimerHandle, this, &ABaseLevelBP::ShowDailyCardToLocalPlayers,
				EndOfDayCardDelay, false);
			return;
		}
	}

	ShowDailyCardToLocalPlayers();
}

void ABaseLevelBP::OpenPhotoAlbum()
{
	auto* GI = Cast<UBaseGameInstance>(GetGameInstance());
	auto* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!GI || !GI->curSaveGameData || !PC || PC->bShowMouseCursor || UGameplayStatics::IsGamePaused(this)
		|| GI->curSaveGameData->PhotoStory.Next == EPhotoScene::Home || bStoryBeforeCard) return;
	StoryWidget = CreateWidget<UPhotoStoryWidget>(PC);
	if (StoryWidget) StoryWidget->Play(GI->curSaveGameData->PhotoStory.Next, true);
}

void ABaseLevelBP::CheckPhotoStory()
{
	auto* GI = Cast<UBaseGameInstance>(GetGameInstance());
	auto* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (!GI || !GI->curSaveGameData || !PC || GI->CharacterSelectWidget
		|| UGameplayStatics::IsGamePaused(this) || (StoryWidget && StoryWidget->IsInViewport())) return;
	const FPhotoStory& Story = GI->curSaveGameData->PhotoStory;
	if (!Story.IsReady() && !bStoryBeforeCard && !PC->bShowMouseCursor
		&& !GetWorldTimerManager().IsTimerActive(DailyCardTimerHandle)
		&& GI->businessSimulation && GI->businessSimulation->TimeSystem
		&& !GI->businessSimulation->TimeSystem->IsEndOfDayReached())
	{
		for (TActorIterator<ATutorialTaskManager> It(GetWorld()); It; ++It)
		{
			const FName Cue = It->GetConversationCue();
			if (Cue.IsNone() || Story.ReadGuides.Contains(Cue)) continue;
			StoryWidget = CreateWidget<UPhotoStoryWidget>(PC);
			if (StoryWidget) StoryWidget->PlayGuide(Cue, **It);
			return;
		}
	}
	if (Story.IsReady())
	{
		if (PC->bShowMouseCursor && !bStoryBeforeCard) return;
		if (Story.bClosed && GetWorldTimerManager().IsTimerActive(DailyCardTimerHandle)) return;
		StoryWidget = CreateWidget<UPhotoStoryWidget>(PC);
		if (StoryWidget)
		{
			StoryWidget->Play(Story.Next, false);
			return;
		}
	}
	if (bStoryBeforeCard)
	{
		bStoryBeforeCard = false;
		ShowDailyCardToLocalPlayers();
	}
}

void ABaseLevelBP::ShowDailyCardToLocalPlayers()
{
	UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	if (!GI || !GI->seasonSystem || !GetWorld())
	{
		return;
	}

	const bool bAwaitNextDay = GI->businessSimulation && GI->businessSimulation->TimeSystem
		&& GI->businessSimulation->TimeSystem->IsEndOfDayReached();

	if (bAwaitNextDay && GI->curSaveGameData && GI->curSaveGameData->PhotoStory.IsReady()
		&& GetWorldTimerManager().IsTimerActive(StoryTimer))
	{
		bStoryBeforeCard = true;
		return;
	}

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* PC = It->Get())
		{
			if (PC->IsLocalController())
			{
				if (bAwaitNextDay) UShopGrowthWidget::CloseForPlayer(PC);
				USeasonDailyCardWidget::ShowForPlayer(PC, GI->seasonSystem, bAwaitNextDay);
			}
		}
	}
}
