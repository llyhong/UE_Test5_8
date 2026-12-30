#include "UI/TrialKitchenWidget.h"
#include "Data/TrialMethod.h"
#include "Machine/ResearchStove.h"
#include "Machine/FridgeStock.h"
#include "Machine/StorageWarehouse.h"
#include "Item/FoodSpawner.h"
#include "Item/OutdoorBasket.h"
#include "Game/BaseGameInstance.h"
#include "Game/TutorialTaskManager.h"
#include "EngineUtils.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

TMap<int32, int32> TrialKitchen::Stock(AShootCharacter* Player, AStorageWarehouse* Fridge, bool bBasket)
{
	TMap<int32,int32> Counts;
	if (bBasket)
	{
		auto* Basket = Player ? Player->GetEquippedBasket() : nullptr;
		if (Basket) for (const auto& Stack : Basket->BasketItems)
			if (Stack.ItemClass && Stack.Quantity > 0)
				Counts.FindOrAdd(Stack.ItemClass->GetDefaultObject<AItemActor>()->GetItemID()) += Stack.Quantity;
	}
	else if (Fridge)
	{
		for (const auto& E : FridgeStock::Read(*Fridge))
		{
			if (E.ItemID < 0 || E.Quantity == 0) continue;
			int32& Count = Counts.FindOrAdd(E.ItemID);
			Count = (Count < 0 || E.Quantity < 0) ? -1 : Count + E.Quantity;
		}
	}
	return Counts;
}

AStorageWarehouse* TrialKitchen::FindFridge(AResearchStove* Station)
{
	AStorageWarehouse* Found = nullptr;
	float Best = MAX_flt;
	if (Station) for (TActorIterator<AStorageWarehouse> It(Station->GetWorld()); It; ++It)
	{
		float Distance = It->GetDistanceTo(Station);
		if (Distance < Best) { Best = Distance; Found = *It; }
	}
	return Found;
}

void UTrialKitchenWidget::Open(APlayerController* PC, AResearchStove* Station)
{
	auto* Panel = CreateWidget<UTrialKitchenWidget>(PC);
	if (!Panel) return;
	Panel->Stove = Station;
	Panel->Fridge = TrialKitchen::FindFridge(Station);
	Panel->SetIsFocusable(true);
	Panel->AddToPlayerScreen(80);
	Panel->Refresh();
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Panel->TakeWidget());
	PC->SetInputMode(Mode);
	PC->bShowMouseCursor = true;
}
TSharedRef<SWidget> UTrialKitchenWidget::RebuildWidget()
{
	return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
	[SNew(SBox).WidthOverride(460).MaxDesiredHeight(620)
	[SNew(SBorder).Padding(24).BorderBackgroundColor(FLinearColor(.14f,.12f,.08f,1))
	[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(Rows,SVerticalBox)]]]];
}
void UTrialKitchenWidget::Refresh()
{
	auto* Player = Cast<AShootCharacter>(GetOwningPlayerPawn());
	auto* GI = GetGameInstance<UBaseGameInstance>();
	if (!Rows || !Player || !GI || !GI->foodSystem || !Stove.IsValid()) return;
	Rows->ClearChildren();
	auto Label = [&](const FString& S) { Rows->AddSlot().AutoHeight().Padding(0,5)
		[SNew(STextBlock).Text(FText::FromString(S)).AutoWrapText(true)]; };
	auto Button = [&](const FString& S, auto Callback, bool bEnabled = true) {
		Rows->AddSlot().AutoHeight().Padding(0,2)[SNew(SButton).Text(FText::FromString(S))
			.IsEnabled(bEnabled).OnClicked_Lambda(Callback)]; };
	Label(TEXT("试菜台"));
	auto Ingredient = [&](int32 ID, int32 Count, bool bBasket) {
		const int32 Selected = Choices.FilterByPredicate([&](auto C){ return C.ID == ID && C.bBasket == bBasket; }).Num();
		Button(FString::Printf(TEXT("%s · %s  %s"), bBasket ? TEXT("篮子") : TEXT("冰箱"),
			*GI->foodSystem->GetItemDisplayName(ID), Count < 0 ? TEXT("不限") : *FString::FromInt(Count - Selected)),
			[this, ID, bBasket] { Choices.Add({ID,bBasket}); Refresh(); return FReply::Handled(); },
			(Count < 0 || Selected < Count) && Choices.Num() + Stove->StoredItemIDs.Num() < AResearchStove::TrayCapacity);
	};
	for (bool bBasket : {true, false})
		for (const auto& Pair : TrialKitchen::Stock(Player, Fridge.Get(), bBasket))
			Ingredient(Pair.Key, Pair.Value, bBasket);
	TArray<FString> Names;
	for (int32 ID : Stove->StoredItemIDs) Names.Add(GI->foodSystem->GetItemDisplayName(ID));
	for (auto C : Choices) Names.Add(GI->foodSystem->GetItemDisplayName(C.ID));
	Label(Names.IsEmpty() ? TEXT("盘中还没有食材。选食材，再选做法。") : FString::Join(Names,TEXT(" + ")));
	if (!Notice.IsEmpty()) Label(Notice);
	Button(TEXT("撤回上一份"), [this]{ Choices.Pop(); Refresh(); return FReply::Handled(); }, !Choices.IsEmpty());
	Button(TEXT("烤"), [this]{ return Cook(ETrialMethod::Roast); }, !Names.IsEmpty());
	Button(TEXT("煮"), [this]{ return Cook(ETrialMethod::Boil); }, !Names.IsEmpty());
	Button(TEXT("榨果汁"), [this]{ return Cook(ETrialMethod::Juice); }, !Names.IsEmpty());
	Button(TEXT("离开"), [this]{ RemoveFromParent(); return FReply::Handled(); });
}

FReply UTrialKitchenWidget::Cook(ETrialMethod Method)
{
	auto* Player = Cast<AShootCharacter>(GetOwningPlayerPawn());
	if (!Player || !Stove.IsValid() || Stove->bResearching || Player->GetOverlappingResearchStove() != Stove.Get())
	{ RemoveFromParent(); return FReply::Handled(); }
	if (TrialKitchen::Submit(Player, Stove.Get(), Fridge.Get(), Choices, Method, Notice)) RemoveFromParent();
	else { Choices.Reset(); Refresh(); }
	return FReply::Handled();
}

bool TrialKitchen::Submit(AShootCharacter* Player, AResearchStove* Stove, AStorageWarehouse* Fridge,
	const TArray<FChoice>& Choices, ETrialMethod Method, FString& Notice)
{
	if (!Player || !Stove || Stove->IsJournalOnly() || Stove->bResearching || (Choices.IsEmpty() && Stove->StoredItemIDs.IsEmpty()))
	{ Notice = TEXT("现在无法开火。"); return false; }
	auto* Basket = Player->GetEquippedBasket();
	auto ReadFridge = [&] { return Fridge ? FridgeStock::Read(*Fridge) : TArray<FFridgeIngredient>(); };
	const auto BasketStock = Stock(Player,Fridge,true);
	const auto FridgeStockCounts = Stock(Player,Fridge,false);
	TMap<int32,int32> BasketNeeds, FridgeNeeds;
	for (auto C : Choices) ++(C.bBasket ? BasketNeeds : FridgeNeeds).FindOrAdd(C.ID);
	bool bEnough = Choices.Num() + Stove->StoredItemIDs.Num() <= AResearchStove::TrayCapacity;
	for (auto Pair : BasketNeeds) bEnough &= BasketStock.FindRef(Pair.Key) >= Pair.Value;
	for (auto Pair : FridgeNeeds)
	{
		const int32 Count = FridgeStockCounts.FindRef(Pair.Key);
		bEnough &= Count < 0 || Count >= Pair.Value;
	}
	if (!bEnough)
	{
		Notice = TEXT("库存变了，请重新选食材。"); return false;
	}
	for (auto C : Choices)
	{
		if (C.bBasket)
		{
			const int32 I = Basket->BasketItems.IndexOfByPredicate([&](const auto& Stack){
				return Stack.ItemClass && Stack.ItemClass->template GetDefaultObject<AItemActor>()->GetItemID() == C.ID; });
			if (I == INDEX_NONE)
			{
				Notice = TEXT("篮中食材已变动，请重新选料。"); return false;
			}
			if (--Basket->BasketItems[I].Quantity == 0) Basket->BasketItems.RemoveAt(I);
		}
		else
		{
			// Read again after each unit so multiple finite boxes can supply a batch.
			const auto Current = ReadFridge();
			const auto* E = Current.FindByPredicate([&](const auto& Row){ return Row.ItemID == C.ID && Row.Quantity != 0; });
			if (!E || (!E->Source && !Fridge->ConsumeOne(E->ItemClass)))
			{
				if (Basket && !BasketNeeds.IsEmpty()) Basket->OnBasketChanged.Broadcast();
				Notice = TEXT("库存已变动。已取的食材留在盘上，可继续选料。");
				return false;
			}
			if (E->Source) E->Source->ConsumeOne();
		}
		Stove->StoredItemIDs.Add(C.ID);
		Stove->HeldFoodStock.Emplace(C.ID, C.bBasket); // 研究失败时按此退还
		ATutorialTaskManager::NotifyAction(Stove->GetWorld(), ETutorialTaskType::ResearchItem, C.ID, Stove);
	}
	if (!BasketNeeds.IsEmpty()) Basket->OnBasketChanged.Broadcast();
	Stove->Experimenter = Player;
	Stove->Method = Method;
	return Stove->TryStartMatchingResearch();
}
FReply UTrialKitchenWidget::NativeOnKeyDown(const FGeometry& G, const FKeyEvent& K)
{
	if (K.GetKey() == EKeys::Escape || K.GetKey() == EKeys::E) { RemoveFromParent(); return FReply::Handled(); }
	return Super::NativeOnKeyDown(G,K);
}
void UTrialKitchenWidget::NativeDestruct()
{
	if (auto* PC = GetOwningPlayer()) { PC->SetInputMode(FInputModeGameOnly()); PC->bShowMouseCursor = false; }
	Super::NativeDestruct();
}
