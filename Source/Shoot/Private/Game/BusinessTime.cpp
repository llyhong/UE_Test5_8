// Fill out your copyright notice in the Description page of Project Settings.

#include "Game/BusinessTime.h"
#include "Engine/Engine.h"
#include "Engine/DirectionalLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Game/BaseGameInstance.h"
#include "Game/BusinessSimulation.h"
#include "Game/TutorialTaskManager.h"
#include "NPC/GuestManager.h"
#include "NPC/GuestCharacter.h"

ESeason UTimeSystem::SeasonFromMonth(int32 InMonth, int32 InMonthsPerSeason)
{
	const int32 PerSeason = FMath::Clamp(InMonthsPerSeason, 1, 12);
	const int32 MonthIndex = FMath::Clamp(InMonth, 1, 12) - 1;
	const int32 SeasonIndex = (MonthIndex / PerSeason) % 4;
	return static_cast<ESeason>(SeasonIndex);
}

FString UTimeSystem::GetSeasonName() const
{
	switch (GetSeason())
	{
	case ESeason::Spring: return TEXT("春");
	case ESeason::Summer: return TEXT("夏");
	case ESeason::Autumn: return TEXT("秋");
	case ESeason::Winter: return TEXT("冬");
	default: return TEXT("春");
	}
}

void UTimeSystem::Init()
{
	Year = FMath::Max(1, StartYear);
	Month = FMath::Clamp(StartMonth, 1, 12);
	Day = FMath::Clamp(StartDay, 1, DaysPerMonth);
	Accum = 0.f;
	DayProgress = 0.f;
	CurrentSeason = SeasonFromMonth(Month, MonthsPerSeason);
	// Init 仍保持打烊，首个 Tick 经 OpenBusiness 广播，不能跳过 UI / 客流的开门通知。
	bIsBusinessOpen = false;
	bBusinessClosedForDay = false;
	bEndOfDayReached = false;
	bWaitingForCheckout = false;
	bFinishDayPending = false;
	bGoalDrivenBusiness = false;
	bNightVisualsForced = false;
	UpdateSun();
}

void UTimeSystem::AdvanceDays(int32 Days)
{
	Days = FMath::Max(0, Days);
	for (int32 i = 0; i < Days; ++i)
	{
		AdvanceOneDay();
	}
	if (Days > 0)
	{
		UpdateBusinessState();
		UpdateSun();
	}
}

void UTimeSystem::AdvanceOneDay(bool bResetDayProgress)
{
	// huanglily：先广播旧日打烊，再回绕经营时钟 / 日期；不取消 GuestManager 的旧日收尾。
	CloseBusiness();
	if (bResetDayProgress)
	{
		bGoalDrivenBusiness = false;
		Accum = 0.0;
		DayProgress = 0.f;
	}
	bBusinessClosedForDay = false;

	// 季节以日期换算出的值为准（而非缓存字段）：读档后缓存可能滞后，也不影响换季判定
	const ESeason PrevSeason = GetSeason();
	const int32 PrevMonth = Month;
	const int32 PrevYear = Year;

	Day++;
	if (Day > DaysPerMonth)
	{
		Day = 1;
		Month++;
		if (Month > 12)
		{
			Month = 1;
			Year++;
		}
	}

	// 季节先于"新的一天"广播：野外采集物在换季时先清掉上一季的，再按新季节补齐
	const ESeason NewSeason = GetSeason();
	if (NewSeason != PrevSeason)
	{
		CurrentSeason = NewSeason;
		OnSeasonChanged.Broadcast(PrevSeason, NewSeason);
	}

	OnDayChanged.Broadcast(Year, Month, Day);
	if (Month != PrevMonth)
	{
		OnMonthChanged.Broadcast(Year, Month, Day);
	}
	if (Year != PrevYear)
	{
		OnYearChanged.Broadcast(Year, Month, Day);
	}
}

bool UTimeSystem::IsFirstKitchenRevenueDay() const
{
	const UBaseGameInstance* GI = GetTypedOuter<UBaseGameInstance>();
	return GetBusinessDayNumber() == FirstKitchenRevenueDay && GI && GI->GetWorld()
		&& UGameplayStatics::GetCurrentLevelName(GI->GetWorld()) == TEXT("Kitchen_New");
}

double UTimeSystem::GetEffectiveDaySeconds() const
{
	// Give the first full service enough time for several rounds of plate washing.
	return RealSecondsPerDay * (IsFirstKitchenRevenueDay() ? 1.75 : 1.0);
}

void UTimeSystem::Tick(float DeltaTime)
{
	if (bWaitingForCheckout)
	{
		if (!HasUnfinishedGuests())
		{
			// 账单清空：此刻才真正关店（熄灯 / 切 HUD / 清场），再走结算
			if (bIsBusinessOpen)
			{
				ReallyCloseBusiness();
			}
			else
			{
				FinishDayAfterCheckout();
			}
		}
		// 视觉仍跟随冻结的经营时钟，保持营业中的灯光
		UpdateSun();
		return;
	}
	const float SafeDeltaTime = FMath::Max(0.f, DeltaTime);
	UpdateBusinessState();

	const bool bPreparing = IsFrozenPreparation();
	if (!bPausedState && !bPreparing && !bGoalDrivenBusiness && bAutoAdvance && RealSecondsPerDay > 0.f)
	{
		const double DaySeconds = GetEffectiveDaySeconds();
		double RemainingSeconds = SafeDeltaTime;
		// 分日处理大 Delta：每个旧日结束前都必须打烊，不能回绕后仍带着上一日的营业状态。
		while (RemainingSeconds > 0.0)
		{
			const double Step = FMath::Min(RemainingSeconds, FMath::Max(0.0, DaySeconds - Accum));
			Accum += Step;
			RemainingSeconds -= Step;
			DayProgress = static_cast<float>(FMath::Clamp(Accum / DaySeconds, 0.0, 1.0));
			UpdateBusinessState();

			// 到点打烊会暂停时钟并等待玩家确认：本帧不再把剩余时间推进到跨天
			if (bEndOfDayReached || bWaitingForCheckout)
			{
				break;
			}

			if (Accum >= DaySeconds)
			{
				AdvanceOneDay(true);
				UpdateBusinessState();
			}
		}
	}

	// 太阳 / 天空的视觉时间始终等于经营时钟，不再因营业状态锁时。
	UpdateSun();

	if (bShowDebugInfo && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 0.2f, FColor::White,
			FString::Printf(TEXT("[Time] %d-%02d-%02d (%.0f%%)"), Year, Month, Day, DayProgress * 100.f));
	}
}

void UTimeSystem::UpdateBusinessState()
{
	// 到点关店：CloseBusiness 内部会先检查未结账的客人，有则保持营业态等收款
	if (bIsBusinessOpen && GetCurrentHour() >= CloseHour)
	{
		CloseBusiness();
	}

	// 玩家提前手动打烊：到了正常打烊点也进入日结流程，避免当天结算拖到午夜
	if (!bEndOfDayReached && !bWaitingForCheckout && bBusinessClosedForDay && !bIsBusinessOpen && GetCurrentHour() >= CloseHour - 0.01f)
	{
		bNightVisualsForced = true;
		// 到点无客情况下本就未开过门：也要弹 CLOSED 翻牌，等翻牌结束才结算
		OnBusinessOpenChanged.Broadcast(false);
		FinishDayAfterCheckout();
	}

	if (bAutoOpenBusiness && !bIsBusinessOpen && !bBusinessClosedForDay
		&& IsWithinBusinessHours() && !HasPendingClosingGuests())
	{
		OpenBusiness();
	}
}

bool UTimeSystem::HasUnfinishedGuests() const
{
	const auto* GI = GetTypedOuter<UBaseGameInstance>();
	UWorld* World = GI ? GI->GetWorld() : nullptr;
	if (!World) return false;
	for (TActorIterator<AGuestCharacter> It(World); It; ++It)
	{
		const AGuestCharacter* Guest = *It;
		if (!IsValid(Guest)) continue;
		// 到 9 点打烊时，只要还有“已经被接待进入店里”的客人，就不弹结算界面；
		// 包括刚进门、带位中、已入座、等餐、进食、等结账等所有在场状态，
		// 排除门外排队 / 等招呼，以及正在离场 / 已销毁的客人。
		const EGuestState State = Guest->GuestState;
		if (State == EGuestState::Waiting || State == EGuestState::AwaitingHost
			|| State == EGuestState::Leaving || State == EGuestState::Dead) continue;
		if (Guest->HasUnpaidBill() || Guest->CurrentOrder != nullptr || Guest->SeatActor != nullptr
			|| State == EGuestState::WalkingIn || State == EGuestState::FollowingHost
			|| State == EGuestState::Seated || State == EGuestState::WaitingOrder
			|| State == EGuestState::WaitingFood || State == EGuestState::Eating
			|| State == EGuestState::ReadingMenu || State == EGuestState::PullingChair
			|| State == EGuestState::WalkingToCashier || State == EGuestState::WaitingToPay)
		{
			return true;
		}
	}
	return false;
}

void UTimeSystem::FinishDayAfterCheckout()
{
	bPausedState = true;
	bWaitingForCheckout = HasUnfinishedGuests();
	bEndOfDayReached = !bWaitingForCheckout;
	if (bEndOfDayReached) OnBusinessDayEnded.Broadcast();
}

bool UTimeSystem::HasPendingClosingGuests() const
{
	const UBaseGameInstance* GI = GetTypedOuter<UBaseGameInstance>();
	UWorld* World = GI ? GI->GetWorld() : nullptr;
	if (!World)
	{
		return false;
	}
	// 管理器通常只有一个；迭代时发现 pending 即返回，不构造每帧 GetAllActors 的大数组。
	for (TActorIterator<AGuestManager> It(World); It; ++It)
	{
		if (IsValid(*It) && It->IsClosingPending())
		{
			return true;
		}
	}
	return false;
}

bool UTimeSystem::IsBusinessVisualFocusActive() const
{
	return bStabilizeBusinessLighting && (bIsBusinessOpen || HasPendingClosingGuests());
}

bool UTimeSystem::IsWithinBusinessHours() const
{
	const float h = GetCurrentHour();
	return h >= OpenHour && h < CloseHour;
}

bool UTimeSystem::OpenBusiness()
{
	if (bEndOfDayReached || bWaitingForCheckout) return false;
	if (bIsBusinessOpen)
	{
		bBusinessClosedForDay = false;
		return true; // 已营业，幂等
	}
	if (!(OpenHour >= DayStartHour && OpenHour < DayEndHour && OpenHour < CloseHour))
	{
		UE_LOG(LogTemp, Warning, TEXT("[TimeSystem] Invalid opening hour %.2f (day %.2f to %.2f, closes %.2f)"),
			OpenHour, DayStartHour, DayEndHour, CloseHour);
		return false;
	}
	const auto* GI = GetTypedOuter<UBaseGameInstance>();
	if (UWorld* World = GI ? GI->GetWorld() : nullptr)
	{
		for (TActorIterator<ATutorialTaskManager> It(World); It; ++It)
		{
			FText Reason;
			if (!It->CanOpenForTutorial(Reason)) return false;
		}
	}
	DayProgress = (OpenHour - DayStartHour) / (DayEndHour - DayStartHour);
	Accum = DayProgress * GetEffectiveDaySeconds();
	bBusinessClosedForDay = false;
	bIsBusinessOpen = true;
	bNightVisualsForced = false;
	UpdateSun();
	UE_LOG(LogTemp, Warning, TEXT("[TimeSystem] >>> 开门营业！当前小时=%.2f（调用来源可能是玩家按 E 或蓝图）"), GetCurrentHour());
	OnBusinessOpenChanged.Broadcast(true);
	return true;
}

void UTimeSystem::EnterCheckoutHold()
{
	if (bWaitingForCheckout) return;
	bWaitingForCheckout = true;
	// 冻结经营时钟，但保持 bIsBusinessOpen：灯 / HUD / 客人流转都还在营业态
	bPausedState = true;
	if (GetCurrentHour() >= CloseHour)
	{
		OnClosingTimeWithGuests.Broadcast();
	}
	UE_LOG(LogTemp, Warning, TEXT("[TimeSystem] 店内还有已接待的客人：保持营业中，不弹打烊结算，等客人全部离店后才真正打烊"));
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 6.f, FColor::Yellow,
			TEXT("[营业] 店内还有客人 —— 请完成接待，客人全部离店后才打烊结算"));
	}
}

void UTimeSystem::ReallyCloseBusiness()
{
	bIsBusinessOpen = false;
	// huanglily：账单清空后才真正打烊；此刻才熄灯、切 HUD、广播并结算
	bEndOfDayReached = bFinishDayPending || (GetCurrentHour() >= CloseHour - 0.01f);
	bNightVisualsForced = true;
	if (bEndOfDayReached)
	{
		bPausedState = true;
	}

	UE_LOG(LogTemp, Warning, TEXT("[TimeSystem] <<< 真正打烊（结清后）%s"), bEndOfDayReached ? TEXT("，今日营业结束") : TEXT(""));
	OnBusinessOpenChanged.Broadcast(false);

	if (bEndOfDayReached)
	{
		FinishDayAfterCheckout();
	}
	bFinishDayPending = false;
}

void UTimeSystem::CloseBusiness()
{
	// 即使当前已打烊，显式关门也抑制当日自动营业；下一日或成功的显式开门才解除。
	bBusinessClosedForDay = true;
	if (!bIsBusinessOpen)
	{
		return;
	}

	// 到点先翻打烊牌，继续接待店内客人，由 Tick 在全部离店后关店结算。
	if (HasUnfinishedGuests())
	{
		EnterCheckoutHold();
		return;
	}

	ReallyCloseBusiness();
}

bool UTimeSystem::FinishBusinessDayEarly()
{
	if (!bIsBusinessOpen || bEndOfDayReached || bWaitingForCheckout) return false;
	// 提前结束的请求先挂起；还有客人没结账时 CloseBusiness 会转为等待，收完钱才真正关店结算
	bFinishDayPending = true;
	CloseBusiness();
	return true;
}

void UTimeSystem::BeginNextBusinessDay()
{
	if (!bEndOfDayReached)
	{
		return;
	}

	bEndOfDayReached = false;
	bFinishDayPending = false;
	bNightVisualsForced = false;
	bPausedState = false;

	// 日结算已在打烊时完成：本次日期推进只换日 / 广播 OnDayChanged，不再重复结算
	if (UBaseGameInstance* GI = GetTypedOuter<UBaseGameInstance>())
	{
		if (GI->businessSimulation)
		{
			GI->businessSimulation->SkipNextDaySettlement();
		}
	}

	AdvanceOneDay(true);
	UpdateBusinessState();
	UpdateSun();
}

void UTimeSystem::SetWeatherSunModifiers(float InIntensityScale, FLinearColor InColorTint)
{
	WeatherSunIntensityScale = FMath::Max(0.f, InIntensityScale);
	WeatherSunColorTint = InColorTint;
}

float UTimeSystem::GetVisualHour() const
{
	// 打烊后强制夜色：即使常亮白天，也让整张场景暗下来，和“营业结束”状态一致
	if (bNightVisualsForced)
	{
		return 23.f;
	}

	const float Hour = GetCurrentHour();
	if (!bAlwaysDaylight)
	{
		return Hour;
	}
	// huanglily：常亮白天把视觉时间钳在白天段内，营业时钟照常推进只用于经营/UI
	const float DayLen = FMath::Max(0.001f, SunsetHour - SunriseHour);
	return SunriseHour + DayLen * FMath::Clamp(AlwaysDaylightTimeOfDay, 0.f, 1.f);
}

void UTimeSystem::UpdateSun()
{
	if (!bDriveSun || IsValid(StylizedSkyActor) || !SunLight)
	{
		return;
	}

	UDirectionalLightComponent* DLC = Cast<UDirectionalLightComponent>(SunLight->GetLightComponent());
	if (!DLC)
	{
		return;
	}

	// 太阳由时间系统驱动旋转，组件 Mobility 必须为 Movable；
	// 关卡里忘了设时（如 Kitchen_New 的 LightSource）在此自动纠正一次，避免 PIE 反复报警告。
	if (DLC->Mobility != EComponentMobility::Movable)
	{
		DLC->SetMobility(EComponentMobility::Movable);
	}

	// 常亮白天时 GetVisualHour 返回固定的上午时刻，太阳角度/颜色/强度也随之固定
	const float Hour = GetVisualHour();
	const bool bIsDay = Hour > SunriseHour && Hour < SunsetHour;

	// 太阳高度系数：白天为 sin 曲线（0 在地平线，1 在正午），夜晚 < 0（在地平线下）
	float Height01 = 0.f;
	if (bIsDay)
	{
		const float DayLen = FMath::Max(0.001f, SunsetHour - SunriseHour);
		const float x = (Hour - SunriseHour) / DayLen; // 0..1
		Height01 = FMath::Sin(x * PI);                  // 0..1..0
	}
	else
	{
		Height01 = -1.f;
	}

	// 强度：夜晚取 NightIntensity，白天在 Night~Noon 之间随高度过渡
	const float Intensity = bIsDay
		? FMath::GetMappedRangeValueClamped(FVector2D(0.f, 1.f), FVector2D(NightIntensity, NoonIntensity), Height01)
		: NightIntensity;
	DLC->SetIntensity(Intensity * FMath::Max(0.f, WeatherSunIntensityScale));

	// 颜色：夜晚 NightColor；白天由 SunsetColor（地平线暖橙）到 NoonColor（正午偏白）过渡
	const FLinearColor Color = bIsDay
		? FLinearColor::LerpUsingHSV(SunsetColor, NoonColor, FMath::Clamp(Height01, 0.f, 1.f))
		: NightColor;
	// 天气染色（阴雨压冷 / 沙尘压黄），晴天为白色不影响原色
	DLC->SetLightColor(Color * WeatherSunColorTint);

	// 方向：太阳在天空中的位置（Z 为上）。白天按高度 / 方位插值，夜晚压到很低角度（强度已近 0，仅占位）
	const float ElevDeg = FMath::Clamp(Height01, 0.f, 1.f) * 90.f; // 0~90°
	const float x = bIsDay ? (Hour - SunriseHour) / FMath::Max(0.001f, SunsetHour - SunriseHour) : 0.5f;
	const float AzimDeg = FMath::GetMappedRangeValueClamped(FVector2D(0.f, 1.f), FVector2D(-90.f, 90.f), x);
	const float ElevRad = FMath::DegreesToRadians(ElevDeg);
	const float AzimRad = FMath::DegreesToRadians(AzimDeg);
	const FVector ToSun = FVector(
		FMath::Cos(ElevRad) * FMath::Sin(AzimRad),
		FMath::Cos(ElevRad) * FMath::Cos(AzimRad),
		FMath::Sin(ElevRad)
	).GetSafeNormal();
	// 平行光没有 SetDirection：其光照沿组件本地 +X 轴（前进方向）传播，太阳在天上则光朝 -ToSun 照射，
	// 故用旋转让组件 X 轴对齐传播方向（-ToSun）。
	DLC->SetWorldRotation(FRotationMatrix::MakeFromX(-ToSun).Rotator());
}
