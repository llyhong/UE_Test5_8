// Fill out your copyright notice in the Description page of Project Settings.

#include "Machine/StorageWarehouse.h"
#include "Game/TutorialTaskManager.h"
#include "Data/ItemActorInfo.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Interaction/InteractionConfig.h"
#include "Game/BaseGameInstance.h"
#include "Game/FoodSystem.h"
#include "Item/ItemActor.h"
#include "Item/FoodSpawner.h"
#include "Item/OutdoorBasket.h"
#include "UObject/UObjectHash.h"

bool AStorageWarehouse::IsLockedWhileOpen() const
{
	if (!bLockWhileBusinessOpen)
	{
		return false;
	}
	// 与 AShootCharacter 打烊拾取重定向同一兜底：取不到营业时钟时按「营业中」处理（即锁定）
	UBaseGameInstance* GI = GetWorld() ? Cast<UBaseGameInstance>(GetWorld()->GetGameInstance()) : nullptr;
	const bool bBusinessOpen = (GI && GI->businessSimulation && GI->businessSimulation->TimeSystem)
		? GI->businessSimulation->TimeSystem->IsBusinessOpen()
		: true;
	return bBusinessOpen;
}

AStorageWarehouse::AStorageWarehouse()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Original(TEXT("/Game/_LOCAL/Props_Whitebox/SM_Fridge"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Case(TEXT("/Game/_LOCAL/Props_Whitebox/SM_FridgeCase"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Door(TEXT("/Game/_LOCAL/Props_Whitebox/SM_FridgeDoor"));
	FridgeReferenceMesh = Original.Object;
	FridgeCaseMesh = Case.Object;
	FridgeDoorMesh = Door.Object;
	PrimaryActorTick.bCanEverTick = false;

	// 外观模型作为根组件，交互球挂在其上
	WarehouseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WarehouseMesh"));
	RootComponent = WarehouseMesh;

	InteractionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractionSphere"));
	InteractionSphere->SetupAttachment(RootComponent);
	InteractionSphere->SetSphereRadius(InteractionRadius * InteractionScale::Get());
	InteractionSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	InteractionSphere->SetGenerateOverlapEvents(true);
	// 视口里未选中也画出判定球（黄色=仓库），方便摆放时目测交互范围
	InteractionSphere->ShapeColor = FColor(230, 200, 60);
	InteractionSphere->bDrawOnlyIfSelected = false;

	// 提示控件：靠近时显示“按 E 存入仓库”等提示。
	// 控件类由蓝图在 TipsWidgetComp 的 Widget Class 上配置（这里不给默认类，避免蓝图未配时占一个空控件）。
	TipsWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("TipsWidgetComp"));
	TipsWidgetComp->SetupAttachment(RootComponent);
	TipsWidgetComp->SetRelativeLocation(TipsOffset);
	TipsWidgetComp->SetWidgetSpace(EWidgetSpace::Screen);
	TipsWidgetComp->SetDrawAtDesiredSize(true);
	TipsWidgetComp->SetTwoSided(true);
	TipsWidgetComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TipsWidgetComp->SetGenerateOverlapEvents(false);
	TipsWidgetComp->SetVisibility(false);
}

void AStorageWarehouse::SetTipsVisible(bool bVisible)
{
	if (!TipsWidgetComp)
	{
		return;
	}
	// E 提示默认统一由角色显示（每个本地玩家一份）；设备控件只做位置锚点，不再自己显示
	if (bVisible && !InteractionPromptTuning::UseDeviceOwnPromptTips())
	{
		return;
	}
	// 组件隐藏时不会创建控件实例，显示前先确保建出来（InitWidget 内部幂等）
	if (bVisible)
	{
		TipsWidgetComp->InitWidget();
	}
	if (TipsWidgetComp->IsVisible() != bVisible)
	{
		TipsWidgetComp->SetVisibility(bVisible);
	}
}

void AStorageWarehouse::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// 编辑器视口预览：改 InteractionRadius 立刻反映到组件上
	ApplyInteractionScale();
}

bool AStorageWarehouse::StoreMeal(AShootCharacter& Player)
{
	AItemActor* Meal = Player.GetPickingItem();
	if (!IsValid(Meal) || !Meal->IsFinishedMeal() || ChilledMeals.Contains(Meal)) return false;
	if (!Meal->bNeedsReheating && !Meal->TryPrepareServingPlate()) return false;
	ShelveMeal(*Meal);
	Player.ClearHeldItemState();
	ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::RefrigerateMeal, Meal->GetMenuFoodID(), this);
	OnWarehouseChanged.Broadcast();
	return true;
}

void AStorageWarehouse::ShelveMeal(AItemActor& Meal)
{
	Meal.bNeedsReheating = !Meal.CanServeChilled();
	Meal.DeAttachMeshToSocket();
	Meal.AttachMeshToSocket(WarehouseMesh, NAME_None);
	Meal.SetActorEnableCollision(false);
	Meal.SetActorHiddenInGame(true);
	Meal.SetItemState(EItemState::EIS_Equipped);
	ChilledMeals.AddUnique(&Meal);
}

void AStorageWarehouse::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Reason == EEndPlayReason::Destroyed)
		for (AItemActor* Meal : ChilledMeals)
			if (IsValid(Meal)) Meal->Destroy();
	Super::EndPlay(Reason);
}

bool AStorageWarehouse::TakeMeal(AShootCharacter& Player, AItemActor* Meal)
{
	if (Player.GetPickingItem() || !IsValid(Meal) || !ChilledMeals.RemoveSingle(Meal)) return false;
	Meal->SetActorHiddenInGame(false);
	Player.HoldItemInHand(Meal);
	Meal->SetActorEnableCollision(true);
	ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::RetrieveMeal, Meal->GetMenuFoodID(), this);
	OnWarehouseChanged.Broadcast();
	return true;
}

void AStorageWarehouse::ApplyInteractionScale()
{
	if (InteractionSphere)
	{
		InteractionSphere->SetSphereRadius(InteractionRadius * InteractionScale::Get(), false);
	}
}

void AStorageWarehouse::BeginPlay()
{
	Super::BeginPlay();

	// 让蓝图里调整的 InteractionRadius 生效
	ApplyInteractionScale();

	InteractionSphere->OnComponentBeginOverlap.AddDynamic(this, &AStorageWarehouse::OnInteractionOverlap);
	InteractionSphere->OnComponentEndOverlap.AddDynamic(this, &AStorageWarehouse::OnInteractionEndOverlap);
}

void AStorageWarehouse::OnInteractionOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (AShootCharacter* Character = Cast<AShootCharacter>(OtherActor))
	{
		Character->AddOverlappingWarehouse(this);
		SetTipsVisible(true);
		OnPlayerNearby(true); // 通知蓝图刷新提示内容（如“按 E 存入仓库（背包 X 件）”）
	}
}

void AStorageWarehouse::OnInteractionEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (AShootCharacter* Character = Cast<AShootCharacter>(OtherActor))
	{
		// 只注销自己，多仓库重叠时不会把别的仓库目标清掉
		Character->RemoveOverlappingWarehouse(this);
	}
	SetTipsVisible(false);
	OnPlayerNearby(false);
}

int32 AStorageWarehouse::DepositFromInventory(AShootCharacter* Player)
{
	// 营业期间仓库锁定：拒绝存入（打烊后解锁）
	if (IsLockedWhileOpen())
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Yellow,
				TEXT("[仓库] 营业期间已锁定，打烊后才能存取"));
		}
		return 0;
	}

	if (!Player)
	{
		return 0;
	}

	int32 Deposited = 0;
	// 逐个把背包第 0 槽位转入仓库（RemoveItemFromInventory 会移除并广播 OnInventoryChanged）；
	// 命中容量上限则停止，剩余留在背包。
	while (Player->GetInventoryCount() > 0)
	{
		if (StorageCapacity > 0 && StoredItems.Num() >= StorageCapacity)
		{
			break;
		}

		const TArray<FInventorySlot>& Slots = Player->GetInventoryItems();
		FInventorySlot Slot = Slots[0];

		// 按 ItemClass 堆叠到已有槽位
		bool bStacked = false;
		for (FInventorySlot& Existing : StoredItems)
		{
			if (Existing.ItemClass == Slot.ItemClass)
			{
				Existing.Quantity += Slot.Quantity;
				bStacked = true;
				break;
			}
		}
		if (!bStacked)
		{
			StoredItems.Add(Slot);
		}

		Player->RemoveItemFromInventory(0);
		const int32 ID = FItemActorInfo::GetItemIDFromRowName(Slot.ItemInfoRow.RowName);
		ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::StoreToWarehouse, ID, this, Slot.Quantity);
		Deposited++;
	}

	OnWarehouseChanged.Broadcast();
	OnPlayerNearby(true); // 库存变化后刷新提示（如数量），玩家仍在范围内

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Green,
			FString::Printf(TEXT("[仓库] 已存入 %d 种，仓库共 %d 种"), Deposited, StoredItems.Num()));
	}
	return Deposited;
}

bool AStorageWarehouse::RetrieveToInventory(AShootCharacter* Player, int32 SlotIndex)
{
	// 营业期间仓库锁定：拒绝取回（打烊后解锁）
	if (IsLockedWhileOpen())
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Yellow,
				TEXT("[仓库] 营业期间已锁定，打烊后才能存取"));
		}
		return false;
	}

	if (!Player || !StoredItems.IsValidIndex(SlotIndex))
	{
		return false;
	}

	FInventorySlot Slot = StoredItems[SlotIndex];
	StoredItems.RemoveAt(SlotIndex);
	Player->AddSlotToInventory(Slot);

	OnWarehouseChanged.Broadcast();

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Green,
			FString::Printf(TEXT("[仓库] 已取回 %s，仓库剩余 %d 种"), *Slot.DisplayName, StoredItems.Num()));
	}
	return true;
}

int32 AStorageWarehouse::DepositBasket(AOutdoorBasket* Basket)
{
	if (!Basket)
	{
		return 0;
	}
	// huanglily：篮子补给不受营业锁定限制——营业中食材见底时玩家正需要外出采集补货，
	// 只允许“往里补”不构成“打烊囤货、营业取回”的绕过（取回仍走 RetrieveToInventory 的锁定）。
	const int32 Moved = DepositSlots(Basket->GetItemsMutable());
	if (Moved > 0 && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Green,
			FString::Printf(TEXT("[仓库] 从背包存入 %d 件，仓库共 %d 种"), Moved, StoredItems.Num()));
	}
	return Moved;
}

int32 AStorageWarehouse::DepositSlots(TArray<FInventorySlot>& InOutSlots)
{
	UBaseGameInstance* GI = GetWorld() ? Cast<UBaseGameInstance>(GetWorld()->GetGameInstance()) : nullptr;
	const bool bWarehouseDriven = GI && GI->bLinkSpawnerToWarehouse;

	int32 Deposited = 0;
	for (int32 Index = InOutSlots.Num() - 1; Index >= 0; --Index)
	{
		FInventorySlot& Slot = InOutSlots[Index];
		if (Slot.Quantity <= 0)
		{
			InOutSlots.RemoveAt(Index);
			continue;
		}

		FInventorySlot* Existing = StoredItems.FindByPredicate([&Slot](const FInventorySlot& Item)
		{
			return Item.ItemClass == Slot.ItemClass;
		});
		if (!Existing && StorageCapacity > 0 && StoredItems.Num() >= StorageCapacity)
		{
			continue; // 仓库槽位已满：留在背包里
		}

		if (Existing)
		{
			Existing->Quantity += Slot.Quantity;
		}
		else
		{
			StoredItems.Add(Slot);
		}

		// 仓库驱动模式：箱子读的就是仓库库存，入库即补货；独立模式下显式给箱子加数量
		if (!bWarehouseDriven)
		{
			RestockSpawnersFor(Slot.ItemClass, Slot.Quantity);
		}

		const int32 ID = FItemActorInfo::GetItemIDFromRowName(Slot.ItemInfoRow.RowName);
		const int32 Count = Slot.Quantity;
		Deposited += Count;
		InOutSlots.RemoveAt(Index);
		ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::StoreToWarehouse, ID, this, Count);
	}

	if (Deposited > 0)
	{
		OnWarehouseChanged.Broadcast();
		OnPlayerNearby(true);
	}
	return Deposited;
}

int32 AStorageWarehouse::DepositSupplyBox(AItemActor* Box)
{
	if (!Box || !Box->bIsSupplyBox || Box->SupplyBoxContents.IsEmpty() || !GetWorld()) return 0;
	const UBaseGameInstance* GI = Cast<UBaseGameInstance>(GetWorld()->GetGameInstance());
	const UDataTable* Expected = GI && GI->foodSystem ? GI->foodSystem->ItemInfoTable.Get() : nullptr;
	TArray<UClass*> Derived;
	GetDerivedClasses(AItemActor::StaticClass(), Derived, true);
	TArray<FInventorySlot> Slots;
	for (const TPair<int32, int32>& Pair : Box->SupplyBoxContents)
	{
		if (Pair.Value <= 0) continue;
		for (UClass* Class : Derived)
		{
			if (!Class || Class->HasAnyClassFlags(CLASS_Abstract)) continue;
			if (Class->IsChildOf(AFoodSpawner::StaticClass()) || Class->IsChildOf(AOutdoorBasket::StaticClass())) continue;
			const AItemActor* CDO = Cast<AItemActor>(Class->GetDefaultObject());
			if (!CDO || !CDO->ItemInfoRow.DataTable) continue;
			if (Expected && CDO->ItemInfoRow.DataTable != Expected) continue;
			if (CDO->GetItemID() != Pair.Key) continue;
			FInventorySlot& Slot = Slots.AddDefaulted_GetRef();
			Slot.ItemClass = Class;
			Slot.ItemInfoRow = CDO->ItemInfoRow;
			Slot.DisplayName = CDO->GetItemDisplayName();
			Slot.Quantity = Pair.Value;
			break;
		}
	}
	if (Slots.IsEmpty()) return 0;
	const int32 Deposited = DepositSlots(Slots);
	// DepositSlots 会把成功存入的槽位移除，剩下的即冰箱放不下的部分，留在箱子里
	TMap<int32, int32> Remaining;
	for (const FInventorySlot& Slot : Slots)
	{
		const int32 ID = FItemActorInfo::GetItemIDFromRowName(Slot.ItemInfoRow.RowName);
		Remaining.FindOrAdd(ID) += Slot.Quantity;
	}
	Box->SupplyBoxContents = MoveTemp(Remaining);
	return Deposited;
}

void AStorageWarehouse::RestockSpawnersFor(TSubclassOf<AItemActor> ItemClass, int32 Quantity)
{
	if (!ItemClass || Quantity <= 0 || !GetWorld())
	{
		return;
	}
	for (TActorIterator<AFoodSpawner> It(GetWorld()); It; ++It)
	{
		if (It->GetStockItemClass() == ItemClass)
		{
			It->AddStock(Quantity);
		}
	}
}

FString AStorageWarehouse::GetStoredDisplayName(int32 SlotIndex) const
{
	if (StoredItems.IsValidIndex(SlotIndex))
	{
		return StoredItems[SlotIndex].DisplayName;
	}
	return TEXT("");
}

int32 AStorageWarehouse::GetStoredQuantity(TSubclassOf<AItemActor> ItemClass) const
{
	if (!ItemClass)
	{
		return 0;
	}
	int32 Total = 0;
	for (const FInventorySlot& Slot : StoredItems)
	{
		if (Slot.ItemClass == ItemClass)
		{
			Total += Slot.Quantity;
		}
	}
	return Total;
}

bool AStorageWarehouse::ConsumeOne(TSubclassOf<AItemActor> ItemClass)
{
	if (!ItemClass)
	{
		return false;
	}
	for (int32 i = 0; i < StoredItems.Num(); ++i)
	{
		FInventorySlot& Slot = StoredItems[i];
		if (Slot.ItemClass == ItemClass)
		{
			const FString ConsumedName = Slot.DisplayName;
			Slot.Quantity--;
			if (Slot.Quantity <= 0)
			{
				StoredItems.RemoveAt(i);
			}
			OnWarehouseChanged.Broadcast();
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Yellow,
					FString::Printf(TEXT("[仓库] 消耗 %s，剩余 %d 种"), *ConsumedName, StoredItems.Num()));
			}
			return true;
		}
	}
	return false;
}
