#include "Misc/AutomationTest.h"
#include "Monster/MonsterSystem.h"
#include "Ship/ShipState.h"
#include "Watch/WatchDirector.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	// Числа теста свои: проверяются правила, а не баланс.
	FBalanceData MakeMonsterBalance()
	{
		FBalanceData Balance;
		Balance.MouseNoisePerSecond = 0.5f;
		Balance.ClickNoise = 0.3f;
		Balance.EngineNoisePerSecond = 0.2f;
		Balance.WinchNoisePerSecond = 0.2f;
		Balance.RadioNoisePerSecond = 0.1f;
		Balance.BreathNoisePerSecond = 0.05f;
		Balance.GaspNoise = 0.5f;
		Balance.GazeNoisePerSecond = 1;
		Balance.SparkNoise = 0.4f;
		Balance.NoiseDecayPerSecond = 0.2f;
		Balance.AirSeconds = 4;
		Balance.AirRecoverSeconds = 2;
		Balance.MonsterLeaveSeconds = 1;
		Balance.RehearsalDawnSeconds = 5;
		Balance.FeltClickMultiplier = 0.5f;
		Balance.OilcanNoiseMultiplier = 0.5f;
		Balance.PocketWatchExtraWarnSeconds = 5;
		Balance.ScarfAirMultiplier = 2;
		Balance.DreadSeconds = 1;
		Balance.DoorWarnSeconds = 1;
		Balance.DoorCheckLeadSeconds = 0.5f;
		Balance.DoorZoneFromDegrees = 120;
		Balance.DoorZoneToDegrees = 330;
		Balance.DoorTailSeconds = 0.5f;
		Balance.DoorMissNoise = 0.2f;
		Balance.BoltSharePerSecond = 2;
		Balance.HandReachSeconds = 2;
		Balance.HandGraspSeconds = 0.5f;
		Balance.HandAimCmPerSecond = 10;
		Balance.HandTouchCm = 10;
		Balance.HeadLeanCm = 30;
		Balance.HeadQuietCmPerSecond = 30;
		Balance.HeadNoisePerSecond = 1;
		return Balance;
	}

	// Сколько точек курсора на сантиметр головы: HeadLeanPoints в Monster/MonsterSystem.cpp — 220 точек на всю HeadLeanCm.
	const float PointsPerCm = 220.f / 30.f;
}

// Монстр ночи: приходит по расписанию, предупреждает, слушает и уходит. Шум копится, только пока он слушает:
// мышь, которую ведут за кругом тишины (стоящая — никогда), щелчки, запитанное шумное, дыхание, взгляд (с нужного прихода),
// искра. Не дышать — воздух тает, кончился — вдох. Шкала полна — он нашёл игрока, и ход вахты кончает ночь провалом. Находки:
// войлок, маслёнка, часы, шарф. Учение повторяет услышанный приход не больше RehearsalRepeats раз за ночь.
// Перед приходом растёт нарастание. Мини-игры приходов: круг тишины встаёт вокруг курсора и сужается; у двери каждый рывок —
// скилл-чек (Great, Good, промах; не нажал — промах; три промаха — дверь открыта); рука тянется к лицу и ведёт за головой —
// голову отводят вовремя и медленно.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterTest, "Unmoored.Monster.Freeze", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMonsterTest::RunTest(const FString& Parameters)
{
	const FBalanceData Balance = MakeMonsterBalance();
	const float Step = 0.1f;
	const float Tolerance = 0.06f;
	const FVector2f Middle(640, 360);   // курсор посередине кадра: здесь появляется круг тишины
	const FVector2f Far(1000, 600);     // далеко за кругом

	// Ночь: два прихода в кабину. Первый через 2 секунды, предупреждение секунду, слушает 3 секунды, уходит секунду.
	// Второй — через 3 секунды после ухода, и с него он чувствует взгляд. Круг тишины стоит на месте.
	FWatchData Night;
	Night.Night = true;
	Night.Monster.Visits = 2;
	Night.Monster.Inside = true;
	Night.Monster.GazeFromVisit = 1;
	Night.Monster.FirstVisitSeconds = 2;
	Night.Monster.GapSeconds = 3;
	Night.Monster.WarnSeconds = 1;
	Night.Monster.ListenSeconds = 3;
	Night.Monster.Hearing = 1;
	Night.Monster.Yaws = { 0, 90 };
	Night.Monster.CalmRadius = 60;
	Night.Monster.CalmShrink = 0.5f;

	UShipState* Ship = NewObject<UShipState>();
	UMonsterSystem* Monster = NewObject<UMonsterSystem>();
	Monster->Setup(Ship, Balance, { Night });
	const auto Run = [Monster, Step](float Seconds)
	{
		for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / Step); ++Index)
		{
			Monster->Advance(Step);
		}
	};
	const auto StartNight = [Ship, Monster, Middle]()
	{
		Ship->StartWatch(50, { EConsumer::Light }, {}, 0);
		Monster->SetHoldingBreath(false);
		Monster->SetCursor(Middle);
		Monster->SetGaze(false);
	};

	// 1. Расписание: далеко, нарастание, предупреждение, слушает, уходит; второй приход — с другой стороны.
	StartNight();
	Run(0.5f);
	TestEqual(TEXT("Far before the visit there is no dread"), Monster->GetDread(), 0.f, Tolerance);
	Run(1);
	TestEqual(TEXT("A second before the visit the dread grows"), Monster->GetDread(), 0.5f, Tolerance);
	Run(0.4f);
	TestTrue(TEXT("At first the monster is away"), Monster->GetState() == EMonsterState::Away);
	Run(0.2f);
	TestTrue(TEXT("Then it approaches"), Monster->GetState() == EMonsterState::Approach);
	TestEqual(TEXT("The dread gives way to the visit"), Monster->GetDread(), 0.f, Tolerance);
	TestEqual(TEXT("The first visit is at the first yaw"), Monster->GetYaw(), 0.f, Tolerance);
	FVector2f Center;
	float Radius = 0;
	TestTrue(TEXT("While it approaches the calm circle is shown"), Monster->GetCalm(Center, Radius));
	TestTrue(TEXT("The calm circle appears at the cursor"), Center.Equals(Middle, 1.f) && FMath::IsNearlyEqual(Radius, 60.f, 1.f));
	Run(1);
	TestTrue(TEXT("After the warning it listens"), Monster->GetState() == EMonsterState::Listen);

	// 2. Тишина: курсор в круге, ничего шумного не запитано, дыхание задержано — шум не растёт. Круг сужается.
	Monster->SetHoldingBreath(true);
	Run(2.5f);
	TestEqual(TEXT("A frozen player makes no noise"), Monster->GetNoise(), 0.f, Tolerance);
	TestFalse(TEXT("A frozen player is not found"), Ship->IsCaught());
	Monster->GetCalm(Center, Radius);
	TestTrue(TEXT("The calm circle shrinks while it listens"), Radius < 40.f && Radius >= 30.f);
	Run(0.8f);
	TestTrue(TEXT("Then it leaves"), Monster->GetState() == EMonsterState::Leave);
	Monster->SetHoldingBreath(false);

	// 3. Шум, пока он не слушает, не копится.
	Monster->SetCursor(Far);
	Monster->OnClick();
	Run(0.5f);
	TestEqual(TEXT("Noise does not count while it does not listen"), Monster->GetNoise(), 0.f, Tolerance);
	Monster->SetCursor(Middle);

	// 4. Второй приход: мышь ведут за кругом, щелчок, взгляд. Взгляд он чувствует с этого прихода.
	Run(4.5f);
	TestTrue(TEXT("The second visit listens"), Monster->GetState() == EMonsterState::Listen);
	TestEqual(TEXT("The second visit is at the second yaw"), Monster->GetYaw(), 90.f, Tolerance);
	Monster->SetHoldingBreath(true);
	for (int32 Index = 0; Index < 4; ++Index)  // 0,4 секунды мышь едет за кругом
	{
		Monster->SetCursor(Far + FVector2f(5.f * Index, 0));
		Monster->Advance(Step);
	}
	TestTrue(TEXT("A mouse moving outside the calm circle is restless"), Monster->IsRestless());
	TestEqual(TEXT("A mouse moving outside the calm circle makes noise"), Monster->GetNoise(), 0.2f, Tolerance);
	Run(0.4f);
	TestFalse(TEXT("A mouse that stopped is not restless, even outside the circle"), Monster->IsRestless());
	TestEqual(TEXT("A mouse that stopped is silent"), Monster->GetNoise(), 0.25f, Tolerance);  // шумит ещё MovingSeconds после остановки: шаг
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Monster->SetCursor(Middle + FVector2f(5.f * Index, 0));
		Monster->Advance(Step);
	}
	TestEqual(TEXT("Moving the cursor inside the circle is silent"), Monster->GetNoise(), 0.25f, Tolerance);
	Monster->OnClick();
	TestEqual(TEXT("A click makes noise"), Monster->GetNoise(), 0.55f, Tolerance);
	Monster->SetGaze(true);
	Run(0.6f);
	TestTrue(TEXT("Looking at it fills the noise and it finds the player"), Ship->IsCaught());
	TestTrue(TEXT("Found by noise: it heard"), Ship->GetCatch() == ECatch::Heard);
	TestEqual(TEXT("The noise is full"), Monster->GetNoise(), 1.f, Tolerance);

	// 5. Взгляд на первом приходе не считается; запитанный приёмник шумит; установленный войлок делает щелчок тише.
	StartNight();
	Run(3.1f);
	Monster->SetHoldingBreath(true);
	Monster->SetGaze(true);
	Run(1);
	TestEqual(TEXT("The first visit does not sense the gaze"), Monster->GetNoise(), 0.f, Tolerance);
	Monster->SetGaze(false);
	Ship->SetPowered(EConsumer::Radio, true);
	Run(1);
	TestEqual(TEXT("A powered radio hisses"), Monster->GetNoise(), 0.1f, Tolerance);
	Ship->SetPowered(EConsumer::Radio, false);
	Ship->AddFind({ TEXT("felt"), FindIds::Felt });
	Ship->Install(FindIds::Felt);
	Monster->OnClick();
	TestEqual(TEXT("With the felt a click is half as loud"), Monster->GetNoise(), 0.25f, Tolerance);
	Ship->MakeNoise(0.4f);
	Run(0.1f);
	TestEqual(TEXT("A spark in the repair is heard"), Monster->GetNoise(), 0.65f, Tolerance);

	// 6. Воздух: 4 секунды. Кончился — шумный вдох, и задержать снова нельзя, пока кнопку не отпустят.
	StartNight();
	Monster->SetHoldingBreath(true);
	Run(3.9f);
	TestTrue(TEXT("Air lasts while holding"), Monster->IsHoldingBreath());
	Run(0.2f);
	TestFalse(TEXT("Out of air the breath is taken"), Monster->IsHoldingBreath());
	Monster->SetHoldingBreath(false);
	Run(2.1f);
	TestEqual(TEXT("Air comes back"), Monster->GetAirShare(), 1.f, Tolerance);
	Monster->SetHoldingBreath(true);
	TestTrue(TEXT("After release the breath can be held again"), Monster->IsHoldingBreath());

	// 7. Шарф — воздуха вдвое больше; карманные часы — предупреждение на 5 секунд дольше.
	Ship->AddFind({ TEXT("scarf"), FindIds::Scarf });
	Ship->AddFind({ TEXT("watch"), FindIds::PocketWatch });
	Ship->Install(FindIds::Scarf);
	Ship->Install(FindIds::PocketWatch);
	StartNight();
	Monster->SetHoldingBreath(true);
	Run(5);
	TestTrue(TEXT("With the scarf the air lasts longer"), Monster->IsHoldingBreath());
	Monster->SetHoldingBreath(false);
	Run(2.5f);
	TestTrue(TEXT("With the pocket watch the warning lasts longer"), Monster->GetState() == EMonsterState::Approach);

	// 8. Нашёл игрока — ход вахты кончает ночь провалом.
	FBalanceData DirectorBalance = Balance;
	DirectorBalance.WakeCharsPerSecond = 10;
	UWatchDirector* Director = NewObject<UWatchDirector>();
	Director->Setup(Ship, DirectorBalance, { Night });
	Director->StartWatch(0);
	Ship->SetCaught();
	Director->Advance(Step);
	TestTrue(TEXT("A caught player fails the night"), Director->GetEndReason() == EWatchEnd::Failed);

	// 9. Учение (первая ночь): услышал — уходит, не тронув; тот же приход повторяется, но не больше RehearsalRepeats раз
	// за ночь, потом засчитан и так: ночь кончается, даже если игрок так и не замер. Временем (DurationSeconds 0) — нет.
	// Задача ночи — сигнал, которого в эфире нет: финала ночи (задача 38, Unmoored.Watch.NightFinal) не будет, ночь кончает
	// рассвет через RehearsalDawnSeconds после последнего прихода.
	FWatchData Drill = Night;
	Drill.Monster.Rehearsal = true;
	Drill.Monster.GazeFromVisit = -1;
	Drill.Quota.Signals = 1;
	FBalanceData DrillBalance = Balance;
	DrillBalance.RehearsalRepeats = 1;
	UShipState* DrillShip = NewObject<UShipState>();
	UMonsterSystem* DrillMonster = NewObject<UMonsterSystem>();
	DrillMonster->Setup(DrillShip, DrillBalance, { Drill });
	UWatchDirector* DrillDirector = NewObject<UWatchDirector>();
	DrillDirector->Setup(DrillShip, DirectorBalance, { Drill });
	DrillDirector->StartWatch(0);
	const auto RunDrill = [DrillMonster, DrillDirector, Step](float Seconds)
	{
		for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / Step); ++Index)
		{
			DrillMonster->Advance(Step);
			DrillDirector->Advance(Step);
		}
	};
	const auto Fidget = [DrillMonster, DrillDirector, Step, Far](float Seconds)  // мышь всё время двигают за кругом
	{
		for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / Step); ++Index)
		{
			DrillMonster->SetCursor(Far + FVector2f(0, 5.f * (Index % 2)));
			DrillMonster->Advance(Step);
			DrillDirector->Advance(Step);
		}
	};
	DrillMonster->SetCursor(Middle);
	RunDrill(3.1f);
	TestTrue(TEXT("Drill: it listens"), DrillMonster->GetState() == EMonsterState::Listen);
	Fidget(2);
	DrillMonster->SetCursor(Middle);  // круг следующего прихода встанет вокруг курсора: снова посередине
	TestFalse(TEXT("Drill: a noisy player is not caught"), DrillShip->IsCaught());
	TestTrue(TEXT("Drill: having heard, it leaves"), DrillMonster->GetState() == EMonsterState::Leave && DrillMonster->WasHeard());
	RunDrill(1.1f);
	TestEqual(TEXT("Drill: the same visit comes again"), DrillMonster->GetVisit(), 0);
	TestFalse(TEXT("Drill: it is not gone for the night"), DrillShip->IsMonsterGone());
	RunDrill(2);
	TestTrue(TEXT("Drill: the repeat waits for the gap, not the first visit"), DrillMonster->GetState() == EMonsterState::Away);
	RunDrill(2);
	TestTrue(TEXT("Drill: it comes again"), DrillMonster->GetState() == EMonsterState::Listen);
	Fidget(2);
	TestTrue(TEXT("Drill: heard again, it leaves"), DrillMonster->GetState() == EMonsterState::Leave && DrillMonster->WasHeard());
	RunDrill(1.1f);
	TestEqual(TEXT("Drill: repeats are limited, the heard visit counts"), DrillMonster->GetVisit(), 1);
	TestTrue(TEXT("Drill: an untimed night does not end by time"), DrillDirector->GetPhase() != EWatchPhase::Summary);
	RunDrill(4);
	TestTrue(TEXT("Drill: the last visit listens"), DrillMonster->GetState() == EMonsterState::Listen);
	DrillMonster->SetHoldingBreath(true);
	RunDrill(3);
	DrillMonster->SetHoldingBreath(false);
	RunDrill(1.2f);
	TestEqual(TEXT("Drill: a frozen visit counts"), DrillMonster->GetVisit(), 2);
	TestTrue(TEXT("Drill: all visits made"), DrillShip->IsMonsterGone());
	RunDrill(Balance.RehearsalDawnSeconds + 0.2f);
	TestTrue(TEXT("Drill: the night ends at dawn"), DrillDirector->GetEndReason() == EWatchEnd::Done);

	// 10. Стоящая мышь не шумит никогда. Пока он подходит, круг тишины идёт за курсором; слушает — круг стоит вокруг
	// курсора, даже если тот лежит у края кадра (на приборах внизу), и не уплывает от него.
	FWatchData Still = Night;
	Still.Monster.Visits = 1;
	Still.Monster.ListenSeconds = 3.5f;  // воздуха — 4 секунды
	UShipState* StillShip = NewObject<UShipState>();
	UMonsterSystem* StillMonster = NewObject<UMonsterSystem>();
	StillMonster->Setup(StillShip, Balance, { Still });
	const auto RunStill = [StillMonster, Step](float Seconds)
	{
		for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / Step); ++Index)
		{
			StillMonster->Advance(Step);
		}
	};
	StillShip->StartWatch(50, { EConsumer::Light }, {}, 0);
	StillMonster->SetCursor(Middle);
	RunStill(2.1f);
	const FVector2f Low(1150, 680);
	StillMonster->SetCursor(Low);
	RunStill(0.1f);
	StillMonster->GetCalm(Center, Radius);
	TestTrue(TEXT("While it approaches the calm circle follows the cursor"), Center.Equals(Low, 1.f));
	RunStill(1);
	TestTrue(TEXT("Still mouse: it listens"), StillMonster->GetState() == EMonsterState::Listen);
	StillMonster->SetHoldingBreath(true);
	RunStill(3.1f);
	TestTrue(TEXT("The calm circle stays around a still cursor"), StillMonster->GetCalm(Center, Radius) && Center.Equals(Low, 1.f));
	TestFalse(TEXT("A still mouse is never restless"), StillMonster->IsRestless());
	TestEqual(TEXT("A still mouse makes no noise"), StillMonster->GetNoise(), 0.f, Tolerance);

	// 11. Дверь: приход к двери — с кормы, рывки по секундам DoorStrikes, каждый — скилл-чек (задача 42): звон, через
	// DoorCheckLeadSeconds кольцо, стрелка за DoorCheckSeconds проходит круг. Great — засов до упора, Good — удержал,
	// раньше зоны или не нажал — промах: лязг, засов на деление; DoorFails промахов без Great — дверь открыта.
	TestTrue(TEXT("Check: the start of the white zone is Great"), JudgeCheck(200, 200, 60, 15) == ECheckResult::Great && JudgeCheck(214.9f, 200, 60, 15) == ECheckResult::Great);
	TestTrue(TEXT("Check: the rest of the white zone is Good"), JudgeCheck(215, 200, 60, 15) == ECheckResult::Good && JudgeCheck(259.9f, 200, 60, 15) == ECheckResult::Good);
	TestTrue(TEXT("Check: before or after the zone is a miss"), JudgeCheck(199.9f, 200, 60, 15) == ECheckResult::Miss && JudgeCheck(260, 200, 60, 15) == ECheckResult::Miss);
	FWatchData DoorNight = Night;
	DoorNight.Monster.Visits = 1;
	DoorNight.Monster.DoorVisit = 0;
	DoorNight.Monster.DoorStrikes = { 1, 2, 2 };
	DoorNight.Monster.DoorCheckSeconds = 1;
	DoorNight.Monster.DoorGoodDegrees = 60;
	DoorNight.Monster.DoorGreatDegrees = 15;
	DoorNight.Monster.DoorFails = 3;
	TestEqual(TEXT("Door: it bangs until the last ring is over, and a little after"), UMonsterSystem::GetDoorListenSeconds(Balance, DoorNight.Monster), 7.f, Tolerance);
	UShipState* DoorShip = NewObject<UShipState>();
	UMonsterSystem* Door = NewObject<UMonsterSystem>();
	Door->Setup(DoorShip, Balance, { DoorNight });
	const float Fine = 0.01f;  // у кольца время мельче: стрелка проходит 3,6° за шаг
	const auto RunDoor = [Door, Fine](float Seconds)
	{
		for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / Fine); ++Index)
		{
			Door->Advance(Fine);
		}
	};
	// Ждёт кольца и ведёт время, пока стрелка не пройдёт Into градусов по белой зоне (меньше нуля — до неё), и щёлкает.
	const auto PressAt = [Door, Fine](float Into)
	{
		FDoorCheck Check;
		for (int32 Index = 0; Index < 1000 && (!Door->IsCheckOpen() || (Door->GetCheck(Check) && Check.Needle < FMath::Max(Check.ZoneFrom + Into, 0.f))); ++Index)
		{
			Door->Advance(Fine);
		}
		return Door->PressCheck();
	};
	const auto Result = [Door]()
	{
		FDoorCheck Check;
		return Door->GetCheck(Check) ? Check.Result : ECheckResult::None;
	};
	DoorShip->StartWatch(50, { EConsumer::Light }, {}, 0);
	Door->SetCursor(Middle);
	RunDoor(2.1f);
	TestTrue(TEXT("Door: the visit is at the door"), Door->GetVisitKind() == EMonsterVisit::Door && Door->GetState() == EMonsterState::Approach);
	TestTrue(TEXT("Door: it comes from the stern, outside"), FMath::IsNearlyEqual(Door->GetYaw(), 180.f) && !Door->IsInside());
	FVector2f Unused;
	TestFalse(TEXT("Door: no calm circle at the door"), Door->GetCalm(Unused, Radius));
	RunDoor(1);
	FDoorCheck Ring;
	TestTrue(TEXT("Door: it bangs"), Door->IsBanging());
	TestFalse(TEXT("Door: before the first warning a click is an ordinary click"), Door->PressCheck() || Door->GetCheck(Ring));
	RunDoor(1);
	TestTrue(TEXT("Door: the warning sounds"), Door->IsCheckOpen() && Door->GetCheck(Ring) && Ring.Needle < 0);
	TestTrue(TEXT("Door: a click during the warning is taken and does nothing"), Door->PressCheck() && Door->IsCheckOpen() && Door->GetStrikeCount() == 0);
	for (int32 Index = 0; Index < 100 && Door->GetCheck(Ring) && Ring.Needle < 0; ++Index)
	{
		Door->Advance(Fine);
	}
	TestTrue(TEXT("Door: then, after the warning, the ring: the needle from 12 o'clock clockwise"), Door->GetCheck(Ring) && Ring.Needle >= 0 && Ring.Needle < 10 && Ring.Since >= 0.5f);
	TestTrue(TEXT("Door: the white zone lies between 4 and 11 o'clock"), Ring.ZoneFrom >= 120 && Ring.ZoneFrom + Ring.GoodDegrees <= 330 && Ring.GreatDegrees == 15);
	Door->SetHoldingBreath(false);
	Door->SetCursor(Far);
	Door->SetGaze(true);
	TestTrue(TEXT("Door: a click at the start of the zone"), PressAt(5));
	TestTrue(TEXT("Door: is Great, a pull of the door"), Result() == ECheckResult::Great && Door->GetGreatCount() == 1 && Door->GetStrikeCount() == 1);
	TestEqual(TEXT("Door: Great keeps the bolt home"), Door->GetBoltShare(), 0.f, Tolerance);
	TestFalse(TEXT("Door: one press per ring"), Door->IsCheckOpen());
	TestEqual(TEXT("Door: behind the door it hears no breath, gaze or mouse"), Door->GetNoise(), 0.f, Tolerance);
	TestTrue(TEXT("Door: a click before the zone"), PressAt(-60));
	TestTrue(TEXT("Door: is a miss"), Result() == ECheckResult::Miss && Door->GetMissCount() == 1);
	TestEqual(TEXT("Door: the bolt slides out a notch"), Door->GetBoltShare(), 1.f / 3, Tolerance);
	TestEqual(TEXT("Door: and the clang is heard"), Door->GetNoise(), 0.2f, Tolerance);
	TestTrue(TEXT("Door: the needle stays where it was pressed"), Door->GetCheck(Ring) && Ring.Needle < Ring.ZoneFrom);
	for (int32 Index = 0; Index < 1000 && Door->GetStrikeCount() < 3; ++Index)
	{
		Door->Advance(Fine);
	}
	TestTrue(TEXT("Door: a needle that went round without a click"), Door->GetCheck(Ring) && Ring.Needle >= 360);
	TestTrue(TEXT("Door: is a miss too"), Result() == ECheckResult::Miss && Door->GetMissCount() == 2 && Door->GetStrikeCount() == 3);
	TestEqual(TEXT("Door: the bolt out two notches"), Door->GetBoltShare(), 2.f / 3, Tolerance);
	Door->OnClick();
	TestEqual(TEXT("Door: he hears clicks on the instruments"), Door->GetNoise(), 0.7f, Tolerance);
	TestFalse(TEXT("Door: two misses of three hold"), DoorShip->IsCaught());
	RunDoor(0.6f);
	TestTrue(TEXT("Door: after the last ring he leaves"), Door->GetState() == EMonsterState::Leave);
	RunDoor(0.4f);
	TestEqual(TEXT("Door: then the bolt is pushed home"), Door->GetBoltShare(), 0.f, Tolerance);

	// Good держит засов там, где он есть; Great возвращает всё, что вырвали промахи; три промаха подряд — дверь открыта.
	DoorShip->StartWatch(50, { EConsumer::Light }, {}, 0);
	RunDoor(3.5f);
	TestTrue(TEXT("Door: a click well inside the zone"), PressAt(-60) && PressAt(30));
	TestTrue(TEXT("Door: is Good"), Result() == ECheckResult::Good && Door->GetGreatCount() == 0);
	TestEqual(TEXT("Door: Good holds the bolt where it is"), Door->GetBoltShare(), 1.f / 3, Tolerance);
	TestTrue(TEXT("Door: Great after a miss"), PressAt(1) && Result() == ECheckResult::Great);
	RunDoor(0.2f);
	TestEqual(TEXT("Door: pushes the bolt home"), Door->GetBoltShare(), 0.f, Tolerance);

	DoorShip->StartWatch(50, { EConsumer::Light }, {}, 0);
	RunDoor(9.8f);
	TestTrue(TEXT("Door: three rings without a click give way"), DoorShip->GetCatch() == ECatch::Door && Door->GetMissCount() == 3);
	TestEqual(TEXT("Door: the bolt is all the way out"), Door->GetBoltShare(), 1.f, Tolerance);

	// 12. Рука: в кабине, тянется к лицу и ведёт за головой медленнее неё. Голова стоит — рука находит лицо;
	// голову отвели вовремя и медленно — рука шарит мимо; резкое движение головы он слышит.
	FWatchData HandNight = Night;
	HandNight.Monster.Visits = 1;
	HandNight.Monster.HandVisit = 0;
	HandNight.Monster.ListenSeconds = 4;
	UShipState* HandShip = NewObject<UShipState>();
	UMonsterSystem* Hand = NewObject<UMonsterSystem>();
	Hand->Setup(HandShip, Balance, { HandNight });
	const auto RunHand = [Hand, Step](float Seconds)
	{
		for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / Step); ++Index)
		{
			Hand->Advance(Step);
		}
	};
	HandShip->StartWatch(50, { EConsumer::Light }, {}, 0);
	Hand->SetCursor(Middle);
	RunHand(3.1f);
	Hand->SetHoldingBreath(true);
	TestTrue(TEXT("Hand: it reaches"), Hand->IsReaching() && Hand->GetVisitKind() == EMonsterVisit::Hand);
	TestFalse(TEXT("Hand: no calm circle while it reaches"), Hand->GetCalm(Unused, Radius));
	RunHand(2.1f);
	TestTrue(TEXT("Hand: a head that stays still is found"), HandShip->GetCatch() == ECatch::Hand);

	HandShip->StartWatch(50, { EConsumer::Light }, {}, 0);
	Hand->SetHoldingBreath(false);
	Hand->SetCursor(Middle);
	RunHand(3.1f);
	Hand->SetHoldingBreath(true);
	TestEqual(TEXT("Hand: the reach starts at the body"), Hand->GetReach(), 0.f, Tolerance);
	RunHand(0.6f);
	for (int32 Index = 0; Index < 20; ++Index)  // 2 секунды: голова уходит вправо на 20 см в секунду, до 28 см
	{
		Hand->SetCursor(Middle + FVector2f(FMath::Min(2.f * (Index + 1), 28.f) * PointsPerCm, 0));
		Hand->Advance(Step);
	}
	TestFalse(TEXT("Hand: a head moved away in time and slowly is not found"), HandShip->IsCaught());
	TestEqual(TEXT("Hand: a slow head is silent"), Hand->GetNoise(), 0.f, Tolerance);
	TestTrue(TEXT("Hand: the hand follows the head, slower than it"), Hand->GetAim().X > 5.f && Hand->GetAim().X < Hand->GetHead().X - 10.f);
	TestEqual(TEXT("Hand: the hand is at the face"), Hand->GetReach(), 1.f, Tolerance);
	Hand->SetCursor(Middle - FVector2f(28 * PointsPerCm, 0));
	Hand->Advance(Step);
	TestTrue(TEXT("Hand: a jerk of the head is heard"), Hand->IsRestless() && Hand->GetNoise() > 0.05f);
	RunHand(1.4f);
	TestTrue(TEXT("Hand: then it leaves"), Hand->GetState() == EMonsterState::Leave);
	TestEqual(TEXT("Hand: the hand is taken back"), Hand->GetReach(), 0.f, Tolerance);
	return true;
}

#endif
