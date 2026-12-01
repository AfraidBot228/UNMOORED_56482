#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Ocean.generated.h"

class UExponentialHeightFogComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UStaticMeshComponent;
class UShipState;
class UWatchDirector;

// Море вокруг буксира: волны, небо с луной, ночная мгла, туман и качка. Только показывает состояние:
// туман — из UShipState, ход судна — из UWatchDirector, день и ночь — из UCutsceneSystem (GetDaylight: сумерки
// и рассвет между вахтами). Режим игры ставит одно море на всю кабину.
//
// Вода — кольцевая сетка вокруг кабины: у борта клетки мелкие, к горизонту крупнеют. Волны поднимает материал M_Ocean,
// небо рисует M_Sky на большой сфере. Оба материала собирает Tools/create_materials.py, все числа — в sea.json.
// Кабина неподвижна, а море с небом медленно качаются вокруг неё: горизонт в окнах плавно ходит, резких движений нет.
UCLASS()
class AOcean : public AActor
{
	GENERATED_BODY()

public:
	AOcean();

	virtual void Tick(float DeltaSeconds) override;

	// Где сейчас поверхность воды над точкой (мир): высота с волнами и качкой — так же, как их считает M_Ocean (без сдвига
	// точек к гребню). По ней держатся на воде фигуры сцен, стоящие в ней по грудь (AStage), и вещи в море (USeaProp).
	// bWaves false — только наклон моря при качке: так стоят вещи на дне (сваи, фонарь с моста).
	float GetWaterZ(const FVector& Point, bool bWaves = true) const;

	// Ветер, см в секунду (мир): туда сносит туман и обломки, по нему полощется флаг на мачте (AShipExterior).
	static FVector GetWindCm();

	// Оси моря в мире: вода и небо качаются вместе с ними, а кабина стоит. Камера главного меню стоит в этих осях —
	// для неё горизонт ровный, а качается судно.
	FTransform GetSeaTransform() const;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	UPROPERTY()
	TObjectPtr<UWatchDirector> Director;

	// Качается: к нему прикреплены вода и небо.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Swell;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProceduralMeshComponent> Water;

	// Ночная мгла у горизонта; в тумане она густеет и закрывает вид из окон.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UExponentialHeightFogComponent> Mist;

	// Пусто, если материал воды не нашёлся: тогда за окнами темно.
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> WaterPaint;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> SkyPaint;

	// Клочья тумана над водой: коробка с материалом Fog Area, видна только внутри объёмного тумана. Пусто, если FogAreaDensity = 0.
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> FogAreaPaint;

	// Карточки туманных банков (материал M_FogBankCard): стоят на воде вокруг судна и уходят назад на ходу.
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> FogCards;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> FogCardPaints;

	TArray<FVector> FogCardSpots;  // где стоит каждая карточка, пока судно не двигалось

	float DawnShown = 0;      // доля рассвета финала, которая сейчас на небе
	float DaylightShown = -1; // доля дневного света на небе; меньше нуля — небо ещё не красилось
	float DuskShown = 0;      // доля заката
	FLinearColor MistShown = FLinearColor::Black;  // мгла у горизонта при этом свете

	float FogShown = 0;   // от 0 до 1: насколько проступил туман
	float Underway = 0;   // от 0 до 1: судно набирает и сбавляет ход плавно
	float TravelCm = 0;   // путь судна по носу: на столько вода сдвинута назад

	// Где судно в осях моря и куда смотрит его нос. В игре судно идёт прямо: путь — TravelCm вдоль носа, курс — ноль.
	// В главном меню оно идёт по кривой (UMenuVoyage): вода, волны, луна и карта на воде поворачиваются вокруг него.
	FVector2D Travel = FVector2D::ZeroVector;
	float HeadingDegrees = 0;
	float MoonHeading = 0;    // с каким курсом сейчас стоит луна на небе и в отражении
	bool bMenuShown = false;  // главное меню открыто: мгла начинается дальше — камера снаружи, в десятках метров от судна
};
