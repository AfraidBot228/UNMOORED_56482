#include "Bridge/BridgePawn.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Tests/WatchTestRig.h"
#include "Unmoored.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const int32 NightFour = 7;  // день 1, ночь 1 … день 4, ночь 4

	struct FHandRun
	{
		bool bApproachLoud = false;   // пока он шёл, приёмник под током был назван шумным
		float OffBeforeListen = -1;   // за сколько секунд до слушания приёмник выключен; меньше нуля — не выключен
		float YawAtListen = 0;        // куда смотрел игрок, когда он начал слушать
		float YawAfter = 0;           // куда смотрит игрок, когда приход кончился и взгляд успокоился
		float Noise = 0;              // шум к концу слушания
		ECatch Catch = ECatch::None;
	};

	// Приход с рукой ночи 4 на настоящих JSON: приёмник оставлен под током, игрок смотрит на «Курс» (0°). bTurn — пока он
	// идёт, игрок сам поворачивается к «Эфиру» (−90°, край кадра или клавиши), щёлкает по тумблеру приёмника и, пока он
	// слушает, не дышит и медленно отводит голову от руки (как автопилот). Иначе ничего не трогает.
	FHandRun PlayHand(const UGameData& Data, bool bTurn)
	{
		const FBalanceData& Balance = Data.GetBalance();
		FWatchTestRig Rig(Balance, Data.GetWatches(), Data.GetSignals(), NightFour);
		const int32 HandVisit = Data.GetWatches()[NightFour].Monster.HandVisit;
		Rig.Monster->StartFromVisit(HandVisit);
		Rig.Power->SetPowered(EConsumer::Radio, true);
		FVector2f Cursor(640, 360);
		Rig.Monster->SetCursor(Cursor);
		ABridgePawn::FHandGaze Gaze;
		float Yaw = 0;
		float Pitch = -10;
		const float Step = FWatchTestRig::StepSeconds;
		const float HeadCmPerPoint = 34.f / 220.f;  // как у автопилота (Debug/QuotaPilot.cpp)
		FHandRun Run;
		bool bListened = false;
		for (int32 Frame = 0; Frame < 6000 && !Rig.Ship->IsCaught(); ++Frame)
		{
			UMonsterSystem& Monster = *Rig.Monster;
			const EMonsterState State = Monster.GetState();
			const bool bHand = Monster.GetVisitKind() == EMonsterVisit::Hand && (State == EMonsterState::Approach || Monster.IsReaching());
			if (State == EMonsterState::Approach)
			{
				EConsumer Loud = EConsumer::Light;
				Run.bApproachLoud |= Monster.GetLoudDevice(Loud) && Loud == EConsumer::Radio;
				if (bTurn && Yaw > -90.f)
				{
					Gaze.bTaken = true;  // ABridgePawn::Look: игрок повернул сам
					Yaw = FMath::Max(Yaw - Balance.TurnDegreesPerSecond * Step, -90.f);
				}
				else if (bTurn && Rig.Ship->IsPowered(EConsumer::Radio))
				{
					Rig.Power->SetPowered(EConsumer::Radio, false);  // APowerSwitch::Pressed
					Rig.Monster->OnClick();
					Run.OffBeforeListen = Monster.GetWarnSeconds() - Monster.GetStateSeconds();
				}
			}
			if (State == EMonsterState::Listen && !bListened)
			{
				bListened = true;
				Run.YawAtListen = Yaw;
			}
			// Не дышит с того мига, как он начинает слушать (воздуха — AirSeconds, на весь приход не хватит).
			Monster.SetHoldingBreath(State == EMonsterState::Listen || (State == EMonsterState::Approach && Monster.GetWarnSeconds() - Monster.GetStateSeconds() < 0.3f));
			if (State == EMonsterState::Listen)
			{
				const float Away = FMath::Clamp((Monster.GetStateSeconds() - 3.4f) * 20.f, 0.f, 32.f);
				Cursor.X += (Away - Monster.GetHead().X) / HeadCmPerPoint;
				Monster.SetCursor(Cursor);
				Run.Noise = Monster.GetNoise();
			}
			if (State == EMonsterState::Away && bListened && !Gaze.bPulled)
			{
				break;  // приход кончился, взгляд успокоился
			}
			Gaze.Step(bHand, Monster.GetYaw(), Step, Yaw, Pitch);
			Rig.Step();
		}
		Run.YawAfter = Yaw;
		Run.Catch = Rig.Ship->GetCatch();
		UE_LOG(LogUnmoored, Display, TEXT("Cabin: hand of night 4, %s: radio off %.1f s before he listens, look %.0f at listen, %.0f after, noise %.2f, catch %d"),
			bTurn ? TEXT("turns and switches off") : TEXT("does nothing"), Run.OffBeforeListen, Run.YawAtListen, Run.YawAfter, Run.Noise, int32(Run.Catch));
		return Run;
	}
}

// Ночи 4–5 (задача 48, 30.11.2026). Пользователь: «монстр появляется в кабине, и если игрок не успел что-то выключить, то
// оно засчитывается как шум, а нужно, чтобы игрок мог управлять камерой и выключать приборы»; «в 4–5 ночи слишком мало
// времени, чтобы выключить все приборы». Приход с рукой прежде сам поворачивал взгляд к двери и держал его, поворот у края
// кадра стоял — до тумблеров не дотянуться. Теперь глаза к нему только тянутся, пока игрок не повернул сам (FHandGaze):
// повернул — успевает за предупреждение выключить шумное, и выключенное не шумит; не трогал — взгляд к нему, а когда
// приход кончился, плавно назад. Предупреждение перед приходом в ночах 4–5 — не короче 5 секунд.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterCabinTest, "Unmoored.Monster.Cabin", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMonsterCabinTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}

	// 1. Предупреждение: в ночах финальной стадии (4 и 5) у игрока не меньше 5 секунд, чтобы выключить шумное.
	for (const FWatchData& Watch : Data->GetWatches())
	{
		if (Watch.Monster.Final)
		{
			TestTrue(TEXT("Nights 4-5: the warning before he listens is 5 s or longer"), Watch.Monster.WarnSeconds >= 5.f);
			TestTrue(TEXT("...and still about 5-6 s"), Watch.Monster.WarnSeconds <= 6.5f);
		}
	}
	TestTrue(TEXT("Night 4 has the hand visit"), Data->GetWatches()[NightFour].Monster.HandVisit >= 0 && Data->GetWatches()[NightFour].Monster.Inside);

	// 2. Взгляд по шагам: тянет к нему, игрок повернул — не тянет, приход кончился — назад, если игрок не поворачивал.
	{
		ABridgePawn::FHandGaze Gaze;
		float Yaw = 0;
		float Pitch = -10;
		for (int32 Frame = 0; Frame < 50; ++Frame)
		{
			Gaze.Step(true, 180.f, 0.1f, Yaw, Pitch);
		}
		TestEqual(TEXT("Not touched: the look is drawn to him within 5 s"), FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, 180.f)), 0.f, 0.01f);
		for (int32 Frame = 0; Frame < 50; ++Frame)
		{
			Gaze.Step(false, 180.f, 0.1f, Yaw, Pitch);
		}
		TestEqual(TEXT("...and comes back where it was after the visit"), Yaw, 0.f, 0.01f);
		TestEqual(TEXT("...the pitch too"), Pitch, -10.f, 0.01f);
		TestFalse(TEXT("...then the look is the player's again"), Gaze.Step(false, 180.f, 0.1f, Yaw, Pitch));

		Yaw = 0;
		Gaze.Step(true, 180.f, 0.1f, Yaw, Pitch);
		Gaze.bTaken = true;
		const float Taken = Yaw;
		TestFalse(TEXT("The player turned: the hand does not lead the look"), Gaze.Step(true, 180.f, 0.1f, Yaw, Pitch));
		TestEqual(TEXT("...the look stays where the player put it"), Yaw, Taken);
		Gaze.Step(false, 180.f, 0.1f, Yaw, Pitch);
		TestFalse(TEXT("...and is not brought back after the visit"), Gaze.Step(false, 180.f, 0.1f, Yaw, Pitch));
	}

	// 3. Настоящий приход с рукой ночи 4, приёмник оставлен под током.
	const FHandRun Turns = PlayHand(*Data, true);
	TestTrue(TEXT("While he approaches, the powered radio is named as the noise"), Turns.bApproachLoud);
	TestTrue(TEXT("The player turns to the radio switch and clicks it before he listens"), Turns.OffBeforeListen > 0);
	TestEqual(TEXT("...the look is where the player turned it"), Turns.YawAtListen, -90.f, 0.01f);
	TestEqual(TEXT("...the switched-off radio makes no noise"), Turns.Noise, 0.f, 0.001f);
	TestEqual(TEXT("...the player survives the hand"), int32(Turns.Catch), int32(ECatch::None));
	TestEqual(TEXT("...and the look is not pulled back after it"), Turns.YawAfter, -90.f, 0.01f);

	const FHandRun Idle = PlayHand(*Data, false);
	TestEqual(TEXT("Not touched: the look is on him when he listens"), FMath::Abs(Idle.YawAtListen), 180.f, 0.01f);
	TestEqual(TEXT("...the radio left on is heard"), int32(Idle.Catch), int32(ECatch::Heard));
	return true;
}

#endif
