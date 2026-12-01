#pragma once

#include "CoreMinimal.h"
#include "Instruments/PanelInstrument.h"
#include "IgnitionKey.generated.h"

class UPowerSystem;
class UProceduralMeshComponent;
class UShipState;
class UStaticMeshComponent;

// Ключ зажигания в замке на посту «Курс», справа внизу. Заменяет прежний тумблер «Двигатель»: повёрнут — двигатель
// запитан (UPowerSystem::SetPowered), и с выбранным курсом судно идёт. Щелчок по ключу поворачивает его в другое
// положение; можно и повернуть мышью по дуге — повернул дальше TurnStartDegrees и отпустил: вправо — пуск, влево — стоп.
// Ключ большой и ходит пружиной: в «I» доворачивается с отдачей, при пуске уходит дальше, в «пуск», дрожит, пока крутит
// стартер, и сам возвращается в «I»; когда он встаёт в «пуск», из замка брызжут короткие искры. Лампа справа: зелёная —
// заведён, красная — нет, при низком заряде мигает, как у тумблеров. Только показывает и передаёт ввод: в состояние не пишет.
UCLASS()
class AIgnitionKey : public APanelInstrument
{
	GENERATED_BODY()

public:
	AIgnitionKey();

	virtual void Pressed() override;
	virtual void Dragged(const FVector2D& Delta) override;
	virtual void Released() override;
	virtual EPressable GetPressable() const override;
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	// Искра: крошечный светящийся кубик, летит из замка и гаснет. Точки — в осях панели.
	struct FSpark
	{
		FVector Place = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		float Age = 0;
		float Life = 0;  // 0 — искра погасла
		double Size = 0;
	};

	void TurnKey(float RealSeconds);  // пружина ключа, дрожь в пуске
	void ThrowSparks();
	void MoveSparks(float RealSeconds);

	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	UPROPERTY()
	TObjectPtr<UPowerSystem> Power;

	// Ось ключа: поворачивается вокруг Z панели (к игроку). На ней ключ.
	UPROPERTY()
	TObjectPtr<USceneComponent> Pivot;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Lamp;

	// Искры созданы сразу и ждут пуска спрятанными: новые детали посреди игры появлялись бы с задержкой.
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> SparkShapes;

	TArray<FSpark> Sparks;
	double Angle = 0;          // поворот ключа сейчас, градусы: 0 — стоп, RunDegrees — «I», StartDegrees — пуск
	double Spin = 0;           // скорость поворота, градусов в секунду: ключ ходит пружиной
	bool bDragging = false;
	double PressAngle = 0;     // где ключ был, когда его взяли
	double DragAngle = 0;      // куда ключ довели мышью
	double DragTurn = 0;       // на сколько градусов мышь повернула его с нажатия, без упоров: мало — это щелчок
	bool bWasRunning = false;  // двигатель работал в прошлом кадре
	int32 GripFailsSeen = 0;   // стартер провернул вхолостую (кракен сжимал хватку): ключ тоже ходил в пуск
	float CrankLeft = 0;       // секунд, пока ключ держат в пуске
	bool bSparkPending = false;  // двигатель завёлся: искры — когда ключ встанет в пуск
};
