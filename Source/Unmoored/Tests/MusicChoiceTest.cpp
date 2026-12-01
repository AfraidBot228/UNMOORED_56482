#include "Data/GameData.h"
#include "Misc/AutomationTest.h"
#include "Sound/MusicChoice.h"

#if WITH_DEV_AUTOMATION_TESTS

// Какая музыка играет: меню, день, ночь (стихает при монстре), погоня кита; сцена — своя или как в вахте.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMusicChoiceTest, "Unmoored.Sound.Music", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMusicChoiceTest::RunTest(const FString& Parameters)
{
	FMusicMoment Menu;
	TestTrue(TEXT("Menu, summary and ending play the menu music"), ChooseMusic(Menu) == EMusic::Menu);

	FMusicMoment Day;
	Day.bWatch = true;
	TestTrue(TEXT("A day plays the day music"), ChooseMusic(Day) == EMusic::Day);

	FMusicMoment Night = Day;
	Night.bNight = true;
	TestTrue(TEXT("A night plays the night music"), ChooseMusic(Night) == EMusic::Night);
	Night.bMonsterNear = true;
	TestTrue(TEXT("The night music goes quiet while the monster is near"), ChooseMusic(Night) == EMusic::None);

	FMusicMoment Chase = Night;
	Chase.bWhaleChase = true;
	TestTrue(TEXT("The whale chase plays the chase music, even with the monster"), ChooseMusic(Chase) == EMusic::Chase);

	// Сцена после вахты: вахта уже кончилась, а музыка — её, если у сцены своей нет.
	FMusicMoment SceneAfterChase;
	SceneAfterChase.bScene = true;
	SceneAfterChase.bNight = true;
	SceneAfterChase.bWhaleChase = true;
	TestTrue(TEXT("A scene without its own music keeps the watch music"), ChooseMusic(SceneAfterChase) == EMusic::Chase);

	FMusicMoment SceneAfterDay = SceneAfterChase;
	SceneAfterDay.bNight = false;
	SceneAfterDay.bWhaleChase = false;
	SceneAfterDay.SceneMusic = MusicIds::Night;
	TestTrue(TEXT("A scene sets its own music"), ChooseMusic(SceneAfterDay) == EMusic::Night);
	SceneAfterDay.SceneMusic = MusicIds::None;
	TestTrue(TEXT("A scene can be silent"), ChooseMusic(SceneAfterDay) == EMusic::None);
	return true;
}

#endif
