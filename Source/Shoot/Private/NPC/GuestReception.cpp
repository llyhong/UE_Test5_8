#include "NPC/GuestCharacter.h"
#include "UI/SeatingLabelComponent.h"
#include "NPC/ChairSeat.h"
#include "NPC/GuestAIController.h"
#include "Machine/GateCounter.h"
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
	for (TActorIterator<AGateCounter> Gate(GetWorld()); Gate; ++Gate)
	{
		const FVector Door = Gate->GetActorLocation();
		FVector Outside = (GetActorLocation() - Door).GetSafeNormal2D();
		if (Outside.IsNearlyZero()) Outside = Gate->GetActorForwardVector();
		// Give each arrival a free standing spot across the entrance.
		ReceptionSpot = Door + Outside * 95.f;
		const FVector Across(-Outside.Y, Outside.X, 0);
		for (int32 Slot = 0; Slot < 10; ++Slot)
		{
			const int32 Row = Slot / 2;
			FVector Candidate = Door + Outside * (95.f + Row * 165.f) + Across * (Slot % 2) * 165.f;
			FNavLocation Nav;
			auto* NavSys = UNavigationSystemV1::GetCurrent(GetWorld());
			if (!NavSys || !NavSys->ProjectPointToNavigation(Candidate, Nav, FVector(130,130,450))) continue;
			bool bOccupied = false;
			for (TActorIterator<AGuestCharacter> Other(GetWorld()); Other; ++Other)
				if (*Other != this && Other->GuestState == EGuestState::AwaitingHost
					&& FVector::DistSquared2D(Nav.Location, Other->ReceptionSpot) < FMath::Square(150.f))
				{ bOccupied = true; break; }
			if (!bOccupied) { ReceptionSpot = Nav.Location; break; }
		}
		ReceptionYaw = (-Outside).Rotation().Yaw;
		UE_LOG(LogTemp, Warning, TEXT("[Reception] %s 找到门 %s spot=%s"), *GetName(), *Gate->GetName(), *ReceptionSpot.ToString());
		return;
	}
	UE_LOG(LogTemp, Warning, TEXT("[Reception] %s 场景里没有 AGateCounter，走原地兜底"), *GetName());
	ReceptionSpot = GetActorLocation();
	ReceptionYaw = GetActorRotation().Yaw;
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
	return IsValid(Player) && GuestState == EGuestState::AwaitingHost && bArrivedAtDoor
		&& FVector::DistSquared(GetActorLocation(), Player->GetActorLocation()) <= FMath::Square(170.f);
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
	MovementCheck -= DeltaSeconds;
	if (GuestState == EGuestState::AwaitingHost)
	{
		if (!bArrivedAtDoor)
		{
			if (FVector::Dist2D(GetActorLocation(), ReceptionSpot) <= 18.f)
			{
				bArrivedAtDoor = true;
				AI->StopMovement();
				if (!bRangBell) RequestSeatOnArrival();
				if (!bRangBell && EntranceBell) UGameplayStatics::PlaySound2D(this, EntranceBell, 0.65f);
				bRangBell = true;
			}
			else if (MovementCheck <= 0.f)
			{
				MovementCheck = 1.f;
				if (AI->GetMoveStatus() != EPathFollowingStatus::Moving)
				{
					UE_LOG(LogTemp, Warning, TEXT("[Reception] %s 发起 MoveTo %s dist=%.0f"), *GetName(), *ReceptionSpot.ToString(), FVector::Dist2D(GetActorLocation(), ReceptionSpot));
					AI->MoveToLocation(ReceptionSpot, 6.f, false, true, true);
				}
			}
		}
		else SetActorRotation(FRotator(0, ReceptionYaw + 20.f * FMath::Sin(StateTime * 1.4f), 0));
		return;
	}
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
