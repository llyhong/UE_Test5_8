#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Subsystems/SubsystemCollection.h"
#include "KitchenBGMusicSubsystem.generated.h"

class UAudioComponent;
class USoundBase;
class UWorld;

/**
 * 厨房游戏背景音乐：随 GameInstance 启动，跨地图切换保持单例，循环播放。
 */
UCLASS(Config = Game)
class SHOOT_API UKitchenBGMusicSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	UKitchenBGMusicSubsystem();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Shoot|Audio")
	void StartBackgroundMusic();

	UFUNCTION(BlueprintCallable, Category = "Shoot|Audio")
	void StopBackgroundMusic();

	UFUNCTION(BlueprintCallable, Category = "Shoot|Audio")
	void SetBackgroundMusicVolume(float NewVolume);

private:
	void HandlePostLoadMapWithWorld(UWorld* World);
	void HandleWorldBeginPlay();
	void TryStartBackgroundMusic(UWorld* World);

	/** 背景音乐资源路径，可在 DefaultGame.ini 的 [/Script/Shoot.KitchenBGMusicSubsystem] 段覆盖 */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Shoot|Audio")
	FSoftObjectPath BackgroundMusicPath;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Shoot|Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MusicVolume = 0.6f;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MusicAudioComponent = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundBase> BackgroundMusic = nullptr;
};
