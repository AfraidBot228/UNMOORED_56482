#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"
#include "Subsystems/WorldSubsystem.h"
#include "MonsterSystem.generated.h"

class UShipState;

// Где монстр в своём приходе.
enum class EMonsterState : uint8
{
	Away,      // далеко: работать можно
	Approach,  // приближается: шаги, лампа мигает — пора закончить действие и замереть
	Listen,    // стоит рядом и слушает: шум копится
	Leave,     // уходит
};

// Какой это приход (FMonsterData::DoorVisit и HandVisit): от него — мини-игра, пока он слушает.
enum class EMonsterVisit : uint8
{
	Calm,  // слушает: мышь не двигать, курсор — в круге тишины, который сужается
	Door,  // с кормы ломится в дверь: каждый рывок — скилл-чек
	Hand,  // в кабине тянет руку к лицу: голову отводить мышью, медленно
};

// Итог скилл-чека у двери (задача 42).
enum class ECheckResult : uint8
{
	None,   // кольцо ещё идёт
	Great,  // в начале белой зоны: засов сел до упора — всё, что вырвали промахи, вернулось
	Good,   // в белой зоне: удержал
	Miss,   // мимо зоны или стрелка прошла круг без нажатия: лязг, засов отъехал на деление
};

// Что видно на кольце скилл-чека (UMonsterSystem::GetCheck, рисует SSkillCheck). Углы — градусы по часовой от 12 часов.
struct FDoorCheck
{
	float Since = 0;          // секунд от предупредительного звона
	float Needle = -1;        // стрелка (после итога — где стояла); меньше нуля — кольца ещё нет, звучит предупреждение
	float ZoneFrom = 0;       // белая зона — от ZoneFrom на GoodDegrees; Great — её первые GreatDegrees
	float GoodDegrees = 0;
	float GreatDegrees = 0;
	ECheckResult Result = ECheckResult::None;
	float SinceResult = 0;    // секунд от итога
};

// Где стрелка в миг нажатия — такой итог.
ECheckResult JudgeCheck(float Needle, float ZoneFrom, float GoodDegrees, float GreatDegrees);

// Монстр ночи: приходит по расписанию вахты (FMonsterData), слушает и уходит. Он слеп: пока он слушает, копится шум —
// от мыши, которую ведут за кругом тишины, щелчков, запитанных двигателя, лебёдки и приёмника, дыхания и (с нужного
// прихода) взгляда. Шум дошёл до единицы — он нашёл игрока: это итог, он уходит в UShipState (SetCaught), и ход вахты
// кончает ночь. На учении (FMonsterData::Rehearsal, первая ночь) он только уходит, а приход повторяется, но не больше
// RehearsalRepeats раз за ночь: потом приход засчитан и так, и ночь кончается.
// Финал ночи (задача 38, UShipState::IsNightFinal): квота выполнена — все оставшиеся приходы (и повтор услышанного на учении)
// идут до рассвета: паузы между ними — поровну из времени, что показывает таймер, за вычетом самих приходов и тишины в конце
// (NightFinalQuietSeconds), но не короче NightFinalMinGapSeconds; ночь, которую ждёт «дверь открыта», держит перед последним
// приходом паузу NightFinalDoorGapSeconds — окно двери. Приход, который уже идёт, доигрывается; таймер вышел — новых нет.
// Правая кнопка мыши — не дышать: запас воздуха тает, кончился — шумный вдох.
// За DreadSeconds до прихода слышно, откуда он идёт (GetDread: звук, лампа и страх берут его отсюда).
// Круг тишины идёт за курсором, пока он подходит, и встаёт вокруг курсора, когда он слушает; потом сужается.
// Шумит только движение мыши за кругом: стоящий курсор не слышно никогда.
// Приход к двери: он идёт по корме и рвёт дверь на себя по секундам DoorStrikes; каждый рывок — скилл-чек (задача 42):
// звон, через DoorCheckLeadSeconds — кольцо, стрелка от 12 часов по часовой, белая зона — случайно. Щелчок в начале зоны
// (Great) — засов сел до упора, в зоне (Good) — удержал, мимо или не успел — лязг, засов отъехал на деление из DoorFails.
// Засов вышел весь — он открыл дверь.
// Приход с рукой: он поднимается из лужи в проходе к двери, шагает ближе и тянет руку к лицу, рука ведёт за головой;
// голова (курсор) должна быть в стороне, когда рука дотянулась, а двигаться медленно — резкое движение он слышит.
//
// Знает только состояние и данные. Какая идёт вахта и что сломано или запитано, узнаёт из UShipState;
// шум систем (искра в починке) забирает оттуда же. Курсор, взгляд, дыхание и нажатия скилл-чека ему передаёт контроллер игрока.
// Рабочие величины — приход, таймер, шум, запас воздуха, круг, кольцо и засов, рука — живут здесь.
UCLASS()
class UMonsterSystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	void Setup(UShipState* InShip, const FBalanceData& InBalance, const TArray<FWatchData>& InWatches);

	// Ввод от контроллера игрока
	void SetCursor(const FVector2f& Point);  // курсор в точках кадра 1280x720: контроллер зовёт, когда он сдвинулся
	void SetGaze(bool bLooking);           // монстр в середине кадра
	void SetHoldingBreath(bool bHold);     // правая кнопка мыши или пробел зажаты
	void OnClick();                        // щелчок по прибору

	// Левая кнопка мыши, пока у двери идёт скилл-чек: упереться в засов. false — скилл-чека нет, щелчок — обычный.
	bool PressCheck();

	// Один шаг времени. В игре его делает Tick, в тесте — сам тест.
	void Advance(float DeltaSeconds);

	// Ключ кадров -Visit: расписание каждой вахты начинается с этого прихода (с нуля).
	void StartFromVisit(int32 InVisit) { FirstVisit = InVisit; }

	// Чтение
	EMonsterState GetState() const { return State; }
	FVector2f GetCursor() const { return Cursor; }  // последний переданный курсор: автопилот ведёт его отсюда
	int32 GetVisit() const { return Visit; }   // номер прихода за вахту, с нуля
	EMonsterVisit GetVisitKind() const;        // этот приход (или следующий, пока его нет)
	bool IsPresent() const { return State != EMonsterState::Away; }
	bool IsInside() const;                 // в кабине; иначе за окном или за дверью
	float GetYaw() const;                  // где он: направление от игрока в градусах, курс — 0
	float GetStateShare() const;           // доля прошедшего в текущем состоянии, от 0 до 1: для движения фигуры
	float GetStateSeconds() const { return Timer; }  // секунд в текущем состоянии
	float GetWarnSeconds() const { return GetWarnSeconds(Visit); }      // сколько длится подход (предупреждение) в этом приходе
	float GetListenSeconds() const { return GetListenSeconds(Visit); }  // сколько он слушает в этом приходе
	float GetDread() const;                // перед приходом: 0 — далеко, к 1 растёт за DreadSeconds до подхода
	bool SensesGaze() const;               // в этот приход он чувствует взгляд
	float GetNoise() const { return Noise; }
	float GetAirShare() const { return Air; }
	bool IsHoldingBreath() const { return bHoldingBreath && !bBreathBlocked; }
	bool IsRestless() const { return bRestless; }               // чем игрок шумит сейчас: ведёт мышь за кругом, голова дёрнулась,
	bool IsGazing() const { return bGaze && SensesGaze() && GetVisitKind() == EMonsterVisit::Calm; }  // смотрит на монстра,
	bool IsGasping() const { return bBreathBlocked; }           // шумно вдохнул: воздух кончился
	bool WasHeard() const { return bHeard; }                    // учение: он услышал игрока и уходит, не тронув
	// Шумное под током, которое он слышит, пока слушает (у двери — нет): работающий двигатель, лебёдка или приёмник, первый
	// из них. Лебёдка без дела не гремит и заряд не тратит, а он её слышит: игроку об этом говорят знак и подсказка (задача 31).
	bool GetLoudDevice(EConsumer& OutConsumer) const;

	// Круг тишины, пока обычный приход подходит или слушает (точки кадра 1280x720). false — круга нет.
	bool GetCalm(FVector2f& OutCenter, float& OutRadius) const;

	// Дверь
	bool IsBanging() const;                // ломится в дверь (приход к двери слушает)
	float GetBoltShare() const { return Bolt; }  // 0 — засов задвинут, 1 — отодвинут весь
	bool IsCheckOpen() const;              // звон прозвучал, итога ещё нет: щелчок — скилл-чеку
	bool GetCheck(FDoorCheck& Out) const;  // кольцо этого рывка (с последнего звона до конца прихода); false — кольца нет
	float GetStrain() const;               // как сильно он тянет дверь до рывка: от звона 0 до 1, когда стрелка прошла бы круг
	float GetSinceStrike() const { return SinceStrike; }  // секунд от последнего рывка
	int32 GetStrikeCount() const { return Strikes; }      // рывков (итогов скилл-чека) за этот приход: выросло — удар, дверь вздрагивает
	int32 GetMissCount() const { return Misses; }         // промахов: выросло — засов лязгнул
	int32 GetGreatCount() const { return Greats; }        // Great: выросло — засов сел в гнездо
	// Сколько он ломится в дверь (слушает в приход к двери): до звона последнего рывка, кольцо и хвост DoorTailSeconds.
	static float GetDoorListenSeconds(const FBalanceData& InBalance, const FMonsterData& Monster);

	// Рука
	bool IsReaching() const;               // приход с рукой слушает: взгляд к нему, голова — за курсором
	FVector2f GetHead() const { return Head; }  // голова, см от середины: X — вправо, Y — вверх
	FVector2f GetAim() const { return Aim; }    // куда тянется рука, в тех же осях
	float GetReach() const;                // насколько рука вытянута: 0 — у него, 1 — у лица

	// UTickableWorldSubsystem
	virtual void Tick(float DeltaTime) override { Advance(DeltaTime); }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UMonsterSystem, STATGROUP_Tickables); }

private:
	const FMonsterData* GetMonster() const;
	EMonsterVisit GetVisitKind(int32 Index) const;
	float GetWarnSeconds(int32 Index) const;
	float GetListenSeconds(int32 Index) const;
	float GetStartAt() const;      // секунд от ухода (до первого прихода — от начала вахты), когда начнётся следующий приход
	bool IsFinalOver() const;      // финал ночи: таймер дошёл до нуля — до рассвета он больше не придёт
	float PlanFinalGap() const;    // финал ночи: пауза перед следующим приходом, чтобы все оставшиеся успели до рассвета
	void AddNoise(float Amount);
	void StartState(EMonsterState NewState);
	FVector2f GetCalmCenter() const;
	float GetCalmRadius() const;
	static float GetCheckTime(const FMonsterData& Monster, int32 Index);  // секунд от начала слушания до звона перед рывком Index
	float GetNeedle() const;                 // стрелка кольца, что идёт; меньше нуля — кольца ещё нет
	void StartCheck();
	void FinishCheck(ECheckResult Result);   // итог: он рванул дверь
	void AdvanceHand(float DeltaSeconds);

	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	FBalanceData Balance;
	TArray<FWatchData> Watches;

	int32 SeenStarts = -1;      // вахта, для которой идёт расписание (UShipState::GetWatchStarts)
	EMonsterState State = EMonsterState::Away;
	float Timer = 0;            // секунд в текущем состоянии
	int32 Visit = 0;            // номер прихода с нуля
	int32 FirstVisit = 0;       // с какого прихода начинается вахта (ключ -Visit)
	float Noise = 0;            // от 0 до 1
	float Air = 1;              // запас воздуха, от 0 до 1
	FVector2f Cursor = FVector2f(640, 360);
	float SinceMoved = 1000;      // секунд с тех пор, как курсор сдвинулся
	bool bRestless = false;
	bool bGaze = false;
	bool bHoldingBreath = false;
	bool bBreathBlocked = false;  // после шумного вдоха: пока кнопку не отпустят, снова не задержать
	bool bHeard = false;          // учение: этот приход кончился тем, что он услышал игрока
	bool bVisited = false;        // за эту вахту он уже приходил (или начался финал): следующий приход — через GapNow
	float GapNow = 0;             // пауза до следующего прихода: GapSeconds, в финале ночи — по времени до рассвета
	bool bFinalPlanned = false;   // финал ночи начался, и пауза, что шла тогда, уже пересчитана под него
	int32 Repeats = 0;            // учение: сколько раз за ночь услышанный приход уже повторился

	FVector2f CalmAnchor = FVector2f::ZeroVector;  // где курсор был, когда он начал слушать: там стоит круг тишины

	float Bolt = 0;               // засов: доля хода, 0 — задвинут
	float BoltGoal = 0;           // куда он едет: промах выбивает его сразу, в гнездо он садится не быстрее BoltSharePerSecond
	int32 Loose = 0;              // промахов с последнего Great: засов вышел на столько делений
	int32 Checks = 0;             // звонов за этот приход: идёт кольцо Checks − 1
	float CheckZone = 0;          // начало белой зоны этого кольца
	ECheckResult CheckResult = ECheckResult::None;
	float CheckNeedle = 0;        // где стояла стрелка в миг итога
	float SinceResult = 0;
	int32 Strikes = 0;
	int32 Misses = 0;
	int32 Greats = 0;
	float SinceStrike = 1000;

	FVector2f HeadAnchor = FVector2f::ZeroVector;  // курсор, когда он начал тянуть руку: голова в середине
	FVector2f Head = FVector2f::ZeroVector;
	FVector2f Aim = FVector2f::ZeroVector;
	float HeadSpeed = 0;          // сглаженная скорость головы, см в секунду
};
