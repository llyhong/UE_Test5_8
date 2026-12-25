// Fill out your copyright notice in the Description page of Project Settings.

#include "NPC/GuestManager.h"
#include "NPC/GuestCharacter.h"
#include "NPC/ChairSeat.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "DrawDebugHelpers.h"
#include "Game/BaseGameInstance.h"
#include "Game/BaseLevelBP.h"
#include "Game/OrderSystem.h"

namespace
{
	EKitchenShift GetGuestPacingShift(const AGuestManager& Manager)
	{
		const UBaseGameInstance* GI = Cast<UBaseGameInstance>(Manager.GetGameInstance());
		const AOrderSystem* Orders = GI && GI->curLevelBP ? GI->curLevelBP->orderSystem.Get() : nullptr;
		return Orders ? Orders->GetKitchenShiftType() : EKitchenShift::None;
	}
}
#include "Game/EconomySystem.h"
#include "Game/BusinessTime.h"
#include "Game/TutorialTaskManager.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "Blueprint/UserWidget.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "UObject/ConstructorHelpers.h"
#include "UI/BusinessSignWidget.h"
#include "Sound/SoundBase.h"

AGuestManager::AGuestManager()
{
	// 需要每帧绘制队列调试球，所以开启 Tick（默认不自动启用，BeginPlay 里按开关决定）
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RouteRoot")));
	ArrivalSpline = CreateDefaultSubobject<USplineComponent>(TEXT("ArrivalSpline"));
	DepartureSpline = CreateDefaultSubobject<USplineComponent>(TEXT("DepartureSpline"));
	ArrivalSpline->SetupAttachment(RootComponent);
	DepartureSpline->SetupAttachment(RootComponent);
	// Local, ground-level defaults for Kitchen_New. Only seed the templates, never overwrite edited points.
	ArrivalSpline->SetSplinePoints({{0, 0, -70}, {-850, 100, -70}, {-1662, 359, -70}}, ESplineCoordinateSpace::Local);
	DepartureSpline->SetSplinePoints({{-1662, 480, -70}, {-850, 625, -70}, {0, 710, -70}}, ESplineCoordinateSpace::Local);
	ArrivalSpline->SetUnselectedSplineSegmentColor(FLinearColor::Green);
	DepartureSpline->SetUnselectedSplineSegmentColor(FLinearColor(1.f, 0.3f, 0.f));

	GuestProfileTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/_Demo/Data/DT_GuestProfiles.DT_GuestProfiles"), nullptr, LOAD_NoWarn);

	static ConstructorHelpers::FClassFinder<UUserWidget> BannerClass(TEXT("/Game/_Demo/Blueprints/UI_2D/WBP_EventBanner"));
	RushBannerClass = BannerClass.Class;
	static ConstructorHelpers::FObjectFinder<UTexture2D> BannerIcon(TEXT("/Game/_Demo/Textures/ICON/T_Event_Rush"));
	RushBannerIcon = BannerIcon.Object;
	RushBannerText = NSLOCTEXT("GuestManager", "CustomerRush", "客流波峰来袭！");
	RushBannerDescription = NSLOCTEXT("GuestManager", "CustomerRushDescription", "来客速度加快，准备接单！");
	PrepWindowText = NSLOCTEXT("GuestManager", "PrepWindow", "备料时间");
	PrepWindowDescription = NSLOCTEXT("GuestManager", "PrepWindowDescription", "波峰结束 · 可去野外采食材");
	static ConstructorHelpers::FObjectFinder<UTexture2D> PrepIcon(TEXT("/Game/_Demo/Textures/ICON/T_Event_Warning"));
	PrepWindowIcon = PrepIcon.Object;
	BusinessOpenText = NSLOCTEXT("GuestManager", "BusinessOpen", "OPEN");
	BusinessClosedText = NSLOCTEXT("GuestManager", "BusinessClosed", "CLOSED");
	BusinessOpenDescription = NSLOCTEXT("GuestManager", "BusinessOpenDescription", "开始营业 · 欢迎光临");
	BusinessClosedDescription = NSLOCTEXT("GuestManager", "BusinessClosedDescription", "已打烊 · 停止接待新客");
	static ConstructorHelpers::FObjectFinder<USoundBase> OpenSound(TEXT("/Game/Audio/SFX/MS_UI_Select"));
	BusinessOpenSound = OpenSound.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> ClosedSound(TEXT("/Game/Audio/SFX/MS_UI_Hover"));
	BusinessClosedSound = ClosedSound.Object;

	// 开店前期逐位来客：1、1、1、2、1、2，走完才进入常规波峰节奏
	EarlyArrivalPattern = {1, 1, 1, 2, 1, 2};
}

USplineComponent* AGuestManager::GetArrivalRoute() const
{
	return bUseArrivalSpline && IsValid(ArrivalSpline) && ArrivalSpline->GetSplineLength() > 1.f
		? ArrivalSpline.Get() : nullptr;
}

USplineComponent* AGuestManager::GetDepartureRoute() const
{
	return bUseDepartureSpline && IsValid(DepartureSpline) && DepartureSpline->GetSplineLength() > 1.f
		? DepartureSpline.Get() : nullptr;
}

int32 AGuestManager::GetReceptionIndex(const AGuestCharacter* Guest, const AGuestCharacter*& Ahead) const
{
	// ActiveGuests keeps spawn order. A greeted or removed guest immediately frees their spot.
	Ahead = nullptr;
	int32 Index = 0;
	for (const AGuestCharacter* Other : ActiveGuests)
	{
		if (Other == Guest) break;
		if (IsValid(Other) && Other->GuestState == EGuestState::AwaitingHost)
		{
			Ahead = Other;
			++Index;
		}
	}
	return Index;
}

void AGuestManager::BeginPlay()
{
	Super::BeginPlay();

	// 只有开启任一调试绘制时才启用 Tick，避免无谓开销
	SetActorTickEnabled(bDrawQueueDebug || bDrawSpawnLeaveDebug);

	// —— 配置自检：快速暴露"看不到客人"的常见原因 ——
	if (bShowDebugInfo)
	{
		if (!GuestClass)
		{
			UE_LOG(LogTemp, Warning, TEXT("[GuestManager] GuestClass 未配置，无法生成客人！请在管理器蓝图中指定客人蓝图类"));
			GEngine->AddOnScreenDebugMessage(-1, 8.0f, FColor::Red, TEXT("[GuestManager] GuestClass 未配置，无法生成客人！"));
		}
		else if (GuestClass->HasAnyClassFlags(CLASS_Abstract))
		{
			UE_LOG(LogTemp, Warning, TEXT("[GuestManager] GuestClass(%s) 是抽象类，无法生成，请指定其蓝图子类"), *GuestClass->GetName());
		}

		int32 SeatCount = 0;
		TArray<AActor*> Seats;
		UGameplayStatics::GetAllActorsOfClass(this, AChairSeat::StaticClass(), Seats);
		SeatCount = Seats.Num();
		if (SeatCount == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("[GuestManager] 场景中没有 AChairSeat 座位，客人找不到座位会立刻离场（看起来像'没有客人'）"));
			GEngine->AddOnScreenDebugMessage(-1, 8.0f, FColor::Red, TEXT("[GuestManager] 场景中没有座位(AChairSeat)，客人会立刻离场"));
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("[GuestManager] 场景座位数 = %d"), SeatCount);
		}
	}

	// 绑定每个座位的“空碟回收释放”委托：空碟被玩家收走时座位才真正释放，
	// 由本管理器安排下一位客人入座（方案B 用餐闭环）。
	{
		TArray<AActor*> AllSeats;
		UGameplayStatics::GetAllActorsOfClass(this, AChairSeat::StaticClass(), AllSeats);
		for (AActor* A : AllSeats)
		{
			if (AChairSeat* Seat = Cast<AChairSeat>(A))
			{
				Seat->OnSeatFreedDelegate.AddDynamic(this, &AGuestManager::OnSeatFreed);
			}
		}
	}

	ResumeSpawning();

	// 座位占用情况自动打印（SeatStatusLogInterval>0 时按间隔循环打印）
	if (SeatStatusLogInterval > 0.0f)
	{
		GetWorld()->GetTimerManager().SetTimer(SeatStatusLogHandle,
			this, &AGuestManager::PrintSeatStatus, SeatStatusLogInterval, true, SeatStatusLogInterval);
	}
}

void AGuestManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	HideBusinessSign();
	PauseSpawning();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SeatStatusLogHandle);
		World->GetTimerManager().ClearTimer(ClosingTimeoutHandle);
		World->GetTimerManager().ClearTimer(PrepWindowTimerHandle);
		World->GetTimerManager().ClearTimer(PrepBannerTimerHandle);
	}
	HidePrepBanner();
	bInPrepWindow = false;
	if (UTimeSystem* TS = BoundTimeSystem.Get())
	{
		TS->OnBusinessOpenChanged.RemoveDynamic(this, &AGuestManager::OnBusinessOpenChanged);
		TS->OnClosingTimeWithGuests.RemoveAll(this);
	}
	BoundTimeSystem.Reset();
	Super::EndPlay(EndPlayReason);
}

UTimeSystem* AGuestManager::BindBusiness()
{
	UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	UTimeSystem* TS = GI && GI->businessSimulation ? GI->businessSimulation->TimeSystem.Get() : nullptr;
	if (TS != BoundTimeSystem.Get())
	{
		if (UTimeSystem* Previous = BoundTimeSystem.Get())
		{
			Previous->OnBusinessOpenChanged.RemoveDynamic(this, &AGuestManager::OnBusinessOpenChanged);
			Previous->OnClosingTimeWithGuests.RemoveAll(this);
		}
		bClosingSignShownDuringCheckout = false;
		BoundTimeSystem = TS;
		if (TS)
		{
			TS->OnBusinessOpenChanged.AddUniqueDynamic(this, &AGuestManager::OnBusinessOpenChanged);
			TS->OnClosingTimeWithGuests.AddUObject(this, &AGuestManager::ShowClosingSignDuringCheckout);
		}
	}
	return TS;
}

int32 AGuestManager::GetUnorderedGuestCount() const
{
	TSet<const AGuestCharacter*> Seen;
	int32 Count = 0;
	auto CountOne = [&Seen, &Count](const TObjectPtr<AGuestCharacter>& Guest)
	{
		AGuestCharacter* G = Guest.Get();
		if (!G || Seen.Contains(G))
		{
			return;
		}
		Seen.Add(G);
		switch (G->GuestState)
		{
		// 还没被玩家接单的阶段都算积压（已点单后转 WaitingFood / Eating，不再计入）
		case EGuestState::AwaitingHost:
		case EGuestState::FollowingHost:
		case EGuestState::ReadingMenu:
		case EGuestState::PullingChair:
		case EGuestState::WalkingIn:
		case EGuestState::Waiting:
		case EGuestState::Seated:
		case EGuestState::WaitingOrder:
			++Count;
			break;
		default:
			break;
		}
	};
	for (const TObjectPtr<AGuestCharacter>& Guest : ActiveGuests)
	{
		CountOne(Guest);
	}
	for (const TObjectPtr<AGuestCharacter>& Guest : WaitingQueue)
	{
		CountOne(Guest);
	}
	return Count;
}

void AGuestManager::ScheduleNextSpawn(float Delay)
{
	if (!bSpawningPaused && bAutoSpawn && (SpawnInterval > 0.0f || bUseScheduleToday))
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(AutoSpawnTimerHandle,
				this, &AGuestManager::TickSpawn, Delay, false);
		}
	}
}

void AGuestManager::TickSpawn()
{
	if (bSpawningPaused || !bAutoSpawn)
	{
		PauseSpawning();
		return;
	}

	UTimeSystem* Previous = BoundTimeSystem.Get();
	UTimeSystem* TS = BindBusiness();
	if (!TS || !TS->IsBusinessOpen() || !bCustomerPacingStarted || TS != Previous)
	{
		// 补上错过的开门状态；首次发现营业只启动节奏，不立即补客。
		ResumeSpawning();
		return;
	}

	if (IsAdmissionStopped())
	{
		// 距打烊太近：停止进新客（PauseSpawning 同时收掉波峰横幅与节奏定时器），已进场客人继续接待
		UE_LOG(LogTemp, Log, TEXT("[GuestManager] 距打烊不足 %.1f 小时，停止进新客"), StopAdmissionHoursBeforeClose);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Yellow,
				FString::Printf(TEXT("[Manager] 即将打烊，停止进新客（还剩 %.1f 小时）"), StopAdmissionHoursBeforeClose));
		}
		PauseSpawning();
		return;
	}

	// 排程有自己的秒数间隔。
	if (bUseScheduleToday)
	{
		TickArrivalSchedule();
		return;
	}

	if (SpawnInterval <= 0.0f)
	{
		PauseSpawning();
		return;
	}

	for (TActorIterator<ATutorialTaskManager> It(GetWorld()); It; ++It)
	{
		if (It->IsDayTwoServiceLesson())
		{
			SpawnGuest();
			ScheduleNextSpawn(0.75f);
			return;
		}
	}
	AGuestCharacter* Guest = nullptr;
	// 前期节奏：按配置表逐次来客（1,1,1,2,1,2…），表走完才落入常规波峰循环。
	// 之前开门后要先干等一个完整周期，再被第一波波峰一次涌入，体验上就是“半天没客、一来一群”。
	const float PressureScale = GetCoopPressureScale();

	// 客人离场后的来客间隔：避免前一位刚走出场景、下一位立刻生成，节奏显得突兀
	if (SpawnDelayAfterGuestLeave > 0.f && LastGuestLeaveWorldTime >= 0.0)
	{
		if (const UWorld* World = GetWorld())
		{
			const double Remain = LastGuestLeaveWorldTime + SpawnDelayAfterGuestLeave - World->GetTimeSeconds();
			if (Remain > 0.0)
			{
				ScheduleNextSpawn(FMath::Max(static_cast<float>(Remain), 0.1f));
				return;
			}
		}
	}

	// 玩家一直不接单时停止进客：避免客人越积越多、餐厅彻底失控
	const int32 Unordered = GetUnorderedGuestCount();
	int32 SpawnAllowance = 10;
	if (MaxUnorderedGuestsBeforePause > 0)
	{
		SpawnAllowance = FMath::Max(0, MaxUnorderedGuestsBeforePause - Unordered);
		if (SpawnAllowance <= 0)
		{
			ScheduleNextSpawn(FMath::Max(SpawnRetryDelay, 0.1f) / PressureScale);
			return;
		}
	}

	if (EarlyArrivalPattern.IsValidIndex(EarlyArrivalIndex))
	{
		if (!EarlyGroupRemaining) EarlyGroupRemaining = FMath::Clamp(EarlyArrivalPattern[EarlyArrivalIndex], 1, 10);
		if (!SpawnGuest())
		{
			ScheduleNextSpawn(FMath::Max(SpawnRetryDelay, 0.1f) / PressureScale);
			return;
		}
		if (--EarlyGroupRemaining > 0)
		{
			ScheduleNextSpawn(MinArrivalGap);
			return;
		}
		++EarlyArrivalIndex;
		if (!EarlyArrivalPattern.IsValidIndex(EarlyArrivalIndex))
		{
			// 前期节奏结束：切回常规间隔，并按 FirstRushDelay 启动第一次波峰
			ScheduleNextSpawn(GetEffectiveSpawnInterval() / PressureScale);
			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().SetTimer(RushPhaseTimerHandle,
					this, &AGuestManager::AdvanceRushPhase, GetFirstRushDelay(), false);
			}
		}
		else
		{
			const UTimeSystem* Clock = BoundTimeSystem.Get();
			const float EarlyInterval = Clock && Clock->IsFirstKitchenRevenueDay() ? EarlyArrivalInterval * 0.75f : EarlyArrivalInterval;
			ScheduleNextSpawn(EarlyInterval / PressureScale);
		}
		return;
	}

	Guest = SpawnGuest();
	if (bCustomerPacingStarted)
	{
		// 备料窗口内放慢来客（GetEffectiveSpawnInterval 只放宽不收紧）
		const float Interval = (bInCustomerRush ? GetRushSpawnInterval() : GetEffectiveSpawnInterval()) / PressureScale;
		ScheduleNextSpawn(Guest ? Interval : FMath::Max(SpawnRetryDelay, 0.1f) / PressureScale);
	}
}

void AGuestManager::AdvanceRushPhase()
{
	// Keep the scheduled first-day service free of rush waves.
	if (const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance()))
		if (GI->curLevelBP && GI->curLevelBP->orderSystem
			&& GI->curLevelBP->orderSystem->GetFirstDayServiceTarget() > 0) return;
	UWorld* World = GetWorld();
	UTimeSystem* Previous = BoundTimeSystem.Get();
	UTimeSystem* TS = BindBusiness();
	if (!World || bSpawningPaused || !bCustomerPacingStarted || !bAutoSpawn || SpawnInterval <= 0.0f)
	{
		PauseSpawning();
		return;
	}
	if (!TS || !TS->IsBusinessOpen() || TS != Previous)
	{
		ResumeSpawning();
		return;
	}

	bInCustomerRush = !bInCustomerRush;
	float PhaseDelay;
	if (bInCustomerRush)
	{
		// 新波峰开始：立刻关闭备料窗口（恢复来客节奏与订单宽限）
		ClosePrepWindow();
		PhaseDelay = FMath::Max(RushDuration, 0.1f);
		const double CycleDuration = FMath::Max(static_cast<double>(GetRushCycleInterval()), static_cast<double>(PhaseDelay) + 0.1);
		NextRushStartTime = World->GetTimeSeconds() + CycleDuration;
		ShowRushBanner();
	}
	else
	{
		PhaseDelay = static_cast<float>(FMath::Max(NextRushStartTime - World->GetTimeSeconds(), 0.1));

		// 波峰结束 = 平峰空档：开一个"备料窗口"，长度取配置值与「距下一波峰剩余 -2 秒」的较小者，
		// 保证玩家赶得回来，且不压缩下一轮波峰。见 营业忙乱机制配置.md 第 16 节。
		if (bEnablePrepWindow)
		{
			const float Available = PhaseDelay - 2.f;
			if (Available >= 1.f)
			{
				OpenPrepWindow(FMath::Min(PrepWindowSeconds, Available));
			}
		}
	}

	ScheduleNextSpawn((bInCustomerRush ? GetRushSpawnInterval() : GetEffectiveSpawnInterval()) / GetCoopPressureScale());
	World->GetTimerManager().SetTimer(RushPhaseTimerHandle,
		this, &AGuestManager::AdvanceRushPhase, PhaseDelay, false);
}

void AGuestManager::ShowRushBanner()
{
	HideRushBanner();
	UWorld* World = GetWorld();
	if (!World || !RushBannerClass)
	{
		return;
	}

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC || !PC->IsLocalController())
		{
			continue;
		}
		UUserWidget* Banner = CreateWidget<UUserWidget>(PC, RushBannerClass);
		if (!Banner)
		{
			continue;
		}
		Banner->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UTextBlock* Title = Cast<UTextBlock>(Banner->GetWidgetFromName(TEXT("Txt_Title"))))
		{
			Title->SetText(RushBannerText);
		}
		if (UTextBlock* Description = Cast<UTextBlock>(Banner->GetWidgetFromName(TEXT("Txt_Desc"))))
		{
			Description->SetText(RushBannerDescription);
		}
		for (FName Name : {FName(TEXT("Txt_Countdown")), FName(TEXT("PB_TimeLeft"))})
		{
			if (UWidget* Countdown = Banner->GetWidgetFromName(Name))
			{
				Countdown->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
		if (UImage* Icon = Cast<UImage>(Banner->GetWidgetFromName(TEXT("Icon_Event"))))
		{
			Icon->SetBrushFromTexture(RushBannerIcon);
			Icon->SetVisibility(RushBannerIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
		Banner->AddToPlayerScreen(90);
		Banner->SetDesiredSizeInViewport(FVector2D(600.f, 160.f));
		Banner->SetPositionInViewport(FVector2D(0.f, 60.f), false);
		Banner->SetAlignmentInViewport(FVector2D(0.5f, 0.f));
		// huanglily：设置尺寸/位置会重置锚点，必须最后设置。
		Banner->SetAnchorsInViewport(FAnchors(0.5f, 0.f));
		RushBanners.Add(Banner);
	}
	World->GetTimerManager().SetTimer(RushBannerTimerHandle,
		this, &AGuestManager::HideRushBanner, FMath::Max(RushBannerSeconds, 0.1f), false);
}

void AGuestManager::HideRushBanner()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RushBannerTimerHandle);
	}
	for (UUserWidget* Banner : RushBanners)
	{
		if (Banner)
		{
			Banner->RemoveFromParent();
		}
	}
	RushBanners.Reset();
}

// ==================== 备料窗口（营业忙乱机制配置.md 第 16 节 P0） ====================

float AGuestManager::GetEffectiveSpawnInterval() const
{
	// 只放宽不收紧：配置里把 PrepWindowSpawnInterval 调小也不会让来客变快
	const EKitchenShift Shift = GetGuestPacingShift(*this);
	const UTimeSystem* Clock = BoundTimeSystem.Get();
	const bool bFirstRegularService = Clock && Clock->IsFirstKitchenRevenueDay();
	const float Regular = Shift == EKitchenShift::PlateTurnover || bFirstRegularService ? SpawnInterval * 0.75f : SpawnInterval;
	return bInPrepWindow && Shift != EKitchenShift::PlateTurnover ? FMath::Max(Regular, PrepWindowSpawnInterval) : Regular;
}

float AGuestManager::GetFirstRushDelay() const
{
	const EKitchenShift Shift = GetGuestPacingShift(*this);
	const float Scale = Shift == EKitchenShift::Rush ? 0.6f : Shift == EKitchenShift::PlateTurnover ? 1.75f : 1.f;
	return FMath::Max(FirstRushDelay * Scale, 0.1f);
}

float AGuestManager::GetRushSpawnInterval() const
{
	const EKitchenShift Shift = GetGuestPacingShift(*this);
	const float Scale = Shift == EKitchenShift::Rush ? 0.8f : Shift == EKitchenShift::PlateTurnover ? 2.5f : 1.f;
	return FMath::Max(RushSpawnInterval * Scale, 0.1f);
}

float AGuestManager::GetRushCycleInterval() const
{
	return GetGuestPacingShift(*this) == EKitchenShift::Rush ? RushInterval * 0.8f : RushInterval;
}

bool AGuestManager::IsAdmissionStopped() const
{
	const UTimeSystem* TS = BoundTimeSystem.Get();
	if (!TS || !TS->IsBusinessOpen())
	{
		return false;
	}
	// 距打烊不足配置的经营小时：新客点了单也做不完，干脆不进客
	return TS->IsWaitingForCheckout()
		|| (bStopAdmissionBeforeClose && TS->CloseHour - TS->GetCurrentHour() <= StopAdmissionHoursBeforeClose);
}

float AGuestManager::GetCoopPressureScale() const
{
	const UWorld* World = GetWorld();
	const UBaseGameInstance* GI = World ? Cast<UBaseGameInstance>(World->GetGameInstance()) : nullptr;
	// 本地玩家数 + AI 搭档（单人带搭档测试也按双人压力算）
	const int32 Players = GI ? FMath::Max(GI->GetCoopActorCount(), 1) : 1;
	return 1.f + CoopPressurePerExtraPlayer * (Players - 1);
}

void AGuestManager::OpenPrepWindow(float Seconds)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float Duration = FMath::Max(Seconds > 0.f ? Seconds : PrepWindowSeconds, 1.f);
	bInPrepWindow = true;

	// 在场订单追加超时宽限；窗口内新接的订单由 AOrderSystem::ActivePrepWindowGrace 继承
	ApplyPrepWindowGrace(FMath::Max(0.f, PrepWindowOrderGraceSeconds));
	ShowPrepBanner(Duration);
	OnPrepWindowChanged.Broadcast(true, Duration);

	World->GetTimerManager().SetTimer(PrepWindowTimerHandle,
		this, &AGuestManager::ClosePrepWindow, Duration, false);

	UE_LOG(LogTemp, Log, TEXT("[GuestManager] 备料窗口开启：%.1fs（来客间隔 %.1fs，订单宽限 +%.1fs）"),
		Duration, GetEffectiveSpawnInterval(), PrepWindowOrderGraceSeconds);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Green,
			FString::Printf(TEXT("备料窗口 %.0f 秒 · 可以出门采食材"), Duration));
	}
}

void AGuestManager::ClosePrepWindow()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PrepWindowTimerHandle);
	}
	HidePrepBanner();
	if (!bInPrepWindow)
	{
		return;
	}
	bInPrepWindow = false;
	ApplyPrepWindowGrace(0.f);
	OnPrepWindowChanged.Broadcast(false, 0.f);
	UE_LOG(LogTemp, Log, TEXT("[GuestManager] 备料窗口关闭：来客间隔与订单宽限已还原"));
}

void AGuestManager::ApplyPrepWindowGrace(float Seconds)
{
	if (AOrderSystem* OS = Cast<AOrderSystem>(UGameplayStatics::GetActorOfClass(this, AOrderSystem::StaticClass())))
	{
		OS->SetPrepWindowGrace(Seconds, bInPrepWindow);
	}
}

void AGuestManager::ShowPrepBanner(float Seconds)
{
	HidePrepBanner();
	UWorld* World = GetWorld();
	if (!World || !RushBannerClass)
	{
		return;
	}

	const FText Desc = FText::FromString(
		FString::Printf(TEXT("%s（%.0f 秒）"), *PrepWindowDescription.ToString(), Seconds));

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC || !PC->IsLocalController())
		{
			continue;
		}
		UUserWidget* Banner = CreateWidget<UUserWidget>(PC, RushBannerClass);
		if (!Banner)
		{
			continue;
		}
		Banner->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UTextBlock* Title = Cast<UTextBlock>(Banner->GetWidgetFromName(TEXT("Txt_Title"))))
		{
			Title->SetText(PrepWindowText);
		}
		if (UTextBlock* Description = Cast<UTextBlock>(Banner->GetWidgetFromName(TEXT("Txt_Desc"))))
		{
			Description->SetText(Desc);
		}
		for (FName Name : {FName(TEXT("Txt_Countdown")), FName(TEXT("PB_TimeLeft"))})
		{
			if (UWidget* Countdown = Banner->GetWidgetFromName(Name))
			{
				Countdown->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
		if (UImage* Icon = Cast<UImage>(Banner->GetWidgetFromName(TEXT("Icon_Event"))))
		{
			Icon->SetBrushFromTexture(PrepWindowIcon);
			Icon->SetVisibility(PrepWindowIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
		Banner->AddToPlayerScreen(90);
		Banner->SetDesiredSizeInViewport(FVector2D(600.f, 160.f));
		Banner->SetPositionInViewport(FVector2D(0.f, 60.f), false);
		Banner->SetAlignmentInViewport(FVector2D(0.5f, 0.f));
		// 设置尺寸/位置会重置锚点，必须最后设置
		Banner->SetAnchorsInViewport(FAnchors(0.5f, 0.f));
		PrepBanners.Add(Banner);
	}
	World->GetTimerManager().SetTimer(PrepBannerTimerHandle,
		this, &AGuestManager::HidePrepBanner, FMath::Max(PrepWindowBannerSeconds, 0.1f), false);
}

void AGuestManager::HidePrepBanner()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PrepBannerTimerHandle);
	}
	for (UUserWidget* Banner : PrepBanners)
	{
		if (Banner)
		{
			Banner->RemoveFromParent();
		}
	}
	PrepBanners.Reset();
}

void AGuestManager::ShowBusinessSign(bool bOpen)
{
	HideBusinessSign();
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	bWaitingForOpeningSign = bOpen;
	const float SignDuration = FMath::Max(BusinessSignSeconds, 0.1f);
	BusinessSignDuration = SignDuration;
	BusinessSignStartedAt = World->GetTimeSeconds();
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC || !PC->IsLocalController())
		{
			continue;
		}
		UBusinessSignWidget* Sign = CreateWidget<UBusinessSignWidget>(PC, UBusinessSignWidget::StaticClass());
		if (!Sign)
		{
			continue;
		}
		Sign->InitializeSign(bOpen, SignDuration, BusinessOpenText, BusinessClosedText,
			BusinessOpenDescription, BusinessClosedDescription,
			bOpen ? BusinessOpenSound : BusinessClosedSound, BusinessSignSoundVolume, BusinessSigns.IsEmpty());
		Sign->AddToPlayerScreen(100);
		Sign->SetDesiredSizeInViewport(FVector2D(560.f, 360.f));
		Sign->SetPositionInViewport(FVector2D::ZeroVector, false);
		Sign->SetAlignmentInViewport(FVector2D(0.5f, 0.5f));
		Sign->SetAnchorsInViewport(FAnchors(0.5f, 0.5f));
		BusinessSigns.Add(Sign);
	}
	World->GetTimerManager().SetTimer(BusinessSignTimerHandle,
		this, &AGuestManager::FinishBusinessSign, SignDuration, false);
}

float AGuestManager::GetBusinessSignRemainingSeconds() const
{
	if (BusinessSigns.IsEmpty() || BusinessSignDuration <= 0.f || BusinessSignStartedAt < 0.f
		|| !GetWorld())
	{
		return 0.f;
	}
	return FMath::Max(0.f, BusinessSignDuration - (GetWorld()->GetTimeSeconds() - BusinessSignStartedAt));
}

void AGuestManager::FinishBusinessSign()
{
	const bool bWasOpen = bWaitingForOpeningSign;
	const bool bResumeAdmissions = bWasOpen && !bSpawningPaused;
	HideBusinessSign();
	if (const UTimeSystem* TS = BoundTimeSystem.Get();
		bResumeAdmissions && TS && TS->IsBusinessOpen() && !TS->IsWaitingForCheckout())
	{
		ResumeSpawning();
	}
	OnBusinessSignFinished.Broadcast(bWasOpen);
}

void AGuestManager::HideBusinessSign()
{
	bWaitingForOpeningSign = false;
	BusinessSignStartedAt = -1.f;
	BusinessSignDuration = 0.f;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BusinessSignTimerHandle);
	}
	for (UBusinessSignWidget* Sign : BusinessSigns)
	{
		if (Sign)
		{
			Sign->RemoveFromParent();
		}
	}
	BusinessSigns.Reset();
}

void AGuestManager::PrintSeatStatus()
{
	TArray<AActor*> SeatActors;
	UGameplayStatics::GetAllActorsOfClass(this, AChairSeat::StaticClass(), SeatActors);
	const int32 Total = SeatActors.Num();
	int32 Occupied = 0;
	int32 Free = 0;
	for (AActor* A : SeatActors)
	{
		if (AChairSeat* Seat = Cast<AChairSeat>(A))
		{
			if (Seat->bIsOccupied)
			{
				Occupied++;
				const FString Who = Seat->Occupant ? Seat->Occupant->GetName() : TEXT("???");
				UE_LOG(LogTemp, Log, TEXT("[SeatStatus] 座位 %s 占用中，占用者=%s"), *Seat->GetName(), *Who);
				if (bShowDebugInfo && GEngine)
				{
					GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red,
						FString::Printf(TEXT("[座位] %s 占用 (%s)"), *Seat->GetName(), *Who));
				}
			}
			else
			{
				Free++;
				UE_LOG(LogTemp, Log, TEXT("[SeatStatus] 座位 %s 空闲"), *Seat->GetName());
			}
		}
	}
	UE_LOG(LogTemp, Warning, TEXT("[SeatStatus] 共 %d 个座位：占用 %d，空闲 %d"), Total, Occupied, Free);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 6.f, FColor::Yellow,
			FString::Printf(TEXT("[座位总览] 共%d 占用%d 空闲%d"), Total, Occupied, Free));
	}
}

void AGuestManager::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (bDrawQueueDebug)
	{
		DrawQueueDebug();
	}
	if (bDrawSpawnLeaveDebug)
	{
		DrawSpawnLeaveDebug();
	}
}

void AGuestManager::DrawQueueDebug()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (const USplineComponent* Route = GetArrivalRoute())
	{
		int32 Index = 0;
		for (const AGuestCharacter* Guest : ActiveGuests)
		{
			if (!IsValid(Guest) || Guest->GuestState != EGuestState::AwaitingHost) continue;
			const float Distance = FMath::Max(0.f, Route->GetSplineLength() - Index * FMath::Max(1.f, QueueSpacing));
			const FVector Target = Route->GetLocationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World);
			DrawDebugSphere(World, Target, QueueDebugSphereRadius, 12, FColor::Green);
			DrawDebugString(World, Target + FVector(0, 0, 200),
				FString::Printf(TEXT("#%d"), ++Index), nullptr, FColor::Green, -1.f, true);
		}
		if (WaitingQueue.IsEmpty()) return;
	}
	const FVector Center = GetQueueWanderCenter();
	const FColor AreaColor = FColor(0, 140, 255);

	// 等候徘徊范围：地面上的蓝色圆环（客人会在这个圈内游走）
	const int32 Segments = 48;
	for (int32 i = 0; i < Segments; ++i)
	{
		const float A0 = (2.0f * PI) * static_cast<float>(i) / Segments;
		const float A1 = (2.0f * PI) * static_cast<float>(i + 1) / Segments;
		const FVector P0 = Center + FVector(FMath::Cos(A0), FMath::Sin(A0), 0.0f) * QueueWanderRadius;
		const FVector P1 = Center + FVector(FMath::Cos(A1), FMath::Sin(A1), 0.0f) * QueueWanderRadius;
		DrawDebugLine(World, P0, P1, AreaColor, false, -1.0f, 0, 2.5f);
	}

	// 范围中心
	DrawDebugPoint(World, Center, 14.0f, AreaColor, false, -1.0f);

	// 每个等待客人当前位置：绿色小球 + 与中心的连线 + 序号（0 号最先入座）
	for (int32 i = 0; i < WaitingQueue.Num(); ++i)
	{
		AGuestCharacter* G = WaitingQueue[i];
		if (!IsValid(G))
		{
			continue;
		}

		const FVector Loc = G->GetActorLocation();
		DrawDebugLine(World, Center, Loc, FColor::Green, false, -1.0f, 0, 1.0f);
		DrawDebugSphere(World, Loc, QueueDebugSphereRadius, 12, FColor::Green, false, -1.0f, 0, 3.0f);
		DrawDebugString(World, Loc + FVector(0.0f, 0.0f, QueueDebugSphereRadius + 10.0f),
			FString::Printf(TEXT("#%d"), i), nullptr, FColor::Green, -1.0f, true);
	}
}

void AGuestManager::DrawSpawnLeaveDebug() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	auto DrawRoute = [World](const USplineComponent* Route, FColor Color)
	{
		const float Length = Route->GetSplineLength();
		FVector Previous = Route->GetLocationAtDistanceAlongSpline(0, ESplineCoordinateSpace::World);
		for (float D = 0.f; D < Length; D += 50.f)
		{
			const FVector Next = Route->GetLocationAtDistanceAlongSpline(FMath::Min(D + 50.f, Length), ESplineCoordinateSpace::World);
			DrawDebugLine(World, Previous, Next, Color, false, -1.f, 0, 2.f);
			Previous = Next;
		}
	};
	const USplineComponent* Arrival = GetArrivalRoute();
	const USplineComponent* Departure = GetDepartureRoute();
	if (Arrival) DrawRoute(Arrival, FColor::Green);
	if (Departure) DrawRoute(Departure, FColor::Orange);
	const FVector Spawn = Arrival ? Arrival->GetLocationAtDistanceAlongSpline(0, ESplineCoordinateSpace::World)
		: (SpawnLocation.IsNearlyZero() ? GetActorLocation() : SpawnLocation);
	const FVector Exit = Departure ? Departure->GetLocationAtDistanceAlongSpline(Departure->GetSplineLength(), ESplineCoordinateSpace::World)
		: LeaveLocation;
	DrawDebugSphere(World, Spawn, 50.f, 12, FColor::Green);
	DrawDebugString(World, Spawn + FVector(0, 0, 90), TEXT("Spawn"), nullptr, FColor::Green, -1.f, true);
	if (Departure || !Exit.IsNearlyZero())
	{
		DrawDebugSphere(World, Exit, 50.f, 12, FColor::Orange);
		DrawDebugString(World, Exit + FVector(0, 0, 90), TEXT("Leave"), nullptr, FColor::Orange, -1.f, true);
	}
}

FName AGuestManager::ChooseGuestProfile(FName RequestedId) const
{
	if (!GuestProfileTable || GuestProfileTable->GetRowStruct() != FGuestProfileRow::StaticStruct())
	{
		return NAME_None;
	}
	if (!RequestedId.IsNone())
	{
		const auto* Row = GuestProfileTable->FindRow<FGuestProfileRow>(RequestedId, TEXT("Guest"), false);
		if (Row && !Row->Mesh.IsNull()) return RequestedId;
		UE_LOG(LogTemp, Warning, TEXT("[Guest] Invalid profile %s, using random selection"), *RequestedId.ToString());
	}

	// Weighted reservoir per type. Adding more specials never changes the overall special chance.
	struct FPool
	{
		FName Id;
		double Total = 0;
	};
	FPool Normal, Special;
	GuestProfileTable->ForeachRow<FGuestProfileRow>(TEXT("Guest"), [&](FName Id, const FGuestProfileRow& Row)
	{
		if (Row.Weight <= 0 || Row.Mesh.IsNull()) return;
		FPool& Pool = Row.GuestType == EGuestType::Special ? Special : Normal;
		Pool.Total += Row.Weight;
		if (Pool.Id.IsNone() || FMath::FRand() * Pool.Total < Row.Weight) Pool.Id = Id;
	});
	if (Special.Id.IsNone()) return Normal.Id;
	if (Normal.Id.IsNone()) return Special.Id;
	return SpecialGuestChance >= 1.f || FMath::FRand() < SpecialGuestChance ? Special.Id : Normal.Id;
}

AGuestCharacter* AGuestManager::SpawnGuest()
{
	return SpawnGuestById(NAME_None);
}

AGuestCharacter* AGuestManager::SpawnGuestById(FName GuestProfileId)
{
	if (bWaitingForOpeningSign) return nullptr;

	const ATutorialTaskManager* DayTwoLesson = nullptr;
	for (TActorIterator<ATutorialTaskManager> It(GetWorld()); It; ++It)
	{
		if (It->IsDayTwoServiceLesson()) DayTwoLesson = *It;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	UTimeSystem* Previous = BoundTimeSystem.Get();
	UTimeSystem* TS = BindBusiness();
	if (!TS || !TS->IsBusinessOpen())
	{
		return nullptr;
	}
	if (DayTwoLesson)
	{
		int32 UnservedGuests = 0;
		for (const AGuestCharacter* Guest : ActiveGuests)
		{
			if (IsValid(Guest) && Guest->GuestState != EGuestState::Leaving && Guest->GuestState != EGuestState::Dead)
				++UnservedGuests;
		}
		if (!DayTwoLesson->CanAdmitDayTwoGuest(UnservedGuests)) return nullptr;
	}
	if (!bSpawningPaused && (!bCustomerPacingStarted || TS != Previous))
	{
		ResumeSpawning();
	}

	// 打烊前停止进客：招揽台爆发生成等手动入口也一并拦住（在制客人不受影响）
	if (IsAdmissionStopped())
	{
		if (bShowDebugInfo)
		{
			UE_LOG(LogTemp, Log, TEXT("[GuestManager] SpawnGuest 跳过：距打烊不足 %.1f 小时，已停止进客"), StopAdmissionHoursBeforeClose);
		}
		return nullptr;
	}

	// 每个失败分支都给出明确原因，避免"静默不生成"
	if (!GuestClass)
	{
		if (bShowDebugInfo)
		{
			UE_LOG(LogTemp, Warning, TEXT("[GuestManager] SpawnGuest 失败：GuestClass 未配置"));
			GEngine->AddOnScreenDebugMessage(-1, 5.0f, FColor::Red, TEXT("[Manager] SpawnGuest 失败：GuestClass 未配置"));
		}
		return nullptr;
	}

	if (GuestClass->HasAnyClassFlags(CLASS_Abstract))
	{
		if (bShowDebugInfo)
		{
			UE_LOG(LogTemp, Warning, TEXT("[GuestManager] SpawnGuest 失败：GuestClass(%s) 是抽象类，请指定蓝图子类"), *GuestClass->GetName());
			GEngine->AddOnScreenDebugMessage(-1, 5.0f, FColor::Red, TEXT("[Manager] SpawnGuest 失败：GuestClass 是抽象类"));
		}
		return nullptr;
	}

	if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(World->GetGameInstance()))
	{
		if (GI->curLevelBP)
		{
			AOrderSystem* OS = GI->curLevelBP->orderSystem;
			if (IsValid(OS) && OS->IsStarted && !OS->CanAcceptNewOrder())
			{
				return nullptr;
			}
		}
	}

	// 受到最大在场数量限制（实际容量随声誉/新餐桌道具动态变化）
	const int32 MaxAllowed = GetEffectiveMaxGuests();
	if (ActiveGuests.Num() >= MaxAllowed)
	{
		if (bShowDebugInfo)
		{
			UE_LOG(LogTemp, Log, TEXT("[GuestManager] SpawnGuest 跳过：已达容量上限 %d/%d"), ActiveGuests.Num(), MaxAllowed);
			GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Orange,
				FString::Printf(TEXT("[Manager] 客人已满 %d/%d"), ActiveGuests.Num(), MaxAllowed));
		}
		return nullptr;
	}

	const USplineComponent* Route = GetArrivalRoute();
	FVector Loc = SpawnLocation.IsNearlyZero() ? GetActorLocation() : SpawnLocation;
	FRotator Rot = GetActorRotation();
	if (Route)
	{
		const AGuestCharacter* Ahead;
		const int32 Index = GetReceptionIndex(nullptr, Ahead);
		if (Index * FMath::Max(1.f, QueueSpacing) > Route->GetSplineLength()) return nullptr;
		Loc = Route->GetLocationAtDistanceAlongSpline(0.f, ESplineCoordinateSpace::World);
		// 样条起点可能低于起伏地形：先投影到可行走导航面，再抬高胶囊半高，
		// 否则客人会生成在地面以下被地形卡住，无法沿样条走到门口。
		if (UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(World))
		{
			FNavLocation Projected;
			if (Nav->ProjectPointToNavigation(Loc, Projected, FVector(200.f, 200.f, 500.f)))
			{
				Loc = Projected.Location;
			}
		}
		Loc.Z += GuestClass.GetDefaultObject()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f;
		Rot = Route->GetDirectionAtDistanceAlongSpline(0.f, ESplineCoordinateSpace::World).GetSafeNormal2D().Rotation();
	}
	const double Now = World->GetTimeSeconds();
	if (Now < NextGuestSpawnTime) return nullptr;
	for (const AGuestCharacter* Existing : ActiveGuests)
		if (IsValid(Existing) && FVector::DistSquared2D(Existing->GetActorLocation(), Loc) < FMath::Square(155.f))
			return nullptr;

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.bDeferConstruction = true;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	NextGuestSpawnTime = Now + MinArrivalGap;
	AGuestCharacter* Guest = World->SpawnActor<AGuestCharacter>(GuestClass, Loc, Rot, SpawnParams);
	if (!Guest)
	{
		if (bShowDebugInfo)
		{
			UE_LOG(LogTemp, Warning, TEXT("[GuestManager] SpawnGuest 失败：SpawnActor 返回空（类不可生成 / 世界未就绪）位置=%s"), *Loc.ToString());
			GEngine->AddOnScreenDebugMessage(-1, 5.0f, FColor::Red, TEXT("[Manager] SpawnActor 返回空，客人未生成"));
		}
		return nullptr;
	}

	// 配置离场点，并把管理器回指给客人（用于销毁时反注册）
	Guest->LeaveLocation = LeaveLocation;
	Guest->SetManager(this);

	// 接单方式下发：管理器开关统一覆盖每个生成出的客人
	Guest->OrderAcceptMode = OrderAcceptMode;

	const FName Id = ChooseGuestProfile(GuestProfileId);
	if (!Id.IsNone())
	{
		Guest->InitializeGuestProfile(Id, *GuestProfileTable->FindRow<FGuestProfileRow>(Id, TEXT("Guest")));
	}
	else if (!GuestProfileTable && FMath::FRand() < SpecialGuestChance)
	{
		Guest->GuestType = EGuestType::Special;
	}
	Guest->FinishSpawning(Guest->GetActorTransform(), true);
	if (!IsValid(Guest)) return nullptr;

	ActiveGuests.Add(Guest);

	if (bShowDebugInfo && GEngine)
	{
		// 生成点可视化：绿色球表示客人实际生成位置
		DrawDebugSphere(World, Loc, 40.0f, 12, FColor::Green, false, 3.0f);

		// 检查生成点是否在 NavMesh 上（不在导航范围内的客人将无法寻路移动）
		bool bOnNavMesh = false;
		if (UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World))
		{
			FNavLocation NavLoc;
			bOnNavMesh = NavSys->ProjectPointToNavigation(Loc, NavLoc, FVector(200.f, 200.f, 400.f));
		}

		GEngine->AddOnScreenDebugMessage(-1, 4.0f, FColor::Green,
			FString::Printf(TEXT("[Manager] 生成客人 %s @ %s NavMesh=%s，当前在场 %d/%d"),
				*Guest->GetName(), *Loc.ToString(), bOnNavMesh ? TEXT("是") : TEXT("否(将无法寻路)"),
				ActiveGuests.Num(), MaxAllowed));

		if (!bOnNavMesh)
		{
			UE_LOG(LogTemp, Warning, TEXT("[GuestManager] 生成点 %s 不在 NavMesh 上，客人无法寻路移动（检查 NavMeshBoundsVolume 是否覆盖此区域）"), *Loc.ToString());
		}

		// 客人是否可见（蓝图未挂网格时只有胶囊体，容易"看不见"）
		USkeletalMeshComponent* GuestMesh = Guest->GetMesh();
		const bool bHasMesh = GuestMesh && GuestMesh->GetSkeletalMeshAsset();
		if (!bHasMesh)
		{
			UE_LOG(LogTemp, Warning, TEXT("[GuestManager] 客人 %s 没有骨骼网格体（蓝图里未设置 Mesh），场景中几乎看不见"), *Guest->GetName());
			GEngine->AddOnScreenDebugMessage(-1, 5.0f, FColor::Yellow, TEXT("[Manager] 客人蓝图没有 Mesh，所以看不清"));
		}
	}

	return Guest;
}

int32 AGuestManager::GetEffectiveMaxGuests() const
{
	int32 Base = MaxGuests;
	if (const UWorld* W = GetWorld())
	{
		if (const UBaseGameInstance* GI = Cast<UBaseGameInstance>(W->GetGameInstance()))
		{
			if (GI->economySystem)
			{
				Base += GI->economySystem->GetReputation() / GuestsPerReputation;
				Base += GI->economySystem->GetOwnedItemCount(EconomyShopItemIDs::ExtraTable) * ExtraGuestsPerTable;
			}
			// 员工服务品质 → 额外招客容量（开罗式资源循环：招人/培养 → 吸引更多顾客）
			if (GI->businessSimulation && GI->businessSimulation->StaffSystem)
			{
				Base += GI->businessSimulation->StaffSystem->GetCustomerAttractionBonus();
			}
		}
	}
	// 本地双人：按玩家数放大容量（与来客频率同倍率），最后仍受硬上限约束
	Base = FMath::RoundToInt(Base * GetCoopPressureScale());
	return FMath::Clamp(Base, 0, MaxGuestsHardCap);
}

void AGuestManager::SpawnGuestsBurst(int32 Count)
{
	if (Count <= 0 || !GetWorld()) return;
	PendingBurstGuests = FMath::Clamp(PendingBurstGuests + FMath::Min(Count, MaxGuestsHardCap), 0, MaxGuestsHardCap);
	if (!GetWorldTimerManager().IsTimerActive(BurstTimer)) AdmitBurstGuest();
}

void AGuestManager::AdmitBurstGuest()
{
	if (PendingBurstGuests <= 0) return;
	if (NextGuestSpawnTime <= GetWorld()->GetTimeSeconds())
	{
		if (!SpawnGuest()) { PendingBurstGuests = 0; return; }
		--PendingBurstGuests;
	}
	if (PendingBurstGuests > 0)
		GetWorldTimerManager().SetTimer(BurstTimer, this, &AGuestManager::AdmitBurstGuest,
			FMath::Max(0.05f, float(NextGuestSpawnTime - GetWorld()->GetTimeSeconds())));
}

void AGuestManager::UnregisterGuest(AGuestCharacter* Guest)
{
	// 记录离场时刻：TickSpawn 据此保证下一位客人不会紧接着生成
	if (const UWorld* World = GetWorld())
	{
		LastGuestLeaveWorldTime = World->GetTimeSeconds();
	}
	if (Guest)
	{
		ActiveGuests.Remove(Guest);
		RemoveFromQueue(Guest);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 2.0f, FColor::Yellow,
				FString::Printf(TEXT("[Manager] 客人 %s 离场，当前在场 %d/%d"),
					*Guest->GetName(), ActiveGuests.Num(), GetEffectiveMaxGuests()));
		}
	}

	// 打烊收尾中：每走一位客人就检测一次，全部处理完才真正打烊
	if (bClosingPending)
	{
		CheckClosingFinished();
	}
}

bool AGuestManager::IsGuestNeedKeepOnClose(const AGuestCharacter* Guest) const
{
	if (!IsValid(Guest))
	{
		return false;
	}
	// 已点菜（等餐）/ 正在进食 的客人需要保留：等玩家上完菜，或等待超时离场
	return Guest->HasUnpaidBill() || (bKeepOrderedGuestsOnClose && (Guest->GuestState == EGuestState::WaitingFood
		|| Guest->GuestState == EGuestState::Eating
		|| Guest->CurrentOrder != nullptr));
}

int32 AGuestManager::GetPendingClosingGuestCount() const
{
	int32 Count = 0;
	for (const TObjectPtr<AGuestCharacter>& G : ActiveGuests)
	{
		if (IsGuestNeedKeepOnClose(G.Get()))
		{
			Count++;
		}
	}
	return Count;
}

void AGuestManager::ClearGuestsExcept(const TArray<AGuestCharacter*>& KeepList)
{
	// 收集需要清走的：在场列表 + 排队列表，跳过需要保留的
	TArray<AGuestCharacter*> ToDestroy;
	for (AGuestCharacter* G : ActiveGuests)
	{
		if (IsValid(G) && !KeepList.Contains(G) && !ToDestroy.Contains(G))
		{
			ToDestroy.Add(G);
		}
	}
	for (AGuestCharacter* Q : WaitingQueue)
	{
		if (IsValid(Q) && !KeepList.Contains(Q) && !ToDestroy.Contains(Q))
		{
			ToDestroy.Add(Q);
		}
	}

	for (AGuestCharacter* G : ToDestroy)
	{
		if (IsValid(G))
		{
			// 立刻释放座位再销毁，避免同帧座位仍被判定为占用
			G->ReleaseSeatIfOccupied();
			G->Destroy();
		}
	}

	// 从列表里移除被清走的（保留的仍留在列表中继续等餐/进食）
	ActiveGuests.RemoveAll([&ToDestroy](const TObjectPtr<AGuestCharacter>& G)
	{
		return !IsValid(G.Get()) || ToDestroy.Contains(G.Get());
	});
	WaitingQueue.RemoveAll([&ToDestroy](const TObjectPtr<AGuestCharacter>& G)
	{
		return !IsValid(G.Get()) || ToDestroy.Contains(G.Get());
	});
}

void AGuestManager::CheckClosingFinished()
{
	if (!bClosingPending)
	{
		return;
	}
	if (GetPendingClosingGuestCount() > 0)
	{
		// 还有已点菜的客人没处理完（等玩家上菜 / 等待超时），继续等
		return;
	}
	FinishClosing();
}

void AGuestManager::FinishClosing()
{
	if (!bClosingPending)
	{
		return;
	}
	bClosingPending = false;

	// 兜底超时定时器清掉
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ClosingTimeoutHandle);
	}

	// 真正清场：此时不应再有需要保留的客人
	ClearAllGuests();

	UE_LOG(LogTemp, Log, TEXT("[GuestManager] 打烊收尾完成：已点菜客人全部处理完，真正打烊结束这一天"));
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Cyan, TEXT("[Manager] 客人已全部接待完，今日打烊"));
	}

	OnClosingFinished.Broadcast();
}

void AGuestManager::ClearAllGuests()
{
	// 收集所有需要销毁的客人：在场列表 + 排队等待列表（排队等待的客人可能尚未入座，
	// 但同样需要离开场景；用 Contains 去重，避免重复 Destroy）。
	TArray<AGuestCharacter*> ToDestroy = ActiveGuests;
	for (AGuestCharacter* Queued : WaitingQueue)
	{
		if (IsValid(Queued) && !ToDestroy.Contains(Queued))
		{
			ToDestroy.Add(Queued);
		}
	}

	for (AGuestCharacter* Guest : ToDestroy)
	{
		if (IsValid(Guest))
		{
			// 立刻释放座位，再销毁：避免 Destroy 延迟到帧末才触发 EndPlay 释放，
			// 导致同帧重新生成客人时该座位仍被判定为占用而找不到空位。
			Guest->ReleaseSeatIfOccupied();
			Guest->Destroy();
		}
	}
	ActiveGuests.Empty();
	WaitingQueue.Empty();
}

void AGuestManager::PauseSpawning()
{
	HideRushBanner();
	ClosePrepWindow();
	bSpawningPaused = true;
	bCustomerPacingStarted = false;
	bInCustomerRush = false;
	// 只停用排程驱动；当天已消费的进度保留，同一天重新开门时继续用剩下的排程
	bUseScheduleToday = false;
	NextRushStartTime = 0.0;
	EarlyArrivalIndex = 0;
	EarlyGroupRemaining = 0;
	PendingBurstGuests = 0;
	GetWorldTimerManager().ClearTimer(BurstTimer);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AutoSpawnTimerHandle);
		World->GetTimerManager().ClearTimer(RushPhaseTimerHandle);
	}
}

void AGuestManager::ResumeSpawning()
{
	if (bWaitingForOpeningSign)
	{
		// Defer the requested resume until the opening sign clears.
		bSpawningPaused = false;
		return;
	}

	PauseSpawning();
	UTimeSystem* TS = BindBusiness();
	UWorld* World = GetWorld();
	if (!World || !bAutoSpawn)
	{
		return;
	}

	if (!TS || !TS->IsBusinessOpen())
	{
		if (SpawnInterval > 0.0f)
		{
			bSpawningPaused = false;
			ScheduleNextSpawn(GetEffectiveSpawnInterval());
		}
		return;
	}

	// 当天有排程就直接按表来客；没配行则继续沿用原有节奏
	PrepareArrivalSchedule();
	if (!bUseScheduleToday && SpawnInterval <= 0.0f)
	{
		return;
	}

	bSpawningPaused = false;
	bCustomerPacingStarted = true;

	if (bUseScheduleToday)
	{
		if (TodayArrivals.IsValidIndex(TodayArrivalIndex))
		{
			ScheduleNextSpawn(FMath::Max(0.1f, TodayArrivals[TodayArrivalIndex].IntervalSeconds));
		}
		return;
	}

	const bool bWaitingForFirstGuest = ActiveGuests.IsEmpty();
	const float InitialDelay = FMath::Max(FirstGuestArrivalDelay, 0.1f);
	if (EarlyArrivalPattern.Num() > 0)
	{
		// 先按前期节奏逐位来客；第一次波峰等表走完后由 TickSpawn 启动
		ScheduleNextSpawn(bWaitingForFirstGuest ? InitialDelay : FMath::Max(EarlyArrivalInterval, 0.1f) / GetCoopPressureScale());
		return;
	}
	ScheduleNextSpawn(bWaitingForFirstGuest ? InitialDelay : GetEffectiveSpawnInterval());
	World->GetTimerManager().SetTimer(RushPhaseTimerHandle,
		this, &AGuestManager::AdvanceRushPhase, GetFirstRushDelay(), false);
}

void AGuestManager::PrepareArrivalSchedule()
{
	bUseScheduleToday = false;

	UTimeSystem* TS = BoundTimeSystem.Get();
	if (!bUseArrivalSchedule || !ArrivalScheduleTable || !TS)
	{
		return;
	}

	const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetGameInstance());
	const int32 Today = (GI && GI->seasonSystem) ? GI->seasonSystem->SeasonDay : TS->GetBusinessDayNumber();
	if (Today <= 0)
	{
		return;
	}

	// 同一天内重复开门（打烊后重开 / 切换绑定）不重置已消费进度；跨天再重新读表
	if (Today != ScheduleDayStamp)
	{
		ScheduleDayStamp = Today;
		TodayArrivalIndex = 0;
		TodayArrivals.Reset();

		TArray<FGuestArrivalRow*> Rows;
		ArrivalScheduleTable->GetAllRows<FGuestArrivalRow>(TEXT("GuestManager.ArrivalSchedule"), Rows);
		Rows.RemoveAll([Today](const FGuestArrivalRow* Row) { return !Row || Row->Day != Today || Row->Count <= 0; });
		Rows.StableSort([](const FGuestArrivalRow& A, const FGuestArrivalRow& B)
		{
			return A.ArrivalOrder == B.ArrivalOrder ? A.ArrivalHour < B.ArrivalHour : A.ArrivalOrder < B.ArrivalOrder;
		});

		const float DayHours = FMath::Max(TS->DayEndHour - TS->DayStartHour, 0.01f);
		const float SecondsPerHour = FMath::Max(TS->RealSecondsPerDay, 0.1f) * (TS->IsFirstKitchenRevenueDay() ? 1.75f : 1.f) / DayHours;
		float PreviousHour = Rows.IsEmpty() ? 0.f : Rows[0]->ArrivalHour;
		for (const FGuestArrivalRow* Row : Rows)
		{
			FGuestArrivalRuntime& Runtime = TodayArrivals.AddDefaulted_GetRef();
			Runtime.IntervalSeconds = Row->ArrivalOrder > 0
				? Row->ArrivalIntervalSeconds : (Row->ArrivalHour - PreviousHour) * SecondsPerHour;
			Runtime.Remaining = Row->Count;
			Runtime.GuestProfileId = Row->GuestProfileId;
			PreviousHour = Row->ArrivalHour;
		}
		bScheduleConfiguredToday = TodayArrivals.Num() > 0;

		if (bShowDebugInfo)
		{
			UE_LOG(LogTemp, Log, TEXT("[GuestManager] 第 %d 天来客排程：%d 条%s"),
				Today, TodayArrivals.Num(), bScheduleConfiguredToday ? TEXT("") : TEXT("（未配置，回退间隔/波峰节奏）"));
		}
	}

	bUseScheduleToday = bScheduleConfiguredToday;
}

void AGuestManager::TickArrivalSchedule()
{
	if (!TodayArrivals.IsValidIndex(TodayArrivalIndex))
	{
		return;
	}

	FGuestArrivalRuntime& Next = TodayArrivals[TodayArrivalIndex];
	if ((MaxUnorderedGuestsBeforePause > 0 && GetUnorderedGuestCount() >= MaxUnorderedGuestsBeforePause)
		|| !SpawnGuestById(Next.GuestProfileId))
	{
		ScheduleNextSpawn(FMath::Max(SpawnRetryDelay, 0.1f) / GetCoopPressureScale());
		return;
	}

	if (--Next.Remaining > 0)
	{
		Next.IntervalSeconds = MinArrivalGap;
		ScheduleNextSpawn(MinArrivalGap);
		return;
	}

	++TodayArrivalIndex;
	if (TodayArrivals.IsValidIndex(TodayArrivalIndex))
	{
		ScheduleNextSpawn(FMath::Max(MinArrivalGap, TodayArrivals[TodayArrivalIndex].IntervalSeconds));
	}
}

FVector AGuestManager::GetQueueWanderCenter() const
{
	// 等候徘徊区就以管理器位置为中心（旋转/移动管理器即可调整等候区域）
	return GetActorLocation();
}

int32 AGuestManager::EnqueueGuest(AGuestCharacter* Guest)
{
	if (!Guest)
	{
		return -1;
	}

	// 已在队列中则先移除，重新排到队尾
	WaitingQueue.Remove(Guest);
	WaitingQueue.Add(Guest);

	const int32 Index = WaitingQueue.Num() - 1;
	Guest->QueueIndex = Index;

	// 不再等距排队：让客人在管理器附近的范围内随机徘徊（走走停停）。
	// 用寻路而非传送，动作更自然；目标点会在徘徊逻辑里投影到 NavMesh。
	Guest->StartWaitingWander(GetQueueWanderCenter(), QueueWanderRadius,
		QueueWanderPauseMin, QueueWanderPauseMax);

	if (bShowDebugInfo)
	{
		UE_LOG(LogTemp, Log, TEXT("[GuestManager] 客人 %s 入队，序号 %d，队列长度 %d，开始在半径 %.0f 内徘徊"),
			*Guest->GetName(), Index, WaitingQueue.Num(), QueueWanderRadius);
	}
	return Index;
}

void AGuestManager::RemoveFromQueue(AGuestCharacter* Guest)
{
	if (Guest && WaitingQueue.Remove(Guest) > 0)
	{
		RefreshQueueSlots();
	}
}

void AGuestManager::RefreshQueueSlots()
{
	// 排队序号仅用于记录先后顺序（提升时按列表顺序取队首），不再摆放位置
	for (int32 i = 0; i < WaitingQueue.Num(); ++i)
	{
		AGuestCharacter* G = WaitingQueue[i];
		if (IsValid(G))
		{
			G->QueueIndex = i;
		}
	}
}

void AGuestManager::OnSeatFreed()
{
	while (WaitingQueue.Num() > 0)
	{
		AGuestCharacter* Next = WaitingQueue[0];
		WaitingQueue.RemoveAt(0);

		// 跳过已失效的条目
		if (!IsValid(Next))
		{
			continue;
		}

		RefreshQueueSlots();

		if (bShowDebugInfo)
		{
			UE_LOG(LogTemp, Log, TEXT("[GuestManager] 座位空出，提升队首客人 %s 入座，剩余等待 %d"),
				*Next->GetName(), WaitingQueue.Num());
		}

		Next->PromoteFromQueue();
		return;
	}
}

void AGuestManager::HandleQueueTimeout(AGuestCharacter* Guest)
{
	RemoveFromQueue(Guest);

	if (const UWorld* W = GetWorld())
	{
		if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(W->GetGameInstance()))
		{
			// 排队超时也算一次“到店未服务”，计入赛季日评级（与是否扣声誉无关）
			if (GI->seasonSystem)
			{
				GI->seasonSystem->NotifyGuestQueueTimeout();
			}

			if (ReputationPenaltyOnWaitTimeout != 0 && GI->economySystem)
			{
				GI->economySystem->AddReputation(-ReputationPenaltyOnWaitTimeout);

				UE_LOG(LogTemp, Log, TEXT("[GuestManager] 客人排队超时离场，声誉 -%d（当前 %d）"),
					ReputationPenaltyOnWaitTimeout, GI->economySystem->GetReputation());

				if (bShowDebugInfo && GEngine)
				{
					GEngine->AddOnScreenDebugMessage(-1, 4.0f, FColor::Red,
						FString::Printf(TEXT("[Manager] 客人等待超时，声誉 -%d（当前 %d）"),
							ReputationPenaltyOnWaitTimeout, GI->economySystem->GetReputation()));
				}
			}
		}
	}
}

void AGuestManager::ShowClosingSignDuringCheckout()
{
	ShowBusinessSign(false);
	bClosingSignShownDuringCheckout = true;
}

void AGuestManager::OnBusinessOpenChanged(bool bOpen)
{
	if (bOpen || !bClosingSignShownDuringCheckout)
	{
		ShowBusinessSign(bOpen);
	}
	bClosingSignShownDuringCheckout = false;
	if (bOpen)
	{
		// 新一次营业的首客不应被上一日离场冷却延后。
		LastGuestLeaveWorldTime = -1.0;
		PauseSpawning();
		// 开门营业：恢复自动生成客人（前提是 bAutoSpawn 开启）
		ResumeSpawning();
		// 新一天开始：清掉上一日残留的打烊收尾状态
		bClosingPending = false;
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(ClosingTimeoutHandle);
		}
		return;
	}

	// 打烊：先停止生成新客人（不再有新客进场）
	PauseSpawning();

	// 打烊时没做完的单按失败结算（扣分并让客人离场），不留到明天、也不静默吞掉
	if (UWorld* World = GetWorld())
	{
		if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(World->GetGameInstance()))
		{
			AOrderSystem* OS = GI->curLevelBP ? GI->curLevelBP->orderSystem : nullptr;
			if (IsValid(OS))
			{
				OS->FailAllPendingOrders();
			}
		}
	}

	// 保留"已点菜"的客人：等玩家把菜上完，或客人等待超时离场，才真正打烊结束这一天
	{
		TArray<AGuestCharacter*> KeepList;
		for (AGuestCharacter* G : ActiveGuests)
		{
			if (IsGuestNeedKeepOnClose(G))
			{
				KeepList.Add(G);
			}
		}
		// 排队中但已点单的（理论上不会，保险起见也保留）
		for (AGuestCharacter* Q : WaitingQueue)
		{
			if (IsGuestNeedKeepOnClose(Q) && !KeepList.Contains(Q))
			{
				KeepList.Add(Q);
			}
		}

		if (KeepList.Num() > 0)
		{
			bClosingPending = true;

			// 清走不需要保留的客人（未点单/排队/进场中），已点菜的留在座位上继续等餐
			ClearGuestsExcept(KeepList);

			UE_LOG(LogTemp, Log, TEXT("[GuestManager] 已打烊：保留 %d 位已点菜客人，等上完菜或等待超时后才真正结束这一天"),
				KeepList.Num());
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Yellow,
					FString::Printf(TEXT("[Manager] 打烊：还有 %d 位客人尚未离店，请完成接待和收银"), KeepList.Num()));
			}

			// 兜底：避免客人异常卡住导致永远打不了烊
			if (ClosingMaxWaitTime > 0.f)
			{
				if (UWorld* World = GetWorld())
				{
					World->GetTimerManager().SetTimer(ClosingTimeoutHandle,
						FTimerDelegate::CreateWeakLambda(this, [this]()
						{
							for (const auto& Customer : ActiveGuests)
								if (IsValid(Customer) && Customer->HasUnpaidBill()) return;
							if (bClosingPending)
							{
								UE_LOG(LogTemp, Warning,
									TEXT("[GuestManager] 打烊收尾超时(%.0fs)，强制结束这一天"), ClosingMaxWaitTime);
								FinishClosing();
							}
						}),
						ClosingMaxWaitTime, false);
				}
			}
			return;
		}
	}

	// 没有需要保留的客人：直接真正清场完成打烊
	bClosingPending = true;
	FinishClosing();
}
