#pragma once

#include "CoreMinimal.h"
#include "Bridge/Station.h"
#include "GameFramework/Actor.h"
#include "BridgeRoom.generated.h"

class UApproachSpot;
class UPointLightComponent;
class USpotLightComponent;
class UShipState;
class UStaticMeshComponent;
struct FBridgePart;

// Кабина буксира 4 × 4 м, игрок в центре. У каждой стены — свой стол поста (Bridge/Desk: одно семейство, своя тема);
// у трёх постов над столом окно, у кормового — глухая стена с дверью. Стол «Инвентарь» стоит в углу слева от двери:
// от центра к двери, выключателю света справа от неё и к иллюминатору двери ничего не мешает.
// Снаружи — палуба вдоль бортов рубки с фальшбортом и корма за дверью (план — Bridge/ShipHull): её видно в иллюминатор
// и в открытую дверь, как море в окно.
// Остальное собирается из базовых фигур движка по таблице деталей в BridgeRoom.cpp.
// Лампа горит, пока на щитке запитан свет. Подсветка панелей горит всегда: приборы читаются и в темноте.
UCLASS()
class ABridgeRoom : public AActor
{
	GENERATED_BODY()

public:
	ABridgeRoom();

	// Плоскость рабочей панели стола поста, к ней крепятся приборы.
	// X — вверх по панели от игрока, Y — вправо, Z — от панели к игроку. Ноль — нижний край; панель — от 0 до 50 по X,
	// по Y — от -80 до 80 (у «Инвентаря» — от -80 до 48). Места приборов размечены строками Pad* в BridgeRoom.cpp.
	USceneComponent* GetPanelRoot(EStation Station) const { return PanelRoots[int32(Station)]; }

	// Щиток под столешницей (перёд тумбы стола): оси как у панели — X вверх, Y вправо, Z от тумбы к игроку,
	// ноль — середина дверцы шкафа щитка (34 × 50 см, перёд дверцы — на 4 см перед тумбой). Щелчок по дверце подводит
	// камеру: GetHatchSpot. Дверца закрыта; GetHatchDoor — её ось на петлях слева: FRotator(0, Угол, 0) открывает её
	// к игроку (90 — настежь). Нет модели шкафа — пусто.
	USceneComponent* GetHatchRoot(EStation Station) const { return HatchRoots[int32(Station)]; }
	UApproachSpot* GetHatchSpot(EStation Station) const { return HatchSpots[int32(Station)]; }
	USceneComponent* GetHatchDoor(EStation Station) const { return HatchDoors[int32(Station)]; }

	// Где стоит тумблер питания поста: на столе — место PadPower, у «Инвентаря» (свет) — на стене справа от двери.
	// Оси как у панели, ноль — середина тумблера.
	USceneComponent* GetSwitchRoot(EStation Station) const { return SwitchRoots[int32(Station)]; }

	// Где гнездо для деталей (AUpgradeSocket): лицевая сторона щитка справа от двери, оси как у панели, ноль — её середина.
	USceneComponent* GetSocketRoot() const { return SocketRoot; }

	// Подход к выключателю света и к двери. Режим игры добавляет в Actors сам выключатель и стук в дверь (ADoorKnocker).
	UApproachSpot* GetLightSwitchSpot() const { return LightSwitchSpot; }
	UApproachSpot* GetDoorSpot() const { return DoorSpot; }
	UApproachSpot* GetPortholeSpot() const { return PortholeSpot; }
	FBox GetDoorway() const;  // проём двери в кормовой стене, в мире: по нему контроллер узнаёт, в кадре ли дверь (задача 34)

	// Все точки подхода кабины: по ним контроллер ищет, к чему подвести камеру.
	TArray<UApproachSpot*> GetApproachSpots() const;

	// Свет судна сейчас: 1 — лампа кабины горит в полную силу, 0 — свет обесточен. Тускнеет и мигает вместе с лампой;
	// по нему горят огни бака и мачты (AShipExterior).
	float GetShipLight() const { return ShipLight; }

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	// Пост: оси поста повёрнуты так, что X смотрит на его стену.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> StationRoots[StationCount];

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> PanelRoots[StationCount];

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> HatchRoots[StationCount];

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UApproachSpot> HatchSpots[StationCount];

	UPROPERTY()
	TObjectPtr<USceneComponent> HatchDoors[StationCount];

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> SwitchRoots[StationCount];

	UPROPERTY()
	TObjectPtr<USceneComponent> SocketRoot;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UApproachSpot> LightSwitchSpot;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UApproachSpot> DoorSpot;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UApproachSpot> PortholeSpot;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> PanelGlows[StationCount];

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> CabinLamp;

	// Пятно света той же лампы по профилю IES (look.json, LampProfile и LampPoolShare)
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> LampPool;

	// Свет прожектора над правым передним окном — на воду перед носом.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> DeckWaterLight;

	// Корма за дверью: свет неба над ней (днём серый, ночью едва-едва) и рабочий фонарь над дверью — свет судна.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> SternSky;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> SternLamp;

	// Плафоны над постами: горят, тускнеют и гаснут вместе с лампой кабины.
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> LampBulbs;

	// Подвешенное, что качается от качки (Tick): тяги плафонов у потолка и куртка на крючке.
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> Pendants;

	UPROPERTY()
	TObjectPtr<USceneComponent> CoatPivot;

	// Фонарь над дверью на корме: гаснет вместе со светом судна.
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> SternBulb;

	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	// Дверь на кормовой стене: полотно с иллюминатором поворачивается на петлях наружу, его двигает сцена. Засов — ADoorBolt.
	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> DoorLeafParts;

	TArray<FTransform> DoorLeafRest;  // где детали полотна стоят, пока дверь закрыта

	float LampLevel = 0;  // яркость лампы кабины без мигания: плавно гаснет и загорается
	float ShipLight = 1;  // свет судна: доля яркости лампы кабины от полной, с миганием, не больше 1 (GetShipLight)
	float LampSag = 0;    // просадка лампы, пока монстр подходит и слушает: от 0 до 1 (look.json, LampSag...)
	float PoolShare = 0;  // какая доля света лампы идёт пятном по профилю; 0 — профиля нет, вся лампа светит ровно
	float PoolGain = 1;   // во сколько раз профиль усиливает пятно в самом ярком направлении: на это его яркость делится

	// Доля яркости лампы от мигания (ElectricFlicker): монстр приближается или заряд низкий; иначе 1.
	float FlickerShare(bool bLowCharge) const;

	void AddPorthole();  // иллюминатор в полотне двери: латунный фланец с болтами и втулка
	void AddPendants();  // плафоны над постами на тягах с потолка
	void AddTitles();    // названия постов — шильдики на кромке стола у игрока
	void AddHatches();   // шкафы щитков под столешницами
};
