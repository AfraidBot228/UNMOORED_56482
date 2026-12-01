#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"
#include "Subsystems/WorldSubsystem.h"
#include "WatchDirector.generated.h"

class UShipState;

// Вахта — день или ночь. Сначала на ленте печатается объявление, потом игрок в любом порядке выполняет квоту.
enum class EWatchPhase : uint8
{
	Wake,     // побудка: на ленте печатается объявление утра или квота ночи
	Work,     // игрок выполняет квоту
	Summary,  // вахта окончена, на экране итог
};

// Чем кончилась вахта.
enum class EWatchEnd : uint8
{
	None,
	Done,    // квота выполнена: день закончен «Отбоем» или временем, ночь — своим финалом (таймер до рассвета), погоня — сразу
	Failed,  // время вышло раньше, чем выполнена квота: днём герой засыпает, ночью его находит монстр
};

// Действие из квоты вахты.
enum class ETask : uint8
{
	Signal,  // принять сигнал целиком, с текстом
	Course,  // дойти по курсу до точки
	Lift,    // поднять находку
	Repair,  // починить прибор
};
const int32 TaskCount = 4;

// Что игроку сделать дальше. По этому часы вахты пишут подсказку, а лента первого дня — обучение.
enum class ENextStep : uint8
{
	Listen,   // побудка: читать большой монитор
	Signal,   // поймать сигнал на посту «Эфир»
	Course,   // выбрать курс на посту «Курс»
	Ignition, // курс выбран, судно стоит: завести двигатель ключом (или починить)
	Moving,   // судно идёт
	Lift,     // судно у находки: опустить канат ручкой лебёдки
	Lifting,  // канат за бортом: ручкой — до дна к находке или обратно наверх
	Grab,     // канат на дне у находки или наверху с закрытым захватом: рычаг захвата
	Rest,     // квота дня выполнена: «Отбой»
	Repair,   // починить сломанный прибор
	Dawn,     // задачи ночи выполнены: дотянуть до рассвета (финал ночи)
	BreakFree,// кракен держит судно: завести двигатель ключом, когда хватка ослабнет
	None,     // ничего не нужно: ночь ещё идёт или вахта окончена
};

// Захват лебёдки на конце каната.
enum class EWinchHook : uint8
{
	Open,   // раскрыт
	Find,   // держит находку
	Empty,  // закрыт, но пуст: на дне ничего не было
};

// Удар кракена по расписанию вахты: по нему он замахивается заранее (AWhaleChase).
enum class EKrakenStrike : uint8
{
	Hull,   // поломка (Breaks): щупальце бьёт по корпусу
	Grip,   // хватка (Grips): щупальце обвивает нос и держит судно
};

// Ход вахты: побудка, квота, часы, путь по курсу, туман, подъём находки лебёдкой.
// Знает только состояние (UShipState) и данные. О приёмнике и щитке узнаёт из состояния (идёт ли приём — часы стоят):
// какие сигналы приняты, какие пеленги взяты и какие потребители запитаны.
//
// Рабочие величины вахты — где стоит судно, пройденный путь, канат и захват лебёдки, остаток времени, счёт квоты — живут здесь.
// Лебёдка — тоже здесь, а не отдельной системой: ей нужно знать, где стоит судно, а курсу — что канат за бортом.
// В UShipState уходит итог: выбранный курс, туман, находка, заряд и шум лебёдки, строка журнала.
UCLASS()
class UWatchDirector : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// Подключает систему к состоянию и данным. Вахта не идёт, пока не вызван StartWatch: его зовёт главное меню («Новая игра», «Продолжить»).
	void Setup(UShipState* InShip, const FBalanceData& InBalance, const TArray<FWatchData>& InWatches);

	// Ввод
	void ChooseCourse(const FString& RouteId);  // идти к этой точке; другой курс начинает путь заново
	void TurnCourseDial(float Degrees);         // ручку курса повели курсором: плюс — по часовой (курс растёт)
	void AcceptCourse();                        // кнопка «Принять»: идти курсом точки, на который села ручка
	void TurnCrank(float Degrees);             // ручку лебёдки повели курсором: плюс — по часовой (канат вниз), минус — вверх
	void PullWinchLever();                      // рычаг захвата: на дне — взять, наверху — отдать находку на борт (стрела несёт её в воронку)
	void Rest();                                // кнопка «Отбой»: закончить день, когда квота выполнена
	void StartWatch(int32 Index);
	void StartNextWatch();                      // кнопка на экране итога, когда квота выполнена
	void RestartWatch();                        // кнопка на экране итога после провала: та же вахта с начала
	// Сложность (настройка, 0 — лёгкая, 1 — средняя, 2 — тяжёлая): часы вахты — DurationSeconds × DifficultyTimeScales.
	// Сменили посреди вахты — оставшееся время пересчитано в той же доле от новых часов.
	void SetDifficulty(int32 Difficulty);

	// Один шаг времени. В игре его делает Tick, в тесте — сам тест.
	void Advance(float DeltaSeconds);

	// Вахта
	EWatchPhase GetPhase() const { return Phase; }
	EWatchEnd GetEndReason() const { return EndReason; }
	int32 GetWatchIndex() const { return WatchIndex; }
	bool IsLastWatch() const { return WatchIndex + 1 >= Watches.Num(); }
	const FWatchData& GetWatch() const { return Watches[WatchIndex]; }
	bool IsNight() const { return GetWatch().Night; }
	bool IsTutorial() const { return !GetWatch().Lessons.IsEmpty(); }  // вахта учит (первые два дня): у неё есть уроки в watches.json
	bool IsTimed() const { return GetWatch().DurationSeconds > 0; }  // у вахты есть часы; без них (учение) время не выходит
	// Монстр в финальной стадии (FMonsterData::Final). bAfter — сцена после вахты: после дня (сумерки и его сцена) она идёт
	// уже ночью — стадия следующей вахты.
	bool IsMonsterFinal(bool bAfter = false) const;
	// Ночь без часов (учение) обязана кончиться: после последнего прихода монстра рассвет ждёт задачу не дольше
	// RehearsalDawnSeconds. Так кончилась — вахта окончена, хотя квота и не выполнена.
	float GetTimeLeft() const { return TimeLeft; }
	// Финал ночи (задача 38): квота ночи (не погони) выполнена — часы вахты встали, до рассвета NightFinalSeconds (красный
	// таймер на мониторе). За это время проходят все оставшиеся приходы монстра; таймер дошёл до нуля, а монстра рядом нет —
	// ночь окончена, итог ждёт «Дальше». Пока монстр ждёт, когда закроют открытую дверь, таймер стоит.
	bool IsNightFinal() const { return FinalLeft >= 0; }
	float GetFinalLeft() const { return FinalLeft; }  // секунд до рассвета; меньше нуля — финала нет
	FString GetWakeText() const;                             // уже напечатанная часть побудки

	// Квота
	int32 GetDone(ETask Task) const;
	int32 GetNeeded(ETask Task) const;
	bool IsQuotaDone() const;
	bool CanRest() const { return Phase == EWatchPhase::Work && !IsNight() && IsQuotaDone(); }
	ENextStep GetNextStep() const;
	TArray<FString> GetLiftedTexts() const;  // находки, поднятые за эту вахту

	// Курс. Точки, к которым нужно идти (PathLength > 0), — в порядке Routes. Курс задаёт ручка курса: её ведут по кругу
	// (не быстрее CourseDialDegreesPerSecond, курсор уходит вперёд не дальше CourseDialLagDegrees), ближе
	// CourseCatchDegrees к известному курсу точки она на него садится, «Принять» — идти этим курсом.
	const TArray<FRouteData>& GetRoutes() const { return GetWatch().Routes; }
	const FRouteData* GetCourseRoute(int32 Index) const;  // nullptr — такой точки в вахте нет
	bool KnowsCourse(const FRouteData& Route) const;      // курс объявлен утром или пеленг сигнала взят
	int32 GetCourseBearing(const FRouteData& Route) const;
	bool CanChooseCourse(const FString& RouteId) const;
	float GetDialBearing() const { return DialBearing; }  // куда смотрит ручка курса, градусы от 0 до 360 по часовой
	void SetDialBearing(float Degrees) { DialBearing = FMath::Fmod(FMath::Fmod(Degrees, 360.f) + 360.f, 360.f); }  // рейс из сохранения (Game/Voyage)
	float GetDialAim() const { return DialBearing + DialLag; }  // куда её ведёт курсор: ручка туда ещё идёт
	const FRouteData* GetDialRoute() const;               // точка, на известный курс которой села ручка; nullptr — ни на чей
	bool CanAcceptCourse() const;                         // ручка на курсе точки, и этот курс можно выбрать
	bool IsMoving() const;                                // судно идёт: курс выбран, двигатель заведён ключом и цел
	float GetPathShare() const;                           // пройденная доля пути к выбранной точке, от 0 до 1
	bool IsCourseLost() const;                            // туман сбил курс, и он ещё не выбран заново
	const FString& GetHere() const { return Here; }       // точка, у которой стоит судно; пусто — открытое море

	// Погоня кита (последняя ночь)
	bool IsWhaleChase() const { return GetWatch().Whale.Enabled; }
	float GetWhaleGap() const { return WhaleGap; }        // насколько кит позади, в единицах пути
	bool IsWhaleCaught() const { return bWhaleCaught; }
	// Через сколько секунд следующий удар по расписанию этой вахты (поломка Breaks, хватка Grips)
	// и какой он; ударов больше нет — отрицательное число. По нему кракен замахивается заранее (AWhaleChase).
	float GetNextStrikeIn(EKrakenStrike* OutKind = nullptr) const;

	// Хватка кракена (Grips): судно стоит, двигатель заглох. Хватка то сжата, то ослаблена (GripSqueezeSeconds,
	// GripSlackSeconds); двигатель, заведённый ключом, пока она ослаблена, — рывок, на следующем сжатии он снова глохнет.
	// GripPulls рывков — судно вырвалось. Завёл, пока сжата, — двигатель не схватил, ключ не отвечает GripLockSeconds.
	bool IsGripped() const { return bGripped; }
	bool IsGripSlack() const;                                   // хватка ослаблена: сейчас заводить
	int32 GetGripPulls() const { return GripPulls; }            // рывков за эту хватку
	int32 GetGripFails() const { return GripFails; }            // заводил не вовремя, с начала игры: выросло — стартер провернул вхолостую
	int32 GetGripSqueezes() const { return GripSqueezes; }      // сжатий с начала игры: выросло — хватка сжалась (корпус стонет)
	bool IsStarterLocked() const { return StarterLock > 0; }

	// Подъём: опустить канат ручкой до дна, рычагом захватить, поднять ручкой, рычагом отдать находку на борт.
	// Ручка идёт за курсором сразу, барабан — за ней через храповик не быстрее CrankDegreesPerSecond: ручка уходит
	// вперёд барабана не дальше CrankLagDegrees, дальше храповик проскальзывает — трещит (ночью это шум), а канат
	// быстрее не идёт. Находка на борту сразу, а стрела ещё WinchUnloadSeconds относит её к воронке у окна:
	// пока она там, ручка стоит.
	bool CanLift() const;                                 // судно у точки, находка там ещё лежит
	bool IsLifted(const FString& RouteId) const { return LiftedRoutes.Contains(RouteId); }  // находка этой точки уже поднята
	bool CanTurnCrank() const;                            // лебёдка запитана и цела, судно стоит, стрела не у воронки
	bool CanPullWinchLever() const;                       // канат на дне или наверху с закрытым захватом
	bool IsWinchStowed() const { return RopeOut <= 0 && Hook == EWinchHook::Open; }  // канат выбран, захват раскрыт: можно идти
	float GetRopeShare() const;                           // доля каната за бортом: 0 — захват у блока, 1 — на дне
	float GetCrankAngle() const { return CrankAngle; }    // поворот ручки с начала игры, градусы по часовой
	float GetCrankSpeedShare() const;                     // скорость барабана от наибольшей, от 0 до 1
	float GetCrankLimit() const { return Balance.CrankDegreesPerSecond; }  // быстрее барабан не идёт: так ведёт ручку автопилот
	float GetCrankSlip() const { return CrankSlip; }      // сколько градусов ручки проскользнуло храповиком с начала игры
	bool IsUnloading() const { return UnloadLeft > 0; }   // стрела несёт находку к воронке и возвращается
	float GetUnloadShare() const;                         // доля этого пути: от 0 до 1
	FString GetHookedKey() const;                         // что в захвате у этой точки: FindId детали или Id точки вещи
	EWinchHook GetHook() const { return Hook; }

	FSimpleMulticastDelegate OnWatchFinished;

	// UTickableWorldSubsystem
	virtual void Tick(float DeltaTime) override { Advance(DeltaTime); }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UWatchDirector, STATGROUP_Tickables); }

private:
	const FRouteData* FindRoute(const FString& RouteId) const;
	bool HasArrived() const { return !PathRouteId.IsEmpty() && Here == PathRouteId; }
	float GetWakeSeconds() const;  // сколько печатается побудка
	void Finish(EWatchEnd Reason);
	void AdvanceWinch(float DeltaSeconds);
	void AdvanceDial(float DeltaSeconds);
	void AdvanceGrip(float DeltaSeconds);
	float GetSpeed() const;  // ход судна в единицах пути в секунду: вслепую (стекло залито) — малый
	float GetWinchNoise(float Loudness) const;  // маслёнка делает лебёдку тише

	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	FBalanceData Balance;
	TArray<FWatchData> Watches;

	int32 WatchIndex = 0;
	EWatchPhase Phase = EWatchPhase::Summary;  // до Setup вахта не идёт
	EWatchEnd EndReason = EWatchEnd::None;
	float TimeLeft = 0;
	float TimeScale = 1;           // часы вахты по сложности (SetDifficulty)
	float FinalLeft = -1;         // финал ночи: секунд до рассвета; меньше нуля — финала нет
	float WakeTime = 0;           // секунд с начала побудки
	FString Here;                 // точка, у которой стоит судно; пусто — открытое море
	FString PathRouteId;          // точка, к которой пройден путь Travelled
	float Travelled = 0;          // в единицах пути
	bool bWasMoving = false;      // судно шло в прошлом шаге: так заметно, что двигатель заглушили посреди пути
	int32 CoursesDone = 0;
	float WorkTime = 0;                // секунд с конца побудки: по ним приходят поломки посреди вахты
	float GoneTime = 0;                // секунд с тех пор, как монстр сделал все приходы: ночь без часов ждёт рассвета
	TArray<int32> BreaksDone;
	float WhaleGap = 0;
	bool bWhaleCaught = false;
	TArray<FString> LiftedRoutes;  // точки, где находка уже поднята за эту вахту
	float RopeOut = 0;             // метров каната за бортом
	EWinchHook Hook = EWinchHook::Open;
	float CrankLag = 0;            // на столько градусов ручка ушла вперёд барабана: барабан её догоняет
	float CrankAngle = 0;
	float CrankSlip = 0;
	float UnloadLeft = 0;          // секунд стреле до конца пути к воронке и обратно
	float CrankSpeed = 0;          // градусов в секунду на прошлом шаге
	float DialBearing = 0;         // ручка курса держит положение между вахтами, как ручка амплитуды
	float DialLag = 0;             // на столько градусов курсор ушёл вперёд ручки курса
	TArray<int32> GripsDone;
	bool bGripped = false;
	int32 GripCycle = 0;           // сжатие по счёту за эту хватку: оно берёт свою длину из GripSqueezeSeconds
	float GripTime = 0;            // секунд с начала этого сжатия (за ним — ослабление)
	int32 GripPulls = 0;
	int32 GripFails = 0;
	int32 GripSqueezes = 0;
	float StarterLock = 0;         // секунд, пока ключ не отвечает
	bool bEngineWas = false;       // двигатель был запитан в прошлом шаге: так заметно, что его завели
};
