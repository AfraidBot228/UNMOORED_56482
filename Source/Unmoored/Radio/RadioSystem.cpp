#include "Radio/RadioSystem.h"

#include "Ship/ShipState.h"

void URadioSystem::Setup(UShipState* InShip, const FBalanceData& InBalance, const TArray<FSignalData>& InSignals)
{
	Ship = InShip;
	Balance = InBalance;
	Signals = InSignals;
	Knobs[int32(ERadioKnob::Wave)] = Balance.KnobStart;
	Knobs[int32(ERadioKnob::Amplitude)] = Balance.KnobStart;
	Ship->OnBearingsLost.AddUObject(this, &URadioSystem::ResetReception);
	ResetReception();
}

void URadioSystem::ResetReception()
{
	Current = INDEX_NONE;
	Progress = 0;
	bLocked = false;
	Status = ERadioStatus::Noise;
	Moved.Init(0, Signals.Num());
	ShiftsDone.Init(0, Signals.Num());
	Shifting = INDEX_NONE;
}

void URadioSystem::StartShift(int32 Index)
{
	// Первый сдвиг уводит цель к середине шкалы — за край шкалы она не уйдёт, — следующий возвращает её обратно.
	const float Home = Signals[Index].Frequency;
	const float Toward = Home < (Balance.ScaleMin + Balance.ScaleMax) / 2 ? 1.f : -1.f;
	Shifting = Index;
	ShiftClock = 0;
	ShiftFrom = Moved[Index];
	ShiftBy = FMath::IsNearlyZero(ShiftFrom) ? Toward * Balance.ShiftDivisions : -ShiftFrom;
	++ShiftsDone[Index];
}

float URadioSystem::GetShiftLeft() const
{
	return Shifting != INDEX_NONE && Shifting == Current && Clarity > 0 ? ShiftFrom + ShiftBy - Moved[Shifting] : 0.f;
}

void URadioSystem::TurnKnob(ERadioKnob Knob, float Divisions)
{
	// Ручка туго идёт: за шаг времени она поворачивается не дальше запаса, остальное движение мыши пропадает.
	const int32 Index = int32(Knob);
	const float Turn = FMath::Clamp(Divisions, -KnobBudget[Index], KnobBudget[Index]);
	KnobBudget[Index] -= FMath::Abs(Turn);
	Knobs[Index] = FMath::Clamp(Knobs[Index] + Turn, Balance.ScaleMin, Balance.ScaleMax);
}

void URadioSystem::SetKnobPosition(ERadioKnob Knob, float Divisions)
{
	Knobs[int32(Knob)] = FMath::Clamp(Divisions, Balance.ScaleMin, Balance.ScaleMax);
}

bool URadioSystem::IsKnobOnSignal(ERadioKnob Knob) const
{
	return (Clarity > 0 || Knob == ERadioKnob::Amplitude) && FMath::Abs(Offsets[int32(Knob)]) <= Balance.GreenZoneHalfWidth;
}

void URadioSystem::Advance(float DeltaSeconds)
{
	if (!Ship)
	{
		return;
	}
	Time += DeltaSeconds;
	for (float& Budget : KnobBudget)
	{
		Budget = Balance.KnobDivisionsPerSecond * DeltaSeconds;  // запас не копится: стоявшая ручка не прыгнет
	}
	Ship->SetReceiving(false);  // приём идёт, только пока в этом шаге идёт расшифровка (шаг 3)
	// Амплитуда у каждого сигнала своя и не дрейфует. Пока ничего не слышно, цель — у первого непринятого сигнала в эфире:
	// ручка на ней или нет, видно и без сигнала. Эфир пуст — цель прежняя.
	const FSignalData* Next = Signals.FindByPredicate([this](const FSignalData& Signal) { return Ship->IsOnAir(Signal.Id) && !Ship->KnowsBearing(Signal.Id); });
	bAirEmpty = Next == nullptr;
	if (Next)
	{
		AmplitudeTarget = Next->Amplitude;
	}
	Offsets[int32(ERadioKnob::Amplitude)] = Knobs[int32(ERadioKnob::Amplitude)] - AmplitudeTarget;

	// Начатый сдвиг доходит до конца, что бы ни делал приёмник: это уходит сигнал, а не ручка. Плавно — без рывка.
	if (Shifting != INDEX_NONE)
	{
		ShiftClock += DeltaSeconds;
		const float Share = FMath::Clamp((ShiftClock - Balance.ShiftWarnSeconds) / FMath::Max(Balance.ShiftSeconds, UE_SMALL_NUMBER), 0.f, 1.f);
		Moved[Shifting] = ShiftFrom + ShiftBy * FMath::SmoothStep(0.f, 1.f, Share);
		if (Share >= 1)
		{
			Shifting = INDEX_NONE;
		}
	}

	// Обесточенный приёмник молчит: ничего не слышно и ничего не расшифровывается.
	if (!Ship->IsWorking(EConsumer::Radio))
	{
		Offsets[int32(ERadioKnob::Wave)] = 0;
		Clarity = 0;
		bLocked = false;
		Status = ERadioStatus::NoPower;
		return;
	}

	// 1. Из сигналов этой вахты, пеленг которых ещё не взят, выбираем тот, который слышно лучше всех: его выбирает
	//    ручка длины волны. Цель дрейфует по синусу вокруг своей длины волны (с ней — сдвиги); в тумане дрейф шире.
	//    Чем сигнал сильнее, тем дальше его слышно.
	int32 Heard = INDEX_NONE;
	float WaveClarity = 0;
	const float Wave = Knobs[int32(ERadioKnob::Wave)];
	for (int32 Index = 0; Index < Signals.Num(); ++Index)
	{
		const FSignalData& Signal = Signals[Index];
		if (!Ship->IsOnAir(Signal.Id) || Ship->KnowsBearing(Signal.Id))
		{
			continue;
		}
		const float Drift = Signal.DriftAmplitude * Ship->GetDriftMultiplier() * FMath::Sin(2 * UE_PI * Time / Signal.DriftPeriod);
		const float SignalOffset = Wave - (Signal.Frequency + Moved[Index] + Drift);
		const float SignalClarity = 1 - FMath::Abs(SignalOffset) / (Balance.HearRange * Signal.Strength);
		if (SignalClarity > WaveClarity)
		{
			Heard = Index;
			Offsets[int32(ERadioKnob::Wave)] = SignalOffset;
			WaveClarity = SignalClarity;
		}
	}
	const bool bHeard = Heard != INDEX_NONE;

	// Слышно сигнал — цель амплитуды его. Чем дальше ручка амплитуды от цели, тем грязнее приём. Чище, чем по худшей
	// из двух ручек, не бывает.
	Clarity = WaveClarity;
	if (bHeard)
	{
		AmplitudeTarget = Signals[Heard].Amplitude;
		Offsets[int32(ERadioKnob::Amplitude)] = Knobs[int32(ERadioKnob::Amplitude)] - AmplitudeTarget;
		Clarity = FMath::Max(FMath::Min(WaveClarity, 1 - FMath::Abs(Offsets[int32(ERadioKnob::Amplitude)]) / Balance.HearRange), 0.01f);  // слышно — значит не ноль
	}
	else
	{
		Offsets[int32(ERadioKnob::Wave)] = 0;
	}

	// 2. Поймали другой сигнал — его расшифровка начинается с нуля.
	if (bHeard && Heard != Current)
	{
		Current = Heard;
		Progress = 0;
		bLocked = false;
	}

	const bool bTuned = bHeard && IsTuned();
	// Шаг расшифровки оплачивается целиком: на остатках заряда приём стоит, а не идёт даром.
	const float StepCharge = Balance.DecodeChargePerSecond * DeltaSeconds;
	const bool bHasCharge = Ship->GetCharge() > 0 && Ship->GetCharge() >= StepCharge;

	// 3. Волны совпали — расшифровка идёт и тратит заряд, а часы вахты стоят. Дошла до доли ShiftAt — цель сдвинется.
	//    Текст сигнала за эту вахту уже принят (пеленг потерян в тумане) — довольно снова взять пеленг: дальше сигнал принят.
	if (bTuned && bHasCharge)
	{
		const FSignalData& Signal = Signals[Current];
		bLocked = true;
		Status = ERadioStatus::Decoding;
		Ship->SetReceiving(true);
		Progress += DeltaSeconds / Signal.DecodeSeconds;
		Ship->SpendCharge(EConsumer::Radio, StepCharge);
		if (Shifting == INDEX_NONE && ShiftsDone[Current] < Balance.ShiftAt.Num() && Progress >= Balance.ShiftAt[ShiftsDone[Current]])
		{
			StartShift(Current);
		}

		const bool bTextKnown = Ship->GetMessages().ContainsByPredicate([&Signal](const FReceivedMessage& Message) { return Message.SignalId == Signal.Id && !Message.Text.IsEmpty(); });
		if (Progress >= 1 || (bTextKnown && Progress >= Balance.BearingShare))
		{
			Progress = 1;
			bLocked = false;
			Status = ERadioStatus::Received;
			Ship->AddMessage({ Signal.Id, Signal.Bearing, Signal.Text });
		}
		return;
	}

	// 4. Срыв: захваченный сигнал ушёл от любой из ручек дальше допуска. Часть расшифровки теряется, но взятый пеленг остаётся.
	const bool bLost = !bHeard || FMath::Abs(Offsets[0]) > Balance.BreakTolerance || FMath::Abs(Offsets[1]) > Balance.BreakTolerance;
	if (bLocked && bLost)
	{
		const float Kept = HasBearing() ? Balance.BearingShare : 0;
		Progress = FMath::Max(Progress * (1 - Balance.RollbackShare), Kept);
		bLocked = false;
		OnReceptionBroken.Broadcast();
	}

	// 5. Расшифровка стоит: говорим приборам почему.
	if (!bHeard)
	{
		// После принятого сигнала его итог остаётся на экране, пока игрок не найдёт следующий.
		if (Status != ERadioStatus::Received)
		{
			Status = ERadioStatus::Noise;
		}
	}
	else
	{
		Status = bHasCharge ? ERadioStatus::Near : ERadioStatus::NoCharge;
	}
}

bool URadioSystem::HasBearing() const
{
	return Current != INDEX_NONE && Progress >= Balance.BearingShare;
}

int32 URadioSystem::GetBearing() const
{
	return HasBearing() ? Signals[Current].Bearing : -1;
}

FString URadioSystem::GetDecodedText() const
{
	if (!HasBearing())
	{
		return FString();
	}
	// Первая доля расшифровки (BearingShare) уходит на пеленг, остальное время буквы печатаются равномерно.
	const FString& Text = Signals[Current].Text;
	const float TextShare = (Progress - Balance.BearingShare) / (1 - Balance.BearingShare);
	return Text.Left(FMath::FloorToInt32(TextShare * Text.Len()));
}

FString URadioSystem::GetSignalText() const
{
	return HasBearing() ? Signals[Current].Text : FString();
}
