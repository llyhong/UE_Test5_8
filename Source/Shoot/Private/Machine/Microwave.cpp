#include "Machine/Microwave.h"
#include "Item/ItemActor.h"
#include "ShootCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "TimerManager.h"
#include "Components/WidgetComponent.h"
#include "UI/ResearchProgressWidget.h"
#include "Game/TutorialTaskManager.h"

AMicrowave::AMicrowave()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickInterval = .08f;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Cream(TEXT("/Game/_LOCAL/Props_Whitebox/M_Col_Cream"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Iron(TEXT("/Game/_LOCAL/Props_Whitebox/M_Col_Iron"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Blue(TEXT("/Game/_LOCAL/Props_Whitebox/M_Col_Blue"));
	auto Part = [&](const TCHAR* Name, FVector Center, FVector Size, UMaterialInterface* Material)
	{
		auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetStaticMesh(Cube.Object);
		Mesh->SetRelativeLocation(Center);
		Mesh->SetRelativeScale3D(Size / 100.);
		Mesh->SetMaterial(0, Material);
		Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	};
	Part(TEXT("Cabinet"), FVector(0,0,37), FVector(48,68,74), Blue.Object);
	Part(TEXT("Worktop"), FVector(0,0,76), FVector(54,74,4), Cream.Object);
	Part(TEXT("Oven"), FVector(0,0,97), FVector(42,64,36), Cream.Object);
	Part(TEXT("DoorGlass"), FVector(21.5,-6,97), FVector(2,46,27), Iron.Object);
	Part(TEXT("Handle"), FVector(24,14,97), FVector(4,2,21), Cream.Object);
	Part(TEXT("ControlPanel"), FVector(21.5,24,97), FVector(2,11,26), Iron.Object);
	Tray = CreateDefaultSubobject<USceneComponent>(TEXT("Tray"));
	Tray->SetupAttachment(RootComponent);
	Tray->SetRelativeLocation(FVector(0,0,90));
	Part(TEXT("ServingShelf"), FVector(32,-9,76), FVector(32,47,4), Cream.Object);
	ServingPoint = CreateDefaultSubobject<USceneComponent>(TEXT("ServingPoint"));
	ServingPoint->SetupAttachment(RootComponent);
	ServingPoint->SetRelativeLocation(FVector(34,-9,78));
	Progress = CreateDefaultSubobject<UWidgetComponent>(TEXT("HeatingProgress"));
	Progress->SetupAttachment(RootComponent);
	Progress->SetRelativeLocation(FVector(0,0,134));
	Progress->SetWidgetSpace(EWidgetSpace::Screen);
	Progress->SetWidgetClass(UResearchProgressWidget::StaticClass());
	Progress->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Progress->SetVisibility(false);
	Display = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Display"));
	Display->SetupAttachment(RootComponent);
	Display->SetRelativeLocation(FVector(23,24,99));
	Display->SetHorizontalAlignment(EHorizTextAligment::EHTA_Center);
	Display->SetWorldSize(3.5f);
	Display->SetTextRenderColor(FColor(140,255,180));
	Display->SetText(FText::FromString(TEXT("--")));
}

AItemActor* AMicrowave::GetReadyMeal() const
{
	auto* Ready = PlateOnShelf.Get();
	return Ready && Ready->GetAttachParentActor() == this && Ready->bAwaitingReheatPickup ? Ready : nullptr;
}

void AMicrowave::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (auto* Card = Cast<UResearchProgressWidget>(Progress->GetUserWidgetObject()))
	{
		Card->SetProgress(GetRemainingHeatTime(), HeatSeconds, TEXT("复热中"));
		Progress->SetDrawSize(Card->GetCardDrawSize());
	}
}

FString AMicrowave::GetHint(const AShootCharacter& Player) const
{
	if (IsValid(Meal))
	{
		if (Meal->bNeedsReheating)
			return FString::Printf(TEXT("微波炉 · 加热中 %d 秒"), FMath::Max(1, FMath::CeilToInt(GetWorldTimerManager().GetTimerRemaining(Heating))));
		return Player.GetPickingItem() ? TEXT("微波炉 · 请空手取餐") : TEXT("取出热菜");
	}
	if (GetReadyMeal()) return Player.GetPickingItem() ? TEXT("请先取走出餐台上的菜") : TEXT("取走复热好的菜");
	return Player.GetPickingItem() && Player.GetPickingItem()->bNeedsReheating
		? FString::Printf(TEXT("开始第 %d 次复热"), Player.GetPickingItem()->ReheatCount + 1) : FString();
}

bool AMicrowave::Interact(AShootCharacter& Player)
{
	if (IsValid(Meal)) return false;
	if (AItemActor* Ready = GetReadyMeal())
	{
		if (Player.GetPickingItem()) return false;
		Player.HoldItemInHand(Ready);
		PlateOnShelf.Reset();
		Display->SetText(FText::FromString(TEXT("--")));
		return true;
	}
	auto* Cold = Player.GetPickingItem();
	if (!IsValid(Cold) || !Cold->IsFinishedMeal() || !Cold->bNeedsReheating) return false;
	LoadMeal(*Cold, FMath::Max(.1f, HeatSeconds));
	Player.ClearHeldItemState();
	return true;
}

float AMicrowave::GetRemainingHeatTime() const
{
	return FMath::Max(0.f, GetWorldTimerManager().GetTimerRemaining(Heating));
}

void AMicrowave::LoadMeal(AItemActor& Dish, float Remaining)
{
	Meal = &Dish;
	Dish.DeAttachMeshToSocket();
	Dish.AttachMeshToSocket(Tray, NAME_None);
	Dish.SetActorEnableCollision(false);
	Dish.SetActorHiddenInGame(true);
	Dish.SetItemState(EItemState::EIS_Equipped);
	GetWorldTimerManager().ClearTimer(Heating);
	if (!Dish.bNeedsReheating) { PutOnServingShelf(Dish); return; }
	Display->SetText(FText::FromString(TEXT("ON")));
	GetWorldTimerManager().SetTimer(Heating, this, &AMicrowave::FinishHeating, FMath::Max(.01f, Remaining));
	Progress->InitWidget();
	Progress->SetVisibility(true);
	SetActorTickEnabled(true);
	Tick(0.f);
}

void AMicrowave::FinishHeating()
{
	if (!IsValid(Meal)) return;
	Meal->bNeedsReheating = false;
	++Meal->ReheatCount;
	Meal->SetIngredientQuality(Meal->GetIngredientQuality() == EIngredientQuality::Premium ? EIngredientQuality::Normal : EIngredientQuality::Inferior);
	Meal->ClearPremiumDishFeedback();
	PutOnServingShelf(*Meal);
}

void AMicrowave::PutOnServingShelf(AItemActor& Dish)
{
	Meal = nullptr;
	Progress->SetVisibility(false);
	SetActorTickEnabled(false);
	Dish.DeAttachMeshToSocket();
	Dish.AttachMeshToSocket(ServingPoint, NAME_None);
	if (Dish.ItemMesh->GetStaticMesh())
		Dish.AddActorWorldOffset(FVector::UpVector * (ServingPoint->GetComponentLocation().Z - Dish.ItemMesh->Bounds.GetBox().Min.Z));
	PlateOnShelf = &Dish;
	Dish.bAwaitingReheatPickup = true;
	Dish.SetItemState(EItemState::EIS_Idle);
	Dish.SetActorHiddenInGame(false);
	Dish.SetActorEnableCollision(true);
	Display->SetText(FText::FromString(TEXT("OK")));
}

void AMicrowave::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(Heating);
	if (Reason == EEndPlayReason::Destroyed && IsValid(Meal)) Meal->Destroy();
	if (Reason == EEndPlayReason::Destroyed && GetReadyMeal()) GetReadyMeal()->Destroy();
	Super::EndPlay(Reason);
}
