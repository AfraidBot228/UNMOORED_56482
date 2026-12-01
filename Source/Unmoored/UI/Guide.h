#pragma once

#include "CoreMinimal.h"
#include "Bridge/Station.h"
#include "Data/GameData.h"
#include "Repair/RepairSystem.h"
#include "Watch/WatchDirector.h"

// Прибор, к которому подсказка ведёт игрока. Его мягко пульсирующую подсветку и стрелку к посту показывает контроллер игрока.
enum class EGuideTarget : uint8
{
	None,          // подсказывать нечего или сейчас не время
	Monitor,       // побудка: читать большой монитор поста «Эфир»
	Knob,          // ручка длины волны
	AmplitudeKnob, // ручка амплитуды: она не на своей цели (у каждого сигнала своя, её настраивают раньше длины волны)
	NextKey,       // итог вахты на мониторе ждёт клавишу «Дальше»
	CourseDial,    // ручка курса: её — на курс точки
	CourseAccept,  // кнопка «Принять»: ручка уже на курсе точки
	Ignition,      // ключ зажигания: он же питание двигателя, поэтому и PowerSwitch с Consumer Engine
	Winch,         // ручка лебёдки
	WinchLever,    // рычаг захвата лебёдки
	Rest,          // «Отбой»
	PowerSwitch,   // тумблер питания потребителя Consumer
	RepairHatch,   // щиток под столом Consumer: подойти и открыть
	RepairSpare,   // запасной предохранитель в зажиме щитка Consumer
	RepairLever,   // рубильник щитка Consumer
	RepairFault,   // неисправность в щитке игрок ищет сам: подсветки нет, стрелка ведёт к посту
	// Цели шагов обучения (UI/Tutor)
	LookAt,        // повернуться к посту Station: только стрелка
	Exit,          // полоса выхода внизу кадра: пульсирует она сама
	ChargeGauge,   // колба заряда на посту Station
	NoiseGauge,    // шкала шума на посту Station
	PathGauge,     // шкала пути на посту «Курс»
	Socket,        // гнездо для деталей у двери: деталь в руке
	Wiper,         // кнопка очистителя
	Box,           // рычаг и ящик «Инвентаря»
};

// Всё, от чего зависит подсказка.
struct FGuideMoment
{
	ENextStep Step = ENextStep::None;       // что сделать дальше (UWatchDirector::GetNextStep)
	int32 WatchIndex = 0;
	int32 GuideWatches = 0;                 // в стольких первых вахтах подсказка видна всегда (balance.json)
	float IdleSeconds = 0;                  // сколько игрок ничего не делает
	float IdleHintSeconds = 0;              // после стольких секунд простоя подсказка видна в любой вахте
	bool bMonsterNear = false;              // монстр пришёл: подсказка не зовёт щёлкать, кроме тумблера шумного
	bool bLoud = false;                     // под током шумное, которое он слышит (UMonsterSystem::GetLoudDevice)
	EConsumer Loud = EConsumer::Light;      // что именно
	bool bAmplitudeSet = false;             // ручка амплитуды на своей цели: дальше ищут только длину волны
	bool bSummaryWaiting = false;           // вахта выполнена, итог на мониторе ждёт клавишу «Дальше»
	bool bPowered[ConsumerCount] = {};
	bool bTripped = false;                  // щиток выбит по нулю заряда: тумблеры и ключ не ответят, пока заряд не накопится
	ERepairStep Repair[ConsumerCount] = {};  // Fine — прибор цел
	bool bCourseFree = false;               // курс какой-то точки можно выбрать
	bool bDialOnCourse = false;             // ручка курса уже на нём: остаётся «Принять»
	ETutorStep Tutor = ETutorStep::None;    // шаг обучения на экране: он сам ведёт к своему прибору, без простоя
	EStation View = EStation::Course;       // к какому посту повёрнут взгляд: колба и шкала шума — на нём
	bool bBoxOpen = false;                  // ящик «Инвентаря» выехал: деталь берут из него, рычаг не нужен
};

struct FGuide
{
	EGuideTarget Target = EGuideTarget::None;
	EConsumer Consumer = EConsumer::Light;  // чей тумблер или чья починка
	EStation Station = EStation::Radio;     // пост прибора; при None не важен
};

// Куда вести игрока. Нужный прибор сломан — к его починке, обесточен — к тумблеру питания, а если щиток выбит по нулю
// заряда — к колбе заряда на его посту (ждать): так подсказка показывает и то, как исправить, а не только что делать. В первых вахтах подсказка видна всегда, потом — после простоя.
// Итог вахты на мониторе ждёт игрока — к клавише «Дальше» подсказка ведёт всегда. Шаг обучения на экране ведёт
// к своему прибору сразу (тумблер и щиток — так же, через ток и починку); шаг без прибора оставляет обычную подсказку.
// Монстр рядом — подсказка молчит, кроме одного: под током шумное, которое он слышит, — пульсирует его тумблер (у двигателя —
// ключ), в любой вахте и без простоя: лебёдка без дела тиха, и иначе игрок не узнал бы, чем шумит (задача 31).
FGuide ChooseGuide(const FGuideMoment& Moment);

// Стрелка к посту у края кадра: -1 — у левого, 1 — у правого, 0 — пост в кадре.
// Пост вне кадра, если взгляд (Yaw) отвернулся от него дальше чем на ArrowDegrees; стрелка — в сторону короткого поворота.
int32 GetGuideArrow(float Yaw, EStation Station, float ArrowDegrees);
