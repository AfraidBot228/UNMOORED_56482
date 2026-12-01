#pragma once

#include "CoreMinimal.h"
#include "Instruments/PanelInstrument.h"
#include "NoteSheet.generated.h"

class UNoteSystem;
class UPanelText;
class UStaticMeshComponent;

// Записка на пульте поста «Курс» (UNoteSystem). Пока «Бесконечность» не получена — «Познай бесконечность» и замок,
// потом — заголовок и действия по строке на шаг; сделанное по порядку зачёркнуто. Пока записки нет, листка не видно.
UCLASS()
class ANoteSheet : public APanelInstrument
{
	GENERATED_BODY()

public:
	ANoteSheet();

	virtual bool IsElectronic() const override { return false; }  // лист бумаги

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UNoteSystem> Note;

	UPROPERTY()
	TObjectPtr<UPanelText> Title;

	UPROPERTY()
	TArray<TObjectPtr<UPanelText>> Lines;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Strikes;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Lock;

	FString ShownTitle;
};

// Дверь кабины для стука: невидимая пластина поверх полотна двери. Щелчок — стук (UNoteSystem::Knock).
// Пока в финале открыт выбор, не отвечает: там дверь открыта, и щелчок по проёму — выбор концовки.
UCLASS()
class ADoorKnocker : public APanelInstrument
{
	GENERATED_BODY()

public:
	ADoorKnocker();

	virtual bool IsElectronic() const override { return false; }  // дверь

	virtual void Pressed() override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UNoteSystem> Note;
};
