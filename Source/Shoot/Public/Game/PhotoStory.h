#pragma once

#include "CoreMinimal.h"
#include "PhotoStory.generated.h"

UENUM()
enum class EPhotoScene : uint8
{
	Home, Yang, Li, Bai, Photograph, Meat, Soup, Egg, Reunion, Complete
};

USTRUCT()
struct SHOOT_API FPhotoStory
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	EPhotoScene Next = EPhotoScene::Home;

	UPROPERTY(SaveGame)
	TArray<FName> ReadGuides;

	UPROPERTY(SaveGame)
	int32 LastStoryDay = 0;

	UPROPERTY(SaveGame)
	bool bClosed = false;

	// Tutorial dialogue runs alongside play. Only the evening coda pauses the game.
	bool RecordClosing(int32 Day, int32 ServedToday, bool bFirstLessonDone, bool bSoldNewDish)
	{
		if (Day <= LastStoryDay || bClosed || Next == EPhotoScene::Home || Next == EPhotoScene::Complete)
			return false;
		if (Next == EPhotoScene::Yang)
		{
			if (Day == 1 && !bFirstLessonDone) return false;
			if (Day > 1 && ServedToday <= 0) return false;
		}
		else if (Next == EPhotoScene::Li)
		{
			if (Day < 2 || !bSoldNewDish) return false;
		}
		else if (Day < 3 || ServedToday <= 0) return false;
		LastStoryDay = Day;
		bClosed = true;
		return true;
	}

	bool IsReady() const
	{
		return Next == EPhotoScene::Home || (Next != EPhotoScene::Complete && bClosed);
	}

	bool Finish(EPhotoScene Scene)
	{
		if (Next != Scene || !IsReady()) return false;
		bClosed = Scene == EPhotoScene::Bai || Scene == EPhotoScene::Egg;
		Next = static_cast<EPhotoScene>(static_cast<uint8>(Scene) + 1);
		return true;
	}
};
