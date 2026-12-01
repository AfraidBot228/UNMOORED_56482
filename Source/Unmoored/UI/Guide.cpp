#include "UI/Guide.h"

namespace
{
	// Пост каждого потребителя (порядок — как в EConsumer): тумблер и щиток починки стоят на посту своего прибора,
	// как в раскладке AUnmooredGameMode::StartPlay.
	const EStation ConsumerStations[ConsumerCount] = { EStation::Inventory, EStation::Radio, EStation::Course, EStation::Finds };

	FGuide Make(EGuideTarget Target, EStation Station, EConsumer Consumer = EConsumer::Light)
	{
		FGuide Guide;
		Guide.Target = Target;
		Guide.Station = Station;
		Guide.Consumer = Consumer;
		return Guide;
	}

	// Прибор Use работает от потребителя Consumer: сломан — сначала починка, обесточен — тумблер (щиток выбит — колба:
	// тумблер не ответит, пока заряд не накопится), иначе — сам прибор.
	FGuide Through(const FGuideMoment& Moment, EConsumer Consumer, const FGuide& Use)
	{
		const int32 Index = int32(Consumer);
		const EStation Station = ConsumerStations[Index];
		switch (Moment.Repair[Index])
		{
		case ERepairStep::Fine:   break;
		case ERepairStep::Closed: return Make(EGuideTarget::RepairHatch, Station, Consumer);
		case ERepairStep::Spare:  return Make(EGuideTarget::RepairSpare, Station, Consumer);
		case ERepairStep::Lever:  return Make(EGuideTarget::RepairLever, Station, Consumer);
		default:                  return Make(EGuideTarget::RepairFault, Station, Consumer);
		}
		if (!Moment.bPowered[Index] && Moment.bTripped)
		{
			return Make(EGuideTarget::ChargeGauge, Station);
		}
		return Moment.bPowered[Index] ? Use : Make(EGuideTarget::PowerSwitch, Station, Consumer);
	}

	// Шумное под током, которое он слышит: его тумблер, у двигателя — ключ (ключ и есть его ток). Шумного нет — подсказки нет.
	FGuide LoudGuide(const FGuideMoment& Moment)
	{
		const EGuideTarget Target = Moment.Loud == EConsumer::Engine ? EGuideTarget::Ignition : EGuideTarget::PowerSwitch;
		return Moment.bLoud ? Make(Target, ConsumerStations[int32(Moment.Loud)], Moment.Loud) : FGuide();
	}

	// Курс: ручку — на курс точки, потом «Принять». Выбрать нечего — подсказки нет.
	FGuide CourseGuide(const FGuideMoment& Moment)
	{
		return Moment.bCourseFree ? Make(Moment.bDialOnCourse ? EGuideTarget::CourseAccept : EGuideTarget::CourseDial, EStation::Course) : FGuide();
	}

	// Первый потребитель на этом шаге починки: к его щитку (Target) ведёт шаг обучения.
	FGuide RepairPart(const FGuideMoment& Moment, ERepairStep Step, EGuideTarget Target)
	{
		for (int32 Index = 0; Index < ConsumerCount; ++Index)
		{
			if (Moment.Repair[Index] == Step)
			{
				return Make(Target, ConsumerStations[Index], EConsumer(Index));
			}
		}
		return FGuide();
	}

	// Прибор шага обучения. Шаг «он идёт» (Coming) своего прибора не называет: его ведёт к шумному ChooseGuide, как всегда при нём.
	FGuide GuideLesson(const FGuideMoment& Moment)
	{
		switch (Moment.Tutor)
		{
		case ETutorStep::Look:       return Make(EGuideTarget::LookAt, EStation::Course);
		case ETutorStep::Approach:   return Make(EGuideTarget::Monitor, EStation::Radio);
		case ETutorStep::Leave:      return Make(EGuideTarget::Exit, Moment.View);
		case ETutorStep::Charge:     return Make(EGuideTarget::ChargeGauge, EStation::Radio);
		case ETutorStep::Breaker:    return Make(EGuideTarget::ChargeGauge, Moment.View);
		case ETutorStep::Still:      return Make(EGuideTarget::NoiseGauge, Moment.View);
		case ETutorStep::RadioPower: return Through(Moment, EConsumer::Radio, Make(EGuideTarget::PowerSwitch, EStation::Radio, EConsumer::Radio));
		case ETutorStep::Amplitude:  return Through(Moment, EConsumer::Radio, Make(EGuideTarget::AmplitudeKnob, EStation::Radio));
		case ETutorStep::Wave:
		case ETutorStep::Shift:
		case ETutorStep::Decode:     return Through(Moment, EConsumer::Radio, Make(EGuideTarget::Knob, EStation::Radio));
		case ETutorStep::Course:
		case ETutorStep::Accept:
		case ETutorStep::Fog:        return CourseGuide(Moment);
		case ETutorStep::Ignition:   return Through(Moment, EConsumer::Engine, Make(EGuideTarget::Ignition, EStation::Course));
		case ETutorStep::Path:       return Make(EGuideTarget::PathGauge, EStation::Course);
		case ETutorStep::Crank:
		case ETutorStep::Hoist:      return Through(Moment, EConsumer::Winch, Make(EGuideTarget::Winch, EStation::Finds));
		case ETutorStep::Grab:
		case ETutorStep::Aboard:     return Through(Moment, EConsumer::Winch, Make(EGuideTarget::WinchLever, EStation::Finds));
		case ETutorStep::Rest:       return Make(EGuideTarget::Rest, EStation::Course);
		case ETutorStep::LightOff:
		case ETutorStep::LightOn:    return Make(EGuideTarget::PowerSwitch, EStation::Inventory, EConsumer::Light);
		case ETutorStep::Broken:     return RepairPart(Moment, ERepairStep::Closed, EGuideTarget::RepairHatch);
		case ETutorStep::Wire:       return RepairPart(Moment, ERepairStep::Wire, EGuideTarget::RepairFault);
		case ETutorStep::Fuse:       return RepairPart(Moment, ERepairStep::Fuse, EGuideTarget::RepairFault);
		case ETutorStep::Spare:      return RepairPart(Moment, ERepairStep::Spare, EGuideTarget::RepairSpare);
		case ETutorStep::Lever:      return RepairPart(Moment, ERepairStep::Lever, EGuideTarget::RepairLever);
		// Установка: ящик в столе — его рычаг; выехал — к нему ведёт стрелка, деталь отмечена янтарной лампой ячейки;
		// деталь у глаз — полоса выхода (с ней деталь остаётся в руке); в руке — гнездо у двери.
		case ETutorStep::Install:    return Make(Moment.bBoxOpen ? EGuideTarget::LookAt : EGuideTarget::Box, EStation::Inventory);
		case ETutorStep::Carry:      return Make(EGuideTarget::Exit, EStation::Inventory);
		case ETutorStep::Plug:       return Make(EGuideTarget::Socket, EStation::Inventory);
		case ETutorStep::Wiper:      return Make(EGuideTarget::Wiper, EStation::Course);
		case ETutorStep::Box:
		case ETutorStep::BoxItem:    return Make(EGuideTarget::Box, EStation::Inventory);
		case ETutorStep::Grip:       return Make(EGuideTarget::Ignition, EStation::Course);
		default:
			return FGuide();
		}
	}
}

FGuide ChooseGuide(const FGuideMoment& Moment)
{
	if (Moment.bSummaryWaiting)
	{
		return Make(EGuideTarget::NextKey, EStation::Radio);
	}
	// Вещь из ящика у глаз — подсказывать нечего: руки заняты ею.
	const FGuide Lesson = GuideLesson(Moment);
	if (Lesson.Target != EGuideTarget::None || Moment.Tutor == ETutorStep::Turn)
	{
		return Lesson;
	}
	// Кракен держит судно — время идёт против игрока: подсказка видна сразу.
	const bool bUrgent = Moment.Step == ENextStep::BreakFree;
	const bool bShow = bUrgent || Moment.WatchIndex < Moment.GuideWatches || Moment.IdleSeconds >= Moment.IdleHintSeconds;
	if (Moment.bMonsterNear)
	{
		return LoudGuide(Moment);  // он рядом: щёлкать стоит только по тумблеру шумного, которое он слышит
	}
	if (!bShow)
	{
		return FGuide();
	}
	switch (Moment.Step)
	{
	case ENextStep::Listen:
		return Make(EGuideTarget::Monitor, EStation::Radio);
	case ENextStep::Signal:
		return Through(Moment, EConsumer::Radio, Make(Moment.bAmplitudeSet ? EGuideTarget::Knob : EGuideTarget::AmplitudeKnob, EStation::Radio));
	case ENextStep::Course:
		return CourseGuide(Moment);
	case ENextStep::Ignition:
		return Through(Moment, EConsumer::Engine, Make(EGuideTarget::Ignition, EStation::Course));
	case ENextStep::Lift:
	case ENextStep::Lifting:
		return Through(Moment, EConsumer::Winch, Make(EGuideTarget::Winch, EStation::Finds));
	case ENextStep::Grab:
		return Through(Moment, EConsumer::Winch, Make(EGuideTarget::WinchLever, EStation::Finds));
	case ENextStep::Rest:
		return Make(EGuideTarget::Rest, EStation::Course);
	case ENextStep::BreakFree:
		return Make(EGuideTarget::Ignition, EStation::Course);  // ключ — он же ток двигателя: заглох не по вине тумблера
	case ENextStep::Repair:
		for (int32 Index = 0; Index < ConsumerCount; ++Index)
		{
			if (Moment.Repair[Index] != ERepairStep::Fine)
			{
				return Through(Moment, EConsumer(Index), FGuide());
			}
		}
		return FGuide();
	default:
		return FGuide();  // судно идёт, ночь ждёт монстра или вахта окончена: ждать
	}
}

int32 GetGuideArrow(float Yaw, EStation Station, float ArrowDegrees)
{
	const float Delta = FMath::FindDeltaAngleDegrees(Yaw, GetStationYaw(Station));
	if (FMath::Abs(Delta) <= ArrowDegrees)
	{
		return 0;
	}
	return Delta > 0 ? 1 : -1;
}
