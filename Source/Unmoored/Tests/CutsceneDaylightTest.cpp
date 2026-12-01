#include "Cutscene/CutsceneSystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Ship/ShipState.h"

#if WITH_DEV_AUTOMATION_TESTS

// День и ночь сменяются без скачков, на настоящих cutscenes.json и watches.json. Вне сцен свет — вахты (день 1,
// ночь 0); между вахтами сцены идут по порядку UGameData::GetScenesBetween — после дня сумерки и его сцена, после ночи
// её сцена и рассвет, — и свет передаётся от сцены к сцене. Свет меняют только сумерки и рассвет, коротко; ни в одном
// кадре он не меняется быстрее, чем на весь путь за MinSeconds, а следующая вахта начинается с того света, на котором
// кончились сцены. Упал — править сцены в cutscenes.json, а не тест.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCutsceneDaylightTest, "Unmoored.Cutscene.Daylight", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FCutsceneDaylightTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const float Frame = 1.f / 60;
	const float MinSeconds = 2.f;          // весь путь от дня до ночи — не быстрее
	const float LongestTransition = 10.f;  // сумерки и рассвет — коротко: управление возвращается быстро
	const float MostSceneSeconds = 120.f;  // длиннее сцен между вахтами нет (финал после последней ночи не проверяется)

	const TArray<FWatchData>& Watches = Data->GetWatches();
	UShipState* Ship = NewObject<UShipState>();
	UCutsceneSystem* Cutscene = NewObject<UCutsceneSystem>();
	Cutscene->Setup(Ship, Data->GetScenes(), Watches);
	const auto WatchLight = [&Watches](int32 Index) { return Watches[Index].Night ? 0.f : 1.f; };

	int32 Transitions = 0;
	FString Transition;
	for (int32 Index = 0; Index + 1 < Watches.Num(); ++Index)
	{
		const FWatchData& Watch = Watches[Index];
		Ship->StartWatch(100, {}, {}, Index);
		Cutscene->Advance(Frame);
		TestEqual(Watch.Title + TEXT(": the watch has its own light"), Cutscene->GetDaylight(), WatchLight(Index));
		Ship->EndWatch();

		// Сумерки — первая сцена после дня, рассвет — последняя после ночи.
		const TArray<FString> Order = Data->GetScenesBetween(Index, Watch.SceneAfter);
		const bool bFlip = Watch.Night != Watches[Index + 1].Night;
		const int32 Turn = !bFlip ? INDEX_NONE : Watch.Night ? Order.Num() - 1 : 0;
		TestTrue(Watch.Title + TEXT(": day and night change in a scene of their own"), !bFlip || Order.IsValidIndex(Turn));

		float Last = Cutscene->GetDaylight();
		float Fastest = 0;
		for (int32 Position = 0; Position < Order.Num(); ++Position)
		{
			const FString& SceneId = Order[Position];
			if (!TestTrue(Watch.Title + TEXT(": scene ") + SceneId + TEXT(" plays"), Cutscene->Play(SceneId)))
			{
				continue;
			}
			const float StartLight = Cutscene->GetDaylight();
			Fastest = FMath::Max(Fastest, FMath::Abs(StartLight - Last));
			float Seconds = 0;
			for (; Cutscene->IsPlaying() && Seconds < MostSceneSeconds; Seconds += Frame)
			{
				Last = Cutscene->GetDaylight();
				Cutscene->Advance(Frame);
				Fastest = FMath::Max(Fastest, FMath::Abs(Cutscene->GetDaylight() - Last));
			}
			Last = Cutscene->GetDaylight();
			if (Position == Turn)
			{
				++Transitions;
				Transition = SceneId;
				TestTrue(Watch.Title + TEXT(": ") + SceneId + TEXT(" is short"), Seconds <= LongestTransition);
				TestEqual(Watch.Title + TEXT(": ") + SceneId + TEXT(" brings the light of the next watch"), Last, WatchLight(Index + 1), 0.01f);
			}
			else
			{
				TestEqual(Watch.Title + TEXT(": ") + SceneId + TEXT(" keeps the light it started with"), Last, StartLight, 1e-3f);
			}
		}

		Ship->StartWatch(100, {}, {}, Index + 1);
		Cutscene->Advance(Frame);
		Fastest = FMath::Max(Fastest, FMath::Abs(Cutscene->GetDaylight() - Last));
		TestTrue(FString::Printf(TEXT("%s: the light never jumps between watches (%.4f a frame)"), *Watch.Title, Fastest), Fastest <= Frame / MinSeconds);
		TestEqual(Watch.Title + TEXT(": the next watch starts in its own light"), Cutscene->GetDaylight(), WatchLight(Index + 1));
	}
	TestTrue(TEXT("Days fall dark at dusk and nights grow light at dawn"), Transitions > 0);

	// Сцена, начатая посреди вахты, берёт её свет: сумерки посреди ночи начинаются ночью.
	Ship->StartWatch(100, {}, {}, 1);
	Cutscene->Advance(Frame);
	TestTrue(TEXT("A transition scene plays during a watch"), Cutscene->Play(Transition));
	TestEqual(TEXT("A scene started during the watch takes its light"), Cutscene->GetDaylight(), WatchLight(1));
	return true;
}

#endif
