#include "NPC/GuestCharacter.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"

namespace
{
	TArray<FTransform> ReferencePoseCS(const FReferenceSkeleton& Skeleton)
	{
		TArray<FTransform> Pose = Skeleton.GetRefBonePose();
		for (int32 I = 1; I < Pose.Num(); ++I)
		{
			Pose[I] *= Pose[Skeleton.GetParentIndex(I)];
		}
		return Pose;
	}
}

// Transfer component-space rotations, preserving the target's local bind lengths,
// helper joints and FBX unit scale. Only the pelvis receives translation.
struct FGuestRetarget
{
	struct FBone
	{
		int32 Source = INDEX_NONE;
		FQuat Offset = FQuat::Identity;
	};
	TArray<FBone> Bones;
	TArray<FTransform> Pose;
	FQuat ToTarget;
	FVector SourceHip;
	FVector TargetHip;
	double HipScale = 1;
	double SeatedOffset = 0;
	int32 Hip = INDEX_NONE;
	int32 Feet[2] = {INDEX_NONE, INDEX_NONE};
	double FloorZ = 0;

	bool Bind(const FReferenceSkeleton& Source, const FReferenceSkeleton& Target, const FGuestProfileRow& Row)
	{
		const auto Src = ReferencePoseCS(Source);
		Pose = ReferencePoseCS(Target);
		Bones.SetNum(Pose.Num());
		ToTarget = Row.MeshTransform.GetRotation().Inverse();
		const auto FindTarget = [&](FName Name)
		{
			return Target.FindBoneIndex(Row.BoneMap.FindRef(Name));
		};
		Hip = FindTarget(TEXT("pelvis"));
		Feet[0] = FindTarget(TEXT("foot_l"));
		Feet[1] = FindTarget(TEXT("foot_r"));
		if (Hip == INDEX_NONE || Feet[0] == INDEX_NONE || Feet[1] == INDEX_NONE) return false;

		// Align the limbs in the bind pose before applying the animated rotation.
		// The chef has several twist joints between shoulder, elbow and wrist.
		static const TMap<FName, FName> Ends = {
			{TEXT("upperarm_l"), TEXT("lowerarm_l")}, {TEXT("upperarm_r"), TEXT("lowerarm_r")},
			{TEXT("lowerarm_l"), TEXT("hand_l")}, {TEXT("lowerarm_r"), TEXT("hand_r")},
			{TEXT("thigh_l"), TEXT("calf_l")}, {TEXT("thigh_r"), TEXT("calf_r")},
			{TEXT("calf_l"), TEXT("foot_l")}, {TEXT("calf_r"), TEXT("foot_r")}
		};
		for (const auto& Pair : Row.BoneMap)
		{
			const int32 S = Source.FindBoneIndex(Pair.Key);
			const int32 T = Target.FindBoneIndex(Pair.Value);
			if (S == INDEX_NONE || T == INDEX_NONE || Bones[T].Source != INDEX_NONE) return false;

			FQuat Align = FQuat::Identity;
			if (const FName* End = Ends.Find(Pair.Key))
			{
				const int32 SE = Source.FindBoneIndex(*End);
				const int32 TE = FindTarget(*End);
				if (SE == INDEX_NONE || TE == INDEX_NONE) return false;
				Align = FQuat::FindBetweenVectors(Pose[TE].GetLocation() - Pose[T].GetLocation(),
					ToTarget.RotateVector(Src[SE].GetLocation() - Src[S].GetLocation()));
			}
			Bones[T].Source = S;
			Bones[T].Offset = Src[S].GetRotation().Inverse() * ToTarget.Inverse() * Align * Pose[T].GetRotation();
		}
		SourceHip = Src[Bones[Hip].Source].GetLocation();
		TargetHip = Pose[Hip].GetLocation();
		FloorZ = FootHeight();
		HipScale = (TargetHip.Z - FloorZ) / FMath::Max(1., SourceHip.Z - Src[Bones[Feet[0]].Source].GetLocation().Z);
		SeatedOffset = Row.SeatedHeightOffset / FMath::Max(0.01, Row.MeshTransform.GetScale3D().Z);
		return true;
	}

	double FootHeight() const
	{
		return FMath::Min(Pose[Feet[0]].GetLocation().Z, Pose[Feet[1]].GetLocation().Z);
	}

	void Apply(const TArray<FTransform>& Source, UPoseableMeshComponent& Target, bool bSeated)
	{
		const FReferenceSkeleton& Skeleton = Target.GetSkinnedAsset()->GetRefSkeleton();
		auto& Local = Target.BoneSpaceTransforms;
		if (Local.Num() != Pose.Num()) return;
		for (int32 I = 0; I < Pose.Num(); ++I)
		{
			const int32 Parent = Skeleton.GetParentIndex(I);
			const FTransform& Base = Parent == INDEX_NONE ? FTransform::Identity : Pose[Parent];
			const FBone& Bone = Bones[I];
			if (Bone.Source != INDEX_NONE)
			{
				if (!Source.IsValidIndex(Bone.Source)) return;
				const FTransform& Motion = Source[Bone.Source];
				const FQuat Rotation = ToTarget * Motion.GetRotation() * Bone.Offset;
				Local[I].SetRotation((Base.GetRotation().Inverse() * Rotation).GetNormalized());
				if (I == Hip)
				{
					const FVector Delta = ToTarget.RotateVector(Motion.GetLocation() - SourceHip);
					Local[I].SetLocation(Base.InverseTransformPosition(TargetHip + Delta * HipScale));
				}
			}
			Pose[I] = Local[I] * Base;
		}
		// Anchor the lower ankle while walking. Seated feet should hang freely.
		const double Lift = bSeated ? SeatedOffset : FloorZ - FootHeight();
		const int32 Parent = Skeleton.GetParentIndex(Hip);
		const FVector Offset(0, 0, Lift);
		Local[Hip].AddToTranslation(Parent == INDEX_NONE ? Offset : Pose[Parent].InverseTransformVector(Offset));
		Target.RefreshBoneTransforms();
	}
};

void AGuestCharacter::InitializeGuestProfile(FName Id, const FGuestProfileRow& Profile)
{
	GuestProfileId = Id;
	GuestDisplayName = Profile.DisplayName;
	GuestType = Profile.GuestType;
	GuestGender = Profile.Gender;
	GuestAge = Profile.Age;
	if (GetNetMode() == NM_DedicatedServer) return;

	USkeletalMeshComponent* Driver = GetMesh();
	USkeletalMesh* Source = Driver->GetSkeletalMeshAsset();
	USkeletalMesh* Target = Profile.Mesh.LoadSynchronous();
	if (!Source || !Target)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Guest] Missing mesh for %s"), *Id.ToString());
		return;
	}
	USkinnedMeshComponent* Visible = Driver;
	if (Profile.BoneMap.IsEmpty() && Source->GetSkeleton() == Target->GetSkeleton())
	{
		Driver->SetSkeletalMesh(Target);
		Driver->SetRelativeTransform(Profile.MeshTransform * Driver->GetRelativeTransform());
	}
	else
	{
		auto Binding = MakeShared<FGuestRetarget>();
		if (!Binding->Bind(Source->GetRefSkeleton(), Target->GetRefSkeleton(), Profile))
		{
			UE_LOG(LogTemp, Warning, TEXT("[Guest] Invalid retarget map for %s, keeping shared mesh"), *Id.ToString());
			return;
		}
		GuestRetarget = Binding;
		GuestAppearance = NewObject<UPoseableMeshComponent>(this);
		GuestAppearance->SetupAttachment(Driver);
		GuestAppearance->SetRelativeTransform(Profile.MeshTransform);
		GuestAppearance->SetSkinnedAssetAndUpdate(Target);
		GuestAppearance->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GuestAppearance->SetCanEverAffectNavigation(false);
		GuestAppearance->RegisterComponent();
		GuestAppearance->SetComponentTickEnabled(false);
		Driver->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Driver->SetVisibility(false, false);
		Driver->RegisterOnBoneTransformsFinalizedDelegate(
			FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(this, &AGuestCharacter::UpdateGuestPose));
		UpdateGuestPose();
		Visible = GuestAppearance;
	}
	for (FName Slot : Profile.HiddenMaterialSlots)
	{
		const int32 Index = Visible->GetMaterialIndex(Slot);
		if (Index == INDEX_NONE) continue;
		for (int32 LOD = 0; LOD < Visible->GetNumLODs(); ++LOD)
			Visible->ShowMaterialSection(Index, INDEX_NONE, false, LOD);
	}
}

void AGuestCharacter::UpdateGuestPose()
{
	if (IsValid(GuestAppearance) && GuestAppearance->IsRegistered())
		GuestRetarget->Apply(GetMesh()->GetComponentSpaceTransforms(), *GuestAppearance, bIsSitting);
}
