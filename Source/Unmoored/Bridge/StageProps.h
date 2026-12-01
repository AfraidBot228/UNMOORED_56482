#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "StageProps.generated.h"

class AOcean;
class UPointLightComponent;
class USpotLightComponent;
class UStaticMeshComponent;

// Вещи в море для сцен: буй (buoy), сигнальный огонь на свае (lantern), судно-призрак (trawler) с прожектором
// (searchlight) на крыше рубки; всегда из базовых фигур: фонарь с моста (streetlamp; мигающий streetlamp_blink,
// погасший streetlamp_dead), обломки (debris) и стул из кафе вверх ногами (chair). Модели с Sketchfab кладёт Tools/import_sea_props.py в Content/Fab/<папка>/ под именами
// SM_<папка>_<номер>; нашлись — модель вписывается в свой настоящий размер, ниже нуля узла (воды) — её подводная часть,
// а огонь — светящийся шар в её фонаре. Не нашлись — вещь собирается из базовых фигур (в логе Sea prop ... built from shapes).
// Живут сами (задача 20): буй, судно, обломки и стул держатся на волне — поднимаются и кренятся по воде вокруг
// (AOcean::GetWaterZ, FloatOnWater в Bridge/Ambient), сваи и фонарь с моста стоят на дне и только наклоняются с морем при качке,
// обломки и стулья поворачиваются и дрейфуют по ветру; огни буя и свай разгораются и гаснут, отблеск — на воде под ними;
// прожектор водит лучом. Только вид: коллизии нет.
UCLASS()
class USeaProp : public USceneComponent
{
	GENERATED_BODY()

public:
	USeaProp();

	// Kind: начало имени фигуры (buoy, lantern, trawler, searchlight, streetlamp, debris, chair). false: такой вещи нет.
	bool Setup(const FString& Kind);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	// Модель из Content/Fab/Folder, вписанная по высоте в HeightCm, доля Underwater высоты — ниже нуля узла; false — модели нет.
	bool AddModel(USceneComponent* Parent, const TCHAR* Folder, float HeightCm, float Underwater = 0);
	UStaticMeshComponent* AddShape(USceneComponent* Parent, const TCHAR* Shape, const FVector& Center, const FVector& Size, const FLinearColor& Color, const FRotator& Turn = FRotator::ZeroRotator);
	void AddSearchlight(USceneComponent* Parent, const FVector& Where);
	// Отблеск огня Lamp на воде: точечный свет на его месте, только для воды.
	void AddWaterGlow(const UStaticMeshComponent* Lamp);

	UPROPERTY()
	TObjectPtr<USceneComponent> Float;  // то, что качается на волне

	UPROPERTY()
	TObjectPtr<AOcean> Ocean;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> WaterGlow;  // отблеск мигающего огня на воде

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Lamps;  // огни, которые мигают

	UPROPERTY()
	TObjectPtr<USceneComponent> Beam;   // прожектор: поворачивается, водя лучом

	UPROPERTY()
	TObjectPtr<USpotLightComponent> BeamLight;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> Glow;  // свет фонаря с моста: в тумане вокруг него ореол

	FLinearColor LampColor = FLinearColor::Black;
	float BlinkSeconds = 0;  // 0 — огонь горит ровно
	bool bFailing = false;   // фонарь с моста мигает вразнобой
	float ReachCm = 0;       // на каком расстоянии от середины мерить воду; 0 — вещь стоит, как поставила сцена
	float Tilt = 0;          // во сколько раз крен сильнее наклона воды
	bool bAnchored = false;  // стоит на дне: волну не ловит, только наклоняется с морем
	float SpinDegreesPerSecond = 0;
	bool bDrift = false;     // дрейфует по ветру
	float Time = 0;          // сколько секунд вещь видна в этот показ
	int32 Parts = 0;
};
