#include "Audio/KitchenBGMusicSubsystem.h"

#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Sound/SoundBase.h"
#include "UObject/UObjectGlobals.h"

namespace
{
	void CollectBGMComponents(UObject* Outer, TArray<UAudioComponent*>& OutComponents)
	{
		TArray<UObject*> Objects;
		GetObjectsWithOuter(Outer, Objects, false);
		for (UObject* Object : Objects)
		{
			if (UAudioComponent* Component = Cast<UAudioComponent>(Object))
			{
				OutComponents.Add(Component);
			}
		}
	}
}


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
			if (World->IsGameWorld())
			{
				World->OnWorldBeginPlay.AddUObject(this, &ThisClass::HandleWorldBeginPlay);
			}
			TryStartBackgroundMusic(World);
		}
	}

	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::HandlePostLoadMapWithWorld);
}

void UKitchenBGMusicSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);

	if (UGameInstance* GameInstance = GetGameInstance())
	{
		if (UWorld* World = GameInstance->GetWorld())
		{
			World->OnWorldBeginPlay.RemoveAll(this);
		}
	}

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
	TArray<UAudioComponent*> Components;
	CollectBGMComponents(this, Components);
	for (UAudioComponent* Component : Components)
	{
		Component->Stop();
		Component->RemoveFromRoot();
		Component->DestroyComponent();
	}
	MusicAudioComponent = nullptr;
}

void UKitchenBGMusicSubsystem::SetBackgroundMusicVolume(float NewVolume)
{
	MusicVolume = FMath::Clamp(NewVolume, 0.f, 1.f);

	TArray<UAudioComponent*> Components;
	CollectBGMComponents(this, Components);
	for (UAudioComponent* Component : Components)
	{
		Component->SetVolumeMultiplier(MusicVolume);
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

	World->OnWorldBeginPlay.AddUObject(this, &ThisClass::HandleWorldBeginPlay);
	TryStartBackgroundMusic(World);
}

void UKitchenBGMusicSubsystem::HandleWorldBeginPlay()
{
	UGameInstance* GameInstance = GetGameInstance();
	TryStartBackgroundMusic(GameInstance ? GameInstance->GetWorld() : nullptr);
}

void UKitchenBGMusicSubsystem::TryStartBackgroundMusic(UWorld* World)
{
	if (!World)
	{
		return;
	}

	// 世界 BeginPlay 之前，PIE 的独立音频设备还没创建，此时 Play 会被静默丢弃。
	// 这里只等 OnWorldBeginPlay 回调，避免提前播放。
	if (!World->HasBegunPlay())
	{
		return;
	}

	if (MusicAudioComponent)
	{
		if (MusicAudioComponent->GetWorld() == World && MusicAudioComponent->IsPlaying())
		{
			return;
		}
		StopBackgroundMusic();
	}

	// 主轨用配置项；打击/弦乐按同曲命名推导，三轨同帧起播并各自循环，合起来就是完整混音。
	TArray<FSoftObjectPath> StemPaths;
	StemPaths.Add(BackgroundMusicPath);

	const FString PrimaryPath = BackgroundMusicPath.ToString();
	if (PrimaryPath.Contains(TEXT("Piano")))
	{
		StemPaths.Add(FSoftObjectPath(PrimaryPath.Replace(TEXT("Piano"), TEXT("Perc"))));
		StemPaths.Add(FSoftObjectPath(PrimaryPath.Replace(TEXT("Piano"), TEXT("Strings"))));
	}

	TArray<UAudioComponent*> Components;
	for (int32 Index = 0; Index < StemPaths.Num(); ++Index)
	{
		USoundBase* Stem = Cast<USoundBase>(StemPaths[Index].TryLoad());
		if (!Stem)
		{
			UE_LOG(LogTemp, Warning, TEXT("[BGM] Failed to load stem %s"), *StemPaths[Index].ToString());
			continue;
		}

		// 循环标记必须保存在资源上才会进入解码代理，运行时再改 bLooping 不生效。
		if (!Stem->IsLooping())
		{
			UE_LOG(LogTemp, Warning, TEXT("[BGM] %s is not marked looping, it will stop at the end"), *Stem->GetName());
		}

		UAudioComponent* Component = NewObject<UAudioComponent>(this,
			FName(*FString::Printf(TEXT("KitchenBGMusicAudio_%d"), Index)));
		Component->bAutoActivate = false;
		Component->bAutoDestroy = false;
		Component->SetSound(Stem);
		Component->SetVolumeMultiplier(MusicVolume);
		Component->RegisterComponentWithWorld(World);
		Component->AddToRoot();
		Components.Add(Component);

		UE_LOG(LogTemp, Log, TEXT("[BGM] Stem %s, Looping=%d"), *Stem->GetName(), Stem->IsLooping() ? 1 : 0);
	}

	if (Components.Num() == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("[BGM] No stem loaded, background music not started"));
		return;
	}

	// 同一帧内依次起播，三轨落在同一个音频渲染回调里，循环起点保持对齐。
	for (UAudioComponent* Component : Components)
	{
		Component->Play();
	}

	MusicAudioComponent = Components[0];
	UE_LOG(LogTemp, Log, TEXT("[BGM] Playing %d stems, Volume=%.2f, Playing=%d"),
		Components.Num(), MusicVolume, MusicAudioComponent->IsPlaying() ? 1 : 0);

	if (FAudioDevice* AudioDevice = World->GetAudioDeviceRaw())
	{
		UE_LOG(LogTemp, Log, TEXT("[BGM] World device ActiveSounds=%d"), AudioDevice->GetActiveSounds().Num());
	}
}
