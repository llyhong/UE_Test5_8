#include "Audio/KitchenBGMusicSubsystem.h"

#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"
#include "UObject/UObjectGlobals.h"

UKitchenBGMusicSubsystem::UKitchenBGMusicSubsystem()
{
	BackgroundMusicPath = FSoftObjectPath(
		TEXT("/Game/Audio/MUSIC/Waves/MUS_Crop_Main_Stem_Piano_Loop.MUS_Crop_Main_Stem_Piano_Loop"));
}

void UKitchenBGMusicSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UE_LOG(LogTemp, Log, TEXT("[BGM] Subsystem Initialize"));

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UWorld* World = GameInstance->GetWorld())
		{
			TryStartBackgroundMusic(World);
		}
	}

	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::HandlePostLoadMapWithWorld);
}

void UKitchenBGMusicSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
	StopBackgroundMusic();

	Super::Deinitialize();
}

void UKitchenBGMusicSubsystem::StartBackgroundMusic()
{
	UGameInstance* GameInstance = GetGameInstance();
	TryStartBackgroundMusic(GameInstance ? GameInstance->GetWorld() : nullptr);
}

void UKitchenBGMusicSubsystem::StopBackgroundMusic()
{
	if (MusicAudioComponent)
	{
		MusicAudioComponent->Stop();
		MusicAudioComponent->DestroyComponent();
		MusicAudioComponent = nullptr;
	}
}

void UKitchenBGMusicSubsystem::SetBackgroundMusicVolume(float NewVolume)
{
	MusicVolume = FMath::Clamp(NewVolume, 0.f, 1.f);
	if (MusicAudioComponent)
	{
		MusicAudioComponent->SetVolumeMultiplier(MusicVolume);
	}
}

void UKitchenBGMusicSubsystem::HandlePostLoadMapWithWorld(UWorld* World)
{
	if (!World || !World->IsGameWorld())
	{
		return;
	}

	UGameInstance* GameInstance = GetGameInstance();
	if (!GameInstance || (World->GetGameInstance() && World->GetGameInstance() != GameInstance))
	{
		return;
	}

	TryStartBackgroundMusic(World);
}

void UKitchenBGMusicSubsystem::TryStartBackgroundMusic(UWorld* World)
{
	if (!World)
	{
		return;
	}

	if (!BackgroundMusic)
	{
		BackgroundMusic = Cast<USoundBase>(BackgroundMusicPath.TryLoad());
	}
	if (!BackgroundMusic)
	{
		return;
	}

	// UE5.8 的循环标记在 SoundWave 资源上，音频组件只负责持续播放。
	if (USoundWave* MusicWave = Cast<USoundWave>(BackgroundMusic))
	{
		MusicWave->bLooping = true;
	}

	if (MusicAudioComponent)
	{
		if (MusicAudioComponent->GetWorld() != World)
		{
			StopBackgroundMusic();
		}
		else if (MusicAudioComponent->IsPlaying())
		{
			return;
		}
	}

	if (!MusicAudioComponent)
	{
		MusicAudioComponent = NewObject<UAudioComponent>(this, TEXT("KitchenBGMusicAudio"));
		MusicAudioComponent->bAutoActivate = false;
		MusicAudioComponent->bAutoDestroy = false;
		MusicAudioComponent->SetSound(BackgroundMusic);
		MusicAudioComponent->SetVolumeMultiplier(MusicVolume);
		MusicAudioComponent->RegisterComponentWithWorld(World);
	}

	MusicAudioComponent->Play();
	UE_LOG(LogTemp, Log, TEXT("[BGM] Playing %s, Volume=%.2f, Looping=%d"),
		*BackgroundMusic->GetName(), MusicVolume, BackgroundMusic->IsLooping() ? 1 : 0);
}
