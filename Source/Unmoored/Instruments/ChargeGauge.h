#pragma once

#include "CoreMinimal.h"
#include "Instruments/PanelInstrument.h"
#include "ChargeGauge.generated.h"

class UPowerSystem;
class UProceduralMeshComponent;
class UShipState;
class UWatchDirector;

// Колба заряда — одна и та же на всех четырёх столах, слева во всю высоту рабочей панели (подложка PadCharge).
// Водомерное стекло: стеклянная трубка между двумя латунными держателями, по бокам защитные прутки, справа шкала.
// Жидкость в трубке светится; её уровень — заряд, сверху мениск. Красная риска шкалы — порог низкого заряда:
// ниже него, пока идёт вахта, жидкость краснеет и медленно дышит светом. Спереди на нижнем держателе — три лампы расхода
// (задача 43): заряд падает медленно — горит синяя, быстрее — синяя и жёлтая, быстро — все три; растёт или полон — тёмные.
UCLASS()
class AChargeGauge : public APanelInstrument
{
	GENERATED_BODY()

public:
	AChargeGauge();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	UPROPERTY()
	TObjectPtr<UWatchDirector> Director;

	UPROPERTY()
	TObjectPtr<UPowerSystem> Power;

	// Столб жидкости и пустая часть стекла над ним: трубки длиной 1 см, растянутые вдоль оси колбы.
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Liquid;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Glass;

	// Мениск: вогнутая поверхность жидкости и светлая полоска по стеклу на её уровне.
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Meniscus;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> MeniscusLine;

	// Лампы расхода слева направо: синяя, жёлтая, красная; их линзы.
	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> DrainLamps;

	TArray<float> LampGlow;  // накал каждой лампы, от 0 до 1: лампа загорается и гаснет плавно
	float ShownDrain = 0;    // расход сверх выработки, сглаженный: лампы не дрожат
	int32 LampsLit = 0;
};

// Сколько ламп расхода горит (задача 43). Drain — на сколько заряд в секунду падает (растёт — меньше нуля), From — с
// какого расхода горит каждая лампа по порядку, Lit — сколько горело. Горящая гаснет, только когда расход ушёл заметно
// ниже её порога: расход у самого порога не зажигает и не гасит её раз за разом.
int32 CountDrainLamps(float Drain, int32 Lit, const TArray<float>& From);
