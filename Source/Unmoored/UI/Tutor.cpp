#include "UI/Tutor.h"

namespace
{
	// Прибор хотя бы одного потребителя на этом шаге починки.
	bool AnyRepair(const FTutorMoment& Moment, ERepairStep Step)
	{
		for (const ERepairStep Repair : Moment.Repair)
		{
			if (Repair == Step)
			{
				return true;
			}
		}
		return false;
	}

	// Чей ток нужен шагу. Двигатель запитывает сам ключ зажигания — у него шаг и есть «включить».
	bool GetStepConsumer(ETutorStep Step, EConsumer& Consumer)
	{
		switch (Step)
		{
		case ETutorStep::RadioPower:
		case ETutorStep::Amplitude:
		case ETutorStep::Wave:
		case ETutorStep::Decode:
		case ETutorStep::Shift:
		case ETutorStep::Signal:  Consumer = EConsumer::Radio; return true;
		case ETutorStep::Ignition: Consumer = EConsumer::Engine; return true;
		case ETutorStep::Crank:
		case ETutorStep::Grab:
		case ETutorStep::Hoist:
		case ETutorStep::Aboard:  Consumer = EConsumer::Winch; return true;
		default:                  return false;
		}
	}
}

ETutorKind GetTutorKind(ETutorStep Step)
{
	switch (Step)
	{
	// Длина волны — снова, как только приём встал (цель ушла дрейфом или сдвигом, а ручку не довели): иначе строка
	// «держи волну на месте» звала бы ждать приёма, который не идёт (задача 14).
	case ETutorStep::Wave:
	case ETutorStep::Install:  // деталь вернули в ящик или нашли следующую — снова «возьми её», «шагни назад», «в гнездо»
	case ETutorStep::Carry:
	case ETutorStep::Plug:
	case ETutorStep::Course:   // ручку свели с курса раньше «Принять» — строка снова о ручке
		return ETutorKind::Again;
	case ETutorStep::Charge:
	case ETutorStep::Night:
	case ETutorStep::Heard:  // учение: почему он не тронул — дочитывается, хотя уходит он за пару секунд
	case ETutorStep::Real:
	case ETutorStep::LowCharge:
	case ETutorStep::Midway:
	case ETutorStep::Chase:
	case ETutorStep::GazeAlways:
	case ETutorStep::Note:
	case ETutorStep::Glimpse:
	case ETutorStep::Door:
	case ETutorStep::Choice:
	case ETutorStep::Bang:
	case ETutorStep::Reach:
	case ETutorStep::Grip:
	case ETutorStep::DeadAir:
	case ETutorStep::Final:
		return ETutorKind::Info;
	case ETutorStep::None:
	case ETutorStep::Power:
	case ETutorStep::Coming:
	case ETutorStep::Still:
	case ETutorStep::Breath:
	case ETutorStep::Gaze:
	case ETutorStep::Freeze:
	case ETutorStep::Passed:
	case ETutorStep::Dawn:
	case ETutorStep::Window:
	case ETutorStep::GazeCheck:
	case ETutorStep::Shift:
		return ETutorKind::State;
	default:
		return ETutorKind::Action;
	}
}

bool IsTutorStepOn(ETutorStep Step, const FTutorMoment& Moment)
{
	const bool bWork = Moment.Phase == EWatchPhase::Work;
	const bool bAway = Moment.Monster == EMonsterState::Away;
	const bool bListen = Moment.Monster == EMonsterState::Listen;
	const bool bNear = Moment.Monster == EMonsterState::Approach || bListen;
	const bool bBoxOpen = Moment.BoxMotion >= 1.95f;
	switch (Step)
	{
	// День 1
	case ETutorStep::Look:       return bWork && Moment.Spot == ETutorSpot::None;
	case ETutorStep::Approach:   return bWork && Moment.Spot == ETutorSpot::None && !Moment.bAmplitudeSet;  // эфир уже настраивают — к монитору незачем
	case ETutorStep::Leave:      return Moment.Spot != ETutorSpot::None;
	case ETutorStep::Charge:     return bWork;
	case ETutorStep::RadioPower:
	case ETutorStep::Amplitude:
	case ETutorStep::Wave:
	case ETutorStep::Decode:     return bWork && !Moment.bSignalsDone;
	case ETutorStep::Shift:      return bWork && Moment.bShift;
	case ETutorStep::Course:
	case ETutorStep::Accept:     return bWork && Moment.bCourseNeeded;
	// Канат за бортом — судно не пойдёт и с заведённым двигателем: ключ ждёт, пока канат выберут (подсказка монитора).
	case ETutorStep::Ignition:   return bWork && Moment.bCourseChosen && !Moment.bArrived && Moment.RopeShare <= 0 && Moment.Hook == EWinchHook::Open;
	case ETutorStep::Path:       return bWork && Moment.bMoving;
	case ETutorStep::Crank:      return bWork && Moment.bCanLift && Moment.Hook == EWinchHook::Open;
	case ETutorStep::Grab:       return bWork && Moment.bCanLift && Moment.Hook == EWinchHook::Open && Moment.RopeShare >= 1;
	case ETutorStep::Hoist:      return bWork && Moment.Hook == EWinchHook::Find && Moment.RopeShare > 0;
	case ETutorStep::Aboard:     return bWork && Moment.Hook == EWinchHook::Find && Moment.RopeShare <= 0;
	case ETutorStep::Rest:       return Moment.Next == ENextStep::Rest;
	case ETutorStep::Next:       return Moment.bSummaryWaiting;
	// Ночь 1: шаги монстра — по его приходам; учение повторяет приход, пока игрок не замрёт
	case ETutorStep::Night:
	case ETutorStep::Real:       return bWork && bAway;
	case ETutorStep::Signal:     return bWork && bAway && !Moment.bSignalsDone;
	case ETutorStep::Coming:     return Moment.Monster == EMonsterState::Approach;
	case ETutorStep::Still:      return bListen && Moment.Visit == 0;
	case ETutorStep::Breath:     return bListen && Moment.Visit == 1;
	case ETutorStep::Gaze:       return bNear && Moment.bSensesGaze && Moment.Visit == Moment.GazeFromVisit;
	case ETutorStep::Freeze:     return bListen && Moment.Visit >= 2;
	case ETutorStep::Heard:      return Moment.Monster == EMonsterState::Leave && Moment.bHeard;
	case ETutorStep::Passed:     return Moment.Monster == EMonsterState::Leave && !Moment.bHeard;
	case ETutorStep::LightOff:   return bWork && bAway && Moment.bPowered[int32(EConsumer::Light)];
	case ETutorStep::LightOn:    return bWork && !Moment.bTripped && !Moment.bPowered[int32(EConsumer::Light)];
	case ETutorStep::Dawn:       return Moment.Next == ENextStep::Dawn && bAway;
	// День 2
	case ETutorStep::Broken:     return bWork && AnyRepair(Moment, ERepairStep::Closed);
	case ETutorStep::Wire:       return AnyRepair(Moment, ERepairStep::Wire);
	case ETutorStep::Fuse:       return AnyRepair(Moment, ERepairStep::Fuse);
	case ETutorStep::Spare:      return AnyRepair(Moment, ERepairStep::Spare);
	case ETutorStep::Lever:      return AnyRepair(Moment, ERepairStep::Lever);
	case ETutorStep::Install:    return bWork && bAway && Moment.bInstallPending && !Moment.bPartAtEyes && !Moment.bCarrying && !Moment.bPlugging;
	case ETutorStep::Carry:      return bAway && Moment.bPartAtEyes;
	case ETutorStep::Plug:       return bAway && (Moment.bCarrying || Moment.bPlugging);
	case ETutorStep::Wiper:      return bWork && Moment.bMoving;  // пока судно идёт — время на то, что не к спеху
	case ETutorStep::Box:        return bWork && Moment.bMoving && !bBoxOpen;
	case ETutorStep::BoxItem:    return bWork && bBoxOpen;
	case ETutorStep::Turn:       return Moment.bInspecting;
	// Ночь 2
	case ETutorStep::Window:     return bListen && Moment.Visit == 0;
	case ETutorStep::GazeCheck:  return bNear && Moment.bSensesGaze;
	case ETutorStep::Final:      return bWork && bAway && Moment.bFinal;
	// Однократные пояснения
	case ETutorStep::LowCharge:  return bWork && !Moment.bTripped && Moment.Charge < Moment.LowCharge;
	case ETutorStep::Breaker:    return Moment.bTripped;
	case ETutorStep::Fog:        return Moment.bCourseLost;
	case ETutorStep::Midway:     return bWork && Moment.bMidwayBreak;
	case ETutorStep::Chase:      return bWork && bAway && Moment.bChase;
	case ETutorStep::GazeAlways: return bNear && Moment.bSensesGaze && Moment.GazeFromVisit == 0;
	case ETutorStep::Note:       return bWork && bAway && Moment.bNote;
	case ETutorStep::Glimpse:    return Moment.bGlimpse;
	case ETutorStep::Door:       return Moment.Spot == ETutorSpot::Door;
	case ETutorStep::Choice:     return Moment.bChoice;
	case ETutorStep::Bang:       return Moment.bBang;
	case ETutorStep::Reach:      return Moment.bReach;
	case ETutorStep::Grip:       return bWork && Moment.bGrip;
	case ETutorStep::DeadAir:    return bWork && Moment.bAirEmpty;
	default:                     return false;
	}
}

bool IsTutorStepDone(ETutorStep Step, const FTutorMoment& Moment)
{
	switch (Step)
	{
	case ETutorStep::Look:       return Moment.Station == EStation::Course;
	case ETutorStep::Approach:   return Moment.Spot == ETutorSpot::Monitor;
	case ETutorStep::Leave:      return Moment.Spot == ETutorSpot::None;
	case ETutorStep::RadioPower: return Moment.bPowered[int32(EConsumer::Radio)];
	case ETutorStep::Amplitude:  return Moment.bAmplitudeSet;
	case ETutorStep::Wave:       return Moment.bReceiving || Moment.bSignalsDone;
	case ETutorStep::Decode:
	case ETutorStep::Signal:     return Moment.bSignalsDone;
	case ETutorStep::Course:     return Moment.bDialOnCourse || Moment.bCourseChosen || Moment.bArrived;
	case ETutorStep::Accept:     return Moment.bCourseChosen || Moment.bArrived;
	case ETutorStep::Ignition:   return Moment.bMoving || Moment.bArrived;
	case ETutorStep::Path:       return Moment.bArrived;
	case ETutorStep::Crank:      return Moment.RopeShare >= 1 || Moment.Hook != EWinchHook::Open;
	case ETutorStep::Grab:       return Moment.Hook == EWinchHook::Find;
	case ETutorStep::Hoist:      return Moment.RopeShare <= 0;
	case ETutorStep::Aboard:     return Moment.Hook == EWinchHook::Open || Moment.bLiftsDone;
	case ETutorStep::Rest:       return Moment.Phase == EWatchPhase::Summary;
	case ETutorStep::Next:       return !Moment.bSummaryWaiting;
	case ETutorStep::LightOff:   return !Moment.bPowered[int32(EConsumer::Light)];
	case ETutorStep::LightOn:    return Moment.bPowered[int32(EConsumer::Light)];
	case ETutorStep::Broken:     return !AnyRepair(Moment, ERepairStep::Closed);
	case ETutorStep::Wire:       return !AnyRepair(Moment, ERepairStep::Wire);
	case ETutorStep::Fuse:       return !AnyRepair(Moment, ERepairStep::Fuse);
	case ETutorStep::Spare:      return !AnyRepair(Moment, ERepairStep::Spare);
	case ETutorStep::Lever:      return !AnyRepair(Moment, ERepairStep::Lever);
	case ETutorStep::Install:    return Moment.bPartAtEyes || Moment.bCarrying || Moment.bPlugging;
	case ETutorStep::Carry:      return Moment.bCarrying || Moment.bPlugging;
	case ETutorStep::Plug:       return Moment.bPlugging;  // галочка, пока деталь входит в гнездо
	case ETutorStep::Wiper:      return Moment.bWiping;
	case ETutorStep::Box:        return Moment.BoxMotion >= 1.95f;
	case ETutorStep::BoxItem:    return Moment.bInspecting;
	case ETutorStep::Turn:       return !Moment.bInspecting;
	case ETutorStep::Breaker:    return !Moment.bTripped;
	case ETutorStep::Fog:        return !Moment.bCourseLost;
	default:                     return false;  // пояснения и состояния так не кончаются
	}
}

void LearnDoneSteps(const TArray<ETutorStep>& Notes, const TArray<ETutorStep>& Lessons, const FTutorMoment& Moment, TSet<ETutorStep>& Learned)
{
	for (const TArray<ETutorStep>* List : { &Notes, &Lessons })
	{
		for (const ETutorStep Step : *List)
		{
			if (GetTutorKind(Step) == ETutorKind::Action && IsTutorStepOn(Step, Moment) && IsTutorStepDone(Step, Moment))
			{
				Learned.Add(Step);
			}
		}
	}
}

ETutorStep FindTutorStep(const TArray<ETutorStep>& Notes, const TArray<ETutorStep>& Lessons, const FTutorMoment& Moment, const TSet<ETutorStep>& Learned)
{
	for (const TArray<ETutorStep>* List : { &Notes, &Lessons })
	{
		for (const ETutorStep Step : *List)
		{
			if (!Learned.Contains(Step) && IsTutorStepOn(Step, Moment) && !IsTutorStepDone(Step, Moment))
			{
				return Step;
			}
		}
	}
	return ETutorStep::None;
}

ETutorStep GetTutorLineStep(ETutorStep Step, const FTutorMoment& Moment)
{
	EConsumer Consumer = EConsumer::Light;
	if (!GetStepConsumer(Step, Consumer))
	{
		return Step;
	}
	if (Moment.Repair[int32(Consumer)] != ERepairStep::Fine)
	{
		return ETutorStep::Broken;
	}
	// Щиток выбит по нулю заряда: ни тумблер, ни ключ не ответят, пока генератор не накопит заряд, — строка просит ждать.
	// Иначе урок ключа звал бы крутить запертый ключ (задача 14).
	if (!Moment.bPowered[int32(Consumer)] && Moment.bTripped)
	{
		return ETutorStep::Breaker;
	}
	// Шаг включения и ключ зажигания сами говорят, как дать ток. Задача ночи (сигнал) тоже остаётся собой: строка о
	// питании скрыла бы, зачем вообще приёмник, и новичок, выключивший его от монстра, не узнал бы задачи (задача 23);
	// тумблер обесточенного приёмника всё равно пульсирует подсказкой.
	const bool bOwnPower = Step == ETutorStep::RadioPower || Step == ETutorStep::Signal || Consumer == EConsumer::Engine;
	return (!Moment.bPowered[int32(Consumer)] && !bOwnPower) ? ETutorStep::Power : Step;
}
