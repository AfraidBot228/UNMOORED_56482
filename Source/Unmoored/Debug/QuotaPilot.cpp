#include "Debug/QuotaPilot.h"

#if !UE_BUILD_SHIPPING

#include "Data/GameData.h"
#include "Monster/MonsterSystem.h"
#include "Power/PowerSystem.h"
#include "Radio/RadioSystem.h"
#include "Repair/RepairSystem.h"
#include "Ship/ShipState.h"
#include "Upgrades/UpgradeSystem.h"
#include "Watch/WatchDirector.h"

namespace
{
	// Мини-игры приходов: у двери автопилот щёлкает, когда стрелка в зоне (что выбить — DoorAim); голову
	// отводит от руки с HeadStartSeconds слушания со скоростью HeadSpeedCm (медленнее, чем HeadQuietCmPerSecond)
	// до HeadAwayCm — к тому времени, как рука дотянется, он дальше от неё, чем HandTouchCm.
	ECheckResult DoorAim = ECheckResult::Great;
	const float HeadStartSeconds = 3.4f;
	const float HeadSpeedCm = 20.f;
	const float HeadAwayCm = 32.f;
	const float HeadCmPerPoint = 34.f / 220.f;  // HeadLeanCm (balance.json) на HeadLeanPoints (Monster/MonsterSystem.cpp)

	// Монстр рядом: в обычный приход мышь стоит (круг тишины встаёт вокруг курсора); ломится в дверь — щелчок, когда стрелка
	// в зоне: Great — первый шаг стрелки в белой зоне (шаг больше малой зоны — выйдет Good), Good — в белой после малой,
	// Miss — сразу, раньше зоны, None — не нажимать; тянет руку — голова в сторону, медленно.
	void PlayMonsterGame(UMonsterSystem& Monster)
	{
		FDoorCheck Check;
		if (Monster.IsCheckOpen() && Monster.GetCheck(Check) && Check.Needle >= 0)
		{
			const float Into = Check.Needle - Check.ZoneFrom;
			const bool bPress = (DoorAim == ECheckResult::Great && Into >= 0) || (DoorAim == ECheckResult::Good && Into >= Check.GreatDegrees)
				|| (DoorAim == ECheckResult::Miss && Into < 0);
			if (bPress)
			{
				Monster.PressCheck();
			}
		}
		if (Monster.IsReaching())
		{
			const float Away = FMath::Clamp((Monster.GetStateSeconds() - HeadStartSeconds) * HeadSpeedCm, 0.f, HeadAwayCm);
			Monster.SetCursor(Monster.GetCursor() + FVector2f((Away - Monster.GetHead().X) / HeadCmPerPoint, 0));
		}
	}

	bool HasText(const UShipState& Ship, const FString& SignalId)
	{
		return Ship.GetMessages().ContainsByPredicate([&SignalId](const FReceivedMessage& Message) { return Message.SignalId == SignalId && !Message.Text.IsEmpty(); });
	}

	// Запитан только свет и Needed; остальные потребители обесточены. Ничего не нужно — Needed равен Light.
	void PowerOnly(UPowerSystem& Power, EConsumer Needed)
	{
		for (int32 Index = 0; Index < ConsumerCount; ++Index)
		{
			const EConsumer Consumer = EConsumer(Index);
			Power.SetPowered(Consumer, Consumer == EConsumer::Light || Consumer == Needed);
		}
	}

	// Ручки: длина волны издалека — сразу на сигнал, вблизи — следом за его дрейфом; амплитуда — к цели сигнала, у каждого
	// своя (ручка идёт не быстрее своего предела, как у человека). Текст, который уже слышан, приёмник сам
	// принимает заново до пеленга.
	EStation Tune(URadioSystem& Radio, UPowerSystem& Power, const FSignalData& Signal, float HearRange)
	{
		PowerOnly(Power, EConsumer::Radio);
		const float ToFrequency = Signal.Frequency - Radio.GetKnobPosition();
		const bool bFar = FMath::Abs(ToFrequency) > HearRange || Radio.GetClarity() <= 0;
		Radio.MoveKnob(bFar ? ToFrequency : -Radio.GetSignalOffset());
		Radio.TurnKnob(ERadioKnob::Amplitude, -Radio.GetSignalOffset(ERadioKnob::Amplitude));
		return EStation::Radio;
	}
}

void SetPilotDoorAim(ECheckResult Aim)
{
	DoorAim = Aim;
}

EStation PilotStep(UShipState& Ship, URadioSystem& Radio, UPowerSystem& Power, URepairSystem& Repair, UMonsterSystem& Monster,
	UWatchDirector& Director, UUpgradeSystem& Upgrades, const TArray<FSignalData>& Signals, float HearRange, float DeltaSeconds)
{
	// Поднятая деталь работает, только когда установлена: автопилот ставит её сразу.
	for (const FFind& Find : Ship.GetFinds())
	{
		Upgrades.Install(Find.FindId);
	}

	// 0. Монстр рядом: всё шумное обесточено заранее, пока он подходит; пока слушает — не дышать и не смотреть на него,
	// играть мини-игру прихода. Тянет руку — смотреть на него (взгляд к нему поворачивается сам).
	PlayMonsterGame(Monster);
	if (Monster.IsPresent())
	{
		PowerOnly(Power, EConsumer::Light);
		Monster.SetHoldingBreath(Monster.GetState() == EMonsterState::Listen);
		if (Monster.GetVisitKind() == EMonsterVisit::Hand)
		{
			return Monster.GetYaw() > 135.f || Monster.GetYaw() < -135.f ? EStation::Inventory
				: Monster.GetYaw() > 45.f ? EStation::Finds : (Monster.GetYaw() < -45.f ? EStation::Radio : EStation::Course);
		}
		for (int32 Index = 0; Index < StationCount; ++Index)
		{
			const EStation Away = EStation(Index);
			if (FMath::Abs(FMath::FindDeltaAngleDegrees(GetStationYaw(Away), Monster.GetYaw())) >= 90.f)
			{
				return Away;
			}
		}
	}
	Monster.SetHoldingBreath(false);

	if (Director.GetPhase() != EWatchPhase::Work)
	{
		return EStation::Radio;  // побудка печатается на ленте
	}
	// Кракен держит судно: ключ — только пока хватка ослаблена, иначе двигатель не схватит и ключ на время замкнёт.
	if (Director.IsGripped())
	{
		PowerOnly(Power, Director.IsGripSlack() && !Director.IsStarterLocked() ? EConsumer::Engine : EConsumer::Light);
		return EStation::Course;
	}
	const auto Needs = [&Director](ETask Task) { return Director.GetDone(Task) < Director.GetNeeded(Task); };
	const auto FindSignal = [&Signals](const FString& Id) { return Signals.FindByPredicate([&Id](const FSignalData& Signal) { return Signal.Id == Id; }); };

	// 1. Починка: первый сломанный прибор. Дверца щитка, неисправность без ошибок, рубильник.
	for (int32 Index = 0; Index < ConsumerCount; ++Index)
	{
		const EConsumer Consumer = EConsumer(Index);
		const ERepairStep Step = Repair.GetStep(Consumer);
		if (Step == ERepairStep::Fine)
		{
			continue;
		}
		switch (Step)
		{
		case ERepairStep::Closed: Repair.OpenDoor(Consumer); break;
		case ERepairStep::Fuse:   Repair.PullFuse(Consumer, Repair.GetBadPart(Consumer)); break;
		case ERepairStep::Spare:  Repair.InsertSpare(Consumer); break;
		case ERepairStep::Wire:   Repair.ConnectWire(Consumer, Repair.GetBadPart(Consumer)); break;
		default:                  break;
		}
		Repair.SetHolding(Consumer, Step == ERepairStep::Lever);
		const EStation Stations[ConsumerCount] = { EStation::Inventory, EStation::Radio, EStation::Course, EStation::Finds };  // порядок — как в EConsumer
		return Stations[Index];
	}

	// 2. Подъём: судно у точки с находкой, а квота подъёмов не выполнена, — или канат уже за бортом.
	// Ручка: к находке — по часовой, обратно — против, ровно с той скоростью, быстрее которой барабан не идёт:
	// храповик не проскальзывает и не трещит.
	// На дне и наверху — рычаг захвата.
	if (!Director.IsWinchStowed() || (Director.CanLift() && Needs(ETask::Lift)))
	{
		PowerOnly(Power, EConsumer::Winch);
		if (Director.GetNextStep() == ENextStep::Grab)
		{
			Director.PullWinchLever();
		}
		else
		{
			const bool bDown = Director.GetHook() == EWinchHook::Open && Director.CanLift();
			Director.TurnCrank((bDown ? 1.f : -1.f) * Director.GetCrankLimit() * DeltaSeconds);
		}
		return EStation::Finds;
	}

	// 3. Сигналы по квоте: первый в эфире, текст которого ещё не принят.
	if (Needs(ETask::Signal))
	{
		for (const FString& Id : Director.GetWatch().SignalsOnAir)
		{
			const FSignalData* Signal = FindSignal(Id);
			if (Signal && !HasText(Ship, Id))
			{
				return Tune(Radio, Power, *Signal, HearRange);
			}
		}
	}

	// 4. Курс: к первой точке, где лежит ещё не поднятая находка, а если нужен только курс — к первой, где судна нет.
	if (Needs(ETask::Course) || Needs(ETask::Lift))
	{
		const FRouteData* Target = nullptr;
		for (int32 Index = 0; !Target && Director.GetCourseRoute(Index); ++Index)
		{
			const FRouteData* Route = Director.GetCourseRoute(Index);
			const bool bUseful = !Needs(ETask::Lift) || (!Route->FindText.IsEmpty() && !Director.IsLifted(Route->Id));
			Target = (bUseful && Director.GetHere() != Route->Id) ? Route : nullptr;
		}
		if (Target && !Director.KnowsCourse(*Target))
		{
			// Курс — пеленг сигнала, а он не взят (или его сбил туман).
			return Tune(Radio, Power, *FindSignal(Target->SignalId), HearRange);
		}
		if (Target)
		{
			// Ручку курса — к курсу точки (быстрее предела она не пойдёт), села на него — «Принять». Ключ зажигания:
			// двигатель заведён — судно идёт.
			PowerOnly(Power, EConsumer::Engine);
			const FRouteData* Dial = Director.GetDialRoute();
			if (Dial && Dial->Id == Target->Id)
			{
				Director.AcceptCourse();
			}
			else
			{
				Director.TurnCourseDial(FMath::FindDeltaAngleDegrees(Director.GetDialAim(), float(Director.GetCourseBearing(*Target))));
			}
			return EStation::Course;
		}
	}

	// 5. Квота выполнена: день кончается «Отбоем», ночь — сама.
	PowerOnly(Power, EConsumer::Light);
	Director.Rest();
	return EStation::Course;
}

#endif
