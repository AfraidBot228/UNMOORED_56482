#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"
#include "Voyage.generated.h"

class UCutsceneSystem;
class UNoteSystem;
class URadioSystem;
class URepairSystem;
class UShipState;
class UWatchDirector;

// Рейс, который можно продолжить («Продолжить» в главном меню): всё, что переживает вахты, на начало вахты WatchIndex.
// Пишется в начале каждой вахты; «Продолжить» кладёт это в состояние и системы и начинает ту же вахту.
// Тексты сюда не попадают: находка записана как «номер вахты:Id точки», шаг обучения — именем. Так рейс, сохранённый
// на одном языке, продолжается на другом.
USTRUCT()
struct FVoyageSave
{
	GENERATED_BODY()

	UPROPERTY() bool bActive = false;         // есть что продолжать
	UPROPERTY() int32 WatchIndex = 0;         // с этой вахты рейс продолжится
	UPROPERTY() TArray<FString> Finds;        // поднятое за рейс, по порядку: «номер вахты:Id точки»
	UPROPERTY() TArray<FString> Installed;    // FindId установленных деталей
	UPROPERTY() TArray<FString> Heard;        // Id сигналов, принятых целиком
	UPROPERTY() bool bAwakening = false;      // записка выполнена: после последней ночи — палата
	UPROPERTY() int32 NoteDone = 0;           // сколько строк записки зачёркнуто
	UPROPERTY() TArray<float> Knobs;          // ручки приёмника по порядку ERadioKnob: ручка держит положение и между сигналами
	UPROPERTY() float DialBearing = 0;        // ручка курса
	UPROPERTY() int32 Repairs = 0;            // починок за рейс: от их числа зависит неисправность в щитке
	UPROPERTY() TArray<float> BrokenWindows;  // куда смотрят разбитые окна
	UPROPERTY() TArray<FString> Learned;      // шаги обучения, которые игрок уже сделал (имена ETutorStep)
	// С какой ночи дверь может оказаться открытой (UCutsceneSystem::GetDoorNight); −1 — рейс записан раньше, чем она появилась:
	// ночь выбирается заново из тех, что ещё впереди
	UPROPERTY() int32 DoorNight = -1;
	UPROPERTY() bool bDoorSeen = false;       // открытую дверь уже заметили: за этот рейс больше не откроется
};

// Откуда берётся и куда кладётся рейс. Записки и сцен может не быть (тест без мира): их часть рейса тогда не трогается.
struct FVoyageCrew
{
	UShipState* Ship = nullptr;
	URadioSystem* Radio = nullptr;
	UWatchDirector* Director = nullptr;
	URepairSystem* Repair = nullptr;
	UNoteSystem* Note = nullptr;
	UCutsceneSystem* Cutscene = nullptr;
};

// Снимок рейса на начало вахты WatchIndex. Watches — вахты на языке игры: по ним находка узнаёт свою точку.
FVoyageSave MakeVoyageSave(const FVoyageCrew& Crew, const TArray<FWatchData>& Watches, int32 WatchIndex, const TSet<ETutorStep>& Learned);

// Положить рейс в состояние и системы (вахту после этого начинает UWatchDirector::StartWatch). Тексты находок
// и строки журнала берутся из Watches — на языке игры. OutLearned — выученные шаги обучения.
void ApplyVoyageSave(const FVoyageSave& Save, const FVoyageCrew& Crew, const TArray<FWatchData>& Watches, TSet<ETutorStep>& OutLearned);
