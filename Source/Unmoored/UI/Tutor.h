#pragma once

#include "CoreMinimal.h"
#include "Bridge/Station.h"
#include "Data/GameData.h"
#include "Monster/MonsterSystem.h"
#include "Repair/RepairSystem.h"
#include "Watch/WatchDirector.h"

// У какого предмета стоит камера: шагам обучения важны только эти.
enum class ETutorSpot : uint8
{
	None,     // камера в центре кабины
	Monitor,  // большой монитор «Эфира»
	Door,     // дверь
	Other,    // любой другой предмет
};

// Всё, от чего зависит обучение, в одном кадре. Собирает контроллер игрока из систем и акторов.
struct FTutorMoment
{
	EWatchPhase Phase = EWatchPhase::Summary;
	ENextStep Next = ENextStep::None;
	bool bSummaryWaiting = false;           // итог на мониторе ждёт клавишу «Дальше»
	EStation Station = EStation::Course;    // к какому посту повёрнут взгляд
	ETutorSpot Spot = ETutorSpot::None;
	bool bPowered[ConsumerCount] = {};
	ERepairStep Repair[ConsumerCount] = {};  // Fine — прибор цел
	float Charge = 100;
	float LowCharge = 0;                    // LowChargeWarning
	bool bTripped = false;                  // щиток выбит на нуле заряда
	bool bAmplitudeSet = false;             // ручка амплитуды на своей цели
	bool bReceiving = false;                // волны совпали, идёт приём
	bool bShift = false;                    // волна-цель слышимого сигнала сейчас сдвигается (или экран о сдвиге предупреждает)
	bool bAirEmpty = false;                 // приёмник работает, а в эфире больше нечего ловить: на экранах помехи
	bool bSignalsDone = false;              // сигналы квоты приняты целиком
	bool bCourseNeeded = false;             // квоте нужен курс, и кнопку курса можно нажать
	bool bDialOnCourse = false;             // ручка курса на курсе точки, его можно принять
	bool bCourseChosen = false;
	bool bMoving = false;
	bool bArrived = false;                  // курсы квоты пройдены
	bool bCourseLost = false;               // туман сбил курс
	bool bCanLift = false;                  // судно у находки, она ещё на дне
	EWinchHook Hook = EWinchHook::Open;
	float RopeShare = 0;                    // 0 — захват у блока, 1 — на дне
	bool bLiftsDone = false;                // подъёмы квоты сделаны
	bool bInstallPending = false;           // поднятая деталь ещё не установлена
	bool bPartAtEyes = false;               // такая деталь у глаз у ящика «Инвентаря»
	bool bCarrying = false;                 // она унесена от ящика в руке
	bool bPlugging = false;                 // она входит в гнездо у двери
	bool bWiping = false;                   // щётки очистителя идут
	float BoxMotion = 0;                    // ящик «Инвентаря»: 0 — в столе, 2 — створка распахнута
	bool bInspecting = false;               // вещь из ящика у глаз
	EMonsterState Monster = EMonsterState::Away;
	int32 Visit = 0;                        // номер прихода с нуля
	bool bHeard = false;                    // учение: он услышал и уходит
	bool bSensesGaze = false;               // в этот приход он чувствует взгляд
	int32 GazeFromVisit = -1;
	bool bMidwayBreak = false;              // поломка посреди вахты ещё не починена
	bool bChase = false;                    // погоня кракена
	bool bNote = false;                     // записка лежит на стекле
	bool bGlimpse = false;                  // в иллюминаторе двери что-то идёт
	bool bChoice = false;                   // финал: выбор открыт
	bool bBang = false;                     // он ломится в дверь
	bool bReach = false;                    // он тянет руку к лицу (или идёт, чтобы тянуть)
	bool bGrip = false;                     // кракен держит судно
	bool bFinal = false;                    // финал ночи: задачи выполнены, красный таймер до рассвета
};

// Как шаг кончается. Action — игрок сделал (шаг запомнен, отмечен звуком и галочкой); Again — так же, но потом
// повторяется, когда снова к месту (деталь ждёт установки, приём встал — веди волну); Info — пояснение: держится ReadSeconds (его время считает
// контроллер); State — виден, пока к месту (монстр рядом), сам не кончается.
enum class ETutorKind : uint8
{
	Action,
	Again,
	Info,
	State,
};

ETutorKind GetTutorKind(ETutorStep Step);

// Шаг к месту сейчас: для него есть что делать (или что пояснить).
bool IsTutorStepOn(ETutorStep Step, const FTutorMoment& Moment);

// Шаг сделан. Пояснения и состояния так не кончаются: у них всегда false.
bool IsTutorStepDone(ETutorStep Step, const FTutorMoment& Moment);

// Действия, которые игрок сделал раньше, чем до них дошла очередь (повернулся к «Эфиру», пока печаталось объявление;
// включил приёмник сам), запоминаются молча: потом они не всплывут не к месту.
void LearnDoneSteps(const TArray<ETutorStep>& Notes, const TArray<ETutorStep>& Lessons, const FTutorMoment& Moment, TSet<ETutorStep>& Learned);

// Какой шаг показать: первое пояснение из Notes, которое к месту и ещё не выучено, иначе первый шаг Lessons вахты,
// который к месту, не сделан и не выучен (Again и State не выучиваются). None — молчать.
ETutorStep FindTutorStep(const TArray<ETutorStep>& Notes, const TArray<ETutorStep>& Lessons, const FTutorMoment& Moment, const TSet<ETutorStep>& Learned);

// Чью строку показать для шага: прибору шага не хватает тока — строку Power (о тумблере), он сломан — Broken (о щитке),
// иначе сам шаг. Обводка при этом ведёт к тумблеру или щитку (UI/Guide).
ETutorStep GetTutorLineStep(ETutorStep Step, const FTutorMoment& Moment);
