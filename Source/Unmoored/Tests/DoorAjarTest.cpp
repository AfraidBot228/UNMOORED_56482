#include "Cutscene/CutsceneSystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Game/ProgressSave.h"
#include "Game/Voyage.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Tests/WatchTestRig.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	// Куда смотрит «игрок». Посты выбирает автопилот (Debug/QuotaPilot); под конец ночи — монстру остался последний приход
	// или ни одного, и его нет рядом — «игрок» у «Курса» и смотрит на дверь по-своему. Это финал ночи (задача 38): приходы
	// в нём чаще, а окно двери — пауза перед последним — около полуминуты, поэтому оглядывается он раз в 15 секунд.
	enum class ELook : uint8
	{
		Glances,  // раз в GlanceEverySeconds оглядывается на дверь
		Never,    // никогда не оглядывается
		Stare,    // смотрит только на дверь: так и не отвернулся
		Holds,    // оглядывается; заметив открытую дверь, смотрит на неё, пока монстр ждёт HoldSeconds, потом отворачивается
	};
	const float GlanceEverySeconds = 15.f;
	const float GlanceSeconds = 3.f;
	const float HoldSeconds = 15.f;

	// Итог на мониторе: столько игрок стоит у «Курса», столько оглядывается, столько у «Эфира» — и жмёт «Дальше».
	const float SummaryCourseSeconds = 15.f;
	const float SummaryDoorSeconds = 3.f;
	const float SummaryRadioSeconds = 3.f;

	// Что дверь сделала за вахту — и было ли что-то не так.
	struct FDoorLog
	{
		int32 OpenedBetween = 0;     // открылась между предпоследним и последним приходом
		int32 OpenedAfter = 0;       // после последнего (запасное окно)
		int32 OpenedInFinal = 0;     // в финале ночи: таймер до рассвета (задача 38) или итог после него
		int32 Closed = 0;
		int32 ClosedForMonster = 0;  // закрылась незамеченной, потому что монстру пора прийти
		int32 Startles = 0;
		int32 StartleVisitsLeft = -1;  // сколько приходов оставалось, когда её заметили
		float HeldSeconds = 0;       // сколько монстр ждал, пока дверь закроют
		bool bOpenedWrong = false;   // открылась на глазах, при монстре, рано, не в ту ночь или уже замеченной
		bool bClosedWrong = false;   // закрылась на глазах или осталась открытой, когда замеченный проём ушёл из кадра
		bool bStartleWrong = false;  // звук, когда двери не видно или она закрыта
		bool bNearMonster = false;   // открыта, пока монстр идёт, рядом или тревога перед ним
		int32 Opened() const { return OpenedBetween + OpenedAfter; }
	};

	// Шаг сцен: где дверь для игрока, повёрнутого к посту Look (у «Инвентаря» проём в кадре, у «Курса» двери не видно —
	// DoorAjarFrom), и что дверь от этого сделала.
	void StepDoor(FWatchTestRig& Rig, UCutsceneSystem& Cutscene, const TArray<FWatchData>& Watches, EStation Look, FDoorLog& Log)
	{
		const bool bInFrame = Look == EStation::Inventory;
		const bool bHidden = Look == EStation::Course;
		const bool bWasAjar = Cutscene.IsDoorAjar();
		const bool bWasSeen = Cutscene.GetDoorAjar() == EDoorAjar::Seen;
		const bool bWasNoticed = Cutscene.IsDoorNoticed();
		const int32 Startles = Cutscene.GetDoorStartles();
		Cutscene.SetDoorView(bHidden, bInFrame, bInFrame);
		Cutscene.Advance(FWatchTestRig::StepSeconds);
		const UShipState& Ship = *Rig.Ship;
		const int32 Watch = Ship.GetWatchIndex();
		if (!bWasAjar && Cutscene.IsDoorAjar())
		{
			(Ship.GetMonsterVisitsLeft() == 1 ? Log.OpenedBetween : Log.OpenedAfter) += 1;
			Log.OpenedInFinal += Ship.IsNightFinal() ? 1 : 0;
			Log.bOpenedWrong |= !bHidden || bInFrame || Ship.IsMonsterNear() || Ship.IsMonsterDue() || Ship.GetMonsterVisitsLeft() > 1
				|| Watches[Watch].OpenDoor <= 0 || Watch < Cutscene.GetDoorNight() || bWasNoticed;
		}
		if (bWasAjar && !Cutscene.IsDoorAjar())
		{
			++Log.Closed;
			Log.ClosedForMonster += !bWasSeen && Ship.IsMonsterDue() ? 1 : 0;
			Log.bClosedWrong |= bInFrame;
		}
		Log.bClosedWrong |= bWasSeen && !bInFrame && Cutscene.IsDoorAjar();
		if (Cutscene.GetDoorStartles() != Startles)
		{
			++Log.Startles;
			Log.StartleVisitsLeft = Ship.GetMonsterVisitsLeft();
			Log.bStartleWrong |= !bInFrame || !Cutscene.IsDoorAjar();
		}
		Log.HeldSeconds += Ship.IsMonsterDue() ? FWatchTestRig::StepSeconds : 0.f;
		Log.bNearMonster |= Cutscene.IsDoorAjar() && (Rig.Monster->IsPresent() || Rig.Monster->GetDread() > 0 || Ship.IsMonsterNear());
	}

	// Вахта до итога, как у игрока: автопилот делает квоту, «игрок» смотрит по-своему. Потом итог на мониторе — событие
	// конца вахты, «Курс», оглянулся (кто оглядывается), «Эфир», «Дальше» — сцена между вахтами до конца. Вернёт, чем
	// кончилась вахта.
	EWatchEnd PlayWatch(FWatchTestRig& Rig, UCutsceneSystem& Cutscene, const TArray<FWatchData>& Watches, ELook Look, FDoorLog& Log)
	{
		float Clock = 0;
		float SeenHold = 0;
		for (int32 Frame = 0; Frame < 30000 && Rig.Director->GetPhase() != EWatchPhase::Summary; ++Frame)
		{
			const EStation Pilot = PilotStep(*Rig.Ship, *Rig.Radio, *Rig.Power, *Rig.Repair, *Rig.Monster, *Rig.Director, *Rig.Upgrades,
				Rig.Signals, Rig.HearRange, FWatchTestRig::StepSeconds);
			Rig.Step();
			Clock += FWatchTestRig::StepSeconds;
			EStation Station = Pilot;
			if (Rig.Ship->GetMonsterVisitsLeft() <= 1 && !Rig.Ship->IsMonsterNear())
			{
				const bool bGlance = FMath::Fmod(Clock, GlanceEverySeconds) < GlanceSeconds;
				SeenHold = Cutscene.GetDoorAjar() == EDoorAjar::Seen && Rig.Ship->IsMonsterDue() ? SeenHold + FWatchTestRig::StepSeconds : SeenHold;
				const bool bHold = Look == ELook::Holds && Cutscene.GetDoorAjar() == EDoorAjar::Seen && SeenHold < HoldSeconds;
				Station = Look == ELook::Stare || bHold || (bGlance && Look != ELook::Never) ? EStation::Inventory : EStation::Course;
			}
			StepDoor(Rig, Cutscene, Watches, Station, Log);
		}
		const FWatchData& Watch = Watches[Rig.Director->GetWatchIndex()];
		Cutscene.Play(Watch.SceneDone);
		const auto Hold = [&Rig, &Cutscene, &Watches, &Log](EStation Station, float Seconds)
		{
			for (int32 Frame = 0; Frame < FMath::RoundToInt32(Seconds / FWatchTestRig::StepSeconds); ++Frame)
			{
				Rig.Step();
				StepDoor(Rig, Cutscene, Watches, Station, Log);
			}
		};
		Hold(Look == ELook::Stare ? EStation::Inventory : EStation::Course, SummaryCourseSeconds);
		Hold(Look == ELook::Never ? EStation::Radio : EStation::Inventory, SummaryDoorSeconds);
		Hold(EStation::Radio, SummaryRadioSeconds);
		if (Cutscene.Play(Watch.SceneAfter))
		{
			for (int32 Frame = 0; Frame < 30000 && Cutscene.IsPlaying(); ++Frame)
			{
				StepDoor(Rig, Cutscene, Watches, EStation::Radio, Log);
			}
		}
		return Rig.Director->GetEndReason();
	}

	// Ничего не так: открывается и закрывается незаметно, звук — только на глазах, при монстре дверь закрыта.
	bool IsClean(const FDoorLog& Log)
	{
		return !Log.bOpenedWrong && !Log.bClosedWrong && !Log.bStartleWrong && !Log.bNearMonster;
	}
}

// Дверь открыта (задача 34) на настоящих JSON. Ночь выбирается одна на рейс — из ночей 2–4 (вес OpenDoor). Весь рейс
// автопилотом, «игрок» под конец ночи стоит у «Курса» и оглядывается: дверь открылась между предпоследним и последним
// приходом своей ночи — в её финале, таймере до рассвета (задача 38), — когда проёма не было в кадре, заметил — звук один
// раз, отвернулся — тут же закрыта, и за рейс — больше
// никогда, в том числе в той же ночи заново. Кто так и не оглянулся — она открывалась и закрывалась незамеченной (монстру пора
// прийти, ночь кончилась), и событие перешло на следующую ночь. Кто так и не отвернулся от двери — события нет. Заметил
// и смотрит на открытую дверь — приход монстра ждёт, пока дверь не закроется. Ночь и «заметили» переживают сохранение рейса.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDoorAjarTest, "Unmoored.Cutscene.DoorAjar", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDoorAjarTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const FBalanceData& Balance = Data->GetBalance();
	const TArray<FWatchData>& Watches = Data->GetWatches();
	TestTrue(TEXT("The door opens only some time after the monster left"), Balance.DoorAjarAfterSeconds > 0);
	TestTrue(TEXT("The door opens behind the back of the player at the post Course"), Balance.DoorAjarFrom.Contains(TEXT("Course")));
	TestTrue(TEXT("The door opens behind the back of the player at a repair hatch"), Balance.DoorAjarFrom.Contains(TEXT("Hatch")));

	// 1. Ночи, где это может случиться, — со второй по четвёртую: не первая (учение) и не последняя (финал сам открывает дверь).
	TArray<int32> Candidates;
	for (int32 Index = 0, Nights = 0; Index < Watches.Num(); ++Index)
	{
		Nights += Watches[Index].Night ? 1 : 0;
		if (Watches[Index].OpenDoor > 0)
		{
			Candidates.Add(Index);
			TestTrue(Watches[Index].Title + TEXT(": the door opens on nights 2 to 4 only"), Watches[Index].Night && Nights >= 2 && Nights <= 4);
			TestTrue(Watches[Index].Title + TEXT(": the night has a penultimate visit"), Watches[Index].Monster.Visits >= 2);
		}
	}
	if (!TestEqual(TEXT("Nights 2, 3 and 4 can be the night of the open door"), Candidates.Num(), 3))
	{
		return false;
	}
	UCutsceneSystem* Chooser = NewObject<UCutsceneSystem>();
	Chooser->Setup(NewObject<UShipState>(), Data->GetScenes(), Watches, Balance);
	TSet<int32> Chosen;
	for (int32 Draw = 0; Draw < 300; ++Draw)
	{
		const int32 Night = Chooser->ChooseDoorNight(0);
		TestTrue(TEXT("The night of the open door is one of the candidates"), Candidates.Contains(Night));
		Chosen.Add(Night);
	}
	TestEqual(TEXT("Any of the three nights can be chosen"), Chosen.Num(), Candidates.Num());
	TestEqual(TEXT("From night 4 on only night 4 is left"), Chooser->ChooseDoorNight(Candidates.Last()), Candidates.Last());
	TestEqual(TEXT("After night 4 there is no night of the open door"), Chooser->ChooseDoorNight(Candidates.Last() + 1), -1);

	// 2. Весь рейс автопилотом: «игрок» под конец ночи у «Курса» и оглядывается. Дверь — один раз за рейс, в свою ночь,
	// между предпоследним и последним приходом.
	{
		FWatchTestRig Rig(Balance, Watches, Data->GetSignals(), 0);
		UCutsceneSystem* Cutscene = NewObject<UCutsceneSystem>();
		Cutscene->Setup(Rig.Ship, Data->GetScenes(), Watches, Balance);
		const int32 Night = Cutscene->GetDoorNight();
		TestTrue(TEXT("The voyage has its night of the open door"), Candidates.Contains(Night));
		int32 Startles = 0;
		for (int32 Index = 0; Index < Watches.Num(); ++Index)
		{
			if (Index > 0)
			{
				Rig.Director->StartNextWatch();
			}
			FDoorLog Log;
			const bool bDone = PlayWatch(Rig, *Cutscene, Watches, ELook::Glances, Log) == EWatchEnd::Done;
			const FString& Title = Watches[Index].Title;
			TestTrue(Title + TEXT(": the pilot does the watch"), bDone);
			TestEqual(Title + TEXT(": the door opens on its night only, once"), Log.Opened(), Index == Night ? 1 : 0);
			TestEqual(Title + TEXT(": the open door is noticed on its night"), Log.Startles, Index == Night ? 1 : 0);
			TestEqual(Title + TEXT(": the door shuts as often as it opens"), Log.Closed, Log.Opened());
			TestTrue(Title + TEXT(": all unseen and in its time"), IsClean(Log));
			if (Index == Night)
			{
				TestEqual(Title + TEXT(": the door opens between the last two visits"), Log.OpenedBetween, 1);
				TestEqual(Title + TEXT(": in the dawn timer of the night"), Log.OpenedInFinal, 1);
				TestEqual(Title + TEXT(": and is noticed there"), Log.StartleVisitsLeft, 1);
			}
			Startles += Log.Startles;
			if (!bDone)
			{
				break;
			}
		}
		TestEqual(TEXT("The open door is noticed exactly once per voyage"), Startles, 1);
		TestTrue(TEXT("The voyage remembers it"), Cutscene->IsDoorNoticed());
	}

	// 3. Каждая из трёх ночей сама: та же ночь, тот же «игрок». Заметил — и та же ночь заново (повтор, «Продолжить»)
	// её больше не покажет: одно событие за прохождение.
	for (const int32 Candidate : Candidates)
	{
		FWatchTestRig Rig(Balance, Watches, Data->GetSignals(), Candidate);
		UCutsceneSystem* Cutscene = NewObject<UCutsceneSystem>();
		Cutscene->Setup(Rig.Ship, Data->GetScenes(), Watches, Balance);
		Cutscene->SetDoorNight(Candidate);
		FDoorLog Log;
		const FString& Title = Watches[Candidate].Title;
		TestTrue(Title + TEXT(" alone: the pilot does the night"), PlayWatch(Rig, *Cutscene, Watches, ELook::Glances, Log) == EWatchEnd::Done);
		TestEqual(Title + TEXT(" alone: the door opens between the last two visits"), Log.OpenedBetween, 1);
		TestEqual(Title + TEXT(" alone: in the dawn timer of the night"), Log.OpenedInFinal, 1);
		TestEqual(Title + TEXT(" alone: and is noticed there once"), Log.Startles, 1);
		TestEqual(Title + TEXT(" alone: and shuts"), Log.Closed, 1);
		TestTrue(Title + TEXT(" alone: all unseen and in its time"), IsClean(Log));

		Rig.Director->StartWatch(Candidate);
		FDoorLog Again;
		TestTrue(Title + TEXT(" again: the pilot does the night"), PlayWatch(Rig, *Cutscene, Watches, ELook::Glances, Again) == EWatchEnd::Done);
		TestEqual(Title + TEXT(" again: noticed once per voyage, the door stays shut"), Again.Opened(), 0);
	}

	// 4. Так и не оглянулся в своей ночи: дверь открывалась у него за спиной и закрывалась незамеченной — когда монстру пора
	// прийти и когда сцена между вахтами забрала взгляд; звука нет. Событие перешло на следующую ночь — там он оглянулся.
	{
		FWatchTestRig Rig(Balance, Watches, Data->GetSignals(), Candidates[0]);
		UCutsceneSystem* Cutscene = NewObject<UCutsceneSystem>();
		Cutscene->Setup(Rig.Ship, Data->GetScenes(), Watches, Balance);
		Cutscene->SetDoorNight(Candidates[0]);
		FDoorLog First;
		TestTrue(TEXT("Never looking back: the pilot does the night"), PlayWatch(Rig, *Cutscene, Watches, ELook::Never, First) == EWatchEnd::Done);
		TestEqual(TEXT("Never looking back: the door opens between the last two visits"), First.OpenedBetween, 1);
		TestEqual(TEXT("Never looking back: shuts unseen when the monster is due"), First.ClosedForMonster, 1);
		TestEqual(TEXT("Never looking back: opens again after the last visit"), First.OpenedAfter, 1);
		TestEqual(TEXT("Never looking back: and shuts as often"), First.Closed, 2);
		TestEqual(TEXT("Never looking back: both times in the dawn timer of the night"), First.OpenedInFinal, 2);
		TestEqual(TEXT("Never looking back: no sound"), First.Startles, 0);
		TestTrue(TEXT("Never looking back: all unseen and in its time"), IsClean(First));
		TestFalse(TEXT("Never looking back: not noticed"), Cutscene->IsDoorNoticed());

		int32 Startles = 0;
		for (int32 Index = Candidates[0] + 1; Index < Watches.Num() - 1; ++Index)
		{
			Rig.Director->StartNextWatch();
			FDoorLog Log;
			const FString& Title = Watches[Index].Title;
			TestTrue(Title + TEXT(" after the missed night: the pilot does the watch"), PlayWatch(Rig, *Cutscene, Watches, ELook::Glances, Log) == EWatchEnd::Done);
			TestEqual(Title + TEXT(" after the missed night: the event moves to the next night"), Log.Startles, Index == Candidates[1] ? 1 : 0);
			TestEqual(Title + TEXT(" after the missed night: the door opens there only"), Log.Opened(), Index == Candidates[1] ? 1 : 0);
			TestTrue(Title + TEXT(" after the missed night: all unseen and in its time"), IsClean(Log));
			Startles += Log.Startles;
		}
		TestEqual(TEXT("The missed event comes once later"), Startles, 1);
	}

	// 5. Последняя ночь из трёх, а «игрок» так и не отвернулся от двери — события нет.
	{
		FWatchTestRig Rig(Balance, Watches, Data->GetSignals(), Candidates.Last());
		UCutsceneSystem* Cutscene = NewObject<UCutsceneSystem>();
		Cutscene->Setup(Rig.Ship, Data->GetScenes(), Watches, Balance);
		Cutscene->SetDoorNight(Candidates.Last());
		FDoorLog Log;
		TestTrue(TEXT("Staring: the pilot does the night"), PlayWatch(Rig, *Cutscene, Watches, ELook::Stare, Log) == EWatchEnd::Done);
		TestEqual(TEXT("Staring at the door: it never opens"), Log.Opened(), 0);
		TestEqual(TEXT("Staring at the door: no sound"), Log.Startles, 0);
	}

	// 6. Заметил и смотрит на открытую дверь: монстру пора прийти, а он ждёт — без тревоги и шагов, — пока дверь не закроется,
	// уйдя из кадра. Потом приход идёт, и ночь кончается, как обычно.
	{
		FWatchTestRig Rig(Balance, Watches, Data->GetSignals(), Candidates[0]);
		UCutsceneSystem* Cutscene = NewObject<UCutsceneSystem>();
		Cutscene->Setup(Rig.Ship, Data->GetScenes(), Watches, Balance);
		Cutscene->SetDoorNight(Candidates[0]);
		FDoorLog Log;
		TestTrue(TEXT("Holding: the pilot does the night"), PlayWatch(Rig, *Cutscene, Watches, ELook::Holds, Log) == EWatchEnd::Done);
		TestEqual(TEXT("Holding: the door is noticed between the last two visits"), Log.StartleVisitsLeft, 1);
		TestTrue(TEXT("Holding: the monster waits while the open door is looked at"), Log.HeldSeconds >= HoldSeconds - 1);
		TestTrue(TEXT("Holding: no dread, no steps while the door is open"), IsClean(Log));
		TestTrue(TEXT("Holding: the last visit comes after the door shut"), Rig.Ship->IsMonsterGone());
	}

	// 7. Рейс через сохранение: ночь двери и «заметили» те же; рейс, записанный до события (−1), выбирает ночь из тех, что впереди.
	{
		FWatchTestRig Rig(Balance, Watches, Data->GetSignals(), 0);
		UCutsceneSystem* Cutscene = NewObject<UCutsceneSystem>();
		Cutscene->Setup(Rig.Ship, Data->GetScenes(), Watches, Balance);
		Cutscene->SetDoorNight(Candidates[1]);
		Cutscene->SetDoorNoticed(true);
		FVoyageCrew Crew{ Rig.Ship, Rig.Radio, Rig.Director, Rig.Repair };
		Crew.Cutscene = Cutscene;
		UUnmooredSave* Written = NewObject<UUnmooredSave>();
		Written->Voyage = MakeVoyageSave(Crew, Watches, 2, {});
		TArray<uint8> Bytes;
		TestTrue(TEXT("The save is written"), UGameplayStatics::SaveGameToMemory(Written, Bytes));
		const UUnmooredSave* Read = Cast<UUnmooredSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
		if (TestNotNull(TEXT("The save is read back"), Read))
		{
			FWatchTestRig Next(Balance, Watches, Data->GetSignals(), 0);
			UCutsceneSystem* Continued = NewObject<UCutsceneSystem>();
			Continued->Setup(Next.Ship, Data->GetScenes(), Watches, Balance);
			FVoyageCrew NextCrew{ Next.Ship, Next.Radio, Next.Director, Next.Repair };
			NextCrew.Cutscene = Continued;
			TSet<ETutorStep> Learned;
			for (int32 Try = 0; Try < 20; ++Try)  // в Setup ночь выбралась случайно: «Продолжить» каждый раз ставит ту же
			{
				ApplyVoyageSave(Read->Voyage, NextCrew, Watches, Learned);
				TestEqual(TEXT("Continue keeps the night of the open door"), Continued->GetDoorNight(), Candidates[1]);
				Continued->SetDoorNight(Continued->ChooseDoorNight(0));
			}
			TestTrue(TEXT("Continue keeps that the door was noticed"), Continued->IsDoorNoticed());
			FVoyageSave Old = Read->Voyage;
			Old.DoorNight = -1;
			Old.bDoorSeen = false;
			Old.WatchIndex = Candidates.Last() - 1;
			ApplyVoyageSave(Old, NextCrew, Watches, Learned);
			TestEqual(TEXT("A voyage saved before the open door gets a night that is still ahead"), Continued->GetDoorNight(), Candidates.Last());
			TestFalse(TEXT("A voyage saved before the open door has not seen it"), Continued->IsDoorNoticed());
		}
	}
	return true;
}

#endif
