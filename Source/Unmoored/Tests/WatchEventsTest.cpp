#include "Data/GameData.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Monster/MonsterSystem.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	// Время вахты заполнено событиями (решение 25.11): в каждой вахте их не меньше стольких.
	const int32 MinEvents = 2;
	// Приход монстра сам по себе событие (и место ночной мини-игры): события по часам вахты держатся от него в стороне
	// до начала прихода (перед ним нарастает тревога) и после ухода.
	const float BeforeVisitSeconds = 25.f;
	const float AfterVisitSeconds = 10.f;
	// Мини-игра по расписанию вахты (хватка кракена — Grips) длится до стольких секунд:
	// столько после их начала нет событий и приходов монстра.
	const float MiniGameSeconds = 30.f;

	float SceneLength(const FSceneData& Scene)
	{
		float Length = 0;
		for (const FSceneStep& Step : Scene.Steps)
		{
			Length = FMath::Max(Length, Step.At + Step.Seconds);
		}
		return Length;
	}
}

// Настоящие watches.json и cutscenes.json: события вахт. В каждой вахте не меньше MinEvents событий и событие конца
// вахты (SceneDone); их сцены есть и управление не забирают. События по часам вахты начинаются после утреннего
// объявления, не идут одно поверх другого, а ночью не задевают приходы монстра (и приход к двери, который дольше) ни по
// обычному расписанию, ни с карманными часами (они предупреждают раньше и сдвигают приходы) в ночах после вахты, где
// часы можно поднять. События по часам хода и тумана зависят от игрока:
// их держит в стороне от монстра сама система сцен (пока он рядом, событие ждёт). Мини-игры по расписанию (Grips;
// их часы — с конца побудки) не задевают ни событий по часам вахты, ни приходов монстра.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWatchEventsTest, "Unmoored.Cutscene.Events", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWatchEventsTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const FBalanceData& Balance = Data->GetBalance();
	const auto FindScene = [Data](const FString& Id) { return Data->GetScenes().FindByPredicate([&Id](const FSceneData& Scene) { return Scene.Id == Id; }); };

	bool bPocketWatchFound = false;
	for (const FWatchData& Watch : Data->GetWatches())
	{
		TestTrue(Watch.Title + TEXT(": the time is filled with events"), Watch.Events.Num() >= MinEvents);
		const FSceneData* Done = FindScene(Watch.SceneDone);
		TestTrue(Watch.Title + TEXT(": the watch ends with an event that leaves the control to the player"), Done && !Done->Blocking);

		const float Wake = (Watch.WakeSeconds > 0 ? Watch.WakeSeconds : Watch.WakeText.Len() / Balance.WakeCharsPerSecond) + Balance.WakeHoldSeconds;
		TArray<TPair<float, float>> Spans;  // события по часам вахты: начало и конец
		for (const FWatchEventData& Event : Watch.Events)
		{
			const FSceneData* Scene = FindScene(Event.Scene);
			if (!TestTrue(Watch.Title + TEXT(": the event scene exists: ") + Event.Scene, Scene != nullptr))
			{
				continue;
			}
			TestFalse(Watch.Title + TEXT(": the event leaves the control to the player: ") + Event.Scene, Scene->Blocking);
			if (Event.Clock == EEventClock::Watch)
			{
				TestTrue(Watch.Title + TEXT(": the event waits for the morning announcement: ") + Event.Scene, Event.AtSeconds >= Wake);
				Spans.Emplace(Event.AtSeconds, Event.AtSeconds + SceneLength(*Scene));
			}
		}
		Spans.Sort([](const TPair<float, float>& A, const TPair<float, float>& B) { return A.Key < B.Key; });
		TArray<float> Games;  // начала мини-игр по часам вахты
		for (const float At : Watch.Grips)
		{
			Games.Add(Wake + At);
		}
		for (const float Game : Games)
		{
			for (const TPair<float, float>& Span : Spans)
			{
				TestTrue(FString::Printf(TEXT("%s: the mini-game at %.0f s keeps clear of the event at %.0f s"), *Watch.Title, Game, Span.Key),
					Span.Value <= Game || Span.Key >= Game + MiniGameSeconds);
			}
		}
		for (int32 Index = 1; Index < Spans.Num(); ++Index)
		{
			TestTrue(FString::Printf(TEXT("%s: the event at %.0f s does not overlap the one before"), *Watch.Title, Spans[Index].Key),
				Spans[Index].Key >= Spans[Index - 1].Value);
		}

		// Карманные часы предупреждают раньше и сдвигают приходы, но только в ночи после вахты, где их можно поднять.
		const FMonsterData& Monster = Watch.Monster;
		TArray<float> Extras = { 0.f };
		if (bPocketWatchFound)
		{
			Extras.Add(Balance.PocketWatchExtraWarnSeconds);
		}
		bPocketWatchFound |= Watch.Routes.ContainsByPredicate([](const FRouteData& Route) { return Route.FindId == FindIds::PocketWatch; });
		// Приход к двери (DoorVisit) дольше: он идёт по корме DoorWarnSeconds и ломится, пока не кончится кольцо последнего
		// рывка (UMonsterSystem::GetWarnSeconds и GetListenSeconds); следующие приходы сдвигаются на столько же.
		const float DoorListen = UMonsterSystem::GetDoorListenSeconds(Balance, Monster);
		const float Before = FMath::Max(BeforeVisitSeconds, Balance.DreadSeconds);  // перед приходом нарастает тревога
		for (const float Extra : Extras)
		{
			float Start = Monster.FirstVisitSeconds;
			for (int32 Index = 0; Index < Monster.Visits; ++Index)
			{
				const bool bDoor = Index == Monster.DoorVisit;
				const float Visit = (bDoor ? Balance.DoorWarnSeconds : Monster.WarnSeconds) + Extra + (bDoor ? DoorListen : Monster.ListenSeconds) + Balance.MonsterLeaveSeconds;
				for (const TPair<float, float>& Span : Spans)
				{
					TestTrue(FString::Printf(TEXT("%s: the event at %.0f s keeps clear of the monster's visit at %.0f s"), *Watch.Title, Span.Key, Start),
						Span.Value <= Start - Before || Span.Key >= Start + Visit + AfterVisitSeconds);
				}
				for (const float Game : Games)
				{
					TestTrue(FString::Printf(TEXT("%s: the mini-game at %.0f s keeps clear of the monster's visit at %.0f s"), *Watch.Title, Game, Start),
						Game + MiniGameSeconds <= Start - Before || Game >= Start + Visit + AfterVisitSeconds);
				}
				Start += Visit + Monster.GapSeconds;
			}
		}
	}
	return true;
}

#endif
