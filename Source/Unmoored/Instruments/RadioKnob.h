#pragma once

#include "CoreMinimal.h"
#include "Instruments/PanelInstrument.h"
#include "Radio/RadioSystem.h"
#include "RadioKnob.generated.h"

// Ручка настройки приёмника: зажать левую кнопку и тянуть мышь вправо или влево. Ручек две — длина волны
// и амплитуда (подложка PadRadioRow), каждая под своим экраном (ATuningScreen); под ручкой подпись.
UCLASS()
class ARadioKnob : public APanelInstrument
{
	GENERATED_BODY()

public:
	ARadioKnob();

	// Режим игры задаёт это до BeginPlay.
	ERadioKnob Knob = ERadioKnob::Wave;

	virtual void Dragged(const FVector2D& Delta) override;
	virtual EPressable GetPressable() const override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<URadioSystem> Radio;

	// Вращается вместе с ручкой и меткой на ней.
	UPROPERTY()
	TObjectPtr<USceneComponent> Pivot;
};
