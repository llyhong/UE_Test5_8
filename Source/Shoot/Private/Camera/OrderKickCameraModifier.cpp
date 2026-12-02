// Fill out your copyright notice in the Description page of Project Settings.

#include "Camera/OrderKickCameraModifier.h"

void UOrderKickCameraModifier::Trigger(float InStrength)
{
	Age = 0.f;
	Strength = FMath::Clamp(InStrength, 0.5f, 2.f);
	EnableModifier();
}

bool UOrderKickCameraModifier::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	Age += DeltaTime;
	if (Age >= Duration)
	{
		DisableModifier(true);
		return false;
	}

	// 平方衰减：起手快、收尾干净，不会拖泥带水
	const float W = 1.f - Age / Duration;
	const float Amp = Strength * W * W;
	const FRotationMatrix Rot(InOutPOV.Rotation);
	InOutPOV.Location += Rot.GetUnitAxis(EAxis::Y) * (1.8f * Amp);
	InOutPOV.Location += FVector::UpVector * (0.9f * Amp);
	return false;
}
