#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"
#include "Subsystems/WorldSubsystem.h"
#include "ShipState.generated.h"

// Сообщение, принятое приёмником. Text пуст, если игрок оборвал приём и взял только пеленг.
// bBearingKnown становится false, когда туман сбивает пеленги: текст остаётся услышанным, а пеленг надо брать заново.
struct FReceivedMessage
{
	FString SignalId;
	int32 Bearing = 0;  // −1 — у сигнала пеленга нет: он не ведёт ни к одной точке
	FString Text;
	bool bBearingKnown = true;
};

// Как монстр нашёл игрока: от этого — строка экрана гибели (и сцена перед ним у двери).
enum class ECatch : uint8
{
	None,
	Heard,    // услышал: шум дошёл до края
	Door,     // засов не выдержал, он вошёл
	Hand,     // рука нашла лицо
};

// Находка, поднятая лебёдкой.
struct FFind
{
	FString Text;
	FString FindId;  // деталь, которая меняет ночь; пусто — вещь из прошлого
};

// Строка судового журнала: оконченная вахта и что за неё поднято. Finds пуст, если ничего.
struct FWatchLog
{
	FString Title;
	FString Finds;
};

// Действие игрока, которое замечает записка. Пишут системы, которые обрабатывают ввод; забирает система записки.
enum class EPlayerAction : uint8
{
	RadioOff,
	RadioOn,
	LightOff,
	LightOn,
	StopMidway,  // рычаг хода опущен посреди пути
	EmptyLift,   // канат опущен до дна там, где ничего нет
	Knock,       // стук в дверь
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnChargeChanged, float /*Charge*/);

// Состояние игры — то, что переживает отдельное действие игрока и нужно нескольким системам.
// Читать — геттерами и делегатами, менять — только методами этого класса.
// Системы друг друга не вызывают: одна пишет сюда итог, другая его отсюда читает.
//
// Это подсистема мира: движок создаёт её вместе с миром и уничтожает вместе с ним. Чтобы начать игру
// заново, достаточно заново открыть карту — состояние и системы появятся чистыми, сбрасывать нечего.
UCLASS()
class UShipState : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	// Начало вахты: сбрасывает всё, что живёт одну вахту. Находки и журнал остаются на всю игру.
	// WatchIndex — номер вахты в watches.json: по нему монстр берёт расписание своей ночи.
	void StartWatch(float StartCharge, const TArray<EConsumer>& PoweredAtStart, const TArray<FString>& SignalsOnAir, int32 InWatchIndex = 0);
	void EndWatch() { bWatchActive = false; }  // вахта окончена: ночь больше не идёт
	bool IsWatchActive() const { return bWatchActive; }
	int32 GetWatchIndex() const { return WatchIndex; }
	int32 GetWatchStarts() const { return WatchStarts; }  // растёт с каждым началом вахты, в том числе той же заново

	// Ночь: монстр нашёл игрока — вахта проиграна. Шум, который сделали системы (искра в починке), ждёт монстра здесь.
	bool IsCaught() const { return Catch != ECatch::None; }
	ECatch GetCatch() const { return Catch; }
	void SetCaught(ECatch How = ECatch::Heard) { Catch = How; }
	bool IsMonsterGone() const { return bMonsterGone; }  // монстр сделал все приходы этой ночи (днём — сразу)
	void SetMonsterGone() { bMonsterGone = true; }
	bool IsMonsterNear() const { return bMonsterNear; }  // монстр подходит, слушает или уходит (и тревога перед приходом): события вахты ждут
	void SetMonsterNear(bool bNear) { bMonsterNear = bNear; }
	int32 GetMonsterVisitsLeft() const { return MonsterVisitsLeft; }  // сколько приходов этой ночи впереди (пишет монстр; до его первого шага — много)
	void SetMonsterVisitsLeft(int32 Left) { MonsterVisitsLeft = Left; }
	// Дверь открыта (задача 34, пишет система сцен): следующий приход не начинается. Monster due — его время пришло, и он ждёт,
	// пока дверь закроют (пишет монстр): система сцен закрывает её, как только её нет в кадре.
	bool IsDoorAjar() const { return bDoorAjar; }
	void SetDoorAjar(bool bAjar) { bDoorAjar = bAjar; }
	bool IsMonsterDue() const { return bMonsterDue; }
	void SetMonsterDue(bool bDue) { bMonsterDue = bDue; }
	// Ночь, которую ещё ждёт «дверь открыта» (пишет система сцен): в финале ночи монстр оставляет перед последним приходом паузу на неё.
	bool IsDoorAwaited() const { return bDoorAwaited; }
	void SetDoorAwaited(bool bAwaited) { bDoorAwaited = bAwaited; }
	bool IsQuotaDone() const { return bQuotaDone; }      // задачи вахты выполнены (пишет ход вахты)
	void SetQuotaDone(bool bDone) { bQuotaDone = bDone; }
	// Финал ночи (задача 38, пишет ход вахты): квота выполнена — до рассвета столько секунд; меньше нуля — финала нет.
	// Монстр раскладывает по ним оставшиеся приходы, система сцен — оставшиеся события вахты.
	bool IsNightFinal() const { return NightFinalLeft >= 0; }
	float GetNightFinalLeft() const { return NightFinalLeft; }
	void SetNightFinalLeft(float Seconds) { NightFinalLeft = Seconds; }
	bool IsUnderway() const { return bUnderway; }        // судно на ходу (пишет ход вахты): по этим часам проплывают вещи в море
	void SetUnderway(bool bOn) { bUnderway = bOn; }
	void MakeNoise(float Loudness) { PendingNoise += Loudness; }
	float TakeNoise() { const float Noise = PendingNoise; PendingNoise = 0; return Noise; }

	// Записка: действия игрока ждут здесь её систему; выполненная последовательность открывает «Пробуждение» до конца игры.
	void RecordAction(EPlayerAction Action) { PendingActions.Add(Action); }
	TArray<EPlayerAction> TakeActions() { return MoveTemp(PendingActions); }
	bool IsAwakening() const { return bAwakening; }
	void SetAwakening() { bAwakening = true; }

	// Провал вахты: находки, установки и записи журнала, сделанные за неё, пропадают. Дальше вахта начинается заново.
	void RollbackWatch();

	// Заряд батареи. Расход записывается на потребителя: по этим числам экран итога показывает, куда ушёл заряд.
	float GetCharge() const { return Charge; }
	void AddCharge(float Amount, float Max);             // выше Max не поднимает, но и запас сверх Max не срезает
	void SpendCharge(EConsumer Consumer, float Amount);  // ниже нуля заряд не опускается
	float GetSpent(EConsumer Consumer) const { return Spent[int32(Consumer)]; }
	FOnChargeChanged OnChargeChanged;

	// Щиток: какие потребители запитаны
	bool IsPowered(EConsumer Consumer) const { return Powered[int32(Consumer)]; }
	void SetPowered(EConsumer Consumer, bool bOn) { Powered[int32(Consumer)] = bOn; }

	// Поломки: сломанный прибор не работает и не тратит заряд, даже если запитан. Живут одну вахту.
	bool IsBroken(EConsumer Consumer) const { return Broken[int32(Consumer)]; }
	bool IsWorking(EConsumer Consumer) const { return Powered[int32(Consumer)] && !Broken[int32(Consumer)]; }
	void Break(EConsumer Consumer) { Broken[int32(Consumer)] = true; }
	void Repair(EConsumer Consumer);
	int32 GetRepairsDone() const { return RepairsDone; }  // сколько поломок починено за вахту

	// Эфир: сигналы этой вахты и принятые сообщения в порядке приёма
	bool IsOnAir(const FString& SignalId) const { return AirSignals.Contains(SignalId); }
	const TArray<FReceivedMessage>& GetMessages() const { return Messages; }
	const TArray<FString>& GetHeardSignals() const { return HeardSignals; }  // сигналы, принятые целиком за всю игру
	bool KnowsBearing(const FString& SignalId) const;
	void AddMessage(const FReceivedMessage& Message);  // повторный приём того же сигнала возвращает пеленг и дополняет текст
	void LoseBearings();                               // пеленги и курс потеряны, услышанные тексты остаются
	FSimpleMulticastDelegate OnBearingsLost;           // также в начале вахты
	bool IsReceiving() const { return bReceiving; }   // идёт расшифровка: волны совпали — часы вахты стоят
	void SetReceiving(bool bOn) { bReceiving = bOn; }

	// Курс: точка (FRouteData::Id), к которой идёт судно. Пустая строка — курс не выбран.
	const FString& GetCourse() const { return Course; }
	void SetCourse(const FString& RouteId) { Course = RouteId; }

	// Условия среды: туман усиливает дрейф сигналов
	bool IsFog() const { return bFog; }
	float GetDriftMultiplier() const { return DriftMultiplier; }
	void SetFog(float InDriftMultiplier);
	void ClearFog() { bFog = false; DriftMultiplier = 1; }

	// Добытое за всю игру. Деталь с FindId меняет ночь, но только установленная — вставленная в гнездо у двери:
	// системы спрашивают IsInstalled. Установить можно поднятую деталь, один раз — дальше она работает всегда.
	const TArray<FFind>& GetFinds() const { return Finds; }
	void AddFind(const FFind& Find) { Finds.Add(Find); }
	bool HasFind(const FString& FindId) const;
	bool IsInstalled(const FString& FindId) const { return Installed.Contains(FindId); }
	void Install(const FString& FindId);  // не поднятая или уже установленная — ничего
	const TArray<FString>& GetInstalled() const { return Installed; }  // FindId установленных деталей, по порядку установки

	// «Продолжить» в главном меню: рейс из сохранения — всё, что переживает вахты (Game/Voyage). Вахту после этого
	// начинает ход вахты (StartWatch): он же запомнит, с чего она началась.
	void RestoreVoyage(const TArray<FFind>& InFinds, const TArray<FString>& InInstalled, const TArray<FString>& InHeard,
		const TArray<FWatchLog>& InLog, bool bInAwakening);

	// Судовой журнал: по строке на оконченную вахту, за всю игру.
	const TArray<FWatchLog>& GetWatchLog() const { return WatchLog; }
	void AddWatchLog(const FWatchLog& Entry) { WatchLog.Add(Entry); }

private:
	float Charge = 0;
	float Spent[ConsumerCount] = {};
	bool Powered[ConsumerCount] = {};
	bool Broken[ConsumerCount] = {};
	int32 WatchIndex = 0;
	int32 WatchStarts = 0;
	bool bWatchActive = false;
	ECatch Catch = ECatch::None;
	bool bMonsterGone = false;
	bool bMonsterNear = false;
	int32 MonsterVisitsLeft = MAX_int32;
	bool bDoorAjar = false;
	bool bMonsterDue = false;
	bool bDoorAwaited = false;
	bool bQuotaDone = false;
	float NightFinalLeft = -1;
	bool bUnderway = false;
	float PendingNoise = 0;
	TArray<EPlayerAction> PendingActions;
	bool bAwakening = false;
	int32 RepairsDone = 0;
	TArray<FString> AirSignals;
	TArray<FReceivedMessage> Messages;
	bool bReceiving = false;
	FString Course;
	bool bFog = false;
	float DriftMultiplier = 1;
	TArray<FFind> Finds;
	TArray<FWatchLog> WatchLog;
	TArray<FString> Installed;    // FindId установленных деталей в порядке установки
	int32 FindsAtWatchStart = 0;  // сколько было в начале вахты: до стольких RollbackWatch и обрежет
	int32 InstalledAtWatchStart = 0;
	int32 LogAtWatchStart = 0;
	TArray<FString> HeardSignals;
	int32 HeardAtWatchStart = 0;
};
