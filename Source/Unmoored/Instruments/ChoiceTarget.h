#pragma once

#include "CoreMinimal.h"
#include "Instruments/PanelInstrument.h"
#include "ChoiceTarget.generated.h"

class UCutsceneSystem;
class UStaticMeshComponent;

// Выбор в финале — мышью, по самим вещам в кабине: шагнуть в темноту за открытой дверью или взять существо за руку.
// Пока выбор не открыт (UCutsceneSystem::IsChoiceOpen), цели не видно и нажать её нельзя.
// Нажатие передаётся контроллеру игрока: он показывает концовку EndingId.
UCLASS()
class AChoiceTarget : public APanelInstrument
{
	GENERATED_BODY()

public:
	AChoiceTarget();

	virtual bool IsElectronic() const override { return false; }  // дверь и рука существа

	// Режим игры задаёт до BeginPlay: какая концовка, где стоит цель (от игрока: направление, расстояние, высота) и её размер.
	FString EndingId;
	float Yaw = 0;
	float Distance = 0;
	float Height = 0;
	FVector Size = FVector::OneVector;
	bool bShapeShown = true;  // false — цель невидима (её показывает фигура сцены), щелчок ловит та же коробка
	bool bOutline = false;    // невидимая коробка под курсором обводится, как прибор: проём двери на корму

	virtual void Pressed() override;
	virtual EPressable GetPressable() const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void ShowHighlight(EHighlight Highlight) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UCutsceneSystem> Cutscene;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Shape;
};
