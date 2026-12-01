#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Tests/WatchTestRig.h"
#include "UI/WatchSummary.h"
#include "Unmoored.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	// Новичок в ночи без часов (учение): ловит сигнал руками, медленнее автопилота, а пока монстр рядом, делает своё.
	struct FNewbie
	{
		const TCHAR* Name = TEXT("");
		float StartsAt = 0;   // с какой секунды он берётся за приёмник; меньше нуля — не берётся вовсе
		bool bNoisy = true;   // пока монстр рядом: приёмник шипит, мышь гуляет за кругом тишины, смотрит на него, дышит
	};

	const float HandDivisionsPerSecond = 10;  // ручку рукой — десять делений в секунду
	const float QuickNightSeconds = 300;      // принял сигнал сразу — ночь кончается за пять минут (с таймером до рассвета), даже если шумел

	void NewbieStep(FWatchTestRig& Rig, const FNewbie& Newbie, int32 Frame)
	{
		UMonsterSystem* Monster = Rig.Monster;
		if (Monster->IsPresent())
		{
			Monster->SetCursor(Newbie.bNoisy ? FVector2f(200.f + 300.f * (Frame % 2), 600.f) : Monster->GetCursor());
			Monster->SetGaze(Newbie.bNoisy);
			Monster->SetHoldingBreath(!Newbie.bNoisy && Monster->GetState() == EMonsterState::Listen);
			if (!Newbie.bNoisy)
			{
				Rig.Power->SetPowered(EConsumer::Radio, false);
			}
			return;
		}
		Monster->SetGaze(false);
		Monster->SetHoldingBreath(false);
		if (Newbie.StartsAt < 0 || Rig.Elapsed < Newbie.StartsAt || Rig.Director->GetPhase() != EWatchPhase::Work || Rig.Director->GetDone(ETask::Signal) > 0)
		{
			return;
		}
		Rig.Power->SetPowered(EConsumer::Radio, true);
		const TArray<FString>& OnAir = Rig.Director->GetWatch().SignalsOnAir;
		const FSignalData* Signal = Rig.Signals.FindByPredicate([&OnAir](const FSignalData& Each) { return OnAir.Contains(Each.Id); });
		URadioSystem* Radio = Rig.Radio;
		const float Step = HandDivisionsPerSecond * FWatchTestRig::StepSeconds;
		const bool bFar = FMath::Abs(Signal->Frequency - Radio->GetKnobPosition()) > Rig.HearRange || Radio->GetClarity() <= 0;
		Radio->MoveKnob(FMath::Clamp(bFar ? Signal->Frequency - Radio->GetKnobPosition() : -Radio->GetSignalOffset(), -Step, Step));
		Radio->TurnKnob(ERadioKnob::Amplitude, FMath::Clamp(-Radio->GetSignalOffset(ERadioKnob::Amplitude), -Step, Step));
	}

	struct FNightRun
	{
		float SignalAt = -1;    // когда сигнал принят; меньше нуля — так и не принят
		float GoneAt = -1;      // когда монстр сделал все приходы
		float EndedAt = -1;     // когда ночь кончилась; меньше нуля — не кончилась за полчаса
		int32 Arrivals = 0;
		int32 LateArrivals = 0; // пришёл после того, как сделал все приходы
		int32 VisitsMade = 0;   // приходов засчитано (повторы учения — не новые приходы)
		FString EndText;
	};

	FNightRun PlayNight(const UGameData& Data, int32 WatchIndex, const FNewbie& Newbie)
	{
		FWatchTestRig Rig(Data.GetBalance(), Data.GetWatches(), Data.GetSignals(), WatchIndex);
		Rig.Radio->SetKnobPosition(ERadioKnob::Wave, 23.7f);       // ручки — как у игрока после дня 1 (рейс из сохранения 28.11)
		Rig.Radio->SetKnobPosition(ERadioKnob::Amplitude, 59.1f);
		FNightRun Run;
		EMonsterState Was = EMonsterState::Away;
		for (int32 Frame = 0; Frame < 18000 && Rig.Director->GetPhase() != EWatchPhase::Summary; ++Frame)
		{
			NewbieStep(Rig, Newbie, Frame);
			Rig.Step();
			const bool bArrived = Rig.Monster->GetState() == EMonsterState::Approach && Was != EMonsterState::Approach;
			Was = Rig.Monster->GetState();
			Run.Arrivals += bArrived ? 1 : 0;
			Run.LateArrivals += (bArrived && Run.GoneAt >= 0) ? 1 : 0;
			Run.SignalAt = (Run.SignalAt < 0 && Rig.Director->GetDone(ETask::Signal) > 0) ? Rig.Elapsed : Run.SignalAt;
			Run.GoneAt = (Run.GoneAt < 0 && Rig.Ship->IsMonsterGone()) ? Rig.Elapsed : Run.GoneAt;
		}
		if (Rig.Director->GetPhase() == EWatchPhase::Summary)
		{
			Run.EndedAt = Rig.Elapsed;
			Run.EndText = GetWatchEndText(*Rig.Ship, *Rig.Director, Data.GetLabels());
		}
		Run.VisitsMade = Rig.Monster->GetVisit();
		UE_LOG(LogUnmoored, Display, TEXT("Untimed: %s, %s: signal at %.0f s, %d arrivals, gone at %.0f s, ended at %.0f s"),
			*Data.GetWatches()[WatchIndex].Title, Newbie.Name, Run.SignalAt, Run.Arrivals, Run.GoneAt, Run.EndedAt);
		return Run;
	}
}

// Вахты без часов (учение: день 1 и ночь 1) обязаны кончаться (задача 23, 28.11.2026). У пользователя ночь 1 «длилась
// бесконечно, монстр приходил и уходил снова и снова»: ночь ждала и сигнала, и всех приходов, а часов, которые её
// закончили бы, у учения нет. Кто так и не принял сигнал, сидел в пустой ночи вечно; кто принял сразу, но шумел, ждал
// шесть приходов — семь минут. Тест играет новичков на настоящих JSON: шумного и тихого, берущегося за приёмник сразу,
// поздно и никогда. Ещё: щиток, выбитый в день 1 (почти каждый новичок разряжает батарею), ночь 1 не держит.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUntimedWatchTest, "Unmoored.Watch.Untimed", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FUntimedWatchTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const FBalanceData& Balance = Data->GetBalance();
	const TArray<FWatchData>& Watches = Data->GetWatches();

	// 1. Каждая ночь без часов кончается у любого новичка, а после последнего прихода монстр больше не приходит.
	const FNewbie Newbies[] = {
		{ TEXT("noisy, tunes at once"), 0, true },
		{ TEXT("quiet, tunes at once"), 0, false },
		{ TEXT("noisy, tunes after 2 min"), 120, true },
		{ TEXT("noisy, tunes after 5 min"), 300, true },
		{ TEXT("noisy, never tunes"), -1, true },
		{ TEXT("quiet, never tunes"), -1, false },
	};
	int32 UntimedNights = 0;
	for (int32 WatchIndex = 0; WatchIndex < Watches.Num(); ++WatchIndex)
	{
		const FWatchData& Watch = Watches[WatchIndex];
		if (!Watch.Night || Watch.DurationSeconds > 0)
		{
			continue;
		}
		++UntimedNights;
		const float PlannedVisits = Watch.Monster.Visits + Balance.RehearsalRepeats;
		const float LongestVisit = Balance.DreadSeconds + Watch.Monster.WarnSeconds + Watch.Monster.ListenSeconds + Balance.MonsterLeaveSeconds;
		const float LatestGone = Watch.Monster.FirstVisitSeconds + PlannedVisits * LongestVisit + (PlannedVisits - 1) * Watch.Monster.GapSeconds;
		for (const FNewbie& Newbie : Newbies)
		{
			const FNightRun Run = PlayNight(*Data, WatchIndex, Newbie);
			const FString What = Watch.Title + TEXT(", ") + Newbie.Name;
			TestTrue(What + TEXT(": the night ends"), Run.EndedAt >= 0);
			TestEqual(What + TEXT(": after his last visit he does not come back"), Run.LateArrivals, 0);
			TestTrue(What + TEXT(": he comes no more than planned (visits and drill repeats)"), Run.Arrivals <= PlannedVisits);
			if (Run.SignalAt >= 0)
			{
				// Задача 38: сигнал принят — финал ночи, таймер до рассвета NightFinalSeconds; приход, что шёл в миг нуля, доигрывается.
				TestTrue(What + TEXT(": the task done — the night lasts its dawn timer"), Run.EndedAt >= Run.SignalAt + Balance.NightFinalSeconds - 1
					&& Run.EndedAt <= Run.SignalAt + Balance.NightFinalSeconds + LongestVisit + 1);
				TestEqual(What + TEXT(": the task done — the summary says so"), Run.EndText, Data->GetLabels().EndDone);
				if (!Newbie.bNoisy)
				{
					TestEqual(What + TEXT(": all his visits come before dawn"), Run.VisitsMade, Watch.Monster.Visits);
				}
			}
			else
			{
				TestTrue(What + TEXT(": dawn waits for the task no longer than RehearsalDawnSeconds after his last visit"),
					Run.EndedAt >= 0 && Run.EndedAt <= Run.GoneAt + Balance.RehearsalDawnSeconds + 1);
				TestTrue(What + TEXT(": the night is over within the planned visits and the dawn wait"), Run.EndedAt >= 0 && Run.EndedAt <= LatestGone + Balance.RehearsalDawnSeconds + 1);
				TestEqual(What + TEXT(": dawn without the task — the summary says the signal was never received"), Run.EndText, Data->GetLabels().EndDawn);
			}
			if (Newbie.StartsAt == 0)
			{
				// Принял сигнал сразу: оставшиеся приходы учения идут в таймере до рассвета — ночь не тянется семь минут.
				TestTrue(What + TEXT(": the task done at once — the night ends within five minutes, even for a noisy player"), Run.EndedAt >= 0 && Run.EndedAt <= QuickNightSeconds);
			}
		}
	}
	TestTrue(TEXT("watches.json has a night without a clock (the drill)"), UntimedNights > 0);

	// 2. Щиток, выбитый в день 1, не переходит в ночь 1. Новичок не выключает ничего — день всё равно проходится; день
	// кончился на пустой батарее с выбитым щитком — ночью приёмник включается сразу, и её сигнал можно поймать.
	FWatchTestRig Day(Balance, Watches, Data->GetSignals(), 0);
	int32 Trips = 0;
	bool bWasTripped = false;
	for (int32 Frame = 0; Frame < 60000 && Day.Director->GetPhase() != EWatchPhase::Summary; ++Frame)
	{
		PilotStep(*Day.Ship, *Day.Radio, *Day.Power, *Day.Repair, *Day.Monster, *Day.Director, *Day.Upgrades, Day.Signals, Day.HearRange, FWatchTestRig::StepSeconds);
		for (int32 Index = 0; Index < ConsumerCount; ++Index)
		{
			Day.Power->SetPowered(EConsumer(Index), true);  // новичок держит запитанным всё, что включил
		}
		Day.Step();
		Trips += (Day.Power->IsBreakerTripped() && !bWasTripped) ? 1 : 0;
		bWasTripped = Day.Power->IsBreakerTripped();
	}
	UE_LOG(LogUnmoored, Display, TEXT("Untimed: day 1 with nothing switched off: %d breaker trips, done in %.0f s"), Trips, Day.Elapsed);
	TestTrue(TEXT("Day 1: a player who switches nothing off gets through the day"), Day.Director->GetEndReason() == EWatchEnd::Done);
	Day.Ship->SpendCharge(EConsumer::Light, Balance.ChargeMax);  // день кончился на пустой батарее: щиток выбит, когда начинается ночь
	Day.Power->Advance(0);  // шаг без времени: генератор не успевает ничего дать, щиток видит нуль
	TestTrue(TEXT("Day 1 ends with the breaker tripped"), Day.Power->IsBreakerTripped());
	Day.Director->StartNextWatch();
	Day.Step();
	TestEqual(TEXT("Night 1 starts with its own charge"), Day.Ship->GetCharge(), Watches[1].ChargeStart, 1.f);
	TestFalse(TEXT("Night 1: the breaker is reset"), Day.Power->IsBreakerTripped());
	Day.Power->SetPowered(EConsumer::Radio, true);
	TestTrue(TEXT("Night 1: the receiver switches on"), Day.Ship->IsWorking(EConsumer::Radio));
	const bool bReceived = Day.PlayUntil([&Day]() { return Day.Director->GetDone(ETask::Signal) > 0; });
	TestTrue(TEXT("Night 1: its signal can be received"), bReceived);
	return true;
}

#endif
