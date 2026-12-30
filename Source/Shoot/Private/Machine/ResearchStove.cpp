// Fill out your copyright notice in the Description page of Project Settings.

#include "Machine/ResearchStove.h"
#include "Algo/AllOf.h"
#include "Machine/ResearchCartVisual.h"
#include "UI/TrialKitchenWidget.h"
#include "UI/RecipeBookWidget.h"
#include "Game/MenuShopping.h"
#include "MySaveGame.h"
#include "Item/OutdoorBasket.h"
#include "Game/ShopGrowth.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Item/ItemActor.h"
#include "Item/FoodSpawner.h"
#include "ShootCharacter.h"
#include "Interaction/InteractionConfig.h"
#include "Game/BaseGameInstance.h"
#include "Game/FoodSystem.h"
#include "Machine/FirstDiscoveryCelebration.h"
#include "UI/DiscoveryToastWidget.h"
#include "UI/ResearchProgressWidget.h"
#include "Game/TutorialTaskManager.h"

AResearchStove::AResearchStove()
{
	// 需要 Tick 推进研究计时
	PrimaryActorTick.bCanEverTick = true;

	// 炉子外观模型作为根组件，交互球挂在其上
	StoveMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StoveMesh"));
	RootComponent = StoveMesh;
	SampleMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TraySample"));
	SampleMesh->SetupAttachment(StoveMesh);
	SampleMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SampleMesh->SetRelativeLocation(FVector(0,0,95));
	SampleMesh->SetVisibility(false);

	InteractionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractionSphere"));
	InteractionSphere->SetupAttachment(RootComponent);
	InteractionSphere->SetSphereRadius(InteractionRadius * InteractionScale::Get());
	// 视口里未选中也画出判定球，摆放关卡时能直接目测交互范围
	InteractionSphere->ShapeColor = FColor(40, 190, 200);
	InteractionSphere->bDrawOnlyIfSelected = false;
	InteractionSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	InteractionSphere->SetGenerateOverlapEvents(true);

	// 交互提示控件（如"按 E 投入食材研究"）：默认隐藏，靠近时显示；Widget Class 由蓝图在组件上配置
	TipsWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("TipsWidget"));
	TipsWidget->SetupAttachment(RootComponent);
	TipsWidget->SetVisibility(false);

	// 研究进度条：世界空间，指向炉子上方；纯 C++ 控件，不依赖蓝图资产
	ProgressWidgetComp = CreateDefaultSubobject<UWidgetComponent>(TEXT("ProgressWidget"));
	ProgressWidgetComp->SetupAttachment(RootComponent);
	ProgressWidgetComp->SetWidgetSpace(EWidgetSpace::World);
	ProgressWidgetComp->SetDrawSize(FVector2D(220.f, 48.f));
	ProgressWidgetComp->SetRelativeLocation(FVector(0.f, 0.f, 180.f));
	ProgressWidgetComp->SetTwoSided(true);
	ProgressWidgetComp->SetVisibility(false);
}

void AResearchStove::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// 编辑器视口预览：改 InteractionRadius 立刻反映到组件上，
	// 摆放关卡时看到的球就是运行时真正生效的判定范围
	ApplyInteractionScale();
}

void AResearchStove::ApplyInteractionScale()
{
	if (InteractionSphere)
	{
		InteractionSphere->SetSphereRadius(InteractionRadius * InteractionScale::Get(), false);
		InteractionSphere->SetRelativeLocation(FVector(0.f, 0.f, InteractionCenterHeight));
		InteractionSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		InteractionSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
		InteractionSphere->SetGenerateOverlapEvents(true);
	}
}

void AResearchStove::BeginPlay()
{
	Super::BeginPlay();
	const auto* GI = GetGameInstance<UBaseGameInstance>();
	UFoodSystem* FoodSystem = GI ? GI->foodSystem.Get() : nullptr;
	if (FoodSystem)
	{
		Recipes.RemoveAll([FoodSystem](const FResearchRecipe& Recipe)
		{
			return FoodSystem->GetMenuData(Recipe.UnlockFoodID).UsesMachineResearch();
		});
	}
	if (ActorHasTag(TEXT("ForestTrial")))
	{
		StoveMesh->SetVisibility(false,false);
		CartVisual = NewObject<UResearchCartVisual>(this);
		CartVisual->Setup(this,GetActorTransform(),false);
		if (FoodSystem)
			for (int32 DishID : FoodSystem->GetAllFoodIDs())
			{
				const auto Menu = FoodSystem->GetMenuData(DishID);
				if (Menu.UsesMachineResearch()) continue;
				if (Menu.TrialResearchMethod != ETrialMethod::None)
				{
					if (!Menu.bRequiresResearch) continue;
					const bool bValidIngredients = !Menu.MenuItems.IsEmpty() && Menu.MenuItems.Num() <= TrayCapacity
						&& Algo::AllOf(Menu.MenuItems, [](const TPair<int32, int32>& Item)
						{
							return Item.Key >= 0 && Item.Value > 0 && Item.Value <= TrayCapacity;
						}) && Menu.GetNumOfItems() <= TrayCapacity;
					if (!bValidIngredients)
					{
						UE_LOG(LogTemp, Warning, TEXT("[ResearchStove] DT_Menu row %d has invalid trial ingredients"), DishID);
						continue;
					}
					Recipes.RemoveAll([DishID](const FResearchRecipe& Existing) { return Existing.UnlockFoodID == DishID; });
					auto& Recipe = Recipes.AddDefaulted_GetRef();
					Recipe.RequiredItems = Menu.MenuItems;
					Recipe.UnlockFoodID = DishID;
					Recipe.Method = Menu.TrialResearchMethod;
					Recipe.RecipeName = Menu.FoodName;
					continue;
				}
				const bool bPan = Menu.MachineID == 1001 && DishID != 1014;
				if ((!bPan && DishID != 1014 && DishID != 1015 && DishID != 1016) || Menu.MenuItems.IsEmpty()) continue;
				auto& Recipe = Recipes.AddDefaulted_GetRef();
				Recipe.RequiredItems = Menu.MenuItems;
				Recipe.UnlockFoodID = DishID;
				Recipe.Method = bPan ? ETrialMethod::Fry : DishID == 1014 ? ETrialMethod::Roast : ETrialMethod::Boil;
			}
	}

	// 统一交互尺度：强制覆盖蓝图里残留的旧半径
	ApplyInteractionScale();

	InteractionSphere->OnComponentBeginOverlap.AddDynamic(this, &AResearchStove::OnInteractionOverlap);
	InteractionSphere->OnComponentEndOverlap.AddDynamic(this, &AResearchStove::OnInteractionEndOverlap);

	// 运行时创建进度条控件：编辑器里不需要预先配 WBP
	if (ProgressWidgetComp)
	{
		ProgressWidgetComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ProgressWidget = CreateWidget<UResearchProgressWidget>(GetWorld(), UResearchProgressWidget::StaticClass());
		if (ProgressWidget)
		{
			ProgressWidgetComp->SetWidget(ProgressWidget);
		}
		else
		{
			ProgressWidgetComp->SetVisibility(false);
		}
	}
}

void AResearchStove::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (CartVisual)
	{
		CartVisual->Display(Method,StoredItemIDs);
		if (bResearching && ResearchTotalTime > 0) CartVisual->Animate(1.f-ResearchRemainTime/ResearchTotalTime);
	}

	if (!bResearching)
	{
		// 备料阶段卡片也在显示，玩家走位后要跟着转，否则只剩一条边
		UpdateProgressWidget();
		return;
	}

	ResearchRemainTime -= DeltaTime;
	if (SampleMesh->IsVisible() && Method == ETrialMethod::Roast)
	{
		const float T = FMath::Clamp(ResearchRemainTime / ResearchTotalTime, 0.f, 1.f);
		SampleMesh->SetVectorParameterValueOnMaterials(TEXT("Color"), FVector(.36f+.64f*T,.12f+.88f*T,.06f+.94f*T));
	}
	if (ResearchRemainTime <= 0.f)
	{
		ResearchRemainTime = 0.f;
		FinishResearch();
		return;
	}

	UpdateProgressWidget();
}

bool AResearchStove::AddFood(AItemActor* Food)
{
	if (Food && Food->bNeedsReheating) return false;
	if (!Food)
	{
		OnResearchFailed(TEXT("NoFood"));
		return false;
	}

	// 研究中不接受新的食材
	if (bResearching)
	{
		UE_LOG(LogTemp, Log, TEXT("[ResearchStove] 投入失败：正在研究中"));
		OnResearchFailed(TEXT("Busy"));
		return false;
	}

	// 空碟/脏碟不是食材，不能投入研究
	if (Food->bIsEmptyPlate || Food->bIsDirtyPlate)
	{
		UE_LOG(LogTemp, Log, TEXT("[ResearchStove] 投入失败：碟子不能用于研究"));
		OnResearchFailed(TEXT("NoItemID"));
		return false;
	}

	const int32 ItemID = Food->GetItemID();
	if (ItemID < 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ResearchStove] 投入失败：物品(%s)没有有效 ItemID（请配置 ItemInfoRow）"), *Food->GetName());
		OnResearchFailed(TEXT("NoItemID"));
		return false;
	}

	if (!Food->IsLooseIngredient() || !CanAcceptItem(ItemID))
	{
		OnResearchFailed(TEXT("TrayUnavailable"));
		return false;
	}
	StoredItemIDs.Add(ItemID);
	// 暂存而非销毁：研究失败/清炉时退还食材
	Food->SetActorEnableCollision(false);
	Food->SetActorHiddenInGame(true);
	Food->SetOwner(this);
	HeldFoodActors.Add(Food);
	ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::ResearchItem, ItemID, this);

	UE_LOG(LogTemp, Log, TEXT("[ResearchStove] 投入食材 ItemID=%d，炉内共 %d 份"), ItemID, StoredItemIDs.Num());
	OnFoodAdded(ItemID, StoredItemIDs.Num());

	// 备料阶段（配方未凑齐）也要立刻把图标显示出来，不等研究开始
	UpdateProgressWidget();

	return true;
}

bool AResearchStove::TryStartMatchingResearch()
{
	if (bResearching)
	{
		return false;
	}

	if (IsJournalOnly() || StoredItemIDs.IsEmpty()) return false;
	StartResearch(INDEX_NONE);
	return true;
}

void AResearchStove::ClearFoods()
{
	SampleMesh->SetVisibility(false);
	RefundHeldFoods();
	StoredItemIDs.Empty();
	bResearching = false;
	ResearchRemainTime = 0.f;
	ResearchTotalTime = 0.f;
	ActiveRecipeIndex = INDEX_NONE;
	UpdateProgressWidget();
}

void AResearchStove::ConsumeHeldFoods()
{
	for (const TWeakObjectPtr<AItemActor>& Weak : HeldFoodActors)
	{
		if (AItemActor* Food = Weak.Get())
		{
			Food->Destroy();
		}
	}
	HeldFoodActors.Reset();
	HeldFoodStock.Reset();
}

void AResearchStove::RefundHeldFoods()
{
	UWorld* World = GetWorld();
	int32 Slot = 0;
	// 1) 手持投入的实物：恢复可见/可拾取，散落在炉前
	for (const TWeakObjectPtr<AItemActor>& Weak : HeldFoodActors)
	{
		AItemActor* Food = Weak.Get();
		if (!IsValid(Food) || Food->IsActorBeingDestroyed()) continue;
		const FVector Drop = GetActorLocation() + GetActorForwardVector() * 70.f
			+ FVector(0.f, (Slot % 2 ? 1.f : -1.f) * 40.f * (Slot / 2 + 1), 30.f);
		Food->SetOwner(nullptr);
		Food->SetActorHiddenInGame(false);
		Food->SetActorEnableCollision(true);
		Food->SetActorLocation(Drop);
		Food->bPickable = true;
		Food->SetItemState(EItemState::EIS_Idle);
		++Slot;
	}
	HeldFoodActors.Reset();
	// 2) 册内选料（篮子/冰箱来源）：按记录生成等价实物丢在炉前，捡到即退还
	if (World && HeldFoodStock.Num() > 0)
	{
		// ID → 物品类：走项目惯例，取食材箱（AFoodSpawner）配置的 SpawnItemActorClass
		TMap<int32, TSubclassOf<AItemActor>> ClassByID;
		for (TActorIterator<AFoodSpawner> It(World); It; ++It)
		{
			const TSubclassOf<AItemActor> Type = It->SpawnItemActorClass;
			if (!Type) continue;
			const AItemActor* CDO = Type->GetDefaultObject<AItemActor>();
			if (CDO && CDO->GetItemID() >= 0) ClassByID.Add(CDO->GetItemID(), Type);
		}
		for (const TPair<int32,bool>& Pair : HeldFoodStock)
		{
			const TSubclassOf<AItemActor>* Found = ClassByID.Find(Pair.Key);
			if (!Found) continue;
			const FVector Drop = GetActorLocation() + GetActorForwardVector() * 70.f
				+ FVector(0.f, (Slot % 2 ? 1.f : -1.f) * 40.f * (Slot / 2 + 1), 30.f);
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			World->SpawnActor<AItemActor>(*Found, FTransform(FRotator::ZeroRotator, Drop), SpawnParams);
			++Slot;
		}
	}
	HeldFoodStock.Reset();
}

namespace
{
	struct FTrialMatch
	{
		int32 Exact = INDEX_NONE;
		int32 OtherMethod = INDEX_NONE;
		int32 MissingItem = INDEX_NONE;
	};

	FTrialMatch MatchTrial(const AResearchStove& Stove, const TMap<int32,int32>& Counts)
	{
		FTrialMatch Match;
		const auto* GI = Stove.GetGameInstance<UBaseGameInstance>();
		int32 FewestMissing = AResearchStove::TrayCapacity + 1;
		for (int32 Index = 0; Index < Stove.Recipes.Num(); ++Index)
		{
			const auto& Recipe = Stove.Recipes[Index];
			if (Recipe.RequiredItems.IsEmpty() || Recipe.UnlockFoodID < 0) continue;
			const bool bKnown = GI && GI->IsRecipeUnlocked(Recipe.UnlockFoodID);
			if (Recipe.RequiredItems.OrderIndependentCompareEqual(Counts))
			{
				if (Recipe.Method == Stove.Method)
				{
					Match.Exact = Index;
					if (!bKnown) return Match;
				}
				else if (!bKnown && (Match.OtherMethod == INDEX_NONE || Recipe.Method == ETrialMethod::Roast))
					Match.OtherMethod = Index;
				continue;
			}
			if (bKnown || Recipe.Method != Stove.Method || Counts.IsEmpty()) continue;

			// Only suggest adding an ingredient if nothing already in the pot needs removing.
			int32 Missing = 0;
			int32 FirstMissing = INDEX_NONE;
			int32 Used = 0;
			for (const auto& Need : Recipe.RequiredItems)
			{
				const int32 Have = Counts.FindRef(Need.Key);
				Used += FMath::Min(Have, Need.Value);
				if (Have < Need.Value)
				{
					Missing += Need.Value - Have;
					if (FirstMissing == INDEX_NONE || Need.Key < FirstMissing) FirstMissing = Need.Key;
				}
			}
			if (Used == Stove.StoredItemIDs.Num() && Used + Missing <= AResearchStove::TrayCapacity
				&& Missing > 0 && Missing < FewestMissing)
			{
				Match.MissingItem = FirstMissing;
				FewestMissing = Missing;
			}
		}
		return Match;
	}

	TMap<int32,int32> CountIngredients(const TArray<int32>& Items)
	{
		TMap<int32,int32> Counts;
		for (int32 ID : Items) ++Counts.FindOrAdd(ID);
		return Counts;
	}
}

int32 AResearchStove::FindMatchingRecipeIndex() const
{
	return MatchTrial(*this, CountIngredients(StoredItemIDs)).Exact;
}

bool AResearchStove::CanAcceptItem(int32 ItemID) const
{
	return !IsJournalOnly() && !bResearching && ItemID >= 0 && StoredItemIDs.Num() < TrayCapacity;
}

bool AResearchStove::GetMissingItemsForBestRecipe(TMap<int32, int32>& OutMissingItems, int32& OutRecipeIndex) const
{
	OutMissingItems.Reset();
	OutRecipeIndex = INDEX_NONE;

	TMap<int32, int32> StoredCount;
	for (const int32 ID : StoredItemIDs)
	{
		StoredCount.FindOrAdd(ID)++;
	}

	int32 BestMissingTotal = TNumericLimits<int32>::Max();
	for (int32 i = 0; i < Recipes.Num(); ++i)
	{
		const FResearchRecipe& Recipe = Recipes[i];
		if (Recipe.RequiredItems.Num() == 0)
		{
			continue;
		}
		if (IsRecipeAlreadyUnlocked(Recipe.UnlockFoodID))
		{
			continue;
		}

		TMap<int32, int32> Missing;
		int32 MissingTotal = 0;
		for (const TPair<int32, int32>& Require : Recipe.RequiredItems)
		{
			const int32* Have = StoredCount.Find(Require.Key);
			const int32 Lack = Require.Value - (Have ? *Have : 0);
			if (Lack > 0)
			{
				Missing.Add(Require.Key, Lack);
				MissingTotal += Lack;
			}
		}

		if (MissingTotal < BestMissingTotal)
		{
			BestMissingTotal = MissingTotal;
			OutRecipeIndex = i;
			OutMissingItems = MoveTemp(Missing);
		}
	}

	return OutRecipeIndex != INDEX_NONE;
}

bool AResearchStove::OpenStation(AShootCharacter* Cook)
{
	auto* PC = Cook ? Cast<APlayerController>(Cook->GetController()) : nullptr;
	if (!PC) return false;
	// 食谱册与研究炉已合并：研究炉空手按 E 一律翻开菜谱册（册内「探索菜肴」用本机做研究）。
	// 研究中不打断；纯展示型旧配置（带 RecipeJournal Tag）行为不变。
	if (!IsJournal() && bResearching) return false;
	URecipeBookWidget::ToggleForPlayer(PC);
	return true;
}

void AResearchStove::StartResearch(int32)
{
	bResearching = true;
	ActiveRecipeIndex = INDEX_NONE;
	ResearchRemainTime = ResearchTotalTime = 3.f;
	if (!CartVisual && StoredItemIDs.Contains(10))
	{
		SampleMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/_Demo/Models/Plants/SM_ApplePickup.SM_ApplePickup")));
		SampleMesh->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/_Demo/Models/Plants/M_AppleRoasting.M_AppleRoasting")));
		SampleMesh->SetVisibility(true);
	}
	OnResearchStart(INDEX_NONE, ResearchTotalTime);
	UpdateProgressWidget();
}

void AResearchStove::FinishResearch()
{
	bResearching = false;
	ResearchRemainTime = 0.f;
	ResearchTotalTime = 0.f;

	SampleMesh->SetVisibility(false);
	const auto Counts = CountIngredients(StoredItemIDs);
	const auto Match = MatchTrial(*this, Counts);
	const int32 Idx = Match.Exact;
	StoredItemIDs.Reset();
	if (!Recipes.IsValidIndex(Idx) || IsRecipeAlreadyUnlocked(Recipes[Idx].UnlockFoodID))
	{
		FString Observation = TEXT("这些味道不太合拍，试试换一种搭配。");
		const TCHAR* Reason = TEXT("NoRecipe");
		if (Recipes.IsValidIndex(Idx))
		{
			Reason = TEXT("AlreadyKnown");
			Observation = TEXT("这道菜已经记录在菜谱册中。");
		}
		else if (Recipes.IsValidIndex(Match.OtherMethod))
		{
			Reason = TEXT("WrongMethod");
			const auto Better = Recipes[Match.OtherMethod].Method;
			const TCHAR* Subject = Counts.Num() == 1 ? TEXT("这种食材") : TEXT("这些食材");
			Observation = Better == ETrialMethod::Juice
				? FString::Printf(TEXT("%s更适合放进榨汁机榨成果汁。"), Subject)
				: FString::Printf(TEXT("%s直接%s，似乎更能激发香味。"), Subject,
					Better == ETrialMethod::Roast ? TEXT("烤") : Better == ETrialMethod::Fry ? TEXT("煎") : TEXT("煮"));
		}
		else if (Match.MissingItem != INDEX_NONE)
		{
			Reason = TEXT("MissingIngredient");
			auto* GI = GetGameInstance<UBaseGameInstance>();
			FString Name = GI && GI->foodSystem ? GI->foodSystem->GetItemDisplayName(Match.MissingItem) : FString();
			if (Name == TEXT("林菇")) Name = TEXT("菌菇");
			if (Name.IsEmpty() || Name.StartsWith(TEXT("食材")) || Name.Len() > 8) Name = TEXT("别的食材");
			Observation = FString::Printf(TEXT("味道有些单调，也许可以加点%s。"), *Name);
		}
		if (TrialResult.IsBound()) TrialResult.Broadcast(INDEX_NONE,Observation);
		else NotifyLocalPlayers(TEXT("试菜结果"), Observation, FLinearColor(.93f,.75f,.45f));
		OnResearchFailed(Reason);
		// 研究失败：不扣除食材，炉前退还
		RefundHeldFoods();
		ActiveRecipeIndex = INDEX_NONE;
		ResearchTotalTime = 0.f;
		UpdateProgressWidget();
		return;
	}

	const int32 UnlockFoodID = Recipes[Idx].UnlockFoodID;
	UnlockRecipe(UnlockFoodID);
	// 研究成功：食材此时才真正消耗
	ConsumeHeldFoods();
	OnResearchComplete(UnlockFoodID);

	// 研究完成反馈：菜名 + "已加入菜单"，让玩家知道接下来客人会点这道菜
	FString FoodName = FString::Printf(TEXT("菜品 %d"), UnlockFoodID);
	TSubclassOf<AActor> DishClass = nullptr;
	if (const UBaseGameInstance* GI = GetWorld() ? Cast<UBaseGameInstance>(GetWorld()->GetGameInstance()) : nullptr)
	{
		if (GI->foodSystem)
		{
			const FMenuData Menu = GI->foodSystem->GetMenuData(UnlockFoodID);
			if (Menu.FoodID >= 0 && !Menu.FoodName.IsEmpty())
			{
				FoodName = Menu.FoodName;
			}
			DishClass = Menu.CookedActorClass;
		}
	}
	const int32 Portions = MenuShopping::Portions(GetWorld(), Recipes[Idx].RequiredItems);
	FString Supply = FString::Printf(TEXT("现有食材够供应 %d 份。"), Portions);
	if (Counts.Num() == 1 && Experimenter.IsValid())
		if (const auto* Basket = Experimenter->GetEquippedBasket())
		{
			const int32 Ingredient = Counts.CreateConstIterator().Key();
			int32 InBasket = 0;
			for (const auto& Slot : Basket->BasketItems)
				if (Slot.ItemClass && Slot.ItemClass->GetDefaultObject<AItemActor>()->GetItemID() == Ingredient) InBasket += Slot.Quantity;
			if (auto* GI = GetGameInstance<UBaseGameInstance>(); GI && GI->foodSystem)
				Supply = FString::Printf(TEXT("篮里还剩 %d 个%s，够供应 %d 份。"), InBasket, *GI->foodSystem->GetItemDisplayName(Ingredient), Portions);
		}
	const bool bPresented = TrialResult.IsBound();
	if (bPresented) TrialResult.Broadcast(UnlockFoodID,Supply);
	else NotifyLocalPlayers(FString(TEXT("新菜谱 · ")) + FoodName,
		TEXT("可在菜谱册查看食材和做法。"), FLinearColor(.65f,.88f,.53f));

	// 首次发现演出：本地玩家各自举起成品模型展示 3 秒（多人分屏互不影响）
	if (!bPresented && DishClass && GetWorld())
	{
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* PC = It->Get();
			if (PC && PC->IsLocalController())
			{
				if (ACharacter* PlayerChar = Cast<ACharacter>(PC->GetPawn()))
				{
					AFirstDiscoveryCelebration::SpawnForPlayer(PlayerChar, DishClass, 3.f);
				}
			}
		}
	}

	// 研究完成后清空炉内食材
	if (bClearAfterResearch)
	{
		StoredItemIDs.Empty();
	}
	ActiveRecipeIndex = INDEX_NONE;
	UpdateProgressWidget();
}

void AResearchStove::UnlockRecipe(int32 FoodID)
{
	if (FoodID < 0)
	{
		return;
	}

	UBaseGameInstance* GI = GetWorld() ? Cast<UBaseGameInstance>(GetWorld()->GetGameInstance()) : nullptr;
	if (!GI)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ResearchStove] 解锁失败：找不到 UBaseGameInstance"));
		return;
	}

	TArray<int32> IDs;
	IDs.Add(FoodID);
	if (!GI->IsRecipeUnlocked(FoodID))
	{
		ShopGrowth::RecordResearch(*GI, FoodID);
	}
	GI->UnlockRecipes(IDs);

	UE_LOG(LogTemp, Log, TEXT("[ResearchStove] 已解锁菜谱 FoodID=%d"), FoodID);
	if (GEngine && !TrialResult.IsBound())
	{
		GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Green,
			FString::Printf(TEXT("[研究炉] 新菜谱已解锁！FoodID = %d"), FoodID));
	}
}

bool AResearchStove::IsRecipeAlreadyUnlocked(int32 FoodID) const
{
	if (FoodID < 0)
	{
		return false;
	}
	const UBaseGameInstance* GI = GetWorld() ? Cast<UBaseGameInstance>(GetWorld()->GetGameInstance()) : nullptr;
	// 查不到 GameInstance 时按未解锁处理：研究功能不能因为初始化顺序被整体关掉
	return GI && GI->IsRecipeUnlocked(FoodID);
}

void AResearchStove::NotifyLocalPlayers(const FString& Title, const FString& Body, FLinearColor Accent) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* PC = It->Get())
		{
			if (PC->IsLocalController())
			{
				UDiscoveryToastWidget::ShowMessage(PC, Title, Body, Accent);
			}
		}
	}
}

void AResearchStove::UpdateProgressWidget()
{
	if (!ProgressWidgetComp)
	{
		return;
	}

	const bool bRunning = bResearching && ResearchTotalTime > 0.f;
	// 配方没凑齐时也显示卡片：玩家要先看到自己往里放了什么
	const bool bWaiting = !bResearching && StoredItemIDs.Num() > 0;
	bool bTargeted = false;
	if (!bRunning && !bWaiting)
	{
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			const auto* PC = It->Get();
			const auto* Cook = PC && PC->IsLocalController() ? Cast<AShootCharacter>(PC->GetPawn()) : nullptr;
			if (Cook && Cook->GetOverlappingResearchStove() == this) { bTargeted = true; break; }
		}
	}
	const int32 Capacity = TrayCapacity;
	const bool bShow = !IsJournalOnly() && (bRunning || bWaiting || bTargeted);
	ProgressWidgetComp->SetVisibility(bShow);
	if (!bShow)
	{
		return;
	}

	if (ProgressWidget)
	{
		if (bRunning)
		{
			ProgressWidget->SetProgress(ResearchRemainTime, ResearchTotalTime);
		}
		else
		{
			// 配方已凑齐时提醒玩家手动确认，避免玩家以为还会自动开始
			ProgressWidget->SetPending(StoredItemIDs.Num(), TEXT("待试菜"));
		}
		ProgressWidget->SetIngredientList(StoredItemIDs, Capacity);
		// 带食材图标行时卡片会变高，世界空间控件不会自动跟着长
		ProgressWidgetComp->SetDrawSize(ProgressWidget->GetCardDrawSize());
	}

	// 游戏相机接近俯视，世界空间控件保持竖直时几乎是侧对屏幕，只剩一条黑边；
	// 每帧转向相机才能看清进度条
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (PC && PC->PlayerCameraManager)
	{
		const FVector ToCamera = PC->PlayerCameraManager->GetCameraLocation() - ProgressWidgetComp->GetComponentLocation();
		ProgressWidgetComp->SetWorldRotation(ToCamera.Rotation());
	}
}

void AResearchStove::OnInteractionOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	AShootCharacter* Character = Cast<AShootCharacter>(OtherActor);
	if (!Character)
	{
		return;
	}

	Character->AddOverlappingResearchStove(this);

	// 当提示控件未被其它玩家占用时，显示"按 E 投入食材研究"提示。
	// 默认关闭：E 提示统一由角色显示（每个本地玩家一份），TipsWidget 只做位置锚点。
	if (LocalPlayer == nullptr && TipsWidget && InteractionPromptTuning::UseDeviceOwnPromptTips())
	{
		TipsWidget->SetVisibility(true);
		if (APawn* AP = Cast<APawn>(OtherActor))
		{
			if (APlayerController* APC = Cast<APlayerController>(AP->GetController()))
			{
				if (ULocalPlayer* LP = APC->GetLocalPlayer())
				{
					// 设置 OwnerPlayer，使控件归属于该本地玩家（多人分屏隔离）
					TipsWidget->SetOwnerPlayer(LP);
					LocalPlayer = LP;
				}
			}
		}
	}
}

void AResearchStove::OnInteractionEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	AShootCharacter* Character = Cast<AShootCharacter>(OtherActor);
	if (!Character)
	{
		return;
	}

	// 只注销自己：多台研究炉范围交叠时，另一台仍是候选目标
	Character->RemoveOverlappingResearchStove(this);

	// 离开时隐藏提示控件（仅当占用者正是该玩家）
	if (LocalPlayer && TipsWidget)
	{
		if (APawn* AP = Cast<APawn>(OtherActor))
		{
			if (APlayerController* APC = Cast<APlayerController>(AP->GetController()))
			{
				if (ULocalPlayer* LP = APC->GetLocalPlayer())
				{
					if (LocalPlayer == LP)
					{
						TipsWidget->SetVisibility(false);
						LocalPlayer = nullptr;
					}
				}
			}
		}
	}
}
