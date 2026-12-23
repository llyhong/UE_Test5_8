#include "Machine/GateCounter.h"
#include "UI/MenuNavigation.h"
#include "UI/FieldCatalogWidget.h"
#include "UI/RecipeBookWidget.h"
#include "UI/ModalHudMask.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Game/BaseLevelBP.h"
#include "Game/FoodSystem.h"
#include "Game/OrderSystem.h"
#include "Game/ShopGrowth.h"
#include "Game/MenuShopping.h"
#include "Engine/Texture2D.h"
#include "UObject/ConstructorHelpers.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "Game/TutorialTaskManager.h"
#include "EngineUtils.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Engine.h"
#include "ShootCharacter.h"
#include "Game/BaseGameInstance.h"
#include "Game/BusinessSimulation.h"
#include "Game/BusinessTime.h"
#include "Interaction/InteractionConfig.h"

AGateCounter::AGateCounter()
{
	PrimaryActorTick.bCanEverTick = false;

	GateMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GateMesh"));
	RootComponent = GateMesh;

	InteractionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractionSphere"));
	InteractionSphere->SetupAttachment(RootComponent);
	InteractionSphere->SetSphereRadius(InteractionRadius * InteractionScale::Get());
	// 视口里未选中也画出判定球，摆放关卡时能直接目测交互范围
	InteractionSphere->ShapeColor = FColor(180, 100, 230);
	InteractionSphere->bDrawOnlyIfSelected = false;
	InteractionSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	InteractionSphere->SetGenerateOverlapEvents(true);

	// 交互提示控件（如“按 E 开门营业”）：默认隐藏，靠近时显示；Widget Class 由蓝图在组件上配置
	TipsWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("TipsWidget"));
	TipsWidget->SetupAttachment(RootComponent);
	TipsWidget->SetVisibility(false);
}

void AGateCounter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// 编辑器视口预览：改 InteractionRadius 立刻反映到组件上，
	// 摆放关卡时看到的球就是运行时真正生效的判定范围
	ApplyInteractionScale();
}

void AGateCounter::ApplyInteractionScale()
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

void AGateCounter::BeginPlay()
{
	Super::BeginPlay();

	if (InteractionSphere)
	{
		// 确保交互球始终可生成重叠事件（防止蓝图层覆盖碰撞导致“靠近没反应”）
		InteractionSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		InteractionSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
		InteractionSphere->SetGenerateOverlapEvents(true);
		// 统一交互尺度：无条件按标准重设，覆盖蓝图里可能残留的旧半径
		ApplyInteractionScale();

		InteractionSphere->OnComponentBeginOverlap.AddDynamic(this, &AGateCounter::OnInteractionOverlap);
		InteractionSphere->OnComponentEndOverlap.AddDynamic(this, &AGateCounter::OnInteractionEndOverlap);
	}
}

UTimeSystem* AGateCounter::GetTimeSystem() const
{
	if (UWorld* W = GetWorld())
	{
		if (UBaseGameInstance* GI = Cast<UBaseGameInstance>(W->GetGameInstance()))
		{
			if (GI->businessSimulation)
			{
				return GI->businessSimulation->TimeSystem;
			}
		}
	}
	return nullptr;
}

bool AGateCounter::OpenBusiness()
{
	UTimeSystem* TS = GetTimeSystem();
	if (TS && !TS->IsBusinessOpen())
	{
		for (TActorIterator<ATutorialTaskManager> It(GetWorld()); It; ++It)
		{
			FText Reason;
			if (!It->CanOpenForTutorial(Reason))
			{
				OnOpenResult(false);
				return false;
			}
		}
	}
	const bool bOk = TS ? TS->OpenBusiness() : false;
	OnOpenResult(bOk);
	if (bOk)
	{
		ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::OpenBusiness, INDEX_NONE, this);
	}
	return bOk;
}

void AGateCounter::OnInteractionOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (AShootCharacter* Player = Cast<AShootCharacter>(OtherActor))
	{
		if (bDebug && GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Yellow,
				FString::Printf(TEXT("[Gate] 重叠注册成功：%s 进入交互范围"), *GetNameSafe(Player)));
		}

		Player->AddOverlappingGate(this);

		// 当提示控件未被其它玩家占用时，显示“按 E 开门营业”提示。
		// 默认关闭：E 提示统一由角色身上的 InteractionPrompt 显示（每个本地玩家一份），
		// 这里的 TipsWidget 只作为统一提示的位置锚点，不再自己显示。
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
}

void AGateCounter::OnInteractionEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (AShootCharacter* Player = Cast<AShootCharacter>(OtherActor))
	{
		// 只注销自己，避免多台大门范围交叠时互相清目标
		Player->RemoveOverlappingGate(this);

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
}

namespace
{
	const FLinearColor GateMenuInk(FColor(59,57,47)), GateMenuPaper(FColor(255,242,211)), GateMenuTeal(FColor(58,112,105));
	void GateMenuPlace(UCanvasPanel* Parent, UWidget* Child, float X, float Y, float W, float H)
	{
		auto* Position = Parent->AddChildToCanvas(Child);
		Position->SetPosition({X,Y});
		Position->SetSize({W,H});
	}

	UTextBlock* GateMenuCaption(UWidgetTree* Tree, const FString& Value, float Size, FLinearColor Color)
	{
		auto* Text = Tree->ConstructWidget<UTextBlock>();
		Text->SetText(FText::FromString(Value));
		Text->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"),Size));
		Text->SetColorAndOpacity(Color);
		Text->SetJustification(ETextJustify::Center);
		return Text;
	}

	UBorder* GateMenuPaperCard(UWidgetTree* Tree, FLinearColor Color, float Radius)
	{
		auto* Card = Tree->ConstructWidget<UBorder>();
		Card->SetBrush(FSlateRoundedBoxBrush(Color,Radius));
		Card->SetPadding(FMargin(0));
		Card->SetVerticalAlignment(VAlign_Center);
		Card->SetHorizontalAlignment(HAlign_Center);
		return Card;
	}
}

UDailyMenuPosters::UDailyMenuPosters(const FObjectInitializer& Initializer) : Super(Initializer)
{
	static ConstructorHelpers::FObjectFinder<UTexture2D> Stamp(TEXT("/Game/_Demo/UI/T_ChefThumb"));
	ChefThumb = Stamp.Object;
	static ConstructorHelpers::FObjectFinder<UTexture2D> Frame(TEXT("/Game/_Demo/UI/T_PinnedMenuFrame"));
	PosterFrame = Frame.Object;
}

TSharedRef<SWidget> UDailyMenuPosters::RebuildWidget()
{
	if (!WidgetTree->RootWidget)
		WidgetTree->RootWidget = WidgetTree->ConstructWidget<UCanvasPanel>();
	return Super::RebuildWidget();
}

void UDailyMenuPosters::Draw(const TArray<int32>& Dishes, int32 Recommended, AOrderSystem* System)
{
	auto* Canvas = Cast<UCanvasPanel>(WidgetTree->RootWidget);
	if (!Canvas) return;
	Canvas->ClearChildren();
	auto* Heading = GateMenuPaperCard(WidgetTree,GateMenuTeal,10);
	Heading->SetContent(GateMenuCaption(WidgetTree,TEXT("今日菜单"),53,GateMenuPaper));
	GateMenuPlace(Canvas,Heading,298,16,428,88);
	auto* GI = GetGameInstance<UBaseGameInstance>();
	if (!GI || !GI->foodSystem) return;
	const float Width = FMath::Min(226.f, 946.f / FMath::Max(1,Dishes.Num()) - 12.f);
	const float Total = (Width + 12.f) * Dishes.Num() - 12.f;
	for (int32 I=0; I<Dishes.Num(); ++I)
	{
		const auto Dish = GI->foodSystem->GetMenuData(Dishes[I]);
		auto* Sheet = WidgetTree->ConstructWidget<UCanvasPanel>();
		const float X = (1024.f - Total)*.5f + I*(Width+12.f);
		GateMenuPlace(Canvas,Sheet,X,126,Width,270);
		Sheet->SetRenderTransformAngle(I%2 ? 1.5f : -1.5f);
		auto* Art = WidgetTree->ConstructWidget<UImage>();
		Art->SetBrushFromTexture(GI->foodSystem->GetFoodIcon(Dishes[I]));
		// The paper has a circular cutout for the dish illustration.
		GateMenuPlace(Sheet,Art,Width*.22f,53,Width*.56f,125);
		auto* Frame = WidgetTree->ConstructWidget<UImage>();
		Frame->SetBrushFromTexture(PosterFrame);
		GateMenuPlace(Sheet,Frame,0,0,Width,270);
		if (Dishes[I] == Recommended)
		{
			auto* Stamp = WidgetTree->ConstructWidget<UImage>();
			Stamp->SetBrushFromTexture(ChefThumb);
			GateMenuPlace(Sheet,Stamp,Width-62,0,64,64);
			auto* Ribbon = GateMenuPaperCard(WidgetTree,FLinearColor(FColor(171,45,37)),5);
			Ribbon->SetContent(GateMenuCaption(WidgetTree,TEXT("主厨推荐"),14,GateMenuPaper));
			GateMenuPlace(Sheet,Ribbon,Width-84,57,83,26);
		}
		GateMenuPlace(Sheet,GateMenuCaption(WidgetTree,Dish.FoodName,22,GateMenuInk),5,190,Width-10,36);
		const bool bSystemPick = System && System->GetSystemRecommendation() == Dishes[I];
		const int32 SellingPrice = System ? System->GetDishPrice(Dishes[I]) : Dish.Price;
		const FString Price = bSystemPick ? FString::Printf(TEXT("系统推荐 · %d 金币"),SellingPrice)
			: FString::Printf(TEXT("%d 金币"),SellingPrice);
		GateMenuPlace(Sheet,GateMenuCaption(WidgetTree,Price,16,bSystemPick ? GateMenuTeal : GateMenuInk),5,230,Width-10,30);
	}
}

ADailyMenuWall::ADailyMenuWall()
{
	WallMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WallMesh"));
	SetRootComponent(WallMesh);
	WallMesh->SetMobility(EComponentMobility::Static);
	WallMesh->SetCollisionProfileName(TEXT("BlockAll"));
	Posters = CreateDefaultSubobject<UWidgetComponent>(TEXT("MenuPosters"));
	Posters->SetupAttachment(RootComponent);
	Posters->SetRelativeLocation(FVector(610,-8,171));
	Posters->SetRelativeRotation(FRotator(0,-90,0));
	Posters->SetWidgetClass(UDailyMenuPosters::StaticClass());
	Posters->SetDrawSize({1024,416});
	Posters->SetBlendMode(EWidgetBlendMode::Transparent);
	Posters->SetRelativeScale3D(FVector(.28));
	Posters->SetCastShadow(false);
	Posters->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Posters->SetCanEverAffectNavigation(false);
	Posters->SetManuallyRedraw(true);
}

void ADailyMenuWall::BeginPlay()
{
	Super::BeginPlay();
	GetWorldTimerManager().SetTimer(BindTimer,this,&ADailyMenuWall::BindOrders,.25f,true);
	BindOrders();
}

void ADailyMenuWall::BindOrders()
{
	auto* GI = GetGameInstance<UBaseGameInstance>();
	auto* System = GI && GI->curLevelBP ? GI->curLevelBP->orderSystem.Get() : nullptr;
	if (!System || !System->orderCfg) return;
	GetWorldTimerManager().ClearTimer(BindTimer);
	Orders = System;
	System->OnDailyMenuRefreshed.AddUObject(this,&ADailyMenuWall::RefreshPosters);
	RefreshPosters();
}

void ADailyMenuWall::RefreshPosters()
{
	if (!Orders.IsValid()) return;
	const auto Menu = Orders->GetDailyMenu();
	const int32 Recommended = Orders->GetChefRecommendation();
	const int32 SystemRecommended = Orders->GetSystemRecommendation();
	const float PriceMultiplier = Orders->orderCfg->SystemRecommendationPriceMultiplier;
	if (bHasDrawn && Displayed == Menu && Recommended == DisplayedRecommendation
		&& SystemRecommended == DisplayedSystemRecommendation && PriceMultiplier == DisplayedPriceMultiplier) return;
	Posters->InitWidget();
	if (auto* Sheet = Cast<UDailyMenuPosters>(Posters->GetUserWidgetObject()))
	{
		Sheet->TakeWidget();
		Sheet->Draw(Menu,Recommended,Orders.Get());
		Displayed = Menu;
		DisplayedRecommendation = Recommended;
		DisplayedSystemRecommendation = SystemRecommended;
		DisplayedPriceMultiplier = PriceMultiplier;
		bHasDrawn = true;
		Posters->RequestRedraw();
	}
}

bool AGateCounter::OpenMenu(APlayerController* Player)
{
	auto* GI = GetGameInstance<UBaseGameInstance>();
	auto* System = GI && GI->curLevelBP ? GI->curLevelBP->orderSystem.Get() : nullptr;
	if (!Player || !Player->IsLocalController() || !System || !System->orderCfg || !GetTimeSystem()) return false;
	auto* Menu = CreateWidget<UGateMenuWidget>(Player);
	return Menu && Menu->Open(this, System);
}

TSharedRef<SWidget> UGateMenuWidget::RebuildWidget()
{
	if (WidgetTree->RootWidget) return Super::RebuildWidget();
	auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;
	auto* Background = Root->AddChildToCanvas(FieldCatalog::Paper(WidgetTree));
	Background->SetAnchors(FAnchors(0,0,1,1));
	Background->SetOffsets(FMargin(0));
	auto* Scale = WidgetTree->ConstructWidget<UScaleBox>();
	auto* Fit = Root->AddChildToCanvas(Scale);
	Fit->SetAnchors(FAnchors(0,0,1,1));
	Fit->SetOffsets(FMargin(0));
	Scale->SetStretch(EStretch::ScaleToFit);
	auto* Size = WidgetTree->ConstructWidget<USizeBox>();
	Size->SetWidthOverride(FieldCatalog::PageSize.X);
	Size->SetHeightOverride(FieldCatalog::PageSize.Y);
	Scale->SetContent(Size);
	auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	Size->SetContent(Canvas);
	const FLinearColor Gold(FColor(246,199,78)), GoldEdge(FColor(255,240,172)), Brown(FColor(141,88,23));
	auto* Title = GateMenuCaption(WidgetTree,TEXT("今日菜单"),36,GateMenuInk);
	Title->SetVisibility(ESlateVisibility::HitTestInvisible);
	GateMenuPlace(Canvas,Title,650,24,300,64);
	for (const float X : {550.f,922.f})
	{
		auto* Rule = GateMenuPaperCard(WidgetTree,GateMenuTeal.CopyWithNewOpacity(.55f),1.f);
		Rule->SetVisibility(ESlateVisibility::HitTestInvisible);
		GateMenuPlace(Canvas,Rule,X,53,128,2);
	}
	GateMenuPlace(Canvas,GateMenuCaption(WidgetTree,TEXT("选择菜谱调整上架菜品 · E / Esc 关闭"),16,Brown),400,94,800,32);
	Catalog = CreateWidget<UFieldCatalogWidget>(GetOwningPlayer());
	Catalog->OnPurchase.BindUObject(this,&UGateMenuWidget::ToggleDish);
	Catalog->OnSecondaryAction.BindUObject(this,&UGateMenuWidget::RecommendDish);
	GateMenuPlace(Canvas,Catalog,FieldCatalog::ContentOrigin.X,FieldCatalog::ContentOrigin.Y,
		FieldCatalog::ContentSize.X,FieldCatalog::ContentSize.Y);
	auto* Done = WidgetTree->ConstructWidget<URecipeChoiceButton>();
	auto DoneStyle = Done->GetStyle();
	DoneStyle.SetNormal(FSlateRoundedBoxBrush(Gold,22.f,GoldEdge,3.f));
	DoneStyle.SetHovered(FSlateRoundedBoxBrush(GoldEdge,22.f,Gold,3.f));
	DoneStyle.SetPressed(FSlateRoundedBoxBrush(Gold*.9f,22.f,GoldEdge,3.f));
	MenuNavigation::Back(WidgetTree, Done);
	Done->Bind(FSimpleDelegate::CreateUObject(this,&UGateMenuWidget::Close));
	GateMenuPlace(Canvas,Done,1502,20,58,58);
	BusinessButton = WidgetTree->ConstructWidget<URecipeChoiceButton>();
	BusinessButton->SetStyle(DoneStyle);
	BusinessLabel = GateMenuCaption(WidgetTree,TEXT("营业"),24,Brown);
	BusinessButton->SetContent(BusinessLabel);
	BusinessButton->Bind(FSimpleDelegate::CreateUObject(this,&UGateMenuWidget::ApplyBusinessAction));
	GateMenuPlace(Canvas,BusinessButton,(FieldCatalog::PageSize.X - 250.f) * .5f,728,250,66);
	Feedback = GateMenuCaption(WidgetTree,FString(),18,Brown);
	GateMenuPlace(Canvas,Feedback,180,797,1240,54);
	return Super::RebuildWidget();
}

bool UGateMenuWidget::Open(AGateCounter* Entrance, AOrderSystem* System)
{
	Gate = Entrance;
	Orders = System;
	SetIsFocusable(true);
	if (!AddToPlayerScreen(300)) return false;
	auto* Clock = Entrance->GetTimeSystem();
	Clock->OnBusinessOpenChanged.AddDynamic(this,&UGateMenuWidget::OnBusinessChanged);
	OnBusinessChanged(Clock->IsBusinessOpen());
	ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::ViewDailyMenu, -1);
	HudMask = ModalHud::Hide(*this);
	System->OnDailyMenuRefreshed.AddUObject(this,&UGateMenuWidget::Refresh);
	GetWorld()->GetTimerManager().SetTimer(SupplyRefreshTimer,this,&UGateMenuWidget::Refresh,.5f,true);
	Refresh();
	ActivateWidget();
	Catalog->ActivateWidget();
	FInputModeUIOnly Input;
	Input.SetWidgetToFocus(TakeWidget());
	GetOwningPlayer()->SetInputMode(Input);
	GetOwningPlayer()->bShowMouseCursor = true;
	return true;
}

void UGateMenuWidget::Refresh()
{
	auto* GI = GetGameInstance<UBaseGameInstance>();
	if (!Catalog || !Orders.IsValid() || !GI || !GI->foodSystem) return;
	const auto Listed = Orders->GetDailyMenu();
	const int32 Recommended = Orders->GetChefRecommendation();
	const int32 SystemRecommended = Orders->GetSystemRecommendation();
	const auto Supply = Orders->GetUnpromisedSupply();
	const auto Available = Orders->GetAvailableDailyDishes();
	TArray<FFieldCatalogEntry> Rows;
	for (int32 ID : GI->foodSystem->GetAllFoodIDs())
	{
		const auto Dish = GI->foodSystem->GetMenuData(ID);
		if (!GI->IsRecipeUnlocked(ID) || !Dish.CookedActorClass || Dish.MenuItems.IsEmpty()) continue;
		const bool bListed = Listed.Contains(ID);
		auto& Row = Rows.AddDefaulted_GetRef();
		Row.ID = ID;
		Row.Icon = GI->foodSystem->GetFoodIcon(ID);
		Row.Name = Dish.FoodName;
		const bool bSystemPick = ID == SystemRecommended;
		const bool bChefPick = bListed && ID == Recommended;
		Row.Section = FString::Printf(TEXT("%s · 售价 %d 金币"), bListed ? TEXT("已上架") : TEXT("未上架"), Orders->GetDishPrice(ID));
		if (bSystemPick) Row.TileBadge = TEXT("系统推荐");
		if (bChefPick) Row.TileBadge += Row.TileBadge.IsEmpty() ? TEXT("主厨推荐") : TEXT(" · 主厨");
		if (bListed && Row.TileBadge.IsEmpty()) Row.TileBadge = TEXT("已上架");
		if (bListed && !bChefPick) Row.SecondaryAction = TEXT("设为主厨推荐");
		const int32 Portions = Supply.RemainingServings(ID,Dish.MenuItems);
		Row.SupplySummary = Portions == MAX_int32 ? TEXT("供应不限") : FString::Printf(TEXT("还能供应 %d 份"),Portions);
		Row.TileInfo = FString::Printf(TEXT("%d 金币\n%s"),Orders->GetDishPrice(ID),*Row.SupplySummary);
		TArray<FString> Details;
		if (bSystemPick) Details.Add(FString::Printf(TEXT("系统推荐：原价 %d，今日加价 %.0f%%"),Dish.Price,
			(Orders->orderCfg->SystemRecommendationPriceMultiplier - 1.f) * 100.f));
		if (bChefPick) Details.Add(FString::Printf(TEXT("主厨推荐：点菜权重 ×%.1f"),Orders->orderCfg->ChefRecommendationWeightMultiplier));
		TArray<int32> ItemIDs;
		Dish.MenuItems.GetKeys(ItemIDs);
		ItemIDs.Sort();
		for (int32 Item : ItemIDs)
		{
			const int32 Unpromised = Supply.Ingredients.FindRef(Item);
			const int32 Stock = MenuShopping::Stock(GetWorld(),Item);
			const FString StockText = Stock == MAX_int32 ? TEXT("不限") : FString::FromInt(Stock);
			const FString FreeText = Unpromised == MAX_int32 ? TEXT("不限") : FString::FromInt(FMath::Max(0,Unpromised));
			Details.Add(FString::Printf(TEXT("%s：每份需 %d 个 / 库存 %s / 可用 %s"),
				*GI->foodSystem->GetItemDisplayName(Item),Dish.MenuItems[Item],*StockText,*FreeText));
		}
		if (Supply.Prepared.FindRef(ID) > 0)
			Details.Add(FString::Printf(TEXT("其中已备好 %d 份"),Supply.Prepared.FindRef(ID)));
		Details.Add(TEXT("已扣除接单占用；共享食材份数不可相加"));
		Row.Action = bListed ? TEXT("下架") : TEXT("上架");
		FString DisabledReason;
		if (!Orders->CanEditDish(ID)) DisabledReason = TEXT("当前菜单已锁定");
		else if (bListed && Listed.Num() <= 1) DisabledReason = TEXT("至少保留一道菜");
		else if (!bListed)
		{
			DisabledReason = Orders->PreparationIssue(ID);
			if (DisabledReason.IsEmpty() && !Available.Contains(ID)) DisabledReason = TEXT("今日无法供应");
			if (DisabledReason.IsEmpty() && Listed.Num() >= Orders->orderCfg->DailyMenuCapacity) DisabledReason = TEXT("菜单已满，请先下架一道菜");
		}
		Row.bCanBuy = DisabledReason.IsEmpty();
		if (!DisabledReason.IsEmpty()) Details.Insert(DisabledReason,0);
		Row.Description = FString::Join(Details,TEXT("\n"));
	}
	Rows.Sort([&Listed](const auto& A,const auto& B){
		if (Listed.Contains(A.ID) != Listed.Contains(B.ID)) return Listed.Contains(A.ID);
		return A.ID < B.ID;
	});
	Catalog->SetEntries(FString::Printf(TEXT("已上架 %d / %d"),Listed.Num(),Orders->orderCfg->DailyMenuCapacity),MoveTemp(Rows),true);
}

void UGateMenuWidget::OnBusinessChanged(bool bOpen)
{
	bShowingClose = bOpen;
	BusinessLabel->SetText(FText::FromString(bOpen ? TEXT("打烊") : TEXT("营业")));
	auto* Clock = Gate.IsValid() ? Gate->GetTimeSystem() : nullptr;
	bool bEnabled = Clock && !Clock->IsEndOfDayReached() && !Clock->IsWaitingForCheckout();
	BusinessButton->SetIsEnabled(bEnabled);
	if (!bEnabled) Feedback->SetText(FText::FromString(bOpen ? TEXT("请先接待完店内的客人") : TEXT("今日营业已结束")));
	Refresh();
}

void UGateMenuWidget::ApplyBusinessAction()
{
	auto* Clock = Gate.IsValid() ? Gate->GetTimeSystem() : nullptr;
	if (!Clock) { Close(); return; }
	if (Clock->IsBusinessOpen() != bShowingClose) { OnBusinessChanged(Clock->IsBusinessOpen()); return; }
	if (bShowingClose)
	{
		Close();
		Clock->CloseBusiness();
		return;
	}
	if (Gate->OpenBusiness()) Close();
	else
	{
		FText Reason;
		for (TActorIterator<ATutorialTaskManager> It(GetWorld()); It; ++It)
			if (!It->CanOpenForTutorial(Reason)) break;
		Feedback->SetText(Reason.IsEmpty() ? FText::FromString(TEXT("当前不在营业时间")) : Reason);
	}
}

void UGateMenuWidget::RecommendDish(int32 ID)
{
	if (Orders.IsValid() && !Orders->SetChefRecommendation(ID)) Refresh();
}

void UGateMenuWidget::ToggleDish(int32 ID)
{
	if (!Orders.IsValid()) return;
	const bool bWasListed = Orders->GetDailyMenu().Contains(ID);
	if (!Orders->ToggleDailyMenuDish(ID)) Refresh();
	else if (!bWasListed)
	{
		ATutorialTaskManager::NotifyAction(GetWorld(), ETutorialTaskType::AddDishToMenu, ID,
			Gate.IsValid() ? Gate.Get() : nullptr);
	}
}

void UGateMenuWidget::Close()
{
	if (Catalog) Catalog->DeactivateWidget();
	MenuNavigation::RestoreGameInput(*this, false);
	RemoveFromParent();
}

FReply UGateMenuWidget::NativeOnKeyDown(const FGeometry& Geometry,const FKeyEvent& Key)
{
	if (Key.GetKey() == EKeys::Escape || Key.GetKey() == EKeys::E)
	{
		Close();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(Geometry,Key);
}

void UGateMenuWidget::NativeDestruct()
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(SupplyRefreshTimer);
	if (Gate.IsValid())
		if (auto* Clock = Gate->GetTimeSystem()) Clock->OnBusinessOpenChanged.RemoveDynamic(this,&UGateMenuWidget::OnBusinessChanged);
	if (Orders.IsValid()) Orders->OnDailyMenuRefreshed.RemoveAll(this);
	HudMask.Reset();
	if (Catalog) Catalog->DeactivateWidget();
	if (IsActivated()) MenuNavigation::RestoreGameInput(*this, false);
	Super::NativeDestruct();
}
