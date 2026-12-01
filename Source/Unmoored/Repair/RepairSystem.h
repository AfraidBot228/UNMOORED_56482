#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"
#include "Subsystems/WorldSubsystem.h"
#include "RepairSystem.generated.h"

class UShipState;

// Шаг починки одного прибора.
enum class ERepairStep : uint8
{
	Fine,    // прибор цел, чинить нечего
	Closed,  // сломан, дверца щитка под столом закрыта: подойти к щитку
	Fuse,    // сгорел предохранитель: вынуть потемневший
	Spare,   // гнездо пустое: вставить запасной из зажима
	Wire,    // оборван провод: протянуть его конец к клемме того же цвета
	Locked,  // искра после ошибки: щиток не отвечает RepairLockSeconds, потом — тот же шаг заново
	Lever,   // неисправность устранена: поднять рубильник и держать, пока не встанет
};

// Неисправность в щитке: одна из двух.
enum class ERepairFault : uint8
{
	Fuse,  // сгорел предохранитель
	Wire,  // оборван провод
};

// Починка в щитке под столом поста. Сломанный прибор не работает; в его щитке одна из двух неисправностей:
// сгоревший предохранитель (вынуть потемневший, вставить запасной) или оборванный провод (довести конец до клеммы
// того же цвета). Потом поднять рубильник — прибор починен. Ошибка (не тот предохранитель, не та клемма) — искра:
// щиток не отвечает RepairLockSeconds, и искру слышит монстр. Быстрые щелчки не помогают.
// Какая неисправность и какой предохранитель или провод, зависит от прибора и от того, сколько раз уже чинили:
// неисправности чередуются, но случайности нет. С ящиком инструментов предохранителей и проводов на один меньше.
// Знает только состояние (UShipState) и данные. Что сломано, узнаёт из состояния, туда же пишет итог — прибор починен.
// Рабочие величины — шаг, неисправность, рубильник — живут здесь, по починке на потребителя.
UCLASS()
class URepairSystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 PartCount = 3;  // предохранителей в колодке и проводов в жгуте

	void Setup(UShipState* InShip, const FBalanceData& InBalance);

	// Ввод
	void OpenDoor(EConsumer Consumer);                   // камера подошла к щитку, дверца открылась
	void PullFuse(EConsumer Consumer, int32 Fuse);       // вынуть предохранитель из гнезда
	void InsertSpare(EConsumer Consumer);                // вставить запасной из зажима в пустое гнездо
	void ConnectWire(EConsumer Consumer, int32 Terminal);  // конец оборванного провода донесли до клеммы (номер = цвет)
	void SetHolding(EConsumer Consumer, bool bHold);     // рубильник тянут вверх или отпустили

	// Один шаг времени. В игре его делает Tick, в тесте — сам тест.
	void Advance(float DeltaSeconds);

	// Чтение
	ERepairStep GetStep(EConsumer Consumer) const;
	ERepairStep GetFixStep(EConsumer Consumer) const;   // как Step, но при искре — шаг, который она прервала
	ERepairFault GetFault(EConsumer Consumer) const { return Jobs[int32(Consumer)].Fault; }
	int32 GetBadPart(EConsumer Consumer) const { return Jobs[int32(Consumer)].Bad; }       // сгоревший предохранитель или оборванный провод
	int32 GetPartCount(EConsumer Consumer) const;       // с ящиком инструментов — на один меньше
	float GetLeverShare(EConsumer Consumer) const;      // насколько поднят рубильник, от 0 до 1

	FSimpleMulticastDelegate OnSpark;  // искра в щитке: ошибка или рубильник замкнул цепь

	// Сколько раз за рейс что-то чинили: от этого зависит следующая неисправность. Рейс из сохранения ставит это число (Game/Voyage).
	int32 GetRepairs() const { return Repairs; }
	void SetRepairs(int32 Count) { Repairs = FMath::Max(Count, 0); }

	// UTickableWorldSubsystem
	virtual void Tick(float DeltaTime) override { Advance(DeltaTime); }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(URepairSystem, STATGROUP_Tickables); }

private:
	struct FJob
	{
		ERepairStep Step = ERepairStep::Closed;  // так начинается починка любого сломанного прибора
		ERepairStep Resume = ERepairStep::Closed;  // к какому шагу щиток вернётся после искры
		ERepairFault Fault = ERepairFault::Fuse;
		int32 Bad = 0;
		int32 Count = PartCount;
		float Timer = 0;    // секунд с искры
		float Hold = 0;     // секунд, что рубильник тянут вверх
		bool bHolding = false;
	};

	void Spark(FJob& Job);  // ошибка: искра, шум, блокировка

	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	FBalanceData Balance;
	FJob Jobs[ConsumerCount];
	int32 Repairs = 0;  // сколько раз за игру что-то чинили: от этого и от прибора зависит неисправность
};
