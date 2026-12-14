#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Kismet/GameplayStatics.h"
#include "MySaveGame.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPhotoStoryTest, "Shoot.Gameplay.PhotoStory",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPhotoStoryTest::RunTest(const FString&)
{
	using Scene = EPhotoScene;
	auto* Save = NewObject<UMySaveGame>();
	auto& Story = Save->PhotoStory;
	TestTrue(TEXT("New game starts at home"), Story.Finish(Scene::Home));
	TestFalse(TEXT("No pop-up during service"), Story.IsReady());
	TestFalse(TEXT("First plate lesson still pending"), Story.RecordClosing(1, 1, false, false));
	TestTrue(TEXT("First shift done"), Story.RecordClosing(1, 3, true, false));
	TestTrue(TEXT("Yang remembers the first egg"), Story.Finish(Scene::Yang));
	TestFalse(TEXT("Ordinary orders do not prove a discovery"), Story.RecordClosing(2, 6, true, false));
	TestTrue(TEXT("Discovery can finish later"), Story.RecordClosing(3, 1, true, true));
	TestTrue(TEXT("Li tasting"), Story.Finish(Scene::Li));
	TestFalse(TEXT("Duplicate daily grade"), Story.RecordClosing(3, 1, true, true));
	TestFalse(TEXT("No service"), Story.RecordClosing(4, 0, true, true));
	TestTrue(TEXT("Independent shift"), Story.RecordClosing(5, 1, true, true));
	TArray<uint8> Bytes;
	if (!UGameplayStatics::SaveGameToMemory(Save, Bytes)) return false;
	auto* Loaded = Cast<UMySaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!TestNotNull(TEXT("Restored save"), Loaded)) return false;
	auto& Restored = Loaded->PhotoStory;
	TestFalse(TEXT("No skipping the last guest"), Restored.Finish(Scene::Photograph));
	TestTrue(TEXT("Pending guest"), Restored.Finish(Scene::Bai));
	TestTrue(TEXT("Photo after closing"), Restored.Finish(Scene::Photograph));
	int32 Day = 6;
	for (Scene Memory : {Scene::Meat, Scene::Soup, Scene::Egg})
	{
		TestFalse(TEXT("No mid-shift interruption"), Restored.IsReady());
		Restored.RecordClosing(Day++, 1, true, true);
		TestTrue(TEXT("Remember a dish"), Restored.Finish(Memory));
	}
	TestTrue(TEXT("Reunion"), Restored.Finish(Scene::Reunion));
	TestFalse(TEXT("No rerun"), Restored.RecordClosing(Day, 3, true, true) || Restored.IsReady());
	return true;
}
#endif
