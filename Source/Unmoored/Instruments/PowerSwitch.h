#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"
#include "Instruments/InstrumentParts.h"
#include "Instruments/PanelInstrument.h"
#include "PowerSwitch.generated.h"

class UPowerSystem;
class UProceduralMeshComponent;
class UShipState;
class UStaticMeshComponent;

// Тумблер питания: запитывает одного потребителя. Таких четыре, по одному на пост: тумблер стоит там, где нужен потребитель
// (ABridgeRoom::GetSwitchRoot): приёмник, двигатель и лебёдка — на своих столах, свет — на стене у двери.
// Тумблер — модель Switchers (коробка и рычажок). Рычажок вверх — запитан, вниз — обесточен.
// Лампа справа от тумблера: зелёная — потребитель работает, красная — обесточен или сломан (чинить — в щитке под столом);
// при низком заряде мигает.
UCLASS()
class APowerSwitch : public APanelInstrument
{
	GENERATED_BODY()

public:
	APowerSwitch();

	// Каким потребителем управляет тумблер. Режим игры задаёт это до BeginPlay.
	EConsumer Consumer = EConsumer::Light;

	virtual void Pressed() override;
	virtual EPressable GetPressable() const override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	UPROPERTY()
	TObjectPtr<UPowerSystem> Power;

	// Невидимая фигура прежнего рычажка: ловит щелчок, это PressPart. Ходит вверх и вниз вместе с рычажком.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Lever;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Lamp;

	// Ось рычажка модели: поворачивается вокруг Y панели. Нет модели — пусто.
	UPROPERTY()
	TObjectPtr<USceneComponent> LeverPivot;

	double Angle = 0;  // наклон рычажка сейчас: он перещёлкивается к положению за доли секунды
};
