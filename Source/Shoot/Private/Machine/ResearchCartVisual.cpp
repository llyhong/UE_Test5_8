#include "Machine/ResearchCartVisual.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	UStaticMesh* Shape(const TCHAR* Path) { return LoadObject<UStaticMesh>(nullptr,Path); }
	const TCHAR* const IngredientShapes[] = {
		TEXT("/Game/_LOCAL/Crops/SM_Tomato"),TEXT("/Game/_Demo/Models/Plants/SM_Corn"),
		TEXT("/Game/Fab/Egg/egg_fbx/StaticMeshes/egg_fbx"),TEXT("/Game/_LOCAL/beef/SM_PROP_food_meat_01"),
		TEXT("/Game/_LOCAL/beef/SM_PROP_food_mushroom_02"),TEXT("/Game/_LOCAL/beef/SM_PROP_food_mushroom_01"),
		TEXT("/Game/_LOCAL/DownloadModel/SHit/SM_Shit"),TEXT("/Game/_LOCAL/DownloadModel/SHit/SM_Shit"),
		TEXT("/Game/Fantastic_Village_Pack/meshes/props/food/SM_PROP_food_salad"),TEXT("/Game/Fantastic_Village_Pack/meshes/environment/SM_ENV_PLANT_leaf_village"),
		TEXT("/Game/_Demo/Models/Plants/SM_ApplePickup"),TEXT("/Game/_LOCAL/beef/SM_PROP_food_mushroom_02")
	};
}

UStaticMeshComponent* UResearchCartVisual::Part(UStaticMesh* Mesh,FVector Position,float Scale)
{
	if (!Mesh) return nullptr;
	AActor* Host = CastChecked<AActor>(GetOuter());
	auto* C = NewObject<UStaticMeshComponent>(Host);
	C->SetStaticMesh(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCanEverAffectNavigation(false);
	C->SetOnlyOwnerSee(bPreview);
	Host->AddInstanceComponent(C);
	C->SetWorldTransform(FTransform(CartFrame.GetRotation(),CartFrame.TransformPositionNoScale(Position),FVector(Scale)));
	C->RegisterComponent();
	return C;
}

void UResearchCartVisual::Setup(AActor* Host,const FTransform& Frame,bool bPrivate)
{
	check(Host == GetOuter());
	CartFrame = Frame;
	bPreview = bPrivate;
	Part(Shape(TEXT("/Game/_Demo/ResearchCart/SM_ResearchCart")),FVector::ZeroVector);
	Display(ETrialMethod::Roast,{});
}

void UResearchCartVisual::Display(ETrialMethod Method,const TArray<int32>& Items)
{
	for (UStaticMeshComponent* Puff : Steam) Puff->SetVisibility(false);
	if (bInitialized && LastMethod == Method && LastItems == Items) return;
	const bool bGrill = Method == ETrialMethod::Roast;
	const bool bSoup = Method == ETrialMethod::Boil;
	const bool bJuice = Method == ETrialMethod::Juice;
	if (!bInitialized || LastMethod != Method)
	{
		for (UStaticMeshComponent* C : Tools) if (C) C->DestroyComponent();
		Tools.Reset();
		if (bJuice)
		{
			auto* Mesh = Shape(TEXT("/Game/_LOCAL/AI_Gen/Juicer/SM_Juicer"));
			if (Mesh)
			{
				const FBox Box = Mesh->GetBoundingBox();
				const float Scale = 80.f / FMath::Max(1., Box.GetSize().GetMax());
				Tools.Add(Part(Mesh,FVector(0,0,79.f-Box.Min.Z*Scale),Scale));
			}
		}
		else
		{
			Tools.Add(Part(Shape(bGrill ? TEXT("/Game/_Demo/ResearchCart/SM_TableGrill") : TEXT("/Game/_Demo/ResearchCart/SM_TableBurner")),FVector(0,0,79)));
			if (!bGrill)
			{
				auto* Mesh = Shape(bSoup ? TEXT("/Game/_LOCAL/KitchenAssets/Meshes/SM_Pot") : TEXT("/Game/_LOCAL/KitchenAssets/Meshes/SM_Fry_Pan"));
				const float Scale = bSoup ? .64f : .61f;
				if (Mesh) Tools.Add(Part(Mesh,FVector(0,bSoup ? 0 : 10,87.5f-Mesh->GetBoundingBox().Min.Z*Scale),Scale));
			}
		}
	}
	for (UStaticMeshComponent* C : Food) if (C) C->DestroyComponent();
	Food.Reset(); Rest.Reset();
	for (int32 I=0; I<Items.Num(); ++I)
	{
		const int32 ID=Items[I];
		if (ID < 0 || ID >= UE_ARRAY_COUNT(IngredientShapes)) continue;
		auto* Mesh = Shape(IngredientShapes[ID]);
		if (!Mesh) continue;
		const FBox Box = Mesh->GetBoundingBox();
		const float Scale = (Items.Num() > 1 ? 12.f : 16.f)/FMath::Max(1.,Box.GetSize().GetMax());
		const float Angle = 2.f*PI*I/Items.Num();
		const float Radius = Items.Num()==1 ? 0.f : 9.f;
		const FVector Middle(Radius*FMath::Cos(Angle),Radius*FMath::Sin(Angle),bJuice ? 152.f : bSoup ? 104.f : 94.f);
		auto* C = Part(Mesh,Middle-FVector(Box.GetCenter().X,Box.GetCenter().Y,Box.Min.Z)*Scale,Scale);
		if (!C) continue;
		if (ID == 10 && bGrill)
			C->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/_Demo/Models/Plants/M_AppleRoasting")));
		Food.Add(C); Rest.Add(C->GetComponentLocation());
	}
	LastItems = Items; LastMethod = Method; bInitialized = true;
}
void UResearchCartVisual::Animate(float Progress)
{
	if (bPreview && Steam.IsEmpty())
	{
		auto* Plane = Shape(TEXT("/Engine/BasicShapes/Plane"));
		auto* Material = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/_Demo/ResearchCart/M_CookingSteam"));
		for (int32 I=0; Plane && Material && I<5; ++I)
		{
			auto* Puff = Part(Plane,FVector::ZeroVector);
			Puff->SetMaterial(0,Material);
			Puff->SetCastShadow(false);
			Steam.Add(Puff);
		}
	}
	for (int32 I=0; I<Steam.Num(); ++I)
	{
		Steam[I]->SetVisibility(true);
		const float Age = FMath::Frac(Progress*2.3f + I*.2f);
		const float Fade = FMath::Sin(Age*PI);
		const FVector Offset(FMath::Sin(I*2.f+Age*4.f)*7,0,105+Age*42);
		Steam[I]->SetWorldLocation(CartFrame.TransformPositionNoScale(Offset));
		Steam[I]->SetWorldRotation(CartFrame.GetRotation()*FRotator(-85,90,0).Quaternion());
		Steam[I]->SetWorldScale3D(FVector(.20f+.20f*Age)*Fade);
	}
	for (int32 I=0; I<Food.Num(); ++I)
	{
		const float Wave = FMath::Sin(Progress*PI*8+I);
		Food[I]->SetWorldLocation(Rest[I]+FVector::UpVector*FMath::Abs(Wave)*(LastMethod==ETrialMethod::Fry ? 5.f : 1.6f));
		if (Food[I]->GetMaterial(0) && Food[I]->GetMaterial(0)->GetName().Contains(TEXT("AppleRoasting")))
			Food[I]->SetVectorParameterValueOnMaterials(TEXT("Color"),FVector(1-.6f*Progress,1-.85f*Progress,1-.92f*Progress));
	}
}
