#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"
#include "Subsystems/WorldSubsystem.h"
#include "NoteSystem.generated.h"

class UShipState;

// Записка при повторной игре: лежит на пульте «Курс» с вахты FromWatch, если игра уже пройдена хотя бы раз.
// Пока не получена «Бесконечность», на ней только «Познай бесконечность» и замок. Потом — список действий на постах;
// каждое сделанное по порядку зачёркивается, действие из списка не по порядку снимает все зачёркивания,
// остальные действия порядок не сбивают. Весь список сделан — UShipState::SetAwakening: после последней ночи «Пробуждение».
//
// Знает только состояние и данные: действия игрока забирает из UShipState (их записывают системы, которые обрабатывают ввод).
// Стук в дверь передаёт прибор у двери. Пройдена ли игра и получена ли «Бесконечность» — сохранение, его отдаёт режим игры.
UCLASS()
class UNoteSystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	void Setup(UShipState* InShip, const FNoteData& InNote, bool bInFinishedBefore, bool bInListUnlocked);

	// Ввод
	void Knock();  // щелчок по двери

	// Один шаг времени. В игре его делает Tick, в тесте — сам тест.
	void Advance(float DeltaSeconds);

	// Чтение
	bool IsShown() const;                        // записка лежит на пульте
	bool IsListUnlocked() const { return bListUnlocked; }  // вместо замка — список действий
	int32 GetDoneCount() const { return Done; }  // сколько строк зачёркнуто
	void SetDoneCount(int32 Count) { Done = FMath::Clamp(Count, 0, Note.Steps.Num()); }  // рейс из сохранения (Game/Voyage)
	const FNoteData& GetNote() const { return Note; }

	// UTickableWorldSubsystem
	virtual void Tick(float DeltaTime) override { Advance(DeltaTime); }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UNoteSystem, STATGROUP_Tickables); }

private:
	// Сделан шаг Action: по порядку — зачёркивается, раньше времени — сбрасывает всё.
	void StepDone(ENoteAction Action);

	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	FNoteData Note;
	bool bFinishedBefore = false;
	bool bListUnlocked = false;
	int32 Done = 0;

	bool bRadioWasOff = false;   // приёмник выключали: включение завершит шаг
	bool bLightOff = false;
	float LightOffSeconds = 0;   // сколько свет уже погашен
	TArray<float> Knocks;        // время стуков в пределах окна
	float Clock = 0;             // секунд с начала игры, для стуков
};
