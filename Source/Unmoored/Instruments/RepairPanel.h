#pragma once

#include "CoreMinimal.h"
#include "Bridge/Station.h"
#include "Data/GameData.h"
#include "Instruments/InstrumentParts.h"
#include "Instruments/PanelInstrument.h"
#include "Repair/RepairSystem.h"
#include "RepairPanel.generated.h"

class ABridgeRoom;
class UApproachSpot;
class UProceduralMeshComponent;
class UStaticMeshComponent;

// Щиток под столом поста (шкаф ABridgeRoom::GetHatchRoot): починка прибора этого поста. Все детали щитка — в осях щитка:
// X — вверх, Y — вправо, Z — к игроку, ноль — середина дверцы. У каждой нажимаемой детали свой актор: контроллер игрока
// передаёт нажатие тому, по которому щёлкнули.
//
// Сам щиток: невидимая коробка перед дверцей ловит щелчок, который подводит камеру (режим игры кладёт актор в Actors точки
// подхода). Пока камера у щитка, дверца открыта, коробка щелчков не ловит, и щелчки доходят до деталей внутри.
// Лампа на дверце мигает красным, пока прибор сломан; лампа у рубильника — красная или зелёная. Искра — вспышка
// у неисправности или у рубильника. Починил — камера сама возвращается к центру.
UCLASS()
class ARepairHatch : public APanelInstrument
{
	GENERATED_BODY()

public:
	ARepairHatch();

	// Режим игры задаёт это до BeginPlay: чей прибор, кабина и пост — у кабины щиток берёт точку подхода и дверцу шкафа.
	EConsumer Consumer = EConsumer::Light;
	EStation Station = EStation::Inventory;
	UPROPERTY()
	TObjectPtr<ABridgeRoom> Room;

	// Детали внутри шкафа (предохранители, провода, рубильник): видны, только пока дверца открыта. Закрытый шкаф
	// заслоняет их, а рисовать их всё равно пришлось бы — четыре щитка по полсотни деталей.
	UPROPERTY()
	TArray<TObjectPtr<AActor>> Interior;

	float GetDoorShare() const { return float(DoorAngle / OpenDegrees); }  // насколько открыта дверца: звук скрипа

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	static constexpr double OpenDegrees = 105;

	UPROPERTY()
	TObjectPtr<URepairSystem> Repair;

	// Точка подхода к щитку и дверца шкафа: кабина строит дверцу в своём BeginPlay, поэтому щиток берёт их в своём.
	UPROPERTY()
	TObjectPtr<UApproachSpot> Spot;

	UPROPERTY()
	TObjectPtr<USceneComponent> Door;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> DoorHit;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> DoorLamp;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> PowerLamp;

	UPROPERTY()
	TObjectPtr<USceneComponent> Inside;  // монтажная плита и лампа у рубильника

	bool bInteriorShown = true;  // так первый кадр спрячет нутро закрытого шкафа

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> SparkFlash;

	double DoorAngle = 0;
	ERepairStep LastStep = ERepairStep::Fine;
	double SparkAt = -1e9;    // когда была искра, настоящее время
	double RepairedAt = -1;   // когда прибор ожил при камере у щитка; меньше нуля — ждать нечего
};

// Сетки предохранителя-патрона (задача 44): фарфоровое тело, латунные колпачки с контактом, красная маркировка (поясок и
// строка надписи спереди). У сгоревшего поверх — копоть и прогар посередине, из прогара торчат концы порванной плавкой
// вставки с каплями металла. Ось патрона — Z формы, от 0 до Length; лицом к игроку — минус X. Where ставит патрон на место.
struct FFuseMeshes
{
	FPartMesh Body;     // фарфор
	FPartMesh Caps;     // латунь
	FPartMesh Print;    // маркировка
	FPartMesh Soot;     // копоть и прогар: только у сгоревшего
	FPartMesh Element;  // концы порванной вставки: только у сгоревшего
};
FFuseMeshes MakeFuseMeshes(double Length, const FTransform& Where = FTransform::Identity);

// Предохранитель в колодке щитка (Socket 0, 1, 2 слева направо) или запасной в зажиме справа (Socket = -1).
// Патрон — MakeFuseMeshes на бакелитовой колодке с пружинными зажимами; щелчок по предохранителю в колодке вынимает его,
// по запасному — вставляет его в пустое гнездо. С ящиком инструментов третьего гнезда нет.
UCLASS()
class ARepairFuse : public APanelInstrument
{
	GENERATED_BODY()

public:
	ARepairFuse();

	static constexpr int32 SpareSocket = -1;

	EConsumer Consumer = EConsumer::Light;
	int32 Socket = 0;  // режим игры задаёт до BeginPlay

	virtual void Pressed() override;
	virtual EPressable GetPressable() const override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<URepairSystem> Repair;

	UPROPERTY()
	TObjectPtr<USceneComponent> Cartridge;  // сам предохранитель: виден, когда он в гнезде

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Body;  // фарфор: у сгоревшего закопчён

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Caps;  // латунь: у сгоревшего потемнела

	UPROPERTY()
	TObjectPtr<USceneComponent> Burn;  // копоть и концы вставки: видны только у сгоревшего

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Hit;
};

// Провода щитка: жгут слева, клеммник справа. Провода разного цвета идут каждый к клемме своего цвета, клеммы
// перемешаны. Оборванный провод висит; его конец тянут мышью и отпускают у клеммы — у клеммы того же цвета он встаёт.
UCLASS()
class ARepairWire : public APanelInstrument
{
	GENERATED_BODY()

public:
	ARepairWire();

	EConsumer Consumer = EConsumer::Light;

	virtual void Pressed() override;
	virtual void Dragged(const FVector2D& Delta) override;
	virtual void Released() override;
	virtual EPressable GetPressable() const override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	FVector GetCursorPoint() const;  // где курсор на плоскости проводов, в осях щитка
	void Lay(int32 Wire, const FVector& End);  // провести провод от жгута до точки

	UPROPERTY()
	TObjectPtr<URepairSystem> Repair;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Segments;  // по WireSegments на провод

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Tips;  // медный наконечник на конце каждого провода

	UPROPERTY()
	TArray<TObjectPtr<UProceduralMeshComponent>> Terminals;  // клеммы: третьей нет при ящике инструментов

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> EndHit;  // ловит щелчок по концу оборванного провода; это PressPart

	bool bDragging = false;
	FVector DragEnd = FVector::ZeroVector;
	TArray<FVector> LaidEnds;  // где сейчас конец каждого провода: провод перекладывается, только когда конец сдвинулся
};

// Рубильник щитка с боковой рукояткой: пока неисправность не устранена, не поднимается. Потом его держат кнопкой мыши —
// рукоять идёт вверх; отпустил раньше — падает. Встала — прибор починен.
UCLASS()
class ARepairLever : public APanelInstrument
{
	GENERATED_BODY()

public:
	ARepairLever();

	EConsumer Consumer = EConsumer::Light;

	virtual void Pressed() override;
	virtual void Released() override;
	virtual EPressable GetPressable() const override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<URepairSystem> Repair;

	UPROPERTY()
	TObjectPtr<USceneComponent> Pivot;  // ось ручки

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Grip;  // невидимая ручка: ловит щелчок, это PressPart

	double Angle = 0;  // наклон рукояти: плюс — вверх
};
