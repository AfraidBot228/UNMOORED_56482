#include "Misc/AutomationTest.h"
#include "Radio/RadioSystem.h"
#include "Ship/ShipState.h"

#if WITH_DEV_AUTOMATION_TESTS

// Расшифровка сигнала на двух ручках: ручка поворачивается не быстрее предела; одной длины волны мало — нужна и амплитуда,
// а её цель у каждого сигнала своя и видна без сигнала; обе на сигнале — прогресс растёт и часы вахты стоят, любая
// сорвалась — откат, заряд на нуле — приём стоит; текст, который уже принят, после тумана принимается заново до пеленга;
// ручки держат своё положение и в новой вахте, а новому сигналу с другой амплитудой ручку амплитуды крутят снова (задача 47).
// Мир не запускается: тест сам создаёт состояние и систему и сам двигает время через Advance.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRadioDecodeTest, "Unmoored.Radio.Decode", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRadioDecodeTest::RunTest(const FString& Parameters)
{
	// Числа теста свои, а не из balance.json: проверяются правила, а не баланс.
	FBalanceData Balance;
	Balance.DecodeChargePerSecond = 1;
	Balance.ScaleMin = 0;
	Balance.ScaleMax = 100;
	Balance.KnobStart = 0;
	Balance.KnobDivisionsPerSecond = 20;  // шаг времени 0,1 с — не больше 2 делений за шаг
	Balance.HearRange = 10;
	Balance.GreenZoneHalfWidth = 2;
	Balance.BreakTolerance = 4;
	Balance.RollbackShare = 0.5f;
	Balance.BearingShare = 0.25f;

	// Сигнал без дрейфа: длина волны 50, амплитуда 30; на полную расшифровку нужно 10 секунд.
	FSignalData Signal;
	Signal.Id = TEXT("test");
	Signal.Frequency = 50;
	Signal.Amplitude = 30;
	Signal.Strength = 1;
	Signal.DriftAmplitude = 0;
	Signal.DriftPeriod = 1;
	Signal.DecodeSeconds = 10;
	Signal.Bearing = 90;
	Signal.Text = TEXT("ABCDEFGH");

	UShipState* Ship = NewObject<UShipState>();
	URadioSystem* Radio = NewObject<URadioSystem>();
	// Второй сигнал — следующей вахты: своя длина волны и своя амплитуда.
	FSignalData Next = Signal;
	Next.Id = TEXT("next");
	Next.Frequency = 80;
	Next.Amplitude = 60;
	Radio->Setup(Ship, Balance, { Signal, Next });
	Ship->StartWatch(20, { EConsumer::Radio }, { Signal.Id });

	int32 Breaks = 0;
	Radio->OnReceptionBroken.AddLambda([&Breaks]() { ++Breaks; });

	// Время идёт шагами по 0,1 секунды, как кадры игры. Из-за округления сравниваем с допуском в два шага.
	const float Step = 0.1f;
	const float Tolerance = 0.02f;
	const auto Run = [Radio, Step](float Seconds)
	{
		for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / Step); ++Index)
		{
			Radio->Advance(Step);
		}
	};
	// Игрок ведёт ручку к делению Target: каждый кадр тянет её прямо туда, а ручка идёт не быстрее предела.
	const auto TurnTo = [Radio, Step](ERadioKnob Knob, float Target)
	{
		for (int32 Index = 0; Index < 100 && Radio->GetKnobPosition(Knob) != Target; ++Index)
		{
			Radio->TurnKnob(Knob, Target - Radio->GetKnobPosition(Knob));
			Radio->Advance(Step);
		}
	};

	// Шум: ручки далеко от сигнала, ничего не расшифровывается и не тратится.
	Run(1);
	TestTrue(TEXT("Far from the signal there is only noise"), Radio->GetStatus() == ERadioStatus::Noise);
	TestEqual(TEXT("Noise does not spend charge"), Ship->GetCharge(), 20.f, Tolerance);
	TestEqual(TEXT("The amplitude target of the signal on air is known without hearing it"), Radio->GetSignalOffset(ERadioKnob::Amplitude), -30.f, 0.001f);
	TestFalse(TEXT("Noise is not receiving: the watch clock goes"), Ship->IsReceiving());

	// Быстрое движение мыши ничего не даёт: за шаг времени ручка поворачивается только на свой предел, остальное пропадает.
	Radio->TurnKnob(ERadioKnob::Wave, 50);
	Radio->TurnKnob(ERadioKnob::Wave, 50);
	TestEqual(TEXT("A knob turns no faster than its limit"), Radio->GetKnobPosition(), 2.f, 0.001f);

	// Длина волны на сигнале, амплитуда — нет: сигнал слышно, но волна неровная и приём не идёт.
	TurnTo(ERadioKnob::Wave, 50);
	TestTrue(TEXT("The wave knob alone finds the signal"), Radio->GetStatus() == ERadioStatus::Near && Radio->IsKnobOnSignal(ERadioKnob::Wave));
	TestFalse(TEXT("The wave knob alone does not tune the signal"), Radio->IsTuned());
	TestEqual(TEXT("Without the amplitude nothing is decoded"), Radio->GetProgress(), 0.f);

	// Обе ручки на сигнале: ещё 4 секунды — прогресс вырос на 0,4, пеленг известен, напечатана первая буква, заряд потрачен.
	TurnTo(ERadioKnob::Amplitude, 30);
	const float Tuned = Radio->GetProgress();
	Run(4);
	TestTrue(TEXT("With both knobs on the signal it is decoding"), Radio->GetStatus() == ERadioStatus::Decoding && Radio->IsTuned());
	TestTrue(TEXT("While decoding the ship is receiving: the watch clock stands"), Ship->IsReceiving());
	TestEqual(TEXT("Progress grows while both knobs are held"), Radio->GetProgress(), Tuned + 0.4f, Tolerance);
	TestEqual(TEXT("Bearing comes first"), Radio->GetBearing(), 90);
	TestEqual(TEXT("Text is printed letter by letter"), Radio->GetDecodedText(), FString(TEXT("A")));
	TestEqual(TEXT("Decoding spends charge"), Ship->GetCharge(), 20 - Radio->GetProgress() * 10, Tolerance * 20);

	// Сорвал амплитудой: ручка ушла дальше допуска. Откат один раз; пеленг остаётся, поэтому прогресс не ниже 0,25.
	TurnTo(ERadioKnob::Amplitude, 36);
	TestEqual(TEXT("A break is reported once"), Breaks, 1);
	TestEqual(TEXT("A break rolls the progress back, but keeps the bearing"), Radio->GetProgress(), 0.25f, Tolerance);
	TestEqual(TEXT("Rolled back text is gone"), Radio->GetDecodedText(), FString());

	// Заряд на нуле: обе ручки снова на сигнале, но приём стоит.
	Ship->SpendCharge(EConsumer::Radio, Ship->GetCharge());
	TurnTo(ERadioKnob::Amplitude, 30);
	Run(2);
	TestTrue(TEXT("Without charge the radio reports it"), Radio->GetStatus() == ERadioStatus::NoCharge);
	TestEqual(TEXT("Without charge the progress stands still"), Radio->GetProgress(), 0.25f, Tolerance);

	// Заряд вернулся: сигнал принят целиком и записан в состояние.
	Ship->AddCharge(20, 20);
	Run(8);
	TestTrue(TEXT("The held signal is received"), Radio->GetStatus() == ERadioStatus::Received);
	TestEqual(TEXT("The whole text is printed"), Radio->GetDecodedText(), Signal.Text);
	TestEqual(TEXT("The message is stored in the ship state"), Ship->GetMessages().Num(), 1);
	TestEqual(TEXT("All spent charge is booked on the radio"), Ship->GetSpent(EConsumer::Radio), 27.5f, Tolerance * 20);
	TestFalse(TEXT("A received signal is not receiving any more"), Ship->IsReceiving());

	// Туман сбил пеленг: текст уже принят — довольно снова взять пеленг (четверть расшифровки, 2,5 секунды).
	Ship->LoseBearings();
	Run(3);
	TestTrue(TEXT("A known text is received again as soon as the bearing is taken"), Radio->GetStatus() == ERadioStatus::Received && Ship->KnowsBearing(Signal.Id));

	// Новая вахта, новый сигнал: ручки держат своё положение, а амплитуда у сигнала другая — её крутят снова.
	Ship->StartWatch(20, { EConsumer::Radio }, { Next.Id });
	Run(0.1f);
	TestEqual(TEXT("The amplitude knob keeps its place between signals"), Radio->GetKnobPosition(ERadioKnob::Amplitude), 30.f, 0.001f);
	TestEqual(TEXT("The new signal has its own amplitude target"), Radio->GetTarget(ERadioKnob::Amplitude), 60.f, 0.001f);
	TestFalse(TEXT("The amplitude of the last signal is off the new one"), Radio->IsKnobOnSignal(ERadioKnob::Amplitude));
	TurnTo(ERadioKnob::Wave, 80);
	Run(2);
	TestTrue(TEXT("The wave knob finds the new signal"), Radio->IsKnobOnSignal(ERadioKnob::Wave));
	TestEqual(TEXT("Until the amplitude is in its zone nothing is decoded"), Radio->GetProgress(), 0.f);
	TurnTo(ERadioKnob::Amplitude, 60);
	Run(1);
	TestTrue(TEXT("The amplitude set for the new signal starts decoding"), Radio->GetStatus() == ERadioStatus::Decoding);

	// Обесточенный приёмник молчит.
	Ship->SetPowered(EConsumer::Radio, false);
	Run(1);
	TestTrue(TEXT("An unpowered radio is silent"), Radio->GetStatus() == ERadioStatus::NoPower);

	return true;
}

// Сдвиг волны-цели во время приёма и пустой эфир: на доле ShiftAt экран предупреждает, а цель ещё стоит; потом она
// плавно уходит к середине шкалы, и ручка, которая её не догоняет, срывает приём; догнавшая принимает дальше, а
// следующий сдвиг возвращает цель обратно. Единственный сигнал принят — эфир пуст; туман сбил пеленг — снова нет;
// вахта без сигналов — пуст сразу.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRadioShiftTest, "Unmoored.Radio.Shift", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRadioShiftTest::RunTest(const FString& Parameters)
{
	FBalanceData Balance;
	Balance.DecodeChargePerSecond = 1;
	Balance.ScaleMin = 0;
	Balance.ScaleMax = 100;
	Balance.KnobStart = 30;
	Balance.KnobDivisionsPerSecond = 20;
	Balance.HearRange = 10;
	Balance.GreenZoneHalfWidth = 2;
	Balance.BreakTolerance = 4;
	Balance.RollbackShare = 0.5f;
	Balance.BearingShare = 0.25f;
	Balance.ShiftAt = { 0.3f, 0.6f };
	Balance.ShiftDivisions = 8;
	Balance.ShiftWarnSeconds = 1;
	Balance.ShiftSeconds = 2;

	// Сигнал без дрейфа на делении 30 — ниже середины шкалы: первый сдвиг уведёт его вверх. Расшифровка — 10 секунд.
	FSignalData Signal;
	Signal.Id = TEXT("low");
	Signal.Frequency = 30;
	Signal.Amplitude = 30;
	Signal.Strength = 1;
	Signal.DriftAmplitude = 0;
	Signal.DriftPeriod = 1;
	Signal.DecodeSeconds = 10;
	Signal.Bearing = 90;
	Signal.Text = TEXT("ABCDEFGH");

	UShipState* Ship = NewObject<UShipState>();
	URadioSystem* Radio = NewObject<URadioSystem>();
	Radio->Setup(Ship, Balance, { Signal });
	Ship->StartWatch(100, { EConsumer::Radio }, { Signal.Id });
	int32 Breaks = 0;
	Radio->OnReceptionBroken.AddLambda([&Breaks]() { ++Breaks; });

	const float Step = 0.1f;
	const auto Run = [Radio, Step](float Seconds)
	{
		for (int32 Index = 0; Index < FMath::RoundToInt32(Seconds / Step); ++Index)
		{
			Radio->Advance(Step);
		}
	};

	// Обе ручки стоят на сигнале с начала: идёт приём, пока расшифровка не дойдёт до первой доли ShiftAt.
	Run(0.1f);
	TestTrue(TEXT("Both knobs on the signal: decoding"), Radio->GetStatus() == ERadioStatus::Decoding);
	TestFalse(TEXT("A signal still on air: the air is not empty"), Radio->IsAirEmpty());
	for (int32 Index = 0; Index < 100 && Radio->GetShiftLeft() == 0; ++Index)
	{
		Radio->Advance(Step);
	}
	TestTrue(TEXT("The first shift comes at its share of the decoding"), Radio->GetProgress() >= 0.3f && Radio->GetProgress() < 0.32f);
	TestEqual(TEXT("The first shift leads the target toward the middle of the scale"), Radio->GetShiftLeft(), 8.f, 0.001f);

	// Предупреждение: цель стоит, приём идёт.
	Run(0.9f);
	TestEqual(TEXT("During the warning the target stands still"), Radio->GetTarget(ERadioKnob::Wave), 30.f, 0.001f);
	TestTrue(TEXT("During the warning the reception goes on"), Radio->GetStatus() == ERadioStatus::Decoding);

	// Цель уходит плавно: за половину времени сдвига — на половину пути. Ручка не догоняет: приём встал, потом сорвался.
	Run(1.1f);
	TestEqual(TEXT("The target moves smoothly"), Radio->GetTarget(ERadioKnob::Wave), 34.f, 0.3f);
	TestTrue(TEXT("Not followed, the wave leaves the green zone: decoding stands"), Radio->GetStatus() != ERadioStatus::Decoding && !Ship->IsReceiving());
	Run(1.2f);  // с запасом: шаги времени складываются с погрешностью
	TestEqual(TEXT("The shift ends where it was shown"), Radio->GetTarget(ERadioKnob::Wave), 38.f, 0.001f);
	TestEqual(TEXT("The shift is over"), Radio->GetShiftLeft(), 0.f);
	TestEqual(TEXT("A target not followed breaks the reception"), Breaks, 1);
	TestEqual(TEXT("The break keeps the bearing"), Radio->GetProgress(), 0.25f, 0.001f);

	// Ручку — на новое место цели, приём идёт до второй доли; второй сдвиг возвращает цель, и ручка ведёт её следом.
	for (int32 Index = 0; Index < 100 && Radio->GetShiftLeft() == 0; ++Index)
	{
		Radio->TurnKnob(ERadioKnob::Wave, -Radio->GetSignalOffset(ERadioKnob::Wave));
		Radio->Advance(Step);
	}
	TestEqual(TEXT("The second shift brings the target back"), Radio->GetShiftLeft(), -8.f, 0.001f);
	bool bHeld = true;
	for (int32 Index = 0; Index < 32; ++Index)
	{
		Radio->TurnKnob(ERadioKnob::Wave, -Radio->GetSignalOffset(ERadioKnob::Wave));
		Radio->Advance(Step);
		bHeld &= Radio->GetStatus() == ERadioStatus::Decoding;
	}
	TestTrue(TEXT("A knob that follows the target keeps decoding"), bHeld);
	TestEqual(TEXT("Followed, the shift breaks nothing"), Breaks, 1);
	TestEqual(TEXT("The target is back on its wave"), Radio->GetTarget(ERadioKnob::Wave), 30.f, 0.001f);

	// Принят единственный сигнал вахты: эфир пуст. Туман сбил пеленг — сигнал снова ждут.
	Run(2);
	TestTrue(TEXT("The signal is received"), Radio->GetStatus() == ERadioStatus::Received);
	TestTrue(TEXT("Nothing more on air: the air is empty"), Radio->IsAirEmpty());
	Ship->LoseBearings();
	Run(0.1f);
	TestFalse(TEXT("A lost bearing is waited for again"), Radio->IsAirEmpty());

	// Новая вахта без сигналов: в эфире пусто сразу.
	Ship->StartWatch(100, { EConsumer::Radio }, {});
	Run(0.1f);
	TestTrue(TEXT("A watch without signals has empty air"), Radio->IsAirEmpty());
	return true;
}

#endif
