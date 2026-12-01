#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShipExterior.generated.h"

class ABridgeRoom;
class UPointLightComponent;
class UPrimitiveComponent;
class UProceduralMeshComponent;
class USpotLightComponent;
class UStageParticles;
struct FFinish;
struct FPartMesh;

// Буксир снаружи — то, что видно из окон рубки (план — Bridge/ShipHull, оси кабины). Впереди — поднятый бак: мокрая
// рифлёная палуба, леера по краю, брашпиль с якорными цепями до клюзов, кнехты, грибки вентиляции, мачта с огнями,
// колоколом, антеннами и снастями, спасательный круг и бухта каната. У бортов рубки — кранцы из покрышек на фальшборте,
// ещё круг, фонари в клетках и антенны; на ходу у форштевня взлетают брызги. За рубкой — корма рабочего буксира: настил
// из стальных листов со швами, леера, буксирные дуги, гак на тумбе, кнехты с заведённым швартовом, шпиль, люк, грибок
// вентиляции, покрышки на цепях, палубный фонарь на стойке (места оборудования — ShipHull::SternGear).
// Сетки строит код, как рамы окон: деталей много, а вызовов отрисовки
// мало — по одному на материал. Только вид: коллизии и теней нет, щелчок проходит сквозь.
// Огни судна — палубный огонь и два белых огня на мачте, красный и зелёный у бортов бака, фонари у бортов, прожекторы освещения палубы
// над окнами рубки — горят в темноте и в тумане, пока горит свет судна (ABridgeRoom::GetShipLight), и гаснут вместе с ним.
// Ветер (ночью свежее, днём слабее, в тумане почти штиль, на ходу — ещё встречный) полощет флаг на правом ноке реи
// и выгибает фал на левом: их сетки перестраиваются каждый кадр.
UCLASS()
class AShipExterior : public AActor
{
	GENERATED_BODY()

public:
	AShipExterior();

	virtual void Tick(float DeltaSeconds) override;

	// Свет судна берётся у кабины: режим игры ставит её сюда сразу после создания.
	UPROPERTY()
	TObjectPtr<ABridgeRoom> Room;

protected:
	virtual void BeginPlay() override;

private:
	void AddForecastle();
	void AddMast();
	void AddSides();
	void AddStern();
	void AddSternGear();
	// Деталь кормы: канал освещения 2, как у её деталей в ABridgeRoom; Surface — строка surfaces.json или пусто.
	UProceduralMeshComponent* AddAftPart(const FPartMesh& Mesh, const TCHAR* Surface, const FFinish& Finish);
	// Яркость огней и цвет их стёкол: Share — доля от полной.
	void ShowLights(float Share);
	// Флаг и фал по ветру Air (направление и сила, 1 — свежий ветер).
	void ShowWind(const FVector& Air, float DeltaSeconds);
	// Готовая модель (Megascans, как на корме): нет её в проекте — предмета нет, в логе предупреждение.
	void AddModel(const TCHAR* Path, const FVector& At, const FRotator& Turn);

	// Палубный огонь на мачте: светит вниз, на бак.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> DeckLight;

	// Прожекторы освещения палубы снаружи над окнами рубки: на бак и на палубы у бортов.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> Floods[3];

	// Красный и зелёный огни бортов: их отсвет ложится на мокрые леера и палубу бака.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> PortGlow;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> StarboardGlow;

	// Фонари на фальшборте у бортов: свет на планширь и покрышку рядом.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> SideGlows[2];

	// Палубный фонарь — прожектор на стойке у лееров левой раковины кормы: узкий луч на крышку люка.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> SternLight;

	// Брызги у форштевня на ходу.
	UPROPERTY()
	TObjectPtr<UStageParticles> Particles;

	// Стёкла огней и цвет каждого, когда он горит.
	UPROPERTY()
	TArray<TObjectPtr<UPrimitiveComponent>> Lamps;
	TArray<FLinearColor> LampColors;

	// Доля, на которую огни включены: в темноте и в тумане — 1, днём — 0; меняется плавно.
	float LightsOn = 0;
	float AppliedShare = -1;  // какая доля огней показана сейчас; -1 — ещё ни одной

	// Флаг на правом ноке реи и фал на левом: полощутся и выгибаются по ветру.
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Flag;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Halyard;

	float UnderwayShare = 0;  // встречный ветер набирается и стихает плавно, вместе с ходом
	double FlagPhase = 0;     // где сейчас волна на флаге: копится, потому что её скорость меняется с ветром
};
