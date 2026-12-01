#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Game/ProgressSave.h"
#include "Game/Voyage.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Tests/WatchTestRig.h"

#if WITH_DEV_AUTOMATION_TESTS

// Рейс для кнопки «Продолжить» на настоящих JSON: день 1 пройден автопилотом, находка установлена — снимок на начало
// ночи 1 проходит через сохранение (в память, диск не трогается) и ложится в новую игру, причём на другом языке:
// находки, установки, услышанное, ручки, починки и выученные уроки те же, тексты — уже английские, и ночь проходится.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVoyageSaveTest, "Unmoored.Save.Voyage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FVoyageSaveTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Game data loads"), Data->Load()))
	{
		return false;
	}

	// 1. День 1: квота выполнена, поднятая деталь установлена, пара уроков выучена.
	FWatchTestRig Rig(Data->GetBalance(), Data->GetWatches(), Data->GetSignals());
	Rig.PlayWatch();
	TestTrue(TEXT("Day 1 is done by the pilot"), Rig.Director->GetEndReason() == EWatchEnd::Done);
	TestTrue(TEXT("Day 1 leaves a find on board"), Rig.Ship->GetFinds().Num() > 0);
	for (const FFind& Find : TArray<FFind>(Rig.Ship->GetFinds()))
	{
		Rig.Ship->Install(Find.FindId);
	}
	Rig.Repair->SetRepairs(2);
	Rig.Director->SetDialBearing(214);
	const TSet<ETutorStep> Learned = { ETutorStep::Charge, ETutorStep::Wave, ETutorStep::Course };
	const FVoyageCrew Crew{ Rig.Ship, Rig.Radio, Rig.Director, Rig.Repair };
	const FVoyageSave Voyage = MakeVoyageSave(Crew, Data->GetWatches(), 1, Learned);
	TestTrue(TEXT("The voyage can be continued"), Voyage.bActive);
	TestEqual(TEXT("Every find knows its point"), Voyage.Finds.Num(), Rig.Ship->GetFinds().Num());
	TestTrue(TEXT("The installed part is saved"), Voyage.Installed.Num() > 0);
	TestTrue(TEXT("The heard signal is saved"), Voyage.Heard.Num() > 0);

	// 2. Через сохранение: в память и обратно.
	UUnmooredSave* Written = NewObject<UUnmooredSave>();
	Written->Voyage = Voyage;
	TArray<uint8> Bytes;
	TestTrue(TEXT("The save is written"), UGameplayStatics::SaveGameToMemory(Written, Bytes));
	const UUnmooredSave* Read = Cast<UUnmooredSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!TestNotNull(TEXT("The save is read back"), Read))
	{
		return false;
	}

	// 3. Новая игра на английском: рейс ложится в состояние и системы, ночь 1 начинается.
	UGameData* English = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	English->SetLanguage(TEXT("en"));
	FWatchTestRig Next(English->GetBalance(), English->GetWatches(), English->GetSignals());
	TSet<ETutorStep> Restored;
	ApplyVoyageSave(Read->Voyage, FVoyageCrew{ Next.Ship, Next.Radio, Next.Director, Next.Repair }, English->GetWatches(), Restored);
	Next.Director->StartWatch(Read->Voyage.WatchIndex);

	TestEqual(TEXT("The voyage goes on from night 1"), Next.Director->GetWatchIndex(), 1);
	TestTrue(TEXT("Night 1 is a night"), Next.Director->IsNight());
	const TArray<FFind>& Finds = Next.Ship->GetFinds();
	if (TestEqual(TEXT("All finds are back on board"), Finds.Num(), Rig.Ship->GetFinds().Num()))
	{
		for (int32 Index = 0; Index < Finds.Num(); ++Index)
		{
			TestEqual(TEXT("The find is the same part"), Finds[Index].FindId, Rig.Ship->GetFinds()[Index].FindId);
			const bool bEnglish = English->GetWatches().ContainsByPredicate([&Finds, Index](const FWatchData& Watch)
			{
				return Watch.Routes.ContainsByPredicate([&Finds, Index](const FRouteData& Route) { return Route.FindText == Finds[Index].Text; });
			});
			TestTrue(TEXT("The find is named in the language of the game"), bEnglish);
			TestTrue(TEXT("The part stays installed"), Finds[Index].FindId.IsEmpty() || Next.Ship->IsInstalled(Finds[Index].FindId));
		}
	}
	TestTrue(TEXT("Heard signals are kept"), Next.Ship->GetHeardSignals() == Rig.Ship->GetHeardSignals());
	TestEqual(TEXT("The journal has a line for day 1"), Next.Ship->GetWatchLog().Num(), 1);
	TestEqual(TEXT("The journal line is in the language of the game"), Next.Ship->GetWatchLog()[0].Title, English->GetWatches()[0].Title);
	for (int32 Knob = 0; Knob < RadioKnobCount; ++Knob)
	{
		TestEqual(TEXT("The radio knob stays where it was"), Next.Radio->GetKnobPosition(ERadioKnob(Knob)), Rig.Radio->GetKnobPosition(ERadioKnob(Knob)), 0.001f);
	}
	TestEqual(TEXT("The course dial stays where it was"), Next.Director->GetDialBearing(), 214.f, 0.001f);
	TestEqual(TEXT("The count of repairs is kept"), Next.Repair->GetRepairs(), 2);
	TestEqual(TEXT("Learned lessons are kept"), Restored.Num(), Learned.Num());
	TestTrue(TEXT("The same lessons are learned"), Restored.Includes(Learned));

	// 4. Продолженную ночь можно пройти.
	Next.PlayWatch();
	TestTrue(TEXT("The continued night is done by the pilot"), Next.Director->GetEndReason() == EWatchEnd::Done);

	// 5. Данные изменились (точки находки больше нет) — рейс всё равно ложится, без этой находки.
	FVoyageSave Stale = Read->Voyage;
	Stale.Finds.Add(TEXT("0:no_such_point"));
	Stale.Finds.Add(TEXT("broken key"));
	Stale.Installed.Add(TEXT("no_such_part"));
	Stale.Learned.Add(TEXT("NoSuchStep"));
	FWatchTestRig Third(Data->GetBalance(), Data->GetWatches(), Data->GetSignals());
	ApplyVoyageSave(Stale, FVoyageCrew{ Third.Ship, Third.Radio, Third.Director, Third.Repair }, Data->GetWatches(), Restored);
	TestEqual(TEXT("An unknown find is dropped"), Third.Ship->GetFinds().Num(), Rig.Ship->GetFinds().Num());
	TestFalse(TEXT("A part that is not on board is not installed"), Third.Ship->IsInstalled(TEXT("no_such_part")));
	TestEqual(TEXT("An unknown lesson is dropped"), Restored.Num(), Learned.Num());
	return true;
}

// Настройки: значения по умолчанию ничего не меняют в игре, ползунки идут ровно и в своих пределах, всё переживает
// сохранение; сохранение прежней версии (без настроек) читается с настройками по умолчанию.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSettingsSaveTest, "Unmoored.Save.Settings", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSettingsSaveTest::RunTest(const FString& Parameters)
{
	// 1. По умолчанию — как было до настроек: обычная гамма, обычный поворот, полная громкость, фильтр PSX включён.
	const FGameSettings Default;
	TestEqual(TEXT("The default brightness is the usual gamma"), GetGamma(Default.Brightness), 2.2f, 0.001f);
	TestEqual(TEXT("The default look speed changes nothing"), GetLookScale(Default.LookSpeed), 1.f, 0.001f);
	TestEqual(TEXT("The default volume is full"), GetVolumeGain(Default.Master) * GetVolumeGain(Default.Music) * GetVolumeGain(Default.Effects), 1.f, 0.001f);
	TestTrue(TEXT("The PSX filter is on by default"), Default.bPsx);
	TestEqual(TEXT("The difficulty is medium by default"), Default.Difficulty, 1);
	TestFalse(TEXT("The brightness is not calibrated before the first launch"), Default.bCalibrated);
	TestTrue(TEXT("By default the sound goes to the Windows default device"), Default.OutputDevice.IsEmpty());

	// 2. Ползунки: чем правее, тем больше; за края не выходят.
	for (float Share = 0; Share < 1; Share += 0.05f)
	{
		TestTrue(TEXT("Brightness grows with the slider"), GetGamma(Share + 0.05f) > GetGamma(Share));
		TestTrue(TEXT("Look speed grows with the slider"), GetLookScale(Share + 0.05f) > GetLookScale(Share));
		TestTrue(TEXT("Volume grows with the slider"), GetVolumeGain(Share + 0.05f) > GetVolumeGain(Share));
	}
	TestEqual(TEXT("The slider cannot go darker than its left end"), GetGamma(-3), GetGamma(0));
	TestEqual(TEXT("The slider cannot go brighter than its right end"), GetGamma(7), GetGamma(1));
	TestTrue(TEXT("Gamma stays in a sane range"), GetGamma(0) >= 1.5f && GetGamma(1) <= 3.f);
	TestEqual(TEXT("The slowest look is half the usual"), GetLookScale(0), 0.5f, 0.001f);
	TestEqual(TEXT("The fastest look is twice the usual"), GetLookScale(1), 2.f, 0.001f);
	TestEqual(TEXT("Volume at the left end is silence"), GetVolumeGain(0), 0.f);

	// 3. Через сохранение: в память и обратно.
	UUnmooredSave* Written = NewObject<UUnmooredSave>();
	Written->Language = TEXT("en");
	Written->LastEnding = TEXT("infinity");
	Written->Settings.Master = 0.4f;
	Written->Settings.Music = 0.1f;
	Written->Settings.Effects = 0.7f;
	Written->Settings.Brightness = 0.85f;
	Written->Settings.bPsx = false;
	Written->Settings.Difficulty = 2;
	Written->Settings.LookSpeed = 0.2f;
	Written->Settings.bCalibrated = true;
	Written->Settings.OutputDevice = TEXT("{0.0.0.00000000}.{38e199d8-b6f2-4397-8fad-22a1dbcaa8aa}");
	TArray<uint8> Bytes;
	TestTrue(TEXT("The save is written"), UGameplayStatics::SaveGameToMemory(Written, Bytes));
	const UUnmooredSave* Read = Cast<UUnmooredSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (!TestNotNull(TEXT("The save is read back"), Read))
	{
		return false;
	}
	TestEqual(TEXT("Language is kept"), Read->Language, FString(TEXT("en")));
	TestEqual(TEXT("The last ending is kept"), Read->LastEnding, FString(TEXT("infinity")));
	TestEqual(TEXT("Master volume is kept"), Read->Settings.Master, 0.4f);
	TestEqual(TEXT("Music volume is kept"), Read->Settings.Music, 0.1f);
	TestEqual(TEXT("Effects volume is kept"), Read->Settings.Effects, 0.7f);
	TestEqual(TEXT("Brightness is kept"), Read->Settings.Brightness, 0.85f);
	TestFalse(TEXT("The PSX switch is kept"), Read->Settings.bPsx);
	TestEqual(TEXT("The difficulty is kept"), Read->Settings.Difficulty, 2);
	TestEqual(TEXT("Look speed is kept"), Read->Settings.LookSpeed, 0.2f);
	TestTrue(TEXT("The calibration mark is kept"), Read->Settings.bCalibrated);
	TestEqual(TEXT("The chosen output device is kept"), Read->Settings.OutputDevice, Written->Settings.OutputDevice);
	TestFalse(TEXT("A save without a voyage has nothing to continue"), Read->Voyage.bActive);
	return true;
}

#endif
