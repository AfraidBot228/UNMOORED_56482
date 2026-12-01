#pragma once

#include "CoreMinimal.h"
#include "Instruments/PanelInstrument.h"
#include "WinchControls.generated.h"

class UPointLightComponent;
class UProceduralMeshComponent;
class UShipState;
class UStaticMeshComponent;
class UWatchDirector;

// Лебёдка поста «Находки». Подъём: ручкой опустить канат до дна, рычагом захватить, ручкой поднять, рычагом отдать
// находку на борт (UWatchDirector). Состояние видно без надписей: глубина — по намотке на барабане и стрелке счётчика,
// захват — по рычагу и лампе рядом с ним, трос — за окном.

// Модуль лебёдки, утопленный в вырез стола (FDeskStyle::Well): ванна, литой барабан с мокрым канатом на шестерне,
// направляющая на верхней кромке стола, через которую канат уходит к борту, и счётчик глубины слева.
// За окном — шлюпбалка на планшире: стрела поворачивается вокруг столба. Без дела она лежит вдоль борта к корме,
// у находки и с канатом за бортом смотрит в море, с её блока трос уходит к воде; на тросе захват, поднятая находка
// висит под ним — какой её достают со дна, в иле, водорослях и ракушках. Отданную рычагом находку стрела несёт
// к воронке у стены под окном и опускает в неё (UWatchDirector::GetUnloadShare).
// Только показывает: нажимать здесь нечего.
UCLASS()
class AWinchDrum : public APanelInstrument
{
	GENERATED_BODY()

public:
	AWinchDrum();

	virtual bool IsElectronic() const override { return false; }  // барабан с канатом

	virtual void Tick(float DeltaSeconds) override;

	int32 GetDropCount() const { return DropCount; }  // находка упала в воронку: для звука (ACabinSound)
	FVector GetFunnelPoint() const;                   // где воронка, в мире

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UWatchDirector> Director;

	UPROPERTY()
	TObjectPtr<USceneComponent> Drum;  // ось барабана: на ней барабан, шестерня и намотка

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Coil;  // намотка: толщина — сколько каната на барабане

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> RopeUp;  // канат от намотки к ролику

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> RopeBack;  // от ролика за стол, к клюзу в стене

	UPROPERTY()
	TObjectPtr<USceneComponent> Needle;  // стрелка счётчика глубины

	// За окном, в осях поста: трос от блока шлюпбалки, захват и находка в нём.
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Cable;

	UPROPERTY()
	TObjectPtr<USceneComponent> Hook;

	UPROPERTY()
	TObjectPtr<USceneComponent> Slew;  // ось стрелы на столбе шлюпбалки

	UPROPERTY()
	TObjectPtr<USceneComponent> Cargo;  // находка в захвате: собирается заново для каждой (BuildCargo)

	UPROPERTY()
	TObjectPtr<USceneComponent> Station;  // оси поста: всё за окном

	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	UPROPERTY()
	TObjectPtr<UPointLightComponent> WorkLamp;  // фонарь на стреле: ночью без него находку из рубки не видно

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> WorkLens;

	void BuildCargo(const FString& Key);

	float WaterZ = 0;  // уровень воды в осях поста (sea.json): ниже него захвата не видно
	double JibAngle = 0;    // поворот стрелы вокруг столба, градусы от оси X поста
	FString CargoKey;       // какая находка сейчас собрана в захвате
	FBox CargoBox = FBox(FVector(-5), FVector(5, 5, 0));  // весь груз в осях захвата, без масштаба: верх — под захватом
	double CargoRadius = 7;  // как далеко груз от оси захвата
	double CargoFit = 1;     // доля размера, при которой груз проходит над воронкой и не входит в стену (BuildCargo)
	float UnloadSeen = 0;   // доля пути к воронке на прошлом кадре
	int32 DropCount = 0;
	float LampShare = 0;    // фонарь на стреле разгорается и гаснет плавно
};

// Ручка лебёдки: ухватить и водить курсором по кругу вокруг её оси. По часовой канат опускается, против — поднимается.
// Ручка идёт за курсором сразу, барабан — за ней через храповик и не быстрее, чем позволяет лебёдка: от быстрых кругов
// храповик проскальзывает и трещит (UWatchDirector::TurnCrank).
UCLASS()
class AWinchCrank : public APanelInstrument
{
	GENERATED_BODY()

public:
	AWinchCrank();

	virtual bool IsElectronic() const override { return false; }  // ручку крутят рукой

	virtual void Dragged(const FVector2D& Delta) override;
	virtual EPressable GetPressable() const override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UWatchDirector> Director;

	UPROPERTY()
	TObjectPtr<USceneComponent> Pivot;  // ось ручки: поворачивается вокруг Z панели вместе с плечом и рукоятью
};

// Большой рычаг захвата (рубильник Switchers) и лампа «захват» над ним. Рычаг вниз — захват раскрыт, вверх — закрыт.
// Лампа: тёмная — раскрыт, зелёная — держит находку, красная — закрыт пустым (на дне ничего не было).
UCLASS()
class AWinchLever : public APanelInstrument
{
	GENERATED_BODY()

public:
	AWinchLever();

	virtual bool IsElectronic() const override { return false; }  // рычаг захвата

	virtual void Pressed() override;
	virtual EPressable GetPressable() const override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UWatchDirector> Director;

	UPROPERTY()
	TObjectPtr<USceneComponent> Handle;  // ось ручки рубильника: поворачивается вокруг Y панели

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Lamp;

	double Angle = 0;  // наклон ручки сейчас: она доходит до положения за доли секунды, как тяжёлая
};
