#pragma once

#include "CoreMinimal.h"
#include "Instruments/PanelInstrument.h"
#include "WatchGauges.generated.h"

class UMonsterSystem;
class UProceduralMeshComponent;
class UWatchDirector;

// Шкала шума — круглый стрелочный прибор на верхнем держателе колбы заряда, на каждом столе: сколько шума услышал
// монстр, пока слушает. Стрелка у красного сектора — он вот-вот найдёт игрока. Ночью циферблат подсвечен,
// днём тёмный, стрелка на нуле.
UCLASS()
class ANoiseGauge : public APanelInstrument
{
	GENERATED_BODY()

public:
	ANoiseGauge();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UMonsterSystem> Monster;

	UPROPERTY()
	TObjectPtr<UWatchDirector> Director;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Face;

	// Ось стрелки: поворачивается вокруг Z панели.
	UPROPERTY()
	TObjectPtr<USceneComponent> Needle;

	float NeedleShare = 0;  // где стрелка сейчас: догоняет шум плавно, без рывков
};
