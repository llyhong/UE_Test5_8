#include "NPC/GuestCharacter.h"
#include "NPC/GuestManager.h"
#include "Components/SplineComponent.h"
#include "UI/SeatingLabelComponent.h"
#include "NPC/ChairSeat.h"
#include "NPC/GuestAIController.h"
#include "Machine/GateCounter.h"
#include "Game/TutorialTaskManager.h"
#include "ShootCharacter.h"
#include "Game/BaseGameInstance.h"
#include "Game/BaseLevelBP.h"
#include "Game/OrderSystem.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

void AGuestCharacter::AwaitReception()
{
	auto* AI = Cast<AGuestAIController>(GetController());
	UE_LOG(LogTemp, Warning, TEXT("[Reception] %s AwaitReception AI=%s"), *GetName(), AI ? TEXT("ok") : TEXT("null"));
	if (!AI) return;
	AI->StopWander();
	ReleaseSeatIfOccupied();
	// 每桌都由玩家亲自接单。客人看完菜单后停在 WaitingOrder，
	// 玩家靠近餐桌按 E 才会向订单系统提交这桌订单。
	OrderAcceptMode = EGuestOrderAcceptMode::NeedPlayerAccept;
	SetGuestState(EGuestState::AwaitingHost);
	SetActorTickEnabled(true);
	bArrivedAtDoor = false;
	MovementCheck = 0.f;
	RouteDistance = 0.f;
	BestWaypointDistance = BIG_NUMBER;
	RouteStalledTime = 0.f;
	CachedGoalRouteDistance = -1.f;
	ReceptionFront = GetActorLocation();
	ReceptionYaw = GetActorRotation().Yaw;
	if (IsValid(Manager) && Manager->GetArrivalRoute())
	{
		// If the host disconnected, walk back to the door instead of restarting at the spawn point.
		if (bRangBell) RouteDistance = Manager->GetArrivalRoute()->GetSplineLength();
		return;
	}
	for (TActorIterator<AGateCounter> Gate(GetWorld()); Gate; ++Gate)
	{
		const FVector Door = Gate->GetActorLocation();
		FVector Outside = (GetActorLocation() - Door).GetSafeNormal2D();
		if (Outside.IsNearlyZero()) Outside = Gate->GetActorForwardVector();
		ReceptionFront = Door + Outside * 95.f;
		ReceptionYaw = (-Outside).Rotation().Yaw;
		break;
	}
}

bool AGuestCharacter::Follows(const AShootCharacter* Player) const
{
	return Player && GuestState == EGuestState::FollowingHost && Host.Get() == Player;
}

void AGuestCharacter::RequestSeatOnArrival()
{
	if (FMath::FRand() >= WindowRequestChance) return;
	for (TActorIterator<AChairSeat> Seat(GetWorld()); Seat; ++Seat)
	{
		if (!Seat->IsWindowSeat() || !Seat->CanOccupy()) continue;
		bWantsWindowSeat = true;
		SeatSpeech->SetLabel(NSLOCTEXT("GuestSeating", "Request", "今天还想坐窗边。"), true);
		return;
	}
}

bool AGuestCharacter::CanGreet(const AShootCharacter* Player) const
{
	if (!IsValid(Player) || GuestState != EGuestState::AwaitingHost || !bArrivedAtDoor) return false;
	const AGuestCharacter* Ahead = nullptr;
	if (IsValid(Manager))
	{
		if (Manager->GetReceptionIndex(this, Ahead) != 0) return false;
		// The previous head may have been greeted this frame, before we started moving up.
		const USplineComponent* Route = Manager->GetArrivalRoute();
		if (Route && RouteDistance < Route->GetSplineLength()) return false;
	}
	return FVector::DistSquared(GetActorLocation(), Player->GetActorLocation()) <= FMath::Square(170.f);
}

bool AGuestCharacter::Greet(AShootCharacter* Player)
{
	if (!CanGreet(Player)) return false;
	for (TActorIterator<AGuestCharacter> Other(GetWorld()); Other; ++Other)
		if (Other->Follows(Player)) return false;
	Host = Player;
	SetGuestState(EGuestState::FollowingHost);
	GreetingMeshRotation = GetMesh()->GetRelativeRotation();
	SetActorRotation((Player->GetActorLocation() - GetActorLocation()).GetSafeNormal2D().Rotation());
	MovementCheck = 0.f;
	return true;
}

bool AGuestCharacter::OfferSeat(AShootCharacter* Player, AChairSeat* Seat)
{
	if (!Follows(Player) || !IsValid(Seat) || !Seat->InteractionSphere->IsOverlappingActor(Player)
		|| !Seat->CanOccupy() || !Seat->Occupy(this)) return false;
	SeatActor = Seat;
	if (bWantsWindowSeat && Seat->IsWindowSeat())
	{
		// 满足窗边偏好：打上标记，结算时发放一笔独立于准时的“窗边满意”奖励，
		// 让玩家真切感到“安排到窗边”比随便找个位子更值。
		bWindowRequestFulfilled = true;
		Satisfaction = 1.25f;
		SeatSpeech->SetLabel(NSLOCTEXT("GuestSeating", "Thanks", "就是这儿！窗边的风景真好，待会儿多给些小费～"), true);
		GetWorldTimerManager().SetTimer(SeatReplyTimer, this, &AGuestCharacter::HideSeatSpeech, 3.5f);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Cyan,
				TEXT("[接待] 窗边偏好满足 · 本单结算将额外给一笔“窗边满意”小费"));
		}
	}
	else HideSeatSpeech();
	StartWalkingToSeat();
	ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::SeatGuest, -1, Seat);
	return true;
}

void AGuestCharacter::RestorePulledChair()
{
	if (auto* ChairMesh = PulledChair.Get()) ChairMesh->SetRelativeLocation(ChairRestLocation);
	PulledChair.Reset();
}

void AGuestCharacter::RequestReheating()
{
	if (GuestState != EGuestState::WaitingFood) return;
	SeatSpeech->SetLabel(NSLOCTEXT("GuestDining", "Reheat", "这道菜凉了，麻烦用微波炉热一下吧！"), true);
	GetWorldTimerManager().SetTimer(SeatReplyTimer, this, &AGuestCharacter::HideSeatSpeech, 4.f);
}

void AGuestCharacter::HideSeatSpeech()
{
	GetWorldTimerManager().ClearTimer(SeatReplyTimer);
	SeatSpeech->ClearLabel();
}

bool AGuestCharacter::FollowRoute(USplineComponent* Route, float EndDistance, float DeltaSeconds)
{
	auto* AI = Cast<AGuestAIController>(GetController());
	if (!AI) return false;
	MovementCheck -= DeltaSeconds;
	RouteStalledTime += DeltaSeconds;
	// Keep an arc-length cursor. A nearest-point search could jump across a hairpin or crossing.
	RouteDistance = FMath::Min(RouteDistance, EndDistance);
	if (Route)
		ReceptionSpot = Route->GetLocationAtDistanceAlongSpline(RouteDistance, ESplineCoordinateSpace::World);

	// 样条点可能埋在起伏地形下：只在切换路径点时投影一次到可行走面并缓存。
	// 每帧投影既浪费，又会让目标点随 NavMesh 抖动，导致走路一顿一顿。
	auto RefreshGoal = [&]()
	{
		RouteGoal = ReceptionSpot;
		if (UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld()))
		{
			FNavLocation Projected;
			if (Nav->ProjectPointToNavigation(ReceptionSpot, Projected, FVector(150.f, 150.f, 500.f)))
				RouteGoal = Projected.Location;
		}
		CachedGoalRouteDistance = RouteDistance;
		BestWaypointDistance = BIG_NUMBER;
		MovementCheck = 0.f;
	};
	if (RouteDistance != CachedGoalRouteDistance) RefreshGoal();

	const float Remaining = FVector::Dist2D(GetActorLocation(), RouteGoal);
	if (Remaining < BestWaypointDistance - 2.f)
	{
		BestWaypointDistance = Remaining;
		RouteStalledTime = 0.f;
	}
	const bool bAtEnd = !Route || RouteDistance >= EndDistance;
	if (Remaining <= (bAtEnd ? 12.f : 24.f))
	{
		if (bAtEnd)
		{
			if (AI->GetMoveStatus() != EPathFollowingStatus::Idle) AI->StopMovement();
			return true;
		}
		RouteDistance = FMath::Min(RouteDistance + 65.f, EndDistance);
		ReceptionSpot = Route->GetLocationAtDistanceAlongSpline(RouteDistance, ESplineCoordinateSpace::World);
		RefreshGoal();
		RouteStalledTime = 0.f;
	}
	// 只在路径已结束或长时间没有接近目标时重新寻路。
	// 每秒无条件 MoveToLocation 会 AbortMove 并重置路径，让客人在路上周期性顿挫；
	// 接受半径保持 4（小于 24 的推进阈值），这样切换路径点时客人仍在行走中，不会停稳再起步。
	if (MovementCheck <= 0.f && (AI->GetMoveStatus() == EPathFollowingStatus::Idle || RouteStalledTime >= 2.f))
	{
		AI->MoveToLocation(RouteGoal, 4.f, false, true, true, false, nullptr, true);
		MovementCheck = 1.f;
		if (RouteStalledTime >= 2.f) RouteStalledTime = 0.f;
	}
	return false;
}

void AGuestCharacter::UpdateDeparture(float DeltaSeconds)
{
	USplineComponent* Route = IsValid(Manager) ? Manager->GetDepartureRoute() : nullptr;
	// Apply the timeout only to stalled movement. Long authored paths can take more than ten seconds.
	if (!Route || !GetController() || FollowRoute(Route, Route->GetSplineLength(), DeltaSeconds)
		|| RouteStalledTime >= 10.f)
	{
		bFollowingDeparture = false;
		OnReachLeavePoint();
	}
}

void AGuestCharacter::UpdateReception(float DeltaSeconds)
{
	StateTime += DeltaSeconds;
	if (GuestState == EGuestState::PullingChair && PulledChair.IsValid() && IsValid(SeatActor))
	{
		const float Travel = 18.f * FMath::Sin(PI * FMath::Clamp(StateTime / 0.62f, 0.f, 1.f));
		const FVector Back = -SeatActor->GetSitTransform().GetRotation().GetForwardVector() * Travel;
		const FVector Offset = SeatActor->GetActorTransform().InverseTransformVector(Back);
		PulledChair->SetRelativeLocation(ChairRestLocation + Offset);
		return;
	}
	if (GuestState == EGuestState::ReadingMenu)
	{
		const float Opening = FMath::Min(StateTime / 0.32f, (ReadingDuration - StateTime) / ClosedMenuTime);
		SetMenuOpening(FMath::Clamp(Opening, 0.f, 1.f));
		return;
	}
	if (GuestState != EGuestState::AwaitingHost && GuestState != EGuestState::FollowingHost) return;
	auto* AI = Cast<AGuestAIController>(GetController());
	if (!AI) return;
	if (GuestState == EGuestState::AwaitingHost)
	{
		const AGuestCharacter* Ahead = nullptr;
		const int32 Index = IsValid(Manager) ? Manager->GetReceptionIndex(this, Ahead) : 0;
		const float Spacing = IsValid(Manager) ? FMath::Max(1.f, Manager->QueueSpacing) : 165.f;
		USplineComponent* Route = IsValid(Manager) ? Manager->GetArrivalRoute() : nullptr;
		float Slot = 0.f;
		if (Route)
		{
			Slot = FMath::Max(0.f, Route->GetSplineLength() - Index * Spacing);
			ReceptionYaw = Route->GetDirectionAtDistanceAlongSpline(Slot, ESplineCoordinateSpace::World).Rotation().Yaw;
		}
		else
		{
			ReceptionSpot = ReceptionFront - FRotator(0, ReceptionYaw, 0).Vector() * (Index * Spacing);
		}
		// Do not catch up to someone still walking to their slot.
		const float Limit = Ahead && Route ? FMath::Clamp(Ahead->RouteDistance - Spacing, 0.f, Slot) : Slot;
		bArrivedAtDoor = FollowRoute(Route, Limit, DeltaSeconds) && Limit >= Slot;
		if (bArrivedAtDoor) RouteStalledTime = 0.f;
		if (!Ahead && RouteStalledTime > 20.f)
		{
			UE_LOG(LogTemp, Warning, TEXT("[Reception] %s cannot reach %s. Check the entry spline and NavMesh."),
				*GetName(), *ReceptionSpot.ToString());
			StartLeaving();
			return;
		}
		if (bArrivedAtDoor)
		{
			if (!bRangBell) RequestSeatOnArrival();
			if (!bRangBell && EntranceBell) UGameplayStatics::PlaySound2D(this, EntranceBell, 0.65f);
			bRangBell = true;
			SetActorRotation(FRotator(0, ReceptionYaw + 20.f * FMath::Sin(StateTime * 1.4f), 0));
		}
		return;
	}
	MovementCheck -= DeltaSeconds;
	AShootCharacter* Player = Host.Get();
	if (!IsValid(Player) || !Player->GetController()) { AwaitReception(); return; }
	const float Nod = FMath::Clamp(StateTime / 0.4f, 0.f, 1.f);
	GetMesh()->SetRelativeRotation(GreetingMeshRotation + FRotator(0, 0, -10.f * FMath::Sin(Nod * PI)));
	if (Nod < 1.f || MovementCheck > 0.f) return;
	MovementCheck = 0.35f;
	// MoveToActor tracks the moving player along the NavMesh and stops outside their capsule.
	if (AI->GetMoveStatus() != EPathFollowingStatus::Moving)
		AI->MoveToActor(Player, 55.f, true, true, false);
}

void AGuestCharacter::SetMenuOpening(float Fraction)
{
	for (int32 Index = 0; Index < MenuPages.Num(); ++Index)
	{
		const float Side = Index == 0 ? -1.f : 1.f;
		const float Angle = FMath::DegreesToRadians(FMath::Lerp(5.f, 72.f, Fraction));
		const FVector Center(34.f - 10.f * FMath::Cos(Angle), Side * 10.f * FMath::Sin(Angle), 39.f);
		MenuPages[Index]->SetRelativeLocationAndRotation(Center,
			FRotator(0, Side * (90.f - FMath::RadiansToDegrees(Angle)), 0));
	}
}

void AGuestCharacter::FinishReadingMenu()
{
	if (GuestState != EGuestState::ReadingMenu || !IsValid(SeatActor) || SeatActor->Occupant != this) return;
	SetGuestState(EGuestState::WaitingOrder);
	SeatActor->RefreshTipsWidget();
}
