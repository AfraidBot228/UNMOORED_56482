#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"
#include "Subsystems/WorldSubsystem.h"
#include "RadioSystem.generated.h"

class UShipState;

// Что сейчас происходит в приёмнике. По этому значению приборы выбирают, что показать.
enum class ERadioStatus : uint8
{
	Noise,          // сигнала не слышно
	Near,           // сигнал слышно, но ручки не на нём: волны на экранах не легли на волны-цели
	Decoding,       // обе ручки на сигнале: волны совпали, идёт расшифровка, тратится заряд, часы вахты стоят
	NoCharge,       // сигнал слышно, но заряд кончился: приём стоит
	NoPower,        // приёмник обесточен на щитке
	Received,       // сигнал принят целиком
};

// Ручка приёмника: длина волны выбирает сигнал, амплитуда подстраивает уровень приёмника под сигнал.
enum class ERadioKnob : uint8
{
	Wave,
	Amplitude,
};
const int32 RadioKnobCount = 2;

DECLARE_MULTICAST_DELEGATE(FOnReceptionBroken);

// Приём радиосигнала. Знает только состояние (UShipState) и данные (FBalanceData, FSignalData).
// Из состояния читает: запитан ли приёмник, какие сигналы в эфире, какие пеленги уже взяты, насколько туман усилил дрейф.
// Об акторах и приборах не знает: они зовут методы ввода и читают геттеры.
//
// Две ручки: длина волны и амплитуда. Длина волны сигнала дрейфует; цель амплитуды у каждого сигнала своя (Amplitude,
// задача 47) и стоит на месте. Цель — у сигнала, который ловят: слышимого, а пока ничего не слышно — первого
// непринятого в эфире, поэтому амплитуду настраивают в начале приёма каждого сигнала, раньше длины волны. Ручка держит
// своё положение между сигналами и вахтами: новому сигналу нужно другое значение, и её крутят снова. Расшифровка идёт, только пока обе ручки ближе GreenZoneHalfWidth к цели. Ручка
// поворачивается не быстрее KnobDivisionsPerSecond: лишнее движение мыши пропадает, быстрые движения ничего не дают.
// Во время приёма цель длины волны сдвигается: на долях расшифровки ShiftAt экран предупреждает, через ShiftWarnSeconds
// она за ShiftSeconds уходит на ShiftDivisions делений — первый раз к середине шкалы, следующий обратно, — и её
// догоняют ручкой; не догнал — приём стоит, а дальше BreakTolerance срывается. Сдвиги у каждого сигнала свои,
// новая вахта и туман возвращают сигналы на их длины волн.
// Сигнал, текст которого за эту вахту уже принят (пеленг потерян в тумане), принимается заново до пеленга.
// Пеленг есть только у сигнала, который ведёт к своей точке: названный пеленг — всегда курс этой вахты.
//
// Рабочие величины приёма — положение ручек, расстояние до сигнала, прогресс расшифровки — живут здесь.
// В UShipState уходит итог: потраченный заряд, принятое сообщение и то, что идёт приём (часы вахты в это время стоят).
UCLASS()
class URadioSystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// Подключает систему к состоянию и данным. Пока Setup не вызван, приёмник молчит.
	void Setup(UShipState* InShip, const FBalanceData& InBalance, const TArray<FSignalData>& InSignals);

	// Ввод
	void MoveKnob(float Divisions) { TurnKnob(ERadioKnob::Wave, Divisions); }
	void TurnKnob(ERadioKnob Knob, float Divisions);  // повернуть ручку на столько делений шкалы, знак — направление
	void SetKnobPosition(ERadioKnob Knob, float Divisions);  // поставить ручку сразу: рейс из сохранения (Game/Voyage)

	// Один шаг времени. В игре его делает Tick, в тесте — сам тест.
	void Advance(float DeltaSeconds);

	// Чтение
	float GetKnobPosition(ERadioKnob Knob = ERadioKnob::Wave) const { return Knobs[int32(Knob)]; }  // в делениях шкалы
	// Ручка минус цель. У длины волны — 0, если сигнала не слышно; у амплитуды — всегда, пока приёмник запитан.
	float GetSignalOffset(ERadioKnob Knob = ERadioKnob::Wave) const { return Offsets[int32(Knob)]; }
	float GetTarget(ERadioKnob Knob) const { return Knobs[int32(Knob)] - Offsets[int32(Knob)]; }  // где сейчас цель ручки на шкале
	bool IsKnobOnSignal(ERadioKnob Knob) const;                // ручка в зелёной зоне: длина волны — у слышимого сигнала, амплитуда — у цели
	bool IsTuned() const { return IsKnobOnSignal(ERadioKnob::Wave) && IsKnobOnSignal(ERadioKnob::Amplitude); }  // волна ровная
	float GetClarity() const { return Clarity; }            // 0 — шум, 1 — обе ручки точно на сигнале
	ERadioStatus GetStatus() const { return Status; }
	float GetProgress() const { return Progress; }          // доля расшифровки, от 0 до 1
	bool HasBearing() const;                                // расшифрована доля BearingShare: дальше печатается текст
	int32 GetBearing() const;                               // названный пеленг; −1 — ещё не назван или у сигнала его нет
	FString GetDecodedText() const;                         // уже напечатанная часть текста
	FString GetSignalText() const;                          // весь текст сигнала, который расшифровывается; пусто — приёма нет
	// Сдвиг цели сигнала, который сейчас слышно: на сколько делений ей ещё уходить, знак — куда. Не 0 — экран
	// предупреждает (первые ShiftWarnSeconds цель стоит), потом она уходит. 0 — сдвига нет.
	float GetShiftLeft() const;
	bool IsAirEmpty() const { return bAirEmpty; }           // в эфире этой вахты больше нечего ловить: всё принято или не было ничего

	// Захваченный сигнал сорвался, часть расшифровки потеряна.
	FOnReceptionBroken OnReceptionBroken;

	// UTickableWorldSubsystem
	virtual void Tick(float DeltaTime) override { Advance(DeltaTime); }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(URadioSystem, STATGROUP_Tickables); }

private:
	// Пеленги сброшены (новая вахта или туман): расшифровка начинается с нуля, сигналы — на своих длинах волн.
	void ResetReception();
	void StartShift(int32 Index);

	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	FBalanceData Balance;
	TArray<FSignalData> Signals;

	float Time = 0;                         // секунд с начала игры: по нему считается дрейф
	float Knobs[RadioKnobCount] = {};
	float KnobBudget[RadioKnobCount] = {};  // на сколько делений ручку ещё можно повернуть до следующего шага времени

	int32 Current = INDEX_NONE;    // сигнал, которому принадлежит расшифровка
	float Offsets[RadioKnobCount] = {};
	float AmplitudeTarget = 0;     // цель ручки амплитуды: у сигнала, который ловят; эфир пуст — прежняя
	float Clarity = 0;
	float Progress = 0;
	bool bLocked = false;          // сигнал побывал в зелёной зоне и ещё не сорвался
	ERadioStatus Status = ERadioStatus::Noise;
	bool bAirEmpty = false;

	TArray<float> Moved;           // на сколько делений сдвиги увели каждый сигнал от его длины волны
	TArray<int32> ShiftsDone;      // сколько сдвигов из ShiftAt у каждого сигнала уже было
	int32 Shifting = INDEX_NONE;   // сигнал, цель которого сейчас сдвигается
	float ShiftClock = 0;          // секунд с начала предупреждения
	float ShiftFrom = 0;
	float ShiftBy = 0;
};
