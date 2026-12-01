#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Tests/WatchTestRig.h"
#include "Unmoored.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	// Сколько секунд обычный игрок, впервые за игрой, тратит на одно действие (раздел 6 docs/bridge-redesign.md).
	// Это не автопилот: он ищет сигнал на слух, держит ручки хуже, крутит лебёдку медленнее предела ручки.
	const float LookSeconds = 3;       // повернуться к другому посту
	const float FindSeconds = 15;      // включить приёмник и провести ручкой длины волны по шкале, пока сигнал не услышан
	const float AmplitudeSeconds = 4;  // подогнать ручку амплитуды под сигнал: у каждого сигнала своя (задача 47)
	const float TuneSeconds = 6;       // подвести ручку длины волны к зелёной зоне
	const float DecodeSlowdown = 1.3f;  // цель дрейфует и дважды сдвигается (ShiftAt): ручка изредка выходит из зелёной зоны, расшифровка стоит
	const float CourseSeconds = 11;    // ручка курса до пеленга, «Принять» и ключ зажигания
	const float FogSeconds = 15;       // туман сбил курс: выбрать его снова
	const float CrankTurnSeconds = 1.5f;  // круг ручки лебёдки рукой (ручка позволяет за секунду)
	const float GrabLeverSeconds = 2;
	const float RepairSeconds = 24;    // подойти к щитку, предохранитель или провод, рубильник (держать секунду), камера обратно
	const float RestSeconds = 3;
	const float ResumeSeconds = 2;     // после прихода монстра: вдохнуть, найти курсор
	// Мини-игра по расписанию: хватка — дождаться ослабления на каждый рывок и ошибиться раз в GripMissEvery рывков
	// (ключ замкнут, ждать следующего).
	const float GripMissEvery = 2;
	// Таймер — с запасом над средним временем и над самым долгим выбором находки на каждом уровне сложности
	// (DifficultyTimeScales: лёгкий, средний, тяжёлый); тяжёлый — почти без запаса.
	struct FMargin
	{
		float Day;
		float Night;
		float SlowChoice;
	};
	const FMargin Margins[DifficultyCount] = { { 1.3f, 1.2f, 1.15f }, { 1.3f, 1.2f, 1.15f }, { 1.05f, 1.05f, 1.f } };
	// Задача 45 (решение пользователя 30.11): дела дня у среднего игрока — не дольше 4 минут, ночи — 5 (без финала ночи),
	// часы — 6 и 7 минут на среднем уровне.
	const float DayWorkSeconds = 240;
	const float NightWorkSeconds = 300;
	// Энергия (задача 37, решение пользователя 29.11): работа — двигатель на ходу, лебёдка, расшифровка — видно тратит
	// заряд, простой его быстро возвращает, а средний игрок ждёт заряд не дольше AverageWaitSeconds за вахту.
	// Видно — значит не медленнее VisibleDrainPerSecond: на колбе это сантиметр за полминуты, и стрелки у уровня горят.
	const float VisibleDrainPerSecond = 0.15f;
	const float FastRecoveryPerSecond = 0.6f;  // одним светом: щиток, выбитый по нулю, встаёт быстрее 20 секунд
	const float AverageWaitSeconds = 15;

	struct FHumanEstimate
	{
		float Average = 0;  // по среднему из выборов находки
		float Slowest = 0;  // если выбрать самую долгую находку
	};

	// Сигнал человеком. На часах вахты (bClock) чистой расшифровки нет: пока волны совпали, часы стоят.
	float SignalSeconds(const FSignalData& Signal, bool bClock, float Share = 1)
	{
		return LookSeconds + AmplitudeSeconds + FindSeconds + TuneSeconds + Signal.DecodeSeconds * Share * (DecodeSlowdown - (bClock ? 1.f : 0.f));
	}

	// Вахта человеком: объявление, обязательные сигналы, курс и подъём (по каждому выбору находки), починки,
	// ночью — замирания на приходы, что выпали на работу (они идут и тогда, когда часы стоят), а после квоты — финал ночи
	// (задача 38): таймер до рассвета, в нём остальные приходы; на часах вахты его нет. bClock — время по часам вахты, иначе — настоящее.
	FHumanEstimate EstimateHuman(const FWatchData& Watch, const FBalanceData& Balance, const TArray<FSignalData>& Signals, bool bClock)
	{
		const auto FindSignal = [&Signals](const FString& Id) { return Signals.FindByPredicate([&Id](const FSignalData& Signal) { return Signal.Id == Id; }); };
		const FQuotaData& Quota = Watch.Quota;
		const float Wake = (Watch.WakeSeconds > 0 ? Watch.WakeSeconds : Watch.WakeText.Len() / Balance.WakeCharsPerSecond) + Balance.WakeHoldSeconds;

		float Work = 0;
		float Paused = 0;  // секунды чистой расшифровки обязательных сигналов: на часах их нет
		TArray<FString> Required;
		for (const FString& Id : Watch.SignalsOnAir)
		{
			const FSignalData* Signal = FindSignal(Id);
			if (!Signal->Optional && Required.Num() < Quota.Signals)
			{
				Required.Add(Id);
				Work += SignalSeconds(*Signal, bClock);
				Paused += bClock ? Signal->DecodeSeconds : 0.f;
			}
		}

		// Курс и подъём: на каждый выбор находки (или на каждую точку с путём, если поднимать не нужно) — своё время.
		TArray<float> Choices;
		const float LiftSeconds = LookSeconds + 2 * (Balance.WinchDepth / Balance.CrankMetresPerTurn) * CrankTurnSeconds + 2 * GrabLeverSeconds;
		float NearestPath = 0;
		for (const FRouteData& Route : Watch.Routes)
		{
			if (Route.PathLength > 0 && (NearestPath == 0 || Route.PathLength < NearestPath))
			{
				NearestPath = Route.PathLength;
			}
		}
		for (const FRouteData& Route : Watch.Routes)
		{
			const bool bChoice = Quota.Lifts > 0 ? !Route.FindText.IsEmpty() : (Quota.Courses > 0 && Route.PathLength > 0);
			if (!bChoice)
			{
				continue;
			}
			float Seconds = 0;
			const float Path = Route.PathLength > 0 ? Route.PathLength : (Quota.Courses > 0 ? NearestPath : 0.f);
			if (Path > 0)
			{
				Seconds += LookSeconds + CourseSeconds + Path / Balance.EngineSpeed + (Watch.HasFog ? FogSeconds : 0.f);
			}
			if (!Route.SignalId.IsEmpty())
			{
				// Курс — по пеленгу сигнала: его надо услышать, а после тумана — услышать снова.
				const FSignalData& Signal = *FindSignal(Route.SignalId);
				Seconds += (Required.Contains(Route.SignalId) ? 0.f : SignalSeconds(Signal, bClock, Balance.BearingShare))
					+ (Watch.HasFog ? SignalSeconds(Signal, bClock, Balance.BearingShare) : 0.f);
			}
			Choices.Add(Seconds + (Quota.Lifts > 0 ? LiftSeconds : 0.f));
		}
		float ChoiceAverage = 0;
		float ChoiceSlowest = 0;
		for (const float Seconds : Choices)
		{
			ChoiceAverage += Seconds / Choices.Num();
			ChoiceSlowest = FMath::Max(ChoiceSlowest, Seconds);
		}
		Work += (Watch.Broken.Num() + Watch.Breaks.Num()) * (LookSeconds + RepairSeconds);
		float Squeeze = 0;
		for (const float Seconds : Balance.GripSqueezeSeconds)
		{
			Squeeze += Seconds / Balance.GripSqueezeSeconds.Num();
		}
		const float GripSeconds = LookSeconds + Balance.GripPulls * (1 + 1 / GripMissEvery) * (Squeeze + Balance.GripSlackSeconds);
		Work += Watch.Grips.Num() * GripSeconds;

		if (!Watch.Night)
		{
			return { Wake + Work + ChoiceAverage + RestSeconds, Wake + Work + ChoiceSlowest + RestSeconds };
		}
		const FMonsterData& Monster = Watch.Monster;
		// Приход к двери дольше: он идёт по корме (DoorWarnSeconds) и ломится, пока не кончится кольцо последнего рывка.
		const auto VisitSeconds = [&Monster, &Balance](int32 Index)
		{
			return Index != Monster.DoorVisit ? Monster.WarnSeconds + Monster.ListenSeconds + Balance.MonsterLeaveSeconds
				: Balance.DoorWarnSeconds + UMonsterSystem::GetDoorListenSeconds(Balance, Monster) + Balance.MonsterLeaveSeconds;
		};
		if (Watch.Whale.Enabled)
		{
			float Busy = Wake + Work;
			for (int32 Index = 0; Index < Monster.Visits; ++Index)
			{
				Busy += VisitSeconds(Index) + ResumeSeconds;
			}
			return { Busy + ChoiceAverage, Busy + ChoiceSlowest };  // погоня кончается с квотой, монстра не ждёт
		}
		// Квота в настоящем времени: каждый приход, что выпал на работу, — замереть на него и собраться ResumeSeconds.
		const auto Night = [&](float Choice)
		{
			float Done = Wake + Work + Paused + Choice;
			float At = Monster.FirstVisitSeconds;
			for (int32 Index = 0; Index < Monster.Visits && At < Done; ++Index)
			{
				Done += VisitSeconds(Index) + ResumeSeconds;
				At += VisitSeconds(Index) + Monster.GapSeconds;
			}
			return bClock ? Done - Paused : Done + Balance.NightFinalSeconds;
		};
		return { Night(ChoiceAverage), Night(ChoiceSlowest) };
	}

	// Ожидание заряда (задачи 28 и 37). Вахта человеком — те же действия и секунды, что в EstimateHuman, по очереди: починки,
	// сигналы, курс и путь, подъём; свет горит всё время. Аккуратный включает только то, что нужно действию; забывчивый
	// не выключает приёмник и двигатель (у пристани двигатель на холостом ходу). Заряд кончился — щиток выбит: человек ждёт,
	// пока генератор накопит BreakerResetCharge, и продолжает. Дольше он не ждёт, поэтому это нижняя оценка. Ночью он всё
	// выключает, пока монстр рядом: приходы — в конце, со светом.
	struct FPowerStep
	{
		float Seconds = 0;
		float Draw = 0;  // расход в секунду
	};

	struct FPowerRun
	{
		float Waited = 0;  // секунд ждал, пока встанет щиток
		float Lowest = 0;  // самый низкий заряд за вахту: насколько работа видно опустошает колбу
	};

	FPowerRun RunPower(const TArray<FPowerStep>& Steps, float StartCharge, const FBalanceData& Balance)
	{
		const float Dt = 0.1f;
		float Charge = StartCharge;
		FPowerRun Run{ 0, StartCharge };
		bool bTripped = false;
		for (const FPowerStep& Step : Steps)
		{
			for (float Left = Step.Seconds; Left > 0;)
			{
				Charge = FMath::Max(Charge, FMath::Min(Charge + Balance.GeneratorChargePerSecond * Dt, Balance.ChargeMax));
				if (bTripped)
				{
					Run.Waited += Dt;
					bTripped = Charge < Balance.BreakerResetCharge;
					continue;
				}
				Charge = FMath::Max(Charge - Step.Draw * Dt, 0.f);
				Run.Lowest = FMath::Min(Run.Lowest, Charge);
				Left -= Dt;
				bTripped = Charge <= 0;
			}
		}
		return Run;
	}

	// Ожидание — среднее по выборам находки, самый низкий заряд — самый низкий из них.
	FPowerRun HumanPower(const FWatchData& Watch, const FBalanceData& Balance, const TArray<FSignalData>& Signals, bool bCareless)
	{
		const auto FindSignal = [&Signals](const FString& Id) { return Signals.FindByPredicate([&Id](const FSignalData& Signal) { return Signal.Id == Id; }); };
		const FQuotaData& Quota = Watch.Quota;
		const float Turns = Balance.WinchDepth / Balance.CrankMetresPerTurn;
		// Рукой круг ручки — CrankTurnSeconds, барабан идёт медленнее предела и тратит меньше.
		const float Crank = Balance.WinchChargePerSecond * 360.f / Balance.CrankDegreesPerSecond / CrankTurnSeconds;
		TArray<FString> Required;
		float NearestPath = 0;
		for (const FString& Id : Watch.SignalsOnAir)
		{
			if (!FindSignal(Id)->Optional && Required.Num() < Quota.Signals)
			{
				Required.Add(Id);
			}
		}
		for (const FRouteData& Route : Watch.Routes)
		{
			NearestPath = Route.PathLength > 0 && (NearestPath == 0 || Route.PathLength < NearestPath) ? Route.PathLength : NearestPath;
		}

		FPowerRun Total{ 0, Watch.ChargeStart };
		int32 Choices = 0;
		for (const FRouteData& Choice : Watch.Routes)
		{
			if (!(Quota.Lifts > 0 ? !Choice.FindText.IsEmpty() : (Quota.Courses > 0 && Choice.PathLength > 0)))
			{
				continue;
			}
			TArray<FPowerStep> Steps;
			bool bRadioLeft = false;
			bool bEngineLeft = false;
			// bUnderway — судно идёт: двигатель тянет полный расход, заведённый у пристани — холостой.
			const auto Add = [&](float Seconds, bool bRadio, bool bEngine, float Extra, bool bUnderway = false)
			{
				bRadioLeft |= bCareless && bRadio;
				bEngineLeft |= bCareless && bEngine;
				Steps.Add({ Seconds, Balance.LightChargePerSecond + Extra + (bRadio || bRadioLeft ? Balance.RadioChargePerSecond : 0.f)
					+ (bEngine || bEngineLeft ? (bUnderway ? Balance.EngineChargePerSecond : Balance.EngineIdleChargePerSecond) : 0.f) });
			};
			const auto Listen = [&](const FSignalData& Signal, float Share)
			{
				Add(LookSeconds + AmplitudeSeconds + FindSeconds + TuneSeconds, true, false, 0);
				Add(Signal.DecodeSeconds * Share, true, false, Balance.DecodeChargePerSecond);  // расшифровка тратит, только пока волны совпали
				Add(Signal.DecodeSeconds * Share * (DecodeSlowdown - 1), true, false, 0);
			};
			Add((Watch.WakeSeconds > 0 ? Watch.WakeSeconds : Watch.WakeText.Len() / Balance.WakeCharsPerSecond) + Balance.WakeHoldSeconds, false, false, 0);
			Add((Watch.Broken.Num() + Watch.Breaks.Num()) * (LookSeconds + RepairSeconds), false, false, 0);
			for (const FString& Id : Required)
			{
				Listen(*FindSignal(Id), 1);
			}
			const FSignalData* Bearing = Choice.SignalId.IsEmpty() ? nullptr : FindSignal(Choice.SignalId);
			if (Bearing && !Required.Contains(Choice.SignalId))
			{
				Listen(*Bearing, Balance.BearingShare);
			}
			const float Path = Choice.PathLength > 0 ? Choice.PathLength : (Quota.Courses > 0 ? NearestPath : 0.f);
			if (Path > 0)
			{
				Add(LookSeconds + CourseSeconds, false, false, 0);
				Add(Path / Balance.EngineSpeed, false, true, 0, true);
				if (Watch.HasFog)
				{
					Add(FogSeconds, false, true, 0);  // туман сбил курс: судно стоит, двигатель на холостом
					if (Bearing)
					{
						Listen(*Bearing, Balance.BearingShare);
					}
				}
			}
			if (Quota.Lifts > 0)
			{
				Add(LookSeconds, false, false, 0);
				Add(2 * Turns * CrankTurnSeconds, false, false, Crank);
				Add(2 * GrabLeverSeconds, false, false, 0);
			}
			Add(RestSeconds, false, false, 0);
			Steps.Add({ Watch.Monster.Visits * (Watch.Monster.WarnSeconds + Watch.Monster.ListenSeconds + Balance.MonsterLeaveSeconds + ResumeSeconds),
				Balance.LightChargePerSecond });
			const FPowerRun Run = RunPower(Steps, Watch.ChargeStart, Balance);
			Total.Waited += Run.Waited;
			Total.Lowest = FMath::Min(Total.Lowest, Run.Lowest);
			++Choices;
		}
		Total.Waited /= FMath::Max(Choices, 1);
		return Total;
	}
}

// Проверка баланса на настоящих числах из Content/Data/*.json. Если тест упал — править числа в JSON, а не тест.
// Для каждой вахты: автопилот, который не ищет сигнал на слух и не ошибается, выполняет квоту до конца времени,
// а таймер на каждом уровне сложности с запасом покрывает время обычного игрока по часам вахты (EstimateHuman: пока идёт
// приём, часы стоят); дела вахты у него — не дольше 4 минут днём и 5 ночью (задача 45). Ночь длиннее дня перед ней.
// Для игры целиком (настоящее время): день человеком в среднем 2–4 минуты, ночь — 4–6:
// квота и три минуты до рассвета (задача 38: после квоты ночь своих приходов не ждёт), а даже самым прямым путём
// все вахты не быстрее десяти минут (правило олимпиады). Энергия (задача 37): работа видно тратит заряд, простой быстро
// его возвращает, аккуратный игрок и автопилот заряд не ждут, забывчивый — не дольше AverageWaitSeconds за вахту.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBalanceTest, "Unmoored.Balance.Watches", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBalanceTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const FBalanceData& Balance = Data->GetBalance();
	const TArray<FWatchData>& Watches = Data->GetWatches();
	const TArray<FSignalData>& Signals = Data->GetSignals();

	float FastestGameSeconds = 0;
	float HumanDaySeconds = 0;
	float HumanNightSeconds = 0;
	int32 Days = 0;
	for (int32 WatchIndex = 0; WatchIndex < Watches.Num(); ++WatchIndex)
	{
		const FWatchData& Watch = Watches[WatchIndex];
		FWatchTestRig Rig(Balance, Watches, Signals, WatchIndex);
		float PilotWait = 0;  // щиток выбит по нулю заряда: автопилоту нечего делать, кроме как ждать
		float PilotLowest = Rig.Ship->GetCharge();
		Rig.PlayUntil([&Rig, &PilotWait, &PilotLowest]()
		{
			const bool bWork = Rig.Director->GetPhase() == EWatchPhase::Work;
			PilotWait += Rig.Power->IsBreakerTripped() && bWork ? FWatchTestRig::StepSeconds : 0.f;
			PilotLowest = bWork ? FMath::Min(PilotLowest, Rig.Ship->GetCharge()) : PilotLowest;
			return Rig.Director->GetPhase() == EWatchPhase::Summary;
		});
		TestTrue(Watch.Title + TEXT(": the quota can be done in time"), Rig.Director->GetEndReason() == EWatchEnd::Done);
		const FHumanEstimate Human = EstimateHuman(Watch, Balance, Signals, false);
		const FHumanEstimate Clock = EstimateHuman(Watch, Balance, Signals, true);
		const FPowerRun Careful = HumanPower(Watch, Balance, Signals, false);
		const FPowerRun Careless = HumanPower(Watch, Balance, Signals, true);
		UE_LOG(LogUnmoored, Display, TEXT("Balance: %s: waiting for charge: autopilot %.0f s, careful player %.0f s, careless player %.0f s; lowest charge: autopilot %.0f, careful %.0f, careless %.0f"),
			*Watch.Title, PilotWait, Careful.Waited, Careless.Waited, PilotLowest, Careful.Lowest, Careless.Lowest);
		// Задачи 28 и 37: кто выключает лишнее, заряд не ждёт совсем; кто не выключает приёмник и двигатель — не дольше
		// AverageWaitSeconds: средний игрок между ними. Автопилот делает всю работу подряд, без передышки, и ручку
		// лебёдки крутит на пределе — ему можно встать на щитке, но не дольше среднего игрока.
		TestTrue(Watch.Title + TEXT(": a careful player never waits for charge"), Careful.Waited <= 0);
		TestTrue(Watch.Title + TEXT(": a careless player waits for charge no longer than the average wait"), Careless.Waited <= AverageWaitSeconds);
		TestTrue(Watch.Title + TEXT(": the autopilot waits for charge no longer than the average wait"), PilotWait <= AverageWaitSeconds);
		UE_LOG(LogUnmoored, Display, TEXT("Balance: %s: human %.0f s (on the clock %.0f, slowest choice %.0f), timers %.0f/%.0f/%.0f s (easy/medium/hard); autopilot %.0f s (on the clock %.0f), charge left %.0f, spent light %.0f, radio %.0f, engine %.0f, winch %.0f"),
			*Watch.Title, Human.Average, Clock.Average, Clock.Slowest, Watch.DurationSeconds * Balance.DifficultyTimeScales[0], Watch.DurationSeconds * Balance.DifficultyTimeScales[1],
			Watch.DurationSeconds * Balance.DifficultyTimeScales[2], Rig.Elapsed, Watch.DurationSeconds - Rig.Director->GetTimeLeft(), Rig.Ship->GetCharge(),
			Rig.Ship->GetSpent(EConsumer::Light), Rig.Ship->GetSpent(EConsumer::Radio), Rig.Ship->GetSpent(EConsumer::Engine), Rig.Ship->GetSpent(EConsumer::Winch));
		FastestGameSeconds += Rig.Elapsed;
		// Вахта-учение без часов (первые день и ночь) временем не кончается: проверять у неё нечего.
		for (int32 Level = 0; Level < DifficultyCount && Watch.DurationSeconds > 0; ++Level)
		{
			const float Timer = Watch.DurationSeconds * Balance.DifficultyTimeScales[Level];
			TestTrue(FString::Printf(TEXT("%s: the timer of difficulty %d leaves an average player some spare time"), *Watch.Title, Level),
				Timer >= FMath::Max(Clock.Average * (Watch.Night ? Margins[Level].Night : Margins[Level].Day), Clock.Slowest * Margins[Level].SlowChoice) - 1);
		}
		// Дела вахты в настоящем времени (ночью — без таймера до рассвета) — не дольше решения пользователя.
		const float Work = Human.Average - (Watch.Night && !Watch.Whale.Enabled ? Balance.NightFinalSeconds : 0.f);
		TestTrue(Watch.Title + TEXT(": an average player does the work in time"), Work <= (Watch.Night ? NightWorkSeconds : DayWorkSeconds));
		(Watch.Night ? HumanNightSeconds : HumanDaySeconds) += Human.Average;
		Days += Watch.Night ? 0 : 1;

		if (Watch.Night && WatchIndex > 0 && Watch.DurationSeconds > 0 && Watches[WatchIndex - 1].DurationSeconds > 0)
		{
			TestTrue(Watch.Title + TEXT(": the night is longer than the day before it"), Watch.DurationSeconds > Watches[WatchIndex - 1].DurationSeconds);
		}
	}

	// Задача 45: день в среднем 2–4 минуты; ночь (задача 38) — квота и три минуты до рассвета, 4–6 минут. Первые две
	// вахты-учения без часов в среднее входят своей короткой квотой.
	const float DayAverage = HumanDaySeconds / FMath::Max(Days, 1);
	const float NightAverage = HumanNightSeconds / FMath::Max(Watches.Num() - Days, 1);
	UE_LOG(LogUnmoored, Display, TEXT("Balance: human day %.0f s, night %.0f s on average, the whole game %.1f min; all watches by the shortest way take %.0f s"),
		DayAverage, NightAverage, (HumanDaySeconds + HumanNightSeconds) / 60, FastestGameSeconds);
	TestTrue(TEXT("An average day takes 2 to 4 minutes"), DayAverage >= 120 && DayAverage <= 240);
	TestTrue(TEXT("An average night takes 4 to 6 minutes"), NightAverage >= 240 && NightAverage <= 360);

	// Правило олимпиады: первое прохождение — не меньше десяти минут, даже у автопилота.
	TestTrue(TEXT("All watches take at least 10 minutes even by the shortest way"), FastestGameSeconds >= 600);

	// «Что запитать» (задачи 28 и 37): всё сразу — свет, приёмник с расшифровкой, двигатель на ходу и барабан лебёдки —
	// разряжает полную батарею быстрее самой короткой вахты с часами (на тяжёлом уровне).
	float ShortestTimer = 0;
	for (const FWatchData& Watch : Watches)
	{
		ShortestTimer = Watch.DurationSeconds > 0 && (ShortestTimer == 0 || Watch.DurationSeconds < ShortestTimer) ? Watch.DurationSeconds : ShortestTimer;
	}
	ShortestTimer *= FMath::Min(Balance.DifficultyTimeScales);
	const float Light = Balance.LightChargePerSecond;
	const float Generator = Balance.GeneratorChargePerSecond;
	const float Everything = Light + Balance.RadioChargePerSecond + Balance.DecodeChargePerSecond + Balance.EngineChargePerSecond + Balance.WinchChargePerSecond;
	const float Drain = Everything - Generator;
	UE_LOG(LogUnmoored, Display, TEXT("Balance: everything at once spends %.3f per second against the generator's %.3f and empties a full battery in %.0f s"),
		Everything, Generator, Drain > 0 ? Balance.ChargeMax / Drain : -1.f);
	TestTrue(TEXT("Everything at once empties a full battery within a watch"), Drain > 0 && Balance.ChargeMax / Drain < ShortestTimer);

	// Задача 37: работа со светом идёт в минус видно, простой — быстро в плюс, а забытые приёмник и двигатель на холостом
	// ходу плюс только уменьшают. Лебёдка — рукой человека, медленнее предела ручки.
	const float Hand = 360.f / Balance.CrankDegreesPerSecond / CrankTurnSeconds;
	const float Decoding = Generator - Light - Balance.RadioChargePerSecond - Balance.DecodeChargePerSecond;
	const float Underway = Generator - Light - Balance.EngineChargePerSecond;
	const float Winding = Generator - Light - Balance.WinchChargePerSecond * Hand;
	const float Idle = Generator - Light;
	const float Forgotten = Idle - Balance.RadioChargePerSecond - Balance.EngineIdleChargePerSecond;
	UE_LOG(LogUnmoored, Display, TEXT("Balance: charge per second with the light: decoding %+.2f, under way %+.2f, winding the winch %+.2f, idle %+.2f, idle with the receiver and the engine left on %+.2f"),
		Decoding, Underway, Winding, Idle, Forgotten);
	TestTrue(TEXT("Decoding visibly drains the battery"), Decoding <= -VisibleDrainPerSecond);
	TestTrue(TEXT("The engine under way visibly drains the battery"), Underway <= -VisibleDrainPerSecond);
	TestTrue(TEXT("Winding the winch visibly drains the battery"), Winding <= -VisibleDrainPerSecond);
	TestTrue(TEXT("Idle, the generator quickly brings the charge back"), Idle >= FastRecoveryPerSecond);
	TestTrue(TEXT("The receiver and the idle engine left on still let the charge grow"), Forgotten > 0);
	return true;
}

#endif
