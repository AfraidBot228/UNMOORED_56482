#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Tests/WatchTestRig.h"
#include "UI/Guide.h"
#include "UI/Tutor.h"
#include "Unmoored.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const int32 NightTwo = 3;  // день 1, ночь 1, день 2, ночь 2

	// Как замирает человек: правая кнопка зажата с подхода до ухода, мышь не трогает, на него не смотрит (стоит у
	// «Находок», где поднимал фото).
	struct FFreezer
	{
		const TCHAR* Name = TEXT("");
		bool bSwitchOff = true;    // пока он идёт, выключает шумное под током
		float Jitter = 0;          // пока он рядом, курсор дрожит на столько точек туда-сюда
		float DriftPerSecond = 0;  // пока он рядом, курсор уползает на столько точек в секунду
		bool bLookAtLast = false;  // в последний приход (он чувствует взгляд) стоит к нему лицом
	};

	struct FNightTwo
	{
		bool bDone = false;         // ночь кончилась итогом
		int32 CaughtVisit = -1;     // в какой приход он нашёл игрока
		int32 Listens = 0;
		int32 ListensAfterLift = 0;  // сколько раз он слушал после подъёма фото
		float LiftedAt = -1;
		float CaughtAt = -1;
		bool bWinchLoud = false;    // пока он шёл, лебёдка под током названа шумным (знак тумблера),
		bool bWinchGuided = false;  // подсказка вела к её тумблеру
		bool bComing = false;       // и строка урока звала выключить шумное
	};

	FNightTwo PlayNightTwo(const UGameData& Data, const FFreezer& Freezer)
	{
		FWatchTestRig Rig(Data.GetBalance(), Data.GetWatches(), Data.GetSignals(), NightTwo);
		// Рейс пользователя 29.11: войлок и ящик инструментов установлены, починок было три.
		Rig.Ship->RestoreVoyage({ { TEXT("felt"), FindIds::Felt }, { TEXT("toolkit"), FindIds::Toolkit } }, { FindIds::Felt, FindIds::Toolkit }, {}, {}, false);
		Rig.Repair->SetRepairs(3);
		const FWatchData& Watch = Data.GetWatches()[NightTwo];
		FVector2f Cursor(700, 560);
		Rig.Monster->SetCursor(Cursor);
		FNightTwo Run;
		EMonsterState Was = EMonsterState::Away;
		for (int32 Frame = 0; Frame < 9000 && Rig.Director->GetPhase() != EWatchPhase::Summary; ++Frame)
		{
			UMonsterSystem& Monster = *Rig.Monster;
			const EMonsterState State = Monster.GetState();
			if (State == EMonsterState::Away)
			{
				// Квоту — починку лебёдки и подъём фото — делает автопилот. Сделана — игрок больше ничего не трогает:
				// лебёдка остаётся под током, как её оставил пользователь.
				Monster.SetHoldingBreath(false);
				if (!Rig.Ship->IsQuotaDone())
				{
					PilotStep(*Rig.Ship, *Rig.Radio, *Rig.Power, *Rig.Repair, Monster, *Rig.Director, *Rig.Upgrades, Rig.Signals, Rig.HearRange, FWatchTestRig::StepSeconds);
				}
			}
			else
			{
				if (State == EMonsterState::Approach)
				{
					// То, что видит игрок, пока он идёт: знак тумблера, подсказка и строка урока.
					FGuideMoment Moment;
					Moment.bMonsterNear = true;
					Moment.bLoud = Monster.GetLoudDevice(Moment.Loud);
					const FGuide Guide = ChooseGuide(Moment);
					FTutorMoment Tutor;
					Tutor.Phase = Rig.Director->GetPhase();
					Tutor.Monster = State;
					Tutor.Visit = Monster.GetVisit();
					Tutor.bSensesGaze = Monster.SensesGaze();
					Tutor.GazeFromVisit = Watch.Monster.GazeFromVisit;
					const bool bWinch = Moment.bLoud && Moment.Loud == EConsumer::Winch;
					Run.bWinchLoud |= bWinch;
					Run.bWinchGuided |= bWinch && Guide.Target == EGuideTarget::PowerSwitch && Guide.Consumer == EConsumer::Winch && Guide.Station == EStation::Finds;
					Run.bComing |= bWinch && FindTutorStep(Data.GetTutorial().Notes, Watch.Lessons, Tutor, {}) == ETutorStep::Coming;
					if (Freezer.bSwitchOff)
					{
						for (const EConsumer Noisy : { EConsumer::Engine, EConsumer::Winch, EConsumer::Radio })
						{
							Rig.Power->SetPowered(Noisy, false);
						}
					}
				}
				Monster.SetHoldingBreath(State != EMonsterState::Leave);
				Cursor.X += Freezer.DriftPerSecond * FWatchTestRig::StepSeconds;
				Monster.SetCursor(Cursor + FVector2f(Frame % 2 == 0 ? Freezer.Jitter : -Freezer.Jitter, 0));
				Monster.SetGaze(Freezer.bLookAtLast && Monster.GetVisit() == Watch.Monster.Visits - 1);
			}
			Rig.Step();
			Run.LiftedAt = (Run.LiftedAt < 0 && Rig.Director->GetDone(ETask::Lift) > 0) ? Rig.Elapsed : Run.LiftedAt;
			const EMonsterState Now = Rig.Monster->GetState();
			const bool bListens = Now == EMonsterState::Listen && Was != EMonsterState::Listen;
			Run.Listens += bListens ? 1 : 0;
			Run.ListensAfterLift += (bListens && Run.LiftedAt >= 0) ? 1 : 0;
			Was = Now;
			if (Rig.Ship->IsCaught())
			{
				Run.CaughtVisit = Rig.Monster->GetVisit();
				Run.CaughtAt = Rig.Elapsed;
				break;
			}
		}
		Run.bDone = Rig.Director->GetPhase() == EWatchPhase::Summary && !Rig.Ship->IsCaught();
		UE_LOG(LogUnmoored, Display, TEXT("Night2: %s: photo lifted at %.0f s, he listened %d times, %s"), Freezer.Name, Run.LiftedAt, Run.Listens,
			*(Run.bDone ? FString(TEXT("the night is done")) : FString::Printf(TEXT("caught on visit %d at %.0f s"), Run.CaughtVisit, Run.CaughtAt)));
		return Run;
	}
}

// Ночь 2 на настоящих JSON (задача 31, 29.11.2026). Пользователь: «зажимаю ПКМ и не смотрю на него, но после того, как
// достал предмет, всегда умираю». Замер: лебёдку запитали для подъёма фото и не выключили — 0,2 шума в секунду, пока он
// слушает (9 секунд), и через 5 секунд он слышит игрока, который всё остальное делает верно. Лебёдка без дела не гремит
// и заряд не тратит, а знаки замирания показывали только мышь, дыхание и взгляд — игрок не мог понять, чем шумит.
// Тест играет ночь 2, как её играет человек: квоту делает автопилот, приходы — «игрок» с правой кнопкой. Выключил
// шумное — переживает все пять приходов, и последний, где он чувствует взгляд, даже дрожа мышью в круге тишины.
// Ошибка игрока — гибель: лебёдка под током, мышь уползла за круг, взгляд на него в последний приход. Пока он идёт,
// а лебёдка под током, игра о ней говорит: она названа шумным, её тумблер пульсирует, строка урока — «выключи шумное».
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNightTwoTest, "Unmoored.Monster.Night2", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FNightTwoTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const int32 Visits = Data->GetWatches()[NightTwo].Monster.Visits;

	// 1. Идеальная игра: шумное выключено, правая кнопка, мышь стоит (или дрожит в круге), взгляд в сторону.
	for (const FFreezer& Freezer : { FFreezer{ TEXT("perfect") }, FFreezer{ TEXT("perfect, the mouse trembles"), true, 8 } })
	{
		const FNightTwo Run = PlayNightTwo(*Data, Freezer);
		TestTrue(FString::Printf(TEXT("%s: the photo is lifted before he hears anything"), Freezer.Name), Run.LiftedAt > 0);
		TestTrue(FString::Printf(TEXT("%s: the night is survived"), Freezer.Name), Run.bDone);
		TestEqual(FString::Printf(TEXT("%s: all visits are heard out, the last one senses the gaze"), Freezer.Name), Run.Listens, Visits);
	}

	// 2. Как у пользователя: лебёдка осталась под током. Он находит игрока в первый же приход после подъёма —
	// но пока он шёл, игра назвала её шумным, вела к её тумблеру и звала выключить.
	const FNightTwo Careless = PlayNightTwo(*Data, { TEXT("the winch left on"), false });
	TestTrue(TEXT("The winch left on: he hears the player"), Careless.CaughtVisit >= 0);
	TestEqual(TEXT("The winch left on: on the first visit after the lift"), Careless.ListensAfterLift, 1);
	TestTrue(TEXT("While he approaches, the powered winch is named as the noise"), Careless.bWinchLoud);
	TestTrue(TEXT("While he approaches, the hint pulses the winch switch on Finds"), Careless.bWinchGuided);
	TestTrue(TEXT("While he approaches, the lesson line says to switch off the noisy"), Careless.bComing);

	// 3. Другие ошибки игрока: мышь уползла за круг тишины, взгляд на него, когда он чувствует взгляд.
	TestEqual(TEXT("The mouse creeping out of the calm circle is heard"), PlayNightTwo(*Data, { TEXT("the mouse creeps"), true, 0, 10 }).CaughtVisit, 0);
	TestEqual(TEXT("Looking at him on the last visit is felt"), PlayNightTwo(*Data, { TEXT("looks at him"), true, 0, 0, true }).CaughtVisit, Visits - 1);
	return true;
}

#endif
