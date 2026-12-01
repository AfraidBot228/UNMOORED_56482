#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GameData.generated.h"

// Все игровые числа и тексты лежат в Content/Data/*.json. Имена полей в файлах совпадают с именами полей
// структур ниже буква в букву. Каждое поле обязательно: без него файл не загрузится, а лог назовёт пропуск.

// Потребитель заряда: у каждого свой тумблер на щитке.
UENUM()
enum class EConsumer : uint8
{
	Light,   // лампа рубки
	Radio,   // приёмник
	Engine,  // двигатель
	Winch,   // лебёдка
};
const int32 ConsumerCount = 4;

// Уровни сложности (настройка FGameSettings::Difficulty): 0 — лёгкая, 1 — средняя, 2 — тяжёлая.
const int32 DifficultyCount = 3;

// Один радиосигнал из signals.json. Частоты и дрейф — в делениях шкалы приёмника.
USTRUCT()
struct FSignalData
{
	GENERATED_BODY()

	UPROPERTY() FString Id;
	UPROPERTY() float Frequency = 0;       // середина сигнала на шкале
	UPROPERTY() float Amplitude = 0;       // цель ручки амплитуды: у каждого сигнала своя, не дрейфует (задача 47)
	UPROPERTY() float Strength = 0;        // от 0 до 1: какая доля дальности слышимости достаётся сигналу (слабый слышно ближе)
	UPROPERTY() float DriftAmplitude = 0;  // на сколько делений сигнал уходит в каждую сторону
	UPROPERTY() float DriftPeriod = 0;     // секунд на одно полное колебание
	UPROPERTY() float DecodeSeconds = 0;   // сколько секунд держать сигнал в зелёной зоне
	UPROPERTY() int32 Bearing = 0;         // пеленг в градусах — курс точки, которая ссылается на сигнал; −1 — сигнал никуда не ведёт
	UPROPERTY() FString Text;
	UPROPERTY() bool Optional = false;     // необязательное послание: если собраны все такие, финал меняется
};

USTRUCT()
struct FSignalList
{
	GENERATED_BODY()

	UPROPERTY() TArray<FSignalData> Signals;
};

// Где существо может стоять на палубе днём: как у фигуры сцены — направление и расстояние от игрока, высота узла от пола.
USTRUCT()
struct FSightingPlaceData
{
	GENERATED_BODY()

	UPROPERTY() float Yaw = 0;
	UPROPERTY() float Distance = 0;
	UPROPERTY() float Height = 0;
};

// Существо на палубе (задача 33, UCutsceneSystem): в вахту с SightingChance, в случайный момент между FromSeconds и ToSeconds,
// оно вдруг стоит в окне (боковом или иллюминаторе двери), куда игрок вот-вот посмотрит, и, увиденное, рассыпается.
// Пока игрок не поворачивается к окну, оно ждёт.
USTRUCT()
struct FSightingData
{
	GENERATED_BODY()

	UPROPERTY() float FromSeconds = 0;           // часы вахты с её начала: раньше этого не бывает
	UPROPERTY() float ToSeconds = 0;             // и момент выбирается не позже этого
	UPROPERTY() float LeadDegrees = 0;           // появляется за краем кадра не дальше стольких градусов от него
	UPROPERTY() float TurnDegreesPerSecond = 0;  // взгляд поворачивается к нему не медленнее — значит, вот-вот посмотрит
	UPROPERTY() float WaitSeconds = 0;           // не увидели за столько — уходит (только вне кадра) и ждёт нового взгляда
	UPROPERTY() float BeatSeconds = 0;           // увидели — стоит ещё столько и рассыпается
	UPROPERTY() float SeenShare = 0;             // увидели: середина тела в такой средней доле кадра по ширине
	UPROPERTY() float ClearSeconds = 0;          // за столько до мини-игры по расписанию (Grips) не появляется
	UPROPERTY() TArray<FSightingPlaceData> Places;
};

// Числа баланса из balance.json. Заряд — в единицах батареи, время — в секундах.
USTRUCT()
struct FBalanceData
{
	GENERATED_BODY()

	// Заряд батареи и щиток
	UPROPERTY() float ChargeMax = 0;
	UPROPERTY() float GeneratorChargePerSecond = 0;   // генератор копит заряд всегда
	UPROPERTY() float LightChargePerSecond = 0;       // расход запитанного потребителя, у каждого свой
	UPROPERTY() float RadioChargePerSecond = 0;       // у приёмника — пока он только слушает эфир; расшифровка — сверху (DecodeChargePerSecond)
	UPROPERTY() float EngineChargePerSecond = 0;      // у двигателя — на ходу
	UPROPERTY() float EngineIdleChargePerSecond = 0;  // двигатель заведён, а судно стоит: холостой ход тянет мало
	UPROPERTY() float WinchChargePerSecond = 0;       // у лебёдки — пока крутится барабан, при наибольшей скорости ручки
	UPROPERTY() float BreakerResetCharge = 0;         // заряд на нуле отключает щиток; включить снова можно с этого заряда
	UPROPERTY() float LowChargeWarning = 0;           // ниже этого заряда лампы у тумблеров мигают, а свет кабины тускнеет
	UPROPERTY() float DecodeChargePerSecond = 0;      // добавка к расходу приёмника, пока идёт расшифровка
	UPROPERTY() TArray<float> DrainLamps;             // лампы расхода на колбе (задача 43): с какого расхода сверх выработки (заряд в секунду) горят синяя, жёлтая, красная

	// Шкала и ручка приёмника
	UPROPERTY() float ScaleMin = 0;
	UPROPERTY() float ScaleMax = 0;
	UPROPERTY() float KnobStart = 0;
	UPROPERTY() float KnobTurnPerScreenWidth = 0;     // делений шкалы за протяжку мыши во всю ширину экрана
	UPROPERTY() float KnobDivisionsPerSecond = 0;     // быстрее ручка не поворачивается: лишнее движение мыши пропадает

	// Приём, всё в делениях шкалы: расстояние между ручкой и сигналом
	UPROPERTY() float HearRange = 0;           // дальше этого сигнала не слышно, один шум
	UPROPERTY() float GreenZoneHalfWidth = 0;  // ближе этого идёт расшифровка
	UPROPERTY() float BreakTolerance = 0;      // дальше этого захваченный сигнал срывается

	// Расшифровка, в долях от полной
	UPROPERTY() float RollbackShare = 0;       // какую часть расшифрованного отнимает срыв
	UPROPERTY() float BearingShare = 0;        // после какой доли известен пеленг; дальше печатается текст

	// Сдвиг волны-цели во время приёма: на этих долях расшифровки экран предупреждает, через ShiftWarnSeconds цель за
	// ShiftSeconds уходит на ShiftDivisions делений (первый раз — к середине шкалы, следующий — обратно), и её догоняют ручкой
	UPROPERTY() TArray<float> ShiftAt;
	UPROPERTY() float ShiftDivisions = 0;
	UPROPERTY() float ShiftWarnSeconds = 0;
	UPROPERTY() float ShiftSeconds = 0;

	// Вахта
	UPROPERTY() float WakeCharsPerSecond = 0;    // скорость печати побудки на ленте, букв в секунду
	UPROPERTY() float WakeHoldSeconds = 0;       // сколько побудка остаётся на ленте после печати
	UPROPERTY() float EngineSpeed = 0;           // единиц пути в секунду

	// Ручка курса: курсор водит по кругу вокруг её оси, градус ручки — градус курса
	UPROPERTY() float CourseDialDegreesPerSecond = 0;  // быстрее ручка не крутится: быстрые круги мышью ничего не дают
	UPROPERTY() float CourseDialLagDegrees = 0;        // на столько курсор может уйти вперёд ручки; лишние круги пропадают
	UPROPERTY() float CourseCatchDegrees = 0;          // ближе этого к известному курсу ручка садится на него

	// Лебёдка: ручкой канат идёт до дна и обратно, рычагом захват берёт находку на дне и отдаёт её на борт наверху
	UPROPERTY() float WinchDepth = 0;             // метров каната до дна
	UPROPERTY() float CrankMetresPerTurn = 0;     // каната за оборот ручки
	UPROPERTY() float CrankDegreesPerSecond = 0;  // быстрее барабан не крутится: быстрые круги мышью ничего не дают
	UPROPERTY() float CrankLagDegrees = 0;        // на столько ручка может уйти вперёд барабана; дальше храповик проскальзывает
	UPROPERTY() float WinchUnloadSeconds = 0;     // стрела относит поднятую находку к воронке у окна и возвращается

	// Починка в щитке под столом
	UPROPERTY() float RepairLockSeconds = 0;     // искра после ошибки: столько секунд щиток не отвечает
	UPROPERTY() float RepairHoldSeconds = 0;     // сколько тянуть рубильник вверх, пока он не встанет

	// Монстр ночью: шум, пока он слушает. Шкала шума — от 0 до 1, на единице монстр находит игрока
	UPROPERTY() float MouseNoisePerSecond = 0;   // мышь ведут за кругом тишины (FMonsterData::CalmRadius); стоящая не шумит
	UPROPERTY() float ClickNoise = 0;            // щелчок по прибору
	UPROPERTY() float EngineNoisePerSecond = 0;  // двигатель запитан
	UPROPERTY() float WinchNoisePerSecond = 0;   // лебёдка запитана
	UPROPERTY() float CrankNoisePerSecond = 0;   // ручка скрипит, барабан гремит: при наибольшей скорости ручки
	UPROPERTY() float WinchLeverNoise = 0;       // рычаг захвата лебёдки, сверх щелчка
	UPROPERTY() float CrankSlipNoisePerTurn = 0; // храповик ручки лебёдки трещит: за оборот ручки, проскользнувший мимо барабана
	UPROPERTY() float RadioNoisePerSecond = 0;   // приёмник запитан: шипит
	UPROPERTY() float BreathNoisePerSecond = 0;  // игрок дышит (правая кнопка мыши не зажата)
	UPROPERTY() float GaspNoise = 0;             // воздух кончился: шумный вдох
	UPROPERTY() float GazeNoisePerSecond = 0;    // игрок смотрит на монстра
	UPROPERTY() float SparkNoise = 0;            // искра при ошибке в починке
	UPROPERTY() float NoiseDecayPerSecond = 0;   // пока монстр не слушает, шум спадает
	UPROPERTY() float AirSeconds = 0;            // столько можно не дышать
	UPROPERTY() float AirRecoverSeconds = 0;     // за столько воздух восстанавливается полностью
	UPROPERTY() float MonsterLeaveSeconds = 0;   // столько монстр уходит
	UPROPERTY() int32 RehearsalRepeats = 0;      // учение (FMonsterData::Rehearsal): столько раз за ночь услышанный приход повторяется
	UPROPERTY() float RehearsalDawnSeconds = 0;  // ночь без часов: после последнего прихода рассвет ждёт задачу не дольше этого
	// Финал ночи (задача 38): квота ночи выполнена — на мониторе красный таймер до рассвета, за него проходят все оставшиеся
	// приходы монстра (UMonsterSystem раскладывает их по времени, что осталось), потом всё стихает и ждёт «Дальше». Не в погоне
	UPROPERTY() float NightFinalSeconds = 0;        // таймер: от выполненной квоты до рассвета
	UPROPERTY() float NightFinalMinGapSeconds = 0;  // пауза перед приходом в финале не короче: в ней ещё и нарастание DreadSeconds
	UPROPERTY() float NightFinalQuietSeconds = 0;   // столько тихо от ухода последнего прихода до конца таймера
	UPROPERTY() float NightFinalDoorGapSeconds = 0; // ночь, которую ждёт «дверь открыта»: пауза перед последним приходом не короче — её окно
	UPROPERTY() float GazeHalfAngle = 0;         // монстр ближе к середине кадра, чем на столько градусов, — игрок смотрит на него

	// Монстр: нарастание перед приходом и мини-игры приходов (UMonsterSystem). Дверь — приход DoorVisit, рука — HandVisit
	UPROPERTY() float DreadSeconds = 0;          // за столько до прихода слышно, откуда он идёт, лампа садится, дыхание чаще
	UPROPERTY() float DoorWarnSeconds = 0;       // приход к двери: лезет через кормовой фальшборт и идёт по корме к двери
	// Скилл-чек у двери (задача 42): каждый рывок — кольцо; стрелка от 12 часов по часовой, зона — числа ночи (FMonsterData)
	UPROPERTY() float DoorCheckLeadSeconds = 0;  // от предупредительного звона до кольца
	UPROPERTY() float DoorZoneFromDegrees = 0;   // белая зона — случайно, не раньше этого угла от 12 часов (120 — 4 часа)
	UPROPERTY() float DoorZoneToDegrees = 0;     // и кончается не позже этого (330 — 11 часов)
	UPROPERTY() float DoorTailSeconds = 0;       // после последнего кольца он слушает ещё столько и уходит
	UPROPERTY() float DoorMissNoise = 0;         // промах: засов лязгнул — это слышно
	UPROPERTY() float BoltSharePerSecond = 0;    // засов садится в гнездо (Great, он ушёл): доля хода в секунду
	UPROPERTY() float HandReachSeconds = 0;      // рука тянется к лицу столько, от начала слушания
	UPROPERTY() float HandGraspSeconds = 0;      // и столько шарит у лица: голова ближе HandTouchCm к руке — нашёл
	UPROPERTY() float HandAimCmPerSecond = 0;    // рука ведёт за головой не быстрее
	UPROPERTY() float HandTouchCm = 0;
	UPROPERTY() float HeadLeanCm = 0;            // голова отклоняется от середины не дальше
	UPROPERTY() float HeadQuietCmPerSecond = 0;  // голова двигается быстрее — шум
	UPROPERTY() float HeadNoisePerSecond = 0;

	// Мини-игра: кракен держит судно (Grips вахты) — рывок ключом зажигания
	UPROPERTY() TArray<float> GripSqueezeSeconds;      // кракен держит судно: хватка сжата столько перед каждым ослаблением, по кругу
	UPROPERTY() float GripSlackSeconds = 0;            // столько хватка ослаблена: ключ заводит двигатель, судно рвётся вперёд
	UPROPERTY() int32 GripPulls = 0;                   // столько рывков — и судно вырвалось
	UPROPERTY() float GripLockSeconds = 0;             // завёл, пока хватка сжата, — двигатель не схватил, столько ключ не отвечает

	// Детали, которые меняют ночь
	UPROPERTY() float FeltClickMultiplier = 0;          // войлок: щелчки тише
	UPROPERTY() float OilcanNoiseMultiplier = 0;        // маслёнка: двигатель и лебёдка тише
	UPROPERTY() float PocketWatchExtraWarnSeconds = 0;  // карманные часы: предупреждение раньше
	UPROPERTY() float BatteryNightCharge = 0;           // запасная батарея: заряда в начале ночи больше, и сверх ChargeMax
	UPROPERTY() float ScarfAirMultiplier = 0;           // тёплый шарф: воздуха больше

	// Дверь открыта (UCutsceneSystem, задача 34): раз за рейс, в ночь OpenDoor, после последнего прихода монстра
	UPROPERTY() float DoorAjarAfterSeconds = 0;         // столько секунд он уже ушёл совсем — «под конец ночи»
	UPROPERTY() TArray<FString> DoorAjarFrom;           // откуда двери не видно — только там она и откроется: посты (как EStation) и Hatch — щиток под столом
	UPROPERTY() float DoorSeenFrameShare = 0;           // середина проёма в такой средней доле кадра — дверь замечена

	// Существо рассыпается (задача 33): на палубе днём (Sighting) и когда сцена прервалась при нём (выбор в финале) — за столько
	UPROPERTY() float CrumbleSeconds = 0;
	UPROPERTY() FSightingData Sighting;

	// Кабина
	UPROPERTY() float TurnDegreesPerSecond = 0;  // поворот взгляда, когда курсор у самого левого или правого края кадра
	UPROPERTY() float TiltDegreesPerSecond = 0;  // наклон взгляда, когда курсор у самого верхнего или нижнего края
	UPROPERTY() float IdleHintSeconds = 0;       // столько секунд без действий — подсказка видна в любой вахте, строка обучения повторяется
	UPROPERTY() int32 GuideWatches = 0;          // с обучением в стольких первых вахтах нужный прибор подсвечен всегда, дальше — после IdleHintSeconds простоя
	UPROPERTY() float LookEaseSeconds = 0;       // за столько секунд поворот взгляда набирает и теряет скорость: курсор ушёл от края — взгляд доезжает

	// Сложность (настройка): часы вахты (DurationSeconds) умножаются на число её уровня — лёгкая, средняя, тяжёлая
	UPROPERTY() TArray<float> DifficultyTimeScales;
};

// Голос реплики из sound.json: откуда звучит её запись.
USTRUCT()
struct FVoiceData
{
	GENERATED_BODY()

	UPROPERTY() FString Id;                // radio, hero, creature, doctor, nurse
	UPROPERTY() bool Radio = false;        // звучит из динамика приёмника: тихо у других постов, полоса динамика
};

// Громкость записи звука события из sound.json.
USTRUCT()
struct FEffectData
{
	GENERATED_BODY()

	UPROPERTY() FString Id;                // имя записи: Content/Data/Sounds/<Id>.wav
	UPROPERTY() float Db = 0;              // у записи 0 — уровень, до которого её выровнял Tools/prepare_sounds.py
};

// Микс звука из sound.json: громкости голосов и то, как звучит приёмник. На ход игры не влияет.
// Громкость — в децибелах: −6 — вдвое тише, −20 — вдесятеро. У записи 0 — уровень, до которого её выровнял
// Tools/prepare_sounds.py (петли — −20 дБ RMS, разовые звуки — пик −1 дБ); у синтеза 0 — голос во всю шкалу.
// Звук ползуна — монстра финальной стадии (Bridge/CrawlerBody): те же записи, что у монстра, по-своему. Доли — от строки
// записи в Effects; скорость записи — выше короче и выше, ниже — глуше и ниже.
USTRUCT()
struct FCrawlerSoundData
{
	GENERATED_BODY()

	UPROPERTY() float StepShare = 0;        // лапа встала: стук когтей (запись latch)
	UPROPERTY() float StepRateMin = 1;      // каждый стук — своей скоростью от сих
	UPROPERTY() float StepRateMax = 1;      // до сих
	UPROPERTY() float ThudShare = 0;        // задняя лапа встала: глухой удар веса (запись hull_hit)
	UPROPERTY() float ThudRate = 1;
	UPROPERTY() float BreathRate = 1;       // дыхание (петля monster_breath) медленнее — ниже и хриплее
	UPROPERTY() float RattleShare = 0;      // удар в дверь — засов дребезжит в скобах (запись bolt)
	UPROPERTY() float ScrapeShare = 0;      // перед ударом когти скребут по двери (запись glass_squeak)
	UPROPERTY() float ScrapeRate = 1;
};

USTRUCT()
struct FSoundData
{
	GENERATED_BODY()

	UPROPERTY() float MasterFadeInSeconds = 0;  // на старте звук проявляется за столько секунд, как картинка из темноты
	UPROPERTY() float GainRampSeconds = 0;      // громкость голоса проходит путь от тишины до полной не быстрее, чем за это время
	UPROPERTY() float PeakLimitDb = 0;          // сумма голосов мягко ограничена этим уровнем: громче не бывает ничего

	// Фон кабины: звучит всегда, и в меню
	UPROPERTY() float WaterDb = 0;              // вода о борт
	UPROPERTY() float WindDb = 0;               // ветер снаружи
	UPROPERTY() float CreaksDb = 0;             // скрипы корпуса
	UPROPERTY() float HumDb = 0;                // гул электрики, пока запитан свет
	UPROPERTY() float HumLowChargeDb = 0;       // при низком заряде гул тише на столько: свет тускнеет, и он вместе с ним

	// Эфир звучит из динамика приёмника, только пока приёмник запитан.
	UPROPERTY() float RadioNoiseDb = 0;         // шум, когда сигнала не слышно; по мере настройки он затихает
	UPROPERTY() float RadioToneDb = 0;          // тон, когда ручка точно на сигнале (синтез: он следует за ручкой)
	UPROPERTY() float RadioHighpassHz = 0;      // полоса маленького динамика: ниже и выше неё звук срезан
	UPROPERTY() float RadioLowpassHz = 0;
	UPROPERTY() float RadioFadeDb = 0;          // шум эфира медленно плывёт: то тише на столько, то громче
	UPROPERTY() float RadioAwayDb = 0;          // игрок лицом к другому посту: приёмник слышен тише на столько

	// Двигатель и лебёдка
	UPROPERTY() float EngineIdleDb = 0;         // запитан, судно стоит: холостой ход
	UPROPERTY() float EngineMovingDb = 0;       // судно идёт
	UPROPERTY() float EngineRampSeconds = 0;    // за столько секунд двигатель набирает или сбрасывает обороты, заводится или глохнет
	UPROPERTY() float WinchDb = 0;              // барабан лебёдки при наибольшей скорости ручки; тише — тише

	// Разовые звуки
	UPROPERTY() float ClickDb = 0;              // тумблер или кнопка
	UPROPERTY() float CrackleDb = 0;            // треск срыва приёма, из динамика приёмника (синтез)
	UPROPERTY() float BreakerDb = 0;            // щиток отключился на нуле заряда: щелчок автомата...
	UPROPERTY() float AlarmDb = 0;              // ...и два тихих гудка (синтез)
	UPROPERTY() float StarterDb = 0;            // стартер: ключ зажигания завёл двигатель (синтез)
	UPROPERTY() float SpotlightDb = 0;          // искра при ошибке в починке (запись включения прожектора)
	UPROPERTY() float ChimeDb = 0;              // шаг обучения сделан: два тихих тона (синтез)
	UPROPERTY() float NoticeDb = 0;             // на большом мониторе новое (сообщение, задача, подсказка): короткий тон у монитора (синтез)
	UPROPERTY() float NoticeMinSeconds = 0;     // не чаще, чем раз в столько секунд: новости одна за другой — одним звуком
	UPROPERTY() float StartleDb = 0;            // дверь открыта, и игрок её заметил: резкий аккорд струнных и удар низа (синтез)
	UPROPERTY() float CrumbleDb = 0;            // существо рассыпается (задача 33): тихий шорох осыпания (синтез), снаружи — через стекло

	// Меню и прибор паузы. Щелчки — записи тумблера и щелчка со своей скоростью, остальное — синтез.
	UPROPERTY() float UiHoverDb = 0;            // курсор встал на строку меню
	UPROPERTY() float UiPressDb = 0;            // нажали
	UPROPERTY() float UiBackDb = 0;             // закрыли окно, отказались
	UPROPERTY() float UiSlideDb = 0;            // ползунок прошёл деление
	UPROPERTY() float DeviceRustleDb = 0;       // прибор паузы подняли или опустили: шорох руки
	UPROPERTY() float LcdTickDb = 0;            // ЖК прибора пытается включиться: щелчки реле
	UPROPERTY() float LcdOnDb = 0;              // включился...
	UPROPERTY() float LcdOffDb = 0;             // ...и погас
	UPROPERTY() float LcdHumDb = 0;             // гудит, пока светится
	UPROPERTY() float GreyWaveDb = 0;           // от прибора расходится серость: низкий глухой толчок
	UPROPERTY() float PauseHushDb = 0;          // под паузой мир тише на столько...
	UPROPERTY() float PauseLowpassHz = 0;       // ...и без верха: выше этого срезано
	UPROPERTY() float PauseHushSeconds = 0;     // глохнет и оживает за столько

	// Главное меню — вид снаружи, в шторм
	UPROPERTY() float StormWindDb = 0;          // ветер громче на столько (при Wind этапа 1; порывами)
	UPROPERTY() float StormWaterDb = 0;         // и вода
	UPROPERTY() float MenuStaticShare = 0;      // шёпот помех из рубки: доля шума эфира...
	UPROPERTY() float MenuToneShare = 0;        // ...и чей-то тон в нём, изредка
	UPROPERTY() float MenuHornMinSeconds = 0;   // далёкий гудок — через случайное время от Min до Max
	UPROPERTY() float MenuHornMaxSeconds = 0;
	UPROPERTY() float MenuGroanMinSeconds = 0;  // стон корпуса
	UPROPERTY() float MenuGroanMaxSeconds = 0;

	// Направление (для наушников, Sound/SoundSpace): звук с местом в рубке слышен оттуда, где источник
	UPROPERTY() float NearCm = 0;               // ближе — во всю громкость; дальше — тише по расстоянию...
	UPROPERTY() float FarDb = 0;                // ...но не тише, чем на столько: далёкое (гром, гудок, кракен) остаётся слышно

	// Голоса
	UPROPERTY() float VoiceClipDb = 0;          // записи реплик
	UPROPERTY() TArray<FVoiceData> Voices;      // голоса реплик

	// Музыка: громкость дорожек (у записи 0 — уровень петли −20 дБ RMS) и время, за которое одна сменяет другую
	UPROPERTY() float MusicMenuDb = 0;
	UPROPERTY() float MusicDayDb = 0;
	UPROPERTY() float MusicNightDb = 0;
	UPROPERTY() float MusicChaseDb = 0;
	UPROPERTY() float MusicFadeSeconds = 0;
	UPROPERTY() float MonsterMusicStopSeconds = 0;  // ночью он появился — музыка стихает совсем за столько (возвращается — за MusicFadeSeconds)

	// Звуки событий: монстр, кракен, погода, кабина, дыхание игрока. Громкость каждой записи — строка Effects;
	// то, что снаружи (шаги на палубе, гром, гудок, кракен), слышно через стекло: выше GlassLowpassHz срезано.
	UPROPERTY() TArray<FEffectData> Effects;
	UPROPERTY() float GlassLowpassHz = 0;
	UPROPERTY() bool RainInFog = false;          // дождь по стеклу, пока туман...
	UPROPERTY() bool RainAtNight = false;        // ...и (или) по ночам
	UPROPERTY() float ThunderMinSeconds = 0;     // далёкий гром ночью — через случайное время от Min до Max
	UPROPERTY() float ThunderMaxSeconds = 0;
	UPROPERTY() float FoghornMinSeconds = 0;     // далёкий гудок в тумане
	UPROPERTY() float FoghornMaxSeconds = 0;
	UPROPERTY() float KrakenCallMinSeconds = 0;  // зов кракена в погоне: чем ближе он, тем громче
	UPROPERTY() float KrakenCallMaxSeconds = 0;

	// Своё напряжение, пока монстр рядом (Sound/Heartbeat, задача 24): сердце, туннель слуха и кадр в такт. Напряжение —
	// от 0 (покой) до 1 (он слушает, шум у предела): к концу предвестия (нарастание перед приходом) — TensionDread,
	// к концу подхода — TensionApproach, слушает в тишине — TensionListen, с шумом растёт до 1.
	UPROPERTY() float TensionDread = 0;
	UPROPERTY() float TensionApproach = 0;
	UPROPERTY() float TensionListen = 0;
	UPROPERTY() float TensionRiseSeconds = 0;     // от покоя до предела напряжение растёт не быстрее, чем за столько
	UPROPERTY() float TensionReleaseSeconds = 0;  // ушёл — от предела до покоя спадает за столько: разрядка, а не обрыв
	UPROPERTY() float HeartRestBpm = 0;           // сердце: ударов в минуту, когда напряжение едва тронулось...
	UPROPERTY() float HeartPeakBpm = 0;           // ...и на пределе
	UPROPERTY() float HeartHoldBpm = 0;           // не дышит — чаще на столько
	UPROPERTY() float HeartQuietShare = 0;        // громкость первого, тихого удара (доля строки heartbeat в Effects); на пределе — вся
	UPROPERTY() float HeartHoldShare = 0;         // не дышит — громче на столько (громче всей строки не бывает)
	UPROPERTY() float HeartFastRate = 0;          // на самом частом ритме запись удара звучит во столько раз быстрее: «тук-тук» короче
	UPROPERTY() float HeartPulseSeconds = 0;      // кадр бьётся в такт: тень по углам после удара держится столько (короче самого частого удара)
	UPROPERTY() float TunnelLowpassHz = 0;        // туннель слуха на пределе: море, ветер, скрипы, гул, дождь и музыка без верха выше этого...
	UPROPERTY() float TunnelDuckDb = 0;           // ...и тише на столько; то, что выдаёт игрока, монстр и своё тело — как есть
	// Гул на грани слышимости и диссонанс страха (задача 51, синтез в CabinSynth): идут за напряжением, днём их нет.
	UPROPERTY() float DroneDb = 0;                // гул 30–45 Гц с медленным биением — на пределе напряжения
	UPROPERTY() float DiscordDb = 0;              // малая секунда и тритон тихим падом — на пределе напряжения
	UPROPERTY() float DreadFinalShare = 0;        // под красным таймером до рассвета гул и диссонанс держатся, как при таком напряжении
	UPROPERTY() float DroneRampSeconds = 0;       // от тишины до предела гул и диссонанс растут не быстрее, чем за столько
	UPROPERTY() float DreadYieldDb = 0;           // остальной звук громче этого — гул и диссонанс во столько же раз тише: сердце и звон слышны поверх
	UPROPERTY() float DreadCeilingDb = 0;         // гул и диссонанс не поднимают звук выше этого, а где он громче — молчат: пики игры прежние
	UPROPERTY() float SubsonicHz = 0;             // у гула и диссонанса ниже этого срезано: низ не съедает запас громкости
	UPROPERTY() FCrawlerSoundData Crawler;        // финальная стадия — ползун
};

// Идентификаторы деталей, которые меняют ночь, когда установлены (UShipState::IsInstalled): те же строки стоят у точек
// в watches.json (FindId) и в upgrades.json (Id — лампа детали на гнезде у двери).
namespace FindIds
{
	inline const FString Toolkit = TEXT("toolkit");          // ящик инструментов: в починке два контакта вместо трёх
	inline const FString Felt = TEXT("felt");                // войлок: щелчки приборов ночью тише
	inline const FString Oilcan = TEXT("oilcan");            // маслёнка: двигатель и лебёдка ночью тише
	inline const FString PocketWatch = TEXT("pocketwatch");  // карманные часы: предупреждение о монстре раньше
	inline const FString Battery = TEXT("battery");          // запасная батарея: ночью больше заряда
	inline const FString Scarf = TEXT("scarf");              // тёплый шарф: воздуха на задержку дыхания больше
}

// Голоса из sound.json, которыми говорит сама игра; реплика сцены называет свой голос сама.
// Что мелькает ночью в иллюминаторе двери (FWatchData::Porthole, Bridge/PortholeGlimpse).
namespace PortholeIds
{
	inline const FString Figure = TEXT("figure");  // тёмная фигура проходит по корме за дверью
	inline const FString Light = TEXT("light");    // далёкий огонёк на воде загорается и гаснет
}

namespace VoiceIds
{
	inline const FString Radio = TEXT("radio");      // утреннее радио
}

// Звук шага сцены Sound, у которого нет записи: его синтезирует UCabinSynth.
namespace SceneSoundIds
{
	inline const FString Crackle = TEXT("crackle");  // треск эфира из динамика приёмника, даже выключенного
}

// Музыка сцены (Music в cutscenes.json): пусто — музыка вахты; none — тишина; остальное — дорожка (Sound/MusicChoice).
namespace MusicIds
{
	inline const FString None = TEXT("none");
	inline const FString Menu = TEXT("menu");
	inline const FString Day = TEXT("day");
	inline const FString Night = TEXT("night");
	inline const FString Chase = TEXT("chase");
}

// Шаг обучения: одно действие игрока или одно короткое пояснение. Когда шаг к месту и когда он сделан, решает UI/Tutor;
// метку и текст шага даёт tutorial.json, в какой вахте он идёт — Lessons вахты в watches.json (пояснения из Notes
// tutorial.json — в любой вахте, один раз, когда событие случилось впервые).
UENUM()
enum class ETutorStep : uint8
{
	None,
	// День 1: осмотр, питание, эфир, курс, лебёдка, конец вахты
	Look,        // курсор у края кадра: повернуться к посту «Курс» (вахта начинается лицом к «Эфиру»)
	Approach,    // щелчок по большому монитору: камера подходит
	Leave,       // камера у предмета: назад — полоса внизу кадра
	Charge,      // колба заряда (пояснение)
	Power,       // нужный прибор обесточен: его тумблер (строка вместо шага, которому не хватает тока)
	RadioPower,  // тумблер приёмника
	Amplitude,   // ручка амплитуды — на цель сигнала (у каждого сигнала своя)
	Wave,        // ручка длины волны: найти сигнал
	Decode,      // держать волну, пока принимается текст
	Shift,       // волна-цель сдвигается во время приёма: вести ручку длины волны за ней (каждый сдвиг, поверх голоса в эфире)
	Course,      // ручка курса: на курс точки
	Accept,      // кнопка «Принять»: идти этим курсом
	Ignition,    // ключ зажигания
	Path,        // судно идёт, пока не придёт
	Crank,       // ручка лебёдки: канат до дна
	Grab,        // рычаг захвата на дне
	Hoist,       // ручка: канат с находкой наверх
	Aboard,      // рычаг наверху: находка на борт
	Rest,        // «Отбой»
	Next,        // клавиша «Дальше» под итогом на мониторе
	// Ночь 1 — учение: монстр и замирание, свет
	Night,       // ночь — учение (пояснение)
	Signal,      // задача ночи — сигнал; приёмник шипит
	Coming,      // он подходит: выключить шумное, отпустить мышь
	Still,       // первый приход: мышь не двигать, шкала шума
	Breath,      // второй приход: не дышать
	Gaze,        // первый приход, когда он чувствует взгляд: не смотреть
	Freeze,      // следующие приходы: всё сразу
	Heard,       // учение: он услышал и ушёл, приход повторится
	Passed,      // ушёл, не услышав
	LightOff,    // выключатель у двери: погасить свет
	LightOn,     // в темноте светят только приборы: включить свет
	Dawn,        // задача ночи выполнена: ждать рассвета
	// День 2: починка, установка детали, очиститель, ящик «Инвентаря»
	Broken,      // прибор сломан: щиток под столом его поста
	Wire,        // в щитке оборванный провод
	Fuse,        // в щитке сгоревший предохранитель
	Spare,       // запасной предохранитель — в пустое гнездо
	Lever,       // рубильник щитка
	Install,     // поднятая деталь ждёт в ящике «Инвентаря»: взять её
	Carry,       // деталь у глаз: шаг назад — она остаётся в руке
	Plug,        // деталь в руке: щелчок по гнезду у двери — она входит в него
	Wiper,       // очиститель стёкол
	Box,         // рычаг ящика «Инвентаря»
	BoxItem,     // вещь в открытом ящике: рассмотреть
	Turn,        // вещь у глаз: вертеть и положить
	// Ночь 2: уже не учение
	Real,        // учение кончилось (пояснение)
	Window,      // первый приход: он у окна (до финальной стадии он в кабину не входит)
	GazeCheck,   // он чувствует взгляд
	Final,       // задачи ночи выполнены: красный таймер до рассвета, он придёт ещё (пояснение)
	// Однократные пояснения (Notes в tutorial.json)
	LowCharge,   // заряд ниже LowChargeWarning
	Breaker,     // заряд на нуле: щиток выбит
	Fog,         // туман сбил курс
	Midway,      // поломка посреди вахты (Breaks)
	Chase,       // погоня кракена
	GazeAlways,  // он чувствует взгляд с первого прихода
	Note,        // записка на стекле (повторная игра)
	Glimpse,     // в иллюминаторе двери что-то мелькнуло
	Door,        // камера у двери: щелчок — стук
	Choice,      // финал: выбор
	Bang,        // он ломится в дверь: скилл-чек — щёлкнуть, когда стрелка в белой зоне
	Reach,       // он тянет руку к лицу: голову отводить медленно
	Grip,        // кракен держит судно: ключ — когда хватка ослабнет
	DeadAir,     // в эфире больше нечего ловить: на экранах ручек помехи
};

// Метка и текст шага обучения из tutorial.json.
USTRUCT()
struct FTutorStepData
{
	GENERATED_BODY()

	UPROPERTY() ETutorStep Step = ETutorStep::None;
	UPROPERTY() FString Tag;   // метка урока прописными: ЭФИР, КУРС, ЗАМРИ
	UPROPERTY() FString Text;  // что сделать, одной короткой строкой
};

// Обучение из tutorial.json: как долго держатся строки и что говорит каждый шаг.
USTRUCT()
struct FTutorialData
{
	GENERATED_BODY()

	UPROPERTY() float ReadSeconds = 0;      // пояснение без действия держится столько, потом следующий шаг
	UPROPERTY() float DoneSeconds = 0;      // сделанный шаг держится с отметкой столько, потом следующий
	UPROPERTY() float CharsPerSecond = 0;   // строка печатается по буквам с такой скоростью
	UPROPERTY() TArray<ETutorStep> Notes;   // однократные пояснения: в любой вахте, раньше уроков вахты
	UPROPERTY() TArray<FTutorStepData> Steps;
};

// Точка, до которой можно дойти за вахту, и что там лежит. Курс на неё объявлен утром по радио (SignalId пуст, курс — Bearing)
// или становится известен, когда взят пеленг сигнала SignalId. PathLength 0 — судно стоит на ней с начала вахты, курс не нужен.
USTRUCT()
struct FRouteData
{
	GENERATED_BODY()

	UPROPERTY() FString Id;            // по нему кнопка курса выбирает точку; уникален в пределах вахты
	UPROPERTY() FString SignalId;      // пусто — курс объявлен утром
	UPROPERTY() int32 Bearing = 0;     // объявленный курс в градусах; если SignalId задан, курс — пеленг сигнала
	UPROPERTY() float PathLength = 0;  // в единицах пути; 0 — судно уже здесь
	UPROPERTY() FString FindText;      // что поднимет лебёдка; пусто — поднимать нечего
	UPROPERTY() FString FindId;        // деталь, которая меняет ночь; пусто — вещь из прошлого, только для сюжета
};

// Квота вахты: сколько раз за вахту сделать каждое действие. Порядок выбирает игрок.
USTRUCT()
struct FQuotaData
{
	GENERATED_BODY()

	UPROPERTY() int32 Signals = 0;  // принять сигнал целиком, с текстом
	UPROPERTY() int32 Courses = 0;  // дойти по курсу до точки
	UPROPERTY() int32 Lifts = 0;    // поднять находку
	UPROPERTY() int32 Repairs = 0;  // починить прибор
};

// Что делает шаг сцены. Сцена — события между вахтами и внутри дней: видны из кабины, игрок их только смотрит.
UENUM()
enum class ESceneAction : uint8
{
	Look,    // повернуть взгляд игрока к Yaw и Pitch за Seconds (только в сцене, которая забирает управление)
	Figure,  // фигура Target: из (Yaw, Distance, Height) в (ToYaw, ToDistance, ToHeight) за Seconds; Value — размер, 0 — обычный;
	         // Pitch — наклон назад в градусах (минус — вперёд); размер и наклон меняются от прежних за шаг
	Hide,    // спрятать фигуру Target
	Lamp,    // яркость лампы кабины — доля Value — за Seconds
	Text,    // реплика: Target — кто говорит, Text — что, держится Seconds
	Tape,    // большой монитор поста «Эфир» печатает Text и держит его Seconds
	Bolt,    // засов двери отходит на долю Value за Seconds
	Door,    // дверь открывается на долю Value за Seconds
	Window,  // стекло окна в направлении Yaw разбито до конца игры
	Dawn,    // рассвет: небо светлеет до доли Value за Seconds
	Free,    // с этого шага сцена больше не ведёт взгляд и отдаёт управление игроку
	Choice,  // финал: с этого шага открыт выбор — дверь или рука существа
	Fade,    // кадр заливается белым до доли Value за Seconds (свет палаты); Target black — чёрным (ночь кончилась временем)
	Shake,   // толчок от удара: кадр вздрагивает на Value градусов и успокаивается за Seconds
	Sway,    // качка: кадр медленно качается на Value градусов; размах меняется от прежнего за Seconds
	Flicker, // лампа мигает Seconds секунд, как при подходе монстра: провалы в случайные моменты, не чаще трёх в секунду
	Particles, // частицы Target (sparks, dust, drips, spray, plunge) в точке (Yaw, Distance, Height) Seconds секунд; Value — густота, 1 — обычная
	Zoom,    // угол обзора — доля Value от обычного (0,5 — вдвое уже: взгляд вглядывается в даль) за Seconds; пока сцена ведёт взгляд
	Lids,    // веки открыты на долю Value за Seconds: 0 — сомкнуты, 1 — открыты (так, пока сцена не задала иначе)
	Blur,    // кадр мутнеет до доли Value за Seconds: 0 — резкий, 1 — совсем мутный
	Walk,    // глаза идут к точке (Yaw, Distance) от центра кабины, Height — выше обычного, за Seconds; Value — сколько шагов
	         // (голова качается, вес переходит с ноги на ногу), 0 — без шагов: подался, наклонился. Шаги Walk не накладывать
	Sound,   // разовый звук Target (Id строки Effects в sound.json) в точке (Yaw, Distance, Height), Distance 0 — у самой головы;
	         // Value — громкость, доля, 0 — полная; Target crackle: треск эфира из динамика приёмника (синтез)
	Daylight, // дневной свет — доля Value (1 — серый день, 0 — ночь) за Seconds: небо, море, мгла и цвет кадра; сцена без
	          // этого шага держит свет, с которым началась (сумерки и рассвет между вахтами — Dusk и Dawn в cutscenes.json)
	Dusk,    // закат: у горизонта тлеет последний свет (DuskColor в sea.json) — доля Value за Seconds
	Crumble, // фигура Target рассыпается за Seconds там, где стоит (тело распадается, пепел сносит ветром — AStage), потом её нет;
	         // шаг Figure, начатый до конца рассыпания, только двигает её, после — показывает заново целой
};

// Действие из записки: что нужно сделать на посту. Порядок действий задаёт note.json.
UENUM()
enum class ENoteAction : uint8
{
	RadioCycle,  // «Эфир»: выключить и снова включить приёмник
	LightDark,   // «Инвентарь»: свет погашен не меньше LightDarkSeconds
	StopMidway,  // «Курс»: опустить рычаг хода посреди пути
	EmptyLift,   // «Находки»: опустить канат до дна там, где ничего нет
	Knock,       // дверь: постучать KnockCount раз за KnockWindowSeconds
};

USTRUCT()
struct FNoteStep
{
	GENERATED_BODY()

	UPROPERTY() ENoteAction Action = ENoteAction::RadioCycle;
	UPROPERTY() FString Text;  // строка на листке
};

// Записка из note.json: лежит на пульте поста «Курс» с вахты FromWatch, если игра уже пройдена хотя бы раз.
// Пока не получена «Бесконечность», на ней Locked и нарисован замок; потом — Title и шаги по порядку.
// Все шаги сделаны по порядку — после последней ночи вместо финала у чёрной дыры «Пробуждение».
USTRUCT()
struct FNoteData
{
	GENERATED_BODY()

	UPROPERTY() int32 FromWatch = 0;             // номер вахты с нуля: 2 — второй день
	UPROPERTY() FString Locked;
	UPROPERTY() FString Title;
	UPROPERTY() TArray<FNoteStep> Steps;
	UPROPERTY() float LightDarkSeconds = 0;
	UPROPERTY() int32 KnockCount = 0;
	UPROPERTY() float KnockWindowSeconds = 0;
	UPROPERTY() FString AwakeningScene;          // сцена вместо финала, если последовательность выполнена
};

// Шаг сцены из cutscenes.json. Шаги идут по своему времени At от начала сцены и могут перекрываться.
// Направления — в градусах от игрока, как у постов: курс — 0, «Находки» — 90, дверь — 180, «Эфир» — минус 90.
// Расстояния — в сантиметрах от игрока по полу, высота — от пола; стёкла окон — на 190 см.
USTRUCT()
struct FSceneStep
{
	GENERATED_BODY()

	UPROPERTY() float At = 0;
	UPROPERTY() ESceneAction Do = ESceneAction::Look;
	UPROPERTY() FString Target;     // фигура (monster, creature, man, kraken, tentacle, hand, handprint, crowd1, buoy, lantern,
	                                // trawler…), кто говорит или вид частиц
	UPROPERTY() float Yaw = 0;
	UPROPERTY() float ToYaw = 0;
	UPROPERTY() float Pitch = 0;
	UPROPERTY() float Distance = 0;
	UPROPERTY() float ToDistance = 0;
	UPROPERTY() float Height = 0;
	UPROPERTY() float ToHeight = 0;
	UPROPERTY() float Seconds = 0;
	UPROPERTY() float Value = 0;
	UPROPERTY() FString Text;
	UPROPERTY() FString Voice;  // реплика: чьим голосом звучит (Id в sound.json, Voices)
	UPROPERTY() FString Clip;   // реплика: запись Content/Data/Sounds/Voice/<Clip>_<язык>.wav; нет файла — только субтитр
};

// Сцена. Blocking — забирает управление: камеру ведёт сама, приборы не нажимаются (между вахтами).
// Без него — событие внутри вахты: игрок продолжает работать.
USTRUCT()
struct FSceneData
{
	GENERATED_BODY()

	UPROPERTY() FString Id;
	UPROPERTY() bool Blocking = false;
	UPROPERTY() FString Music;  // музыка сцены (MusicIds); пусто — музыка вахты, после которой или во время которой она идёт
	UPROPERTY() TArray<FSceneStep> Steps;
};

// Перевод из en.json: русская строка данных → английская. Ключ — сам русский текст: если поправить русскую строку
// и забыть перевод, тест Unmoored.Data.English её найдёт.
USTRUCT()
struct FTranslationList
{
	GENERATED_BODY()

	UPROPERTY() TMap<FString, FString> Translations;
};

USTRUCT()
struct FSceneList
{
	GENERATED_BODY()

	UPROPERTY() FString Opening;  // сцена после «Новая игра», до первой вахты (пробуждение); пусто — сразу вахта
	UPROPERTY() FString Dusk;     // сумерки: после дня, до его сцены (SceneAfter) — день уходит в ночь; пусто — без них
	UPROPERTY() FString Dawn;     // рассвет: после сцены ночи, до следующего дня — ночь уходит в серое утро; пусто — без него
	UPROPERTY() TArray<FSceneData> Scenes;
};

// По каким часам считается время события внутри вахты.
UENUM()
enum class EEventClock : uint8
{
	Watch,     // с начала вахты
	Underway,  // сколько судно было на ходу: вещи в море проплывают мимо, только пока оно идёт
	Fog,       // сколько длится туман
};

// Событие внутри вахты: сцена Scene начинается, когда часы Clock дошли до AtSeconds, и рядом нет монстра.
USTRUCT()
struct FWatchEventData
{
	GENERATED_BODY()

	UPROPERTY() float AtSeconds = 0;
	UPROPERTY() FString Scene;
	UPROPERTY() EEventClock Clock = EEventClock::Watch;
};

// Поломка посреди вахты: прибор ломается через AtSeconds после конца побудки.
USTRUCT()
struct FWatchBreakData
{
	GENERATED_BODY()

	UPROPERTY() float AtSeconds = 0;
	UPROPERTY() EConsumer Consumer = EConsumer::Engine;
};

// Кит (в игре — кракен) в последнюю ночь: идёт следом. Судно на ходу уходит от него, стоит — он нагоняет; догнал — ночь проиграна.
// Расстояние — в единицах пути, как путь по курсу. Пока идёт погоня, ночь кончается, как только выполнена квота.
USTRUCT()
struct FWhaleData
{
	GENERATED_BODY()

	UPROPERTY() bool Enabled = false;
	UPROPERTY() float StartDistance = 0;
	UPROPERTY() float Speed = 0;  // единиц пути в секунду
};

// Монстр вахты: сколько раз за ночь он приходит, где стоит и что чувствует. Днём Visits — 0.
// Приход: предупреждение (шаги, лампа мигает), потом он слушает, потом уходит.
USTRUCT()
struct FMonsterData
{
	GENERATED_BODY()

	UPROPERTY() int32 Visits = 0;
	UPROPERTY() bool Inside = false;                // в кабине (только финальная стадия); иначе снаружи — у окна или у двери
	UPROPERTY() int32 GazeFromVisit = -1;           // с какого прихода (с нуля) он чувствует взгляд; -1 — не чувствует
	UPROPERTY() float FirstVisitSeconds = 0;        // с начала вахты до первого прихода
	UPROPERTY() float GapSeconds = 0;               // от ухода до следующего прихода
	UPROPERTY() float WarnSeconds = 0;              // сколько длится предупреждение
	UPROPERTY() float ListenSeconds = 0;            // сколько он слушает
	UPROPERTY() float Hearing = 0;                  // множитель шума: снаружи он слышит хуже
	UPROPERTY() TArray<float> Yaws;                 // где он стоит, по приходам по кругу: направление от игрока в градусах, курс — 0;
	                                                // снаружи — -90 и 90 (боковые окна) или 180 (у двери): перед носом бак, там он не стоит
	UPROPERTY() bool Rehearsal = false;             // учение: услышал — уходит, не тронув игрока, и приход повторится (RehearsalRepeats)
	// Круг тишины, пока он слушает: мышь, которую ведут за кругом, шумит (MouseNoisePerSecond), стоящая — нет. Круг
	// встаёт вокруг курсора, когда он начинает слушать, и сужается. Точки — кадра 1280x720
	UPROPERTY() float CalmRadius = 0;               // радиус, когда он начинает слушать
	UPROPERTY() float CalmShrink = 0;               // доля радиуса к концу слушания
	UPROPERTY() int32 DoorVisit = -1;               // этот приход (с нуля) — к двери с кормы: ломится в неё; -1 — нет
	// Рывки двери — скилл-чеки (задача 42): сложность растёт с ночью
	UPROPERTY() TArray<float> DoorStrikes;          // секунды до звона перед каждым рывком: от того, как он встал у двери, или от прошлого звона
	UPROPERTY() float DoorCheckSeconds = 0;         // стрелка проходит круг за столько
	UPROPERTY() float DoorGoodDegrees = 0;          // белая зона: удержал
	UPROPERTY() float DoorGreatDegrees = 0;         // её начало, первое на пути стрелки: засов сел до упора
	UPROPERTY() int32 DoorFails = 0;                // столько промахов без Great между ними — засов вышел весь, дверь открыта
	UPROPERTY() int32 HandVisit = -1;               // в этот приход (в кабине) тянет руку к лицу; -1 — нет
	// Финальная стадия (задача 29): он больше не притворяется человеком — это ползун (Bridge/CrawlerBody): другое тело,
	// походка и звук, правила приходов те же. Сцены после дня идут уже ночью: их стадия — следующей вахты
	// (UWatchDirector::IsMonsterFinal)
	UPROPERTY() bool Final = false;
};

// Одна вахта из watches.json: день или ночь.
USTRUCT()
struct FWatchData
{
	GENERATED_BODY()

	UPROPERTY() FString Title;                     // «ДЕНЬ 1», «НОЧЬ 1»: на часах вахты и на экране итога
	UPROPERTY() bool Night = false;                // ночь кончается сама, как только квота выполнена; день — кнопкой «Отбой»
	UPROPERTY() float DurationSeconds = 0;         // 0 — часов нет (учение): вахта кончается, когда квота выполнена
	UPROPERTY() float ChargeStart = 0;
	UPROPERTY() TArray<EConsumer> PoweredAtStart;  // какие тумблеры включены в начале вахты
	UPROPERTY() FString WakeText;                  // утром — объявление по радио, ночью — квота; печатается на ленте
	UPROPERTY() FString WakeClip;                  // запись утреннего радио; пусто — ночью радио молчит
	float WakeSeconds = 0;                         // не из JSON: длина записи WakeClip на языке игры; 0 — записи нет
	UPROPERTY() TArray<ETutorStep> Lessons;        // шаги обучения этой вахты по порядку (UI/Tutor); пусто — ведения за руку нет
	UPROPERTY() FQuotaData Quota;
	UPROPERTY() TArray<EConsumer> Broken;          // что ломается, как только кончилась побудка
	UPROPERTY() FMonsterData Monster;
	UPROPERTY() TArray<FWatchEventData> Events;    // события внутри вахты
	UPROPERTY() FString SceneAfter;                // сцена после выполненной вахты, перед следующей; пусто — без сцены
	UPROPERTY() FString SceneAfterAllHeard;        // она же, если собраны все необязательные послания; пусто — та же
	UPROPERTY() FString SceneTimeUp;               // ночь кончилась временем, квота не выполнена: сцена перед экраном гибели; пусто — сразу экран
	UPROPERTY() FString SceneDone;                 // вахта выполнена: событие, пока итог ждёт «Дальше» (управление не забирает); пусто: без него
	UPROPERTY() FString SceneDoorFail;             // засов не выдержал (FMonsterData::DoorVisit): сцена перед экраном гибели; пусто — сразу экран
	UPROPERTY() TArray<FWatchBreakData> Breaks;    // поломки посреди вахты
	UPROPERTY() TArray<float> Grips;               // секунды с конца побудки: щупальце кракена держит судно (погоня)
	UPROPERTY() FWhaleData Whale;
	UPROPERTY() TArray<FString> SignalsOnAir;      // сигналы в эфире; пеленг сигнала может вести к точке из Routes
	UPROPERTY() TArray<FRouteData> Routes;         // точки с находками

	// Туман: дрейф сигналов растёт. С начала вахты — просто мгла; посреди пути — ещё и курс теряется, ход стоит
	UPROPERTY() bool FogFromStart = false;
	UPROPERTY() bool HasFog = false;               // туман посреди пути
	UPROPERTY() float FogAtPathShare = 0;          // на какой доле пути он приходит
	UPROPERTY() float FogDriftMultiplier = 0;      // во сколько раз растёт дрейф

	// Что ночью мелькнёт в иллюминаторе двери, пока камера у выключателя или у иллюминатора (PortholeIds); пусто — ничего
	UPROPERTY() FString Porthole;

	// Вес ночи при выборе ночи, когда дверь окажется открытой (UCutsceneSystem::ChooseDoorNight: одна на рейс); 0 — не эта
	UPROPERTY() float OpenDoor = 0;

	// Доля таких вахт, когда существо вдруг стоит на палубе в окне и рассыпается (UCutsceneSystem, FSightingData; задача 33):
	// раз за вахту; 0 — не в эту вахту
	UPROPERTY() float SightingChance = 0;
};

// Сколько печатается побудка вахты на ленте: в темпе записи радио на языке игры или по буквам (UWatchDirector). После неё
// побудка держится ещё WakeHoldSeconds.
inline float GetWakeTypeSeconds(const FWatchData& Watch, const FBalanceData& Balance)
{
	return Watch.WakeSeconds > 0 ? Watch.WakeSeconds : Watch.WakeText.Len() / Balance.WakeCharsPerSecond;
}

USTRUCT()
struct FWatchList
{
	GENERATED_BODY()

	UPROPERTY() TArray<FWatchData> Watches;
};

// Очиститель стёкол из upgrades.json: щётки на переднем окне, только для вида.
USTRUCT()
struct FUpgradeData
{
	GENERATED_BODY()

	UPROPERTY() FString Id;
	UPROPERTY() FString Name;               // подпись кнопки
	UPROPERTY() FString Tip;                // что даёт деталь: подпись под курсором; пусто — подписи нет
	UPROPERTY() float CooldownSeconds = 0;  // проход щёток: пока он идёт, кнопка не отвечает; у деталей — 0
};

USTRUCT()
struct FUpgradeList
{
	GENERATED_BODY()

	UPROPERTY() TArray<FUpgradeData> Upgrades;
};

// Вещь в ящике «Инвентаря» из items.json: подпись, пока её рассматривают (AInventoryBox). Id — FindId детали
// или, у вещи из прошлого, Id точки в watches.json; у каждой находки вахты есть своя запись.
USTRUCT()
struct FItemData
{
	GENERATED_BODY()

	UPROPERTY() FString Id;
	UPROPERTY() FString Name;  // название над подписью
	UPROPERTY() FString Text;  // какая она вблизи; у детали — ещё и что она даёт
};

USTRUCT()
struct FItemList
{
	GENERATED_BODY()

	UPROPERTY() TArray<FItemData> Items;
};

// Концовка из endings.json. Какую показать, решает финал по Id.
USTRUCT()
struct FEndingData
{
	GENERATED_BODY()

	UPROPERTY() FString Id;
	UPROPERTY() FString Title;
	UPROPERTY() FString Text;
};

USTRUCT()
struct FEndingList
{
	GENERATED_BODY()

	UPROPERTY() TArray<FEndingData> Endings;
};

// Набор карт одной поверхности из surfaces.json: один скан, который можно положить на несколько деталей.
USTRUCT()
struct FSkinData
{
	GENERATED_BODY()

	UPROPERTY() FString Id;         // по нему на набор ссылаются детали
	UPROPERTY() FString BaseColor;  // путь к карте цвета
	UPROPERTY() FString Normal;     // путь к карте нормалей; пустая строка — карт нет, поверхность плоская и матовая
	UPROPERTY() FString Masks;      // путь к картинке масок: красный канал — затенение в щелях, зелёный — шероховатость, синий — металл
	UPROPERTY() float Metal = 0;    // какая доля металла из маски идёт в материал, от 0 до 1
	UPROPERTY() float TileCm = 0;   // ширина одного повтора, см: физический размер скана
	UPROPERTY() float Wet = 0;      // мокрая поверхность, от 0 до 1: темнее и глаже (палуба и железо снаружи)
};

// Поверхность одной детали кабины из surfaces.json. Детали, которой в файле нет, текстура не нужна: она однотонная.
USTRUCT()
struct FSurfaceData
{
	GENERATED_BODY()

	UPROPERTY() FString Part;                             // имя детали в таблице BridgeParts (Bridge/BridgeRoom.cpp)
	UPROPERTY() FString Skin;                             // Id набора карт
	UPROPERTY() FLinearColor Tint = FLinearColor::White;  // оттенок: цвет текстуры умножается на него
	UPROPERTY() float Scratches = 0;                      // царапины поверх краски: 0 — нет, 1 — в полную силу
};

USTRUCT()
struct FSurfaceList
{
	GENERATED_BODY()

	UPROPERTY() FString ScratchMask;    // путь к картинке царапин, общей для всех деталей
	UPROPERTY() float ScratchTileCm = 0;  // ширина одного повтора царапин, см
	UPROPERTY() TArray<FSkinData> Skins;
	UPROPERTY() TArray<FSurfaceData> Surfaces;
};

// Цвет кадра одной фазы игры (ABridgePawn::GradeFrame): постобработка и отсвет из окон. Фазы сменяются плавно.
USTRUCT()
struct FGradeData
{
	GENERATED_BODY()

	UPROPERTY() float Exposure = 0;        // добавка к Exposure, в ступенях
	UPROPERTY() float WhiteTemp = 6500;    // баланс белого, К: меньше 6500 — кадр холоднее, больше — теплее
	UPROPERTY() float WhiteTint = 0;       // оттенок: меньше нуля — зеленее, больше — пурпурнее
	UPROPERTY() float Saturation = 1;      // множитель к Saturation
	UPROPERTY() float Contrast = 1;        // множитель к Contrast
	UPROPERTY() FLinearColor Shadows = FLinearColor::Black;     // цвет, добавленный в тени: тёмное не проваливается в чёрное
	UPROPERTY() FLinearColor Highlights = FLinearColor::White;  // множитель светов: тёплые лампы, белый свет
	UPROPERTY() float WindowShare = 1;     // отсвет из окон (ASeaView): доля WindowCandelas
	UPROPERTY() FLinearColor WindowColor = FLinearColor::White;  // и его цвет
};

// Вид кабины из look.json: числа, которые подбираются на глаз по кадру. На ход игры они не влияют.
USTRUCT()
struct FLookData
{
	GENERATED_BODY()

	UPROPERTY() float LampCandelas = 0;                // лампа под потолком кабины
	UPROPERTY() FLinearColor LampColor = FLinearColor::White;
	UPROPERTY() float PanelGlowCandelas = 0;           // подсветка приборов над панелью каждого поста: горит, пока горит свет
	UPROPERTY() FLinearColor PanelGlowColor = FLinearColor::White;
	UPROPERTY() float DarkGlowCandelas = 0;            // свет погас: панели освещает только слабый отсвет экранов и шкал
	UPROPERTY() FLinearColor DarkGlowColor = FLinearColor::White;
	UPROPERTY() float WindowCandelas = 0;              // отсвет из окна; доля и цвет — у фазы (Grade...)
	UPROPERTY() float DeckLampCandelas = 0;            // палубный огонь на носу: свет на палубу
	UPROPERTY() float DeckLampWaterCandelas = 0;       // и свет того же огня на воду перед носом
	UPROPERTY() FLinearColor DeckLampColor = FLinearColor::White;
	UPROPERTY() float SternLampCandelas = 0;           // фонарь над дверью на корме (свет судна, цвет — DeckLampColor)
	UPROPERTY() float SternSkyCandelas = 0;            // свет неба над кормой; умножается на WindowShare фазы
	UPROPERTY() float SternPostCandelas = 0;           // палубный прожектор на стойке у левой раковины кормы (свет судна, цвет — DeckLampColor): узкий луч на крышку люка
	UPROPERTY() float SeaGlowCandelas = 0;             // свет неба на судно за окнами (ASeaView); умножается на WindowShare фазы
	UPROPERTY() float NavGlowCandelas = 0;             // отсвет красного и зелёного огней бортов на баке (AShipExterior)
	UPROPERTY() float FloodCandelas = 0;               // прожекторы освещения палубы над окнами рубки (свет судна, цвет — DeckLampColor)
	UPROPERTY() float SideLampCandelas = 0;            // фонари на фальшборте у бортов: свет на планширь и покрышку рядом
	UPROPERTY() float WinchLampCandelas = 0;           // фонарь на стреле шлюпбалки: светит на захват и находку, пока лебёдка в работе
	UPROPERTY() float CargoSwallowSeconds = 0;         // захват раскрылся над воронкой: за столько секунд находка уменьшается к устью и уходит в неё
	UPROPERTY() float CargoSwallowEase = 0;            // кривая этого входа: доля — время в этой степени (1 — ровно, больше — медленно в начале, быстро в конце)
	UPROPERTY() float SeaBrightness = 0;               // яркость моря и неба за окном
	UPROPERTY() float IndicatorGlow = 0;               // во сколько раз яркий цвет лампы или шкалы светится сильнее своего цвета
	UPROPERTY() float MonsterSkinBrightness = 0;       // яркость кожи монстра: множитель цвета её карты (с ним и её свечения); 1 — карта автора как есть. Глаз, тени, существа и кракена не касается
	UPROPERTY() float CrawlerSkinBrightness = 0;       // то же у ползуна — монстра финальной стадии (Bridge/CrawlerBody)
	UPROPERTY() float Exposure = 0;                    // экспозиция кадра, в ступенях
	UPROPERTY() float Vignette = 0;                    // затемнение углов кадра
	UPROPERTY() float Grain = 0;                       // зерно
	UPROPERTY() float Bloom = 0;                       // ореол вокруг светящихся деталей
	UPROPERTY() float Saturation = 0;                  // насыщенность цвета: 1 — без изменений
	UPROPERTY() float Contrast = 0;                    // контраст: 1 — без изменений
	UPROPERTY() bool Psx = false;                      // кадр в стиле PSX (материал набора с Fab): true — включён, false — выключен
	UPROPERTY() float PsxPixelation = 0;               // крупность квадратов: 0 — полное разрешение, 0.5 — вдвое грубее, 1 — в 20 раз
	UPROPERTY() float PsxColorLevels = 0;              // сколько уровней яркости остаётся у каждого канала цвета

	// Стёкла окон (ABridgeWindow, материал M_Glass)
	UPROPERTY() FLinearColor GlassTint = FLinearColor::White;  // цвет чистого стекла на просвет
	UPROPERTY() float GlassOpacity = 0;                // насколько заметно само чистое стекло: 0 — не видно совсем
	UPROPERTY() float GlassSkyGlow = 0;                // насколько грязь, соль, конденсат и капли подсвечены небом снаружи (цвет — SkyHorizonColor из sea.json)
	UPROPERTY() float GlassDirt = 0;                   // грязевые потёки: 0 — нет, 1 — густо
	UPROPERTY() FLinearColor GlassDirtColor = FLinearColor::Black;
	UPROPERTY() float GlassSalt = 0;                   // соль — кольца высохших брызг: 0 — нет, 1 — густо
	UPROPERTY() FLinearColor GlassSaltColor = FLinearColor::Black;  // этим же цветом белеет конденсат
	UPROPERTY() float GlassEdgeCm = 0;                 // как далеко от рамы грязь и соль заметно гуще
	UPROPERTY() float GlassScratches = 0;              // мелкие царапины: видны только в блике лампы
	UPROPERTY() float GlassHaze = 0;                   // густота конденсата, когда стекло запотело полностью
	UPROPERTY() float GlassDrops = 0;                  // насколько капли преломляют и отражают свет
	UPROPERTY() float GlassDropTileCm = 0;             // размер картинки капель на стекле: больше — капли крупнее
	UPROPERTY() float GlassRunWidthCm = 0;             // ширина полосы, по которой стекает одна капля: больше — капли крупнее и реже
	UPROPERTY() float GlassRunSpeedCm = 0;             // скорость стекающих капель, см в секунду
	UPROPERTY() float GlassFogSeconds = 0;             // за сколько секунд тумана стекло запотевает полностью
	UPROPERTY() float GlassSpraySeconds = 0;           // за сколько секунд хода брызги покрывают стекло
	UPROPERTY() float GlassDrySeconds = 0;             // за сколько секунд мокрое стекло высыхает, когда туман ушёл или судно встало
	UPROPERTY() float GlassWipeClean = 0;              // какую долю грязи и соли снимает очиститель переднего окна: 0 — ничего, 1 — всю
	UPROPERTY() float GlassResoilSeconds = 0;          // за сколько секунд грязь и соль на протёртом стекле возвращаются полностью
	UPROPERTY() float GlassNightDrops = 0;             // ночью стекло снаружи покрывается каплями росы: доля капель брызг (Spray) в полной темноте, 0 — сухое
	UPROPERTY() float BreathVignette = 0;  // пока игрок не дышит, края кадра темнеют сильнее: на столько при пустом запасе воздуха

	// Отклик: обводка прибора (материал M_Highlight). Цвет — уже с яркостью: чем темнее, тем слабее обводка, чёрный — нет её.
	UPROPERTY() FLinearColor HighlightColor = FLinearColor::Black;        // вещь под курсором, её можно нажать: кость «Лоции»
	UPROPERTY() FLinearColor HighlightElectronicColor = FLinearColor::Black;  // то же у электронного прибора: зелёный «Люминофора»
	UPROPERTY() FLinearColor PlateGlowColor = FLinearColor::Black;  // ночью гравировка латунных пластинок светится этим цветом (светящаяся краска); чем темнее, тем слабее
	UPROPERTY() FLinearColor HighlightLockedColor = FLinearColor::Black;  // прибор под курсором, но сейчас он не ответит
	UPROPERTY() FLinearColor HighlightErrorColor = FLinearColor::Black;   // вспышка, когда щёлкнули по такому прибору
	UPROPERTY() FLinearColor HighlightGuideColor = FLinearColor::Black;   // подсказка, куда идти: пульсирует от нуля до этого цвета
	UPROPERTY() float HighlightWidth = 0;              // толщина обводки в долях высоты кадра
	UPROPERTY() float HighlightFill = 0;               // какая доля цвета обводки ложится на саму деталь
	UPROPERTY() float HighlightReachCm = 0;            // обводятся детали не дальше этого от нажимаемой части прибора: подписи и шкалы рядом — нет
	UPROPERTY() float GuidePulseSeconds = 0;           // период пульсации подсказки
	UPROPERTY() float GuidePulseFloor = 0;             // доля цвета подсказки в самой тусклой точке пульсации: подсказка не гаснет совсем
	UPROPERTY() float ErrorFlashSeconds = 0;           // за столько секунд гаснет вспышка ошибки
	UPROPERTY() float GuideArrowDegrees = 0;           // пост дальше этого угла от взгляда — у края кадра стрелка к нему
	UPROPERTY() float GuideArrowAlpha = 0;             // непрозрачность стрелки в самой яркой точке пульсации
	UPROPERTY() float ThreatGlowAlpha = 0;             // обучение: край кадра со стороны угрозы светится красным — непрозрачность у самого края

	// Живая камера (ABridgePawn). Ноль выключает своё движение.
	UPROPERTY() float CameraBreathCm = 0;              // дыхание: камера поднимается и опускается на столько; не дышит — замирает
	UPROPERTY() float CameraBreathDegrees = 0;         // и чуть кивает
	UPROPERTY() float CameraBreathSeconds = 0;         // один вдох и выдох
	UPROPERTY() float CameraSeaShare = 0;              // какую долю качки моря (sea.json) повторяет голова: 0 — камера неподвижна в кабине
	UPROPERTY() float CameraStepBobCm = 0;             // шаг сцены (Walk): голова опускается на столько, когда нога встаёт
	UPROPERTY() float CameraStepNodDegrees = 0;        // и чуть кивает
	UPROPERTY() float CameraStepSwayCm = 0;            // перенос веса: за два шага голова уходит на столько вбок и обратно
	UPROPERTY() float CameraJoltDegrees = 0;           // толчок при ударе кракена: наклон в самой сильной точке, без тряски
	UPROPERTY() float CameraJoltSeconds = 0;           // за столько секунд толчок доходит до самой сильной точки, потом плавно гаснет
	UPROPERTY() float CameraJoltDelaySeconds = 0;      // толчок — когда щупальце долетает (как звук удара в ACabinSound)

	// Цвет кадра по фазам (ABridgePawn::GradeFrame): вахта даёт день, ночь или погоню, туман ложится поверх;
	// рассвет финала и белый свет палаты — поверх всего, долями сцены.
	UPROPERTY() FGradeData GradeDay;
	UPROPERTY() FGradeData GradeNight;
	UPROPERTY() FGradeData GradeChase;                 // последняя ночь, погоня
	UPROPERTY() FGradeData GradeFog;
	UPROPERTY() FGradeData GradeDawn;                  // рассвет финала (UCutsceneSystem::GetDawnShare)
	UPROPERTY() FGradeData GradeWard;                  // белый свет палаты (UCutsceneSystem::GetFadeShare)
	UPROPERTY() float GradeFogAtNight = 0;             // какую долю тумана берёт туманная ночь: ночь остаётся тёмной
	UPROPERTY() float GradeBlendSeconds = 0;           // за столько секунд цвет кадра переходит от фазы к фазе

	// Мигание лампы кабины (ABridgeRoom::Tick, ElectricFlicker): нерегулярные провалы, не больше одного за промежуток.
	UPROPERTY() float FlickerSlotSeconds = 0;          // промежуток: не короче 1/3 с — не чаще трёх провалов в секунду
	UPROPERTY() float FlickerDepth = 0;                // насколько проседает лампа в самом глубоком провале: 0,65 — до 35 %
	UPROPERTY() float FlickerMonsterChance = 0;        // вероятность провала в промежутке, когда монстр начал приближаться...
	UPROPERTY() float FlickerMonsterLateChance = 0;    // ...и к концу подхода: чем он ближе, тем чаще (промежуток тот же — не чаще трёх в секунду)
	UPROPERTY() float FlickerLowChargeChance = 0;      // и при низком заряде

	// Экраны-кинескопы дышат яркостью (UPanelText::Shimmer, ScreenShimmer в Bridge/Ambient): насколько тускнеют
	// в самой тёмной точке. Это не мигание: яркость плывёт медленно (тест Unmoored.Look.Ambient).
	UPROPERTY() float ScreenShimmerDay = 0;            // днём — едва
	UPROPERTY() float ScreenShimmerNight = 0;          // ночью, в темноте, заметнее; не больше 0,15

	// Лампа кабины: профиль света и просадка при монстре (ABridgeRoom).
	UPROPERTY() FString LampProfile;                   // профиль IES пятна света под лампой (набор с Fab); пусто — пятна нет, лампа светит ровно во все стороны
	UPROPERTY() float LampPoolShare = 0;               // какая доля света лампы идёт этим пятном на пульты: 0 — вся лампа светит ровно, 1 — только пятно
	UPROPERTY() float LampSagShare = 0;                // до этой доли яркости лампа садится, пока монстр подходит и слушает
	UPROPERTY() FLinearColor LampSagColor = FLinearColor::White;  // и желтеет до этого цвета
	UPROPERTY() float LampSagSeconds = 0;              // за столько секунд лампа садится и возвращается
	UPROPERTY() float LampDreadShare = 0;              // какую долю просадки лампа набирает ещё до прихода, пока он только идёт (DreadSeconds)

	// Страх в кадре (ABridgePawn, FearTarget в Bridge/PhaseLight): пока монстр подходит и слушает, кадр сжимается
	// тем сильнее, чем больше шума. Ноль в любом из чисел силы выключает свою часть.
	UPROPERTY() float FearDread = 0;                   // доля страха перед самым приходом: растёт за DreadSeconds (balance.json)
	UPROPERTY() float FearApproach = 0;                // доля страха к концу подхода: подходит — растёт от FearDread до этой
	UPROPERTY() float FearListen = 0;                  // пока он слушает в тишине; с шумом растёт отсюда до 1
	UPROPERTY() float FearRampSeconds = 0;             // от нуля до полного страха кадр идёт не быстрее, чем за столько секунд...
	UPROPERTY() float FearReleaseSeconds = 0;          // ...а ушёл — от полного страха к покою за столько: разрядка, как у сердца
	UPROPERTY() float HeartVignette = 0;               // кадр бьётся в такт сердцу (Sound/Heartbeat): углы темнеют на столько при самом громком ударе
	UPROPERTY() float FearShift = 0;                   // при полном страхе красный и зелёный расходятся на эту долю ширины кадра (материал Hallucination, набор с Fab)
	UPROPERTY() float FearGrain = 0;                   // добавка к зерну
	UPROPERTY() float FearVignette = 0;                // добавка к затемнению углов
	UPROPERTY() float FearDesaturate = 0;              // какая доля цвета уходит
	UPROPERTY() float BreathDistortion = 0;            // пока игрок не дышит, кадр выгибается линзой: на столько при пустом запасе воздуха (материал Distortion, набор с Fab)

	// Задача 39: монстр появился (начало подхода) — кадр темнеет, пока он, уходя, не закинет руку на поручень (AMonsterFigure::IsNear);
	// потом возвращается. Только 3D-кадр: курсор, круг тишины, кольцо у двери и надписи поверх кадра не темнеют.
	UPROPERTY() float DimExposure = 0;                 // добавка к экспозиции кадра, пока он здесь (меньше нуля — темнее)
	UPROPERTY() float DimVignette = 0;                 // и к затемнению углов
	UPROPERTY() float DimSeconds = 0;                  // темнеет за столько секунд...
	UPROPERTY() float DimReleaseSeconds = 0;           // ...а возвращается за столько
	// Обучение: он закинул руку на поручень — герой сам оглядывается на окно (или дверь), где он был, и возвращает взгляд.
	UPROPERTY() float LookBackDegreesPerSecond = 0;    // поворот туда и обратно — в среднем с этой скоростью, плавно
	UPROPERTY() float LookBackHoldSeconds = 0;         // столько смотрит туда
	UPROPERTY() float LookBackPitchDegrees = 0;        // наклон взгляда, пока смотрит: в окно, на поручень

	// Главное меню: морская карта на воде — чернила изобат, глубин и розы ветров и золото пунктира курса (свечение воды).
	UPROPERTY() FLinearColor ChartInkColor = FLinearColor::Black;
	UPROPERTY() FLinearColor ChartCourseColor = FLinearColor::Black;
};

// Одна волна моря из sea.json. Волн в материале моря четыре: крупная зыбь и мелкие волны поверх неё.
USTRUCT()
struct FSeaWaveData
{
	GENERATED_BODY()

	UPROPERTY() float DirectionDegrees = 0;  // куда бежит волна: 0 — по носу, 90 — вправо
	UPROPERTY() float LengthCm = 0;          // длина волны, от гребня до гребня
	UPROPERTY() float HeightCm = 0;          // высота, от ложбины до гребня
	UPROPERTY() float Sharpness = 0;         // острота гребня: 0 — плавный синус, 1 — острый гребень
};

// Море за окнами из sea.json: волны, цвет воды, небо, луна, мгла, туман, качка. На ход игры не влияет.
USTRUCT()
struct FSeaData
{
	GENERATED_BODY()

	UPROPERTY() float LevelCm = 0;                        // уровень воды относительно пола кабины
	UPROPERTY() TArray<FSeaWaveData> Waves;               // ровно четыре
	UPROPERTY() float RippleLengthCm = 0;                 // мелкая рябь: размер узора
	UPROPERTY() float RippleStrength = 0;                 // и насколько она наклоняет воду
	UPROPERTY() float WaveFadeCm = 0;                     // дальше этого волны сглаживаются: у горизонта сетка редкая
	UPROPERTY() FLinearColor WaterColor = FLinearColor::Black;   // сама вода, без отражения
	UPROPERTY() FLinearColor CrestColor = FLinearColor::Black;   // гребень, просвеченный насквозь
	UPROPERTY() FLinearColor FoamColor = FLinearColor::Black;    // пена
	UPROPERTY() float Whitecaps = 0;                      // пена на острых гребнях: 0 — нет, 1 — много
	UPROPERTY() FLinearColor SkyZenithColor = FLinearColor::Black;
	UPROPERTY() FLinearColor SkyHorizonColor = FLinearColor::Black;
	UPROPERTY() float Clouds = 0;                         // тучи: 0 — чистое небо, 1 — сплошные
	UPROPERTY() float MoonAzimuthDegrees = 0;             // где луна: 0 — по носу, минус — левее
	UPROPERTY() float MoonElevationDegrees = 0;           // высота над горизонтом
	UPROPERTY() FLinearColor MoonColor = FLinearColor::Black;
	UPROPERTY() float MoonGlint = 0;                      // яркость лунной дорожки на воде
	UPROPERTY() FLinearColor MistColor = FLinearColor::Black;    // ночная мгла: прячет горизонт
	UPROPERTY() float MistDensity = 0;
	UPROPERTY() FLinearColor FogColor = FLinearColor::Black;     // туман второй вахты: закрывает вид из окон
	UPROPERTY() float FogDensity = 0;
	UPROPERTY() float FogStartCm = 0;                     // ближе этого мгла и туман не ложатся: кабина остаётся чистой
	UPROPERTY() float FogVolumetricCm = 0;                // в тумане объёмный туман до этой дальности: свет фонарей виден в нём; 0 — выключен
	UPROPERTY() FLinearColor FogGlow = FLinearColor::Black;      // собственный свет объёмного тумана: неба как источника света нет, без него туман чёрный
	UPROPERTY() float FogAlbedo = 0;                      // какую долю света фонарей туман рассеивает: от неё яркость ореола вокруг огня
	UPROPERTY() float FogAreaDensity = 0;                 // клочья тумана над водой (материал Fog Area внутри объёмного тумана); 0 — нет
	UPROPERTY() int32 FogCards = 0;                       // карточки туманных банков вокруг судна; 0 — нет
	UPROPERTY() float FogCardOpacity = 0;
	UPROPERTY() FLinearColor FogCardColor = FLinearColor::Black;
	UPROPERTY() float RollDegrees = 0;                    // качка с борта на борт
	UPROPERTY() float RollSeconds = 0;
	UPROPERTY() float PitchDegrees = 0;                   // качка с носа на корму
	UPROPERTY() float PitchSeconds = 0;
	UPROPERTY() float ShipSpeedCm = 0;                    // скорость хода на виде, см в секунду
	UPROPERTY() float WakeAngleDegrees = 0;               // угол расхождения пены от носа
	UPROPERTY() FLinearColor DawnZenithColor = FLinearColor::Black;   // небо в рассвете финала: зенит
	UPROPERTY() FLinearColor DawnHorizonColor = FLinearColor::Black;  // и горизонт
	UPROPERTY() float DawnBrightness = 1;                             // во сколько раз ярче небо и вода в рассвете
	// Серый день: небо, луна за тучами и мгла днём. Цвета без Day — ночь; между ними — сумерки и рассвет между вахтами
	// (доля дневного света, UCutsceneSystem::GetDaylight).
	UPROPERTY() FLinearColor DaySkyZenithColor = FLinearColor::Black;
	UPROPERTY() FLinearColor DaySkyHorizonColor = FLinearColor::Black;
	UPROPERTY() FLinearColor DayMoonColor = FLinearColor::Black;
	UPROPERTY() FLinearColor DayMistColor = FLinearColor::Black;
	UPROPERTY() FLinearColor DuskColor = FLinearColor::Black;  // закат в сумерки: последний свет у горизонта, в мгле и на небе
};

// Надписи из labels.json.
USTRUCT()
struct FLabelData
{
	GENERATED_BODY()

	UPROPERTY() FString Bearing;

	// Строка состояния приёмника на мониторе приёма
	UPROPERTY() FString StatusNoise;
	UPROPERTY() FString StatusNear;
	UPROPERTY() FString StatusDecoding;
	UPROPERTY() FString StatusNoCharge;
	UPROPERTY() FString StatusReceived;
	UPROPERTY() FString StatusBroken;  // сразу после срыва приёма

	// Ручки приёмника и большой монитор поста «Эфир»
	UPROPERTY() FString RadioWave;       // подпись ручки длины волны
	UPROPERTY() FString RadioAmplitude;  // подпись ручки амплитуды
	UPROPERTY() FString RadioMatch;      // на экране ручки: её волна легла на волну-цель
	UPROPERTY() FString RadioShift;      // на экране длины волны: волна-цель сейчас уйдёт, стрелки — куда вести ручку
	UPROPERTY() FString RadioDead;       // на экранах ручек помехи: в эфире больше нечего ловить
	UPROPERTY() FString MonitorStart;    // первая строка сообщения в начале вахты
	UPROPERTY() FString MonitorEnd;      // первая строка итога вахты
	UPROPERTY() FString MonitorTasks;    // заголовок задач
	UPROPERTY() FString HintNext;        // итог на мониторе ждёт клавишу «Дальше»

	// Посты кабины и то, что собрано
	UPROPERTY() FString StationRadio;
	UPROPERTY() FString StationCourse;
	UPROPERTY() FString StationFinds;
	UPROPERTY() FString StationInventory;
	UPROPERTY() FString Box;               // рычаг ящика на посту «Инвентарь»

	// Тумблеры питания, по одному на пост
	UPROPERTY() FString SwitchLight;
	UPROPERTY() FString SwitchRadio;
	UPROPERTY() FString SwitchEngine;
	UPROPERTY() FString SwitchWinch;

	// Курс, ход, лебёдка, отбой
	UPROPERTY() FString CourseDial;       // пластинка ручки курса
	UPROPERTY() FString CourseAccept;     // пластинка кнопки «Принять»: идти курсом, на котором стоит ручка
	UPROPERTY() FString CourseOnPoint;    // экран курса: ручка на курсе точки, его можно принять
	UPROPERTY() FString CourseTaken;      // экран курса: курс принят
	UPROPERTY() FString CourseSignal;     // экран курса: пеленг сигнала
	UPROPERTY() FString Path;
	UPROPERTY() FString Heading;          // экран курса: куда смотрит нос сейчас
	UPROPERTY() FString Drift;            // экран курса: снос в тумане
	UPROPERTY() FString CourseLost;       // экран курса: туман сбил курс
	UPROPERTY() FString Socket;           // гнездо для деталей у двери
	UPROPERTY() FString Rest;             // кнопка «Отбой»: квота дня выполнена, день можно закончить

	// Большой монитор: подсказка, что сейчас можно сделать
	UPROPERTY() FString HintAir;
	UPROPERTY() FString HintCourse;
	UPROPERTY() FString HintTransit;
	UPROPERTY() FString HintMoving;   // судно идёт по курсу
	UPROPERTY() FString HintFind;
	UPROPERTY() FString HintLift;     // канат за бортом: ручкой до дна или обратно
	UPROPERTY() FString HintGrab;     // канат на дне у находки или наверху с грузом: рычаг захвата
	UPROPERTY() FString HintRest;     // квота дня выполнена
	UPROPERTY() FString HintRepair;   // что-то сломано, а починка в квоте
	UPROPERTY() FString HintDawn;           // задачи ночи выполнены, монстр ещё придёт
	UPROPERTY() FString HintGrip;           // кракен держит судно: ключ, когда хватка ослабнет
	UPROPERTY() FString HintMonsterNear;    // монстр приближается
	UPROPERTY() FString HintMonsterListen;  // монстр слушает
	UPROPERTY() FString HintMonsterDoor;    // монстр ломится в дверь
	UPROPERTY() FString HintMonsterHand;    // монстр тянет руку к лицу
	UPROPERTY() FString Noise;              // шкала шума на планке часов ночью
	UPROPERTY() TArray<FString> MonsterPhrases;  // монстр шепчет, пока слушает: по фразе на приход, по кругу
	UPROPERTY() FString MonsterHush;             // шкала шума выше половины
	UPROPERTY() FString SpeakerRadio;            // субтитр: кто говорит утром по радио
	UPROPERTY() FString SpeakerSignal;           // субтитр: голос, пробившийся в эфир (сигнал)
	UPROPERTY() FString SpeakerMonster;          // субтитр: монстр шепчет
	UPROPERTY() FString WhaleGap;           // на мониторе в последнюю ночь: насколько кракен позади
	UPROPERTY() FString HintFog;      // туман: курс потерян
	UPROPERTY() FString HintBreaker;  // заряд на нуле: щиток отключён

	UPROPERTY() FString NoClock;      // на месте часов вахты без таймера (учение)
	UPROPERTY() FString FinalTimer;   // финал ночи: красным рядом с таймером до рассвета, вместо часов вахты

	// Итог вахты (на мониторе) и экран провала
	UPROPERTY() FString SummaryTitle;
	UPROPERTY() FString EndDone;    // квота выполнена
	UPROPERTY() FString EndDawn;    // ночь без часов (учение): рассвет пришёл, а квота не выполнена
	UPROPERTY() FString EndSleep;   // день: время вышло, квота не выполнена
	UPROPERTY() FString EndCaught;  // ночь: время вышло, квота не выполнена
	UPROPERTY() FString EndHeard;   // ночь: монстр услышал игрока
	UPROPERTY() FString EndWhale;   // последняя ночь: кракен догнал
	UPROPERTY() FString EndDoor;    // ночь: засов не выдержал, он вошёл
	UPROPERTY() FString EndTouched; // ночь: рука нашла лицо
	UPROPERTY() FString DeathTitle; // провал ночью: экран гибели (под ним — EndHeard, EndDoor, EndTouched, EndCaught или EndWhale)
	UPROPERTY() FString SleepTitle; // провал днём: экран сна (под ним — EndSleep)
	UPROPERTY() FString Quota;      // строка квоты: сделано из нужного
	UPROPERTY() FString QuotaSignals;
	UPROPERTY() FString QuotaCourses;
	UPROPERTY() FString QuotaLifts;
	UPROPERTY() FString QuotaRepairs;
	UPROPERTY() FString GotFinds;
	UPROPERTY() FString GotNothing;
	UPROPERTY() FString Spent;
	UPROPERTY() FString NextWatch;
	UPROPERTY() FString ToEnding;   // кнопка итога последней вахты
	UPROPERTY() FString Restart;
	UPROPERTY() FString NoSignal;   // метка экрана гибели рядом с названием вахты

	// Знаки и подписи поверх кадра
	UPROPERTY() FString KeyUse;        // левая кнопка мыши — у кнопки экрана
	UPROPERTY() FString KeyBreath;     // правая кнопка мыши — у знака дыхания, пока монстр слушает
	UPROPERTY() FString ChoiceStay;    // выбор финала: у руки существа
	UPROPERTY() FString ChoiceLeave;   // и у двери
	UPROPERTY() FString TipInstalled;  // подпись детали: она установлена
	UPROPERTY() FString TipFound;      // поднята, но ещё не установлена

	UPROPERTY() FString Quit;          // кнопка концовки: закрыть игру (тексты меню — menu.json, FMenuData)

	// Совет перед меню при запуске
	UPROPERTY() FString AdviceText;  // играть в наушниках и в темноте
	UPROPERTY() FString AdviceHint;  // щелчок — дальше

	// Открывающая сцена при повторной игре с выключенным обучением: её можно пропустить щелчком.
	UPROPERTY() FString SkipScene;
};

// Как стоит судно в главном меню (Ship этапа в menu.json).
namespace MenuShipIds
{
	inline const FString Sail = TEXT("sail");      // идёт по курсу
	inline const FString Loop = TEXT("loop");      // ходит по кругу
	inline const FString Drift = TEXT("drift");    // дрейфует без света и хода
	inline const FString Moored = TEXT("moored");  // стоит у свай
}

// Этап главного меню из menu.json: каким меню выглядит на этом отрезке рейса или после концовки. Чем дальше рейс,
// тем хуже погода, больше обломков и чаще приходит монстр.
USTRUCT()
struct FMenuStageData
{
	GENERATED_BODY()

	UPROPERTY() FString Id;
	UPROPERTY() int32 FromWatch = 0;       // этап рейса: с этой вахты (с нуля), пока не начнётся следующий этап
	UPROPERTY() FString Ending;            // не пусто — этап после этой концовки (Id из endings.json), пока нет нового рейса
	UPROPERTY() FString Ship;              // MenuShipIds
	UPROPERTY() FString Legend;            // строка под названием игры: легенда карты, по ней видно, как далеко зашёл рейс
	UPROPERTY() float Daylight = 0;        // 0 — ночь, 1 — серый день
	UPROPERTY() float Rain = 0;            // дождь, от 0 до 1
	UPROPERTY() float Wind = 0;            // ветер (звук), от 0 до 1
	UPROPERTY() float Mist = 0;            // плотность мглы
	UPROPERTY() float Dark = 0;            // на столько ступеней экспозиции кадр темнее
	UPROPERTY() float CellCm = 0;          // на отрезок пути такой длины — не больше одной вещи в море
	UPROPERTY() float PropChance = 0;      // доля отрезков с вещью
	UPROPERTY() TArray<FString> Props;     // какие вещи встречаются (имена USeaProp; повтор — чаще)
	UPROPERTY() float CreatureChance = 0;  // доля буёв, за которыми прячется существо
	UPROPERTY() float BoardFirstSeconds = 0;  // через сколько секунд монстр взбирается на борт в первый раз; 0 — не приходит
	UPROPERTY() float BoardGapSeconds = 0;    // и через сколько после ухода — снова
};

// Главное меню и меню паузы из menu.json: ход судна по курсу, приход монстра, этапы и все тексты меню.
USTRUCT()
struct FMenuData
{
	GENERATED_BODY()

	// Ход и курс: курс — две синусоиды поперёк пути (размах и длина), по нему идёт судно и рисуется пунктир на воде
	UPROPERTY() float ShipSpeedCm = 0;
	UPROPERTY() float SwingACm = 0;
	UPROPERTY() float LengthACm = 0;
	UPROPERTY() float SwingBCm = 0;
	UPROPERTY() float LengthBCm = 0;
	UPROPERTY() float LoopRadiusCm = 0;     // круг, по которому судно ходит после «Бесконечности»
	UPROPERTY() float DriftSpeedShare = 0;  // дрейф: доля хода
	UPROPERTY() float AheadCm = 0;          // вещи в море появляются на столько впереди судна
	UPROPERTY() float BehindCm = 0;         // и убираются на столько позади
	UPROPERTY() float CourseAheadCm = 0;    // на столько вперёд нарисован курс
	UPROPERTY() float UnderwaySeconds = 0;  // за столько судно набирает и теряет ход

	// Монстр на борту, секунды: лампа садится и мигает; двигатель глохнет, свет гаснет; тишина; он взбирается, сидит
	// (не меньше SitSeconds и пока слышит мышь, но не дольше SitMaxSeconds; тихо QuietSeconds — уходит); тишина после; пуск
	UPROPERTY() float DreadSeconds = 0;
	UPROPERTY() float StopSeconds = 0;
	UPROPERTY() float HushSeconds = 0;
	UPROPERTY() float SitSeconds = 0;
	UPROPERTY() float SitMaxSeconds = 0;
	UPROPERTY() float QuietSeconds = 0;
	UPROPERTY() float AfterSeconds = 0;
	UPROPERTY() float StartSeconds = 0;
	// Без хода судно разворачивает бортом к луне: за SwingSeconds нос встаёт на BoardBowDegrees правее взгляда камеры
	// (она смотрит на луну). Поэтому приход монстра камера всегда снимает с одного места — с воды у правого борта.
	UPROPERTY() float BoardBowDegrees = 0;
	UPROPERTY() float SwingSeconds = 0;
	UPROPERTY() float MouseLoudShare = 0;    // мышь слышно в полную силу, когда курсор идёт со скоростью в столько ширин кадра в секунду
	UPROPERTY() float ClickHoldSeconds = 0;  // щелчок он слушает столько секунд
	UPROPERTY() float LeaveSeconds = 0;      // затемнение, с которым меню уходит в игру

	UPROPERTY() TArray<FMenuStageData> Stages;

	// Главное меню
	UPROPERTY() FString Title;
	UPROPERTY() FString Continue;
	UPROPERTY() FString NewGame;
	UPROPERTY() FString Settings;
	UPROPERTY() FString Quit;
	UPROPERTY() FString Team;

	// Подтверждения: новая игра поверх рейса, выход из игры, выход в главное меню из паузы
	UPROPERTY() FString ConfirmNewTitle;
	UPROPERTY() FString ConfirmNewText;
	UPROPERTY() FString ConfirmNewYes;
	UPROPERTY() FString ConfirmQuitTitle;
	UPROPERTY() FString ConfirmQuitText;   // только если есть рейс
	UPROPERTY() FString ConfirmLeaveTitle;
	UPROPERTY() FString ConfirmLeaveText;
	UPROPERTY() FString ConfirmYes;
	UPROPERTY() FString ConfirmNo;
	UPROPERTY() FString Cancel;

	// Настройки
	UPROPERTY() FString Language;
	UPROPERTY() FString LanguageRu;
	UPROPERTY() FString LanguageEn;
	UPROPERTY() FString LanguageLater;     // язык выбран посреди вахты: включится со следующей
	UPROPERTY() FString Tutorial;
	UPROPERTY() FString Difficulty;
	UPROPERTY() TArray<FString> DifficultyLevels;  // лёгкая, средняя, тяжёлая — как DifficultyTimeScales в balance.json
	UPROPERTY() FString On;
	UPROPERTY() FString Off;
	UPROPERTY() FString Master;
	UPROPERTY() FString Music;
	UPROPERTY() FString Effects;
	UPROPERTY() FString OutputDevice;
	UPROPERTY() FString OutputSystem;      // устройство вывода не выбрано: звучит устройство Windows по умолчанию
	UPROPERTY() FString Brightness;
	UPROPERTY() FString Calibrate;
	UPROPERTY() FString Psx;
	UPROPERTY() FString LookSpeed;
	UPROPERTY() FString Back;

	// Калибровка яркости
	UPROPERTY() FString CalibrateText;
	UPROPERTY() FString CalibrateSeen;
	UPROPERTY() FString CalibrateHidden;
	UPROPERTY() FString Done;

	// Меню паузы (прибор с ЖК) и концовка
	UPROPERTY() FString PauseTitle;
	UPROPERTY() FString PauseNote;
	UPROPERTY() FString Resume;
	UPROPERTY() FString PauseSettings;
	UPROPERTY() FString PauseLeave;
	UPROPERTY() FString ToMenu;            // кнопка концовки: в главное меню
};

// Данные игры: читаются из JSON один раз при запуске и дальше не меняются.
UCLASS()
class UGameData : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	// false, если хотя бы один файл не прочитан или не прошёл проверку. Причина — в логе, категория LogUnmoored.
	bool IsLoaded() const { return bLoaded; }

	const FBalanceData& GetBalance() const { return Balance; }
	const FSoundData& GetSound() const { return Sound; }
	const TArray<FSignalData>& GetSignals() const { return SignalList.Signals; }
	const FLabelData& GetLabels() const { return Labels; }
	const TArray<FWatchData>& GetWatches() const { return WatchList.Watches; }
	const TArray<FUpgradeData>& GetUpgrades() const { return UpgradeList.Upgrades; }
	const TArray<FItemData>& GetItems() const { return ItemList.Items; }
	const TArray<FEndingData>& GetEndings() const { return EndingList.Endings; }
	const FSurfaceList& GetSurfaces() const { return SurfaceList; }
	const FLookData& GetLook() const { return Look; }
	const FSeaData& GetSea() const { return Sea; }
	const TArray<FSceneData>& GetScenes() const { return SceneList.Scenes; }
	const FString& GetOpening() const { return SceneList.Opening; }
	// Сцены между вахтой WatchIndex и следующей, по порядку: день уходит в ночь — сумерки (Dusk), потом сцена дня;
	// ночь уходит в день — сцена ночи, потом рассвет (Dawn); после последней вахты — только её сцена (финал).
	// SceneAfter — сцена вахты, которую выбрал контроллер (SceneAfter или SceneAfterAllHeard). Пустые пропущены.
	TArray<FString> GetScenesBetween(int32 WatchIndex, const FString& SceneAfter) const;
	const FNoteData& GetNote() const { return Note; }
	const FTutorialData& GetTutorial() const { return Tutorial; }
	const FMenuData& GetMenu() const { return Menu; }

	// Запись реплики (WakeClip вахты, Clip шага сцены) на языке игры: Content/Data/Sounds/Voice/<id>_<язык>.wav.
	FString GetClipPath(const FString& ClipId) const;

	// Читает и проверяет все файлы. Этим же методом тест баланса берёт настоящие числа.
	bool Load();

	// Язык текстов: ru или en. Английский — тот же русский текст, переведённый по en.json при загрузке.
	// Смена языка перечитывает файлы; мир после этого открывается заново, и системы берут уже переведённые данные.
	const FString& GetLanguage() const { return Language; }
	void SetLanguage(const FString& InLanguage);
	const TArray<FString>& GetMissingTranslations() const { return MissingTranslations; }  // русские строки без перевода

private:
	bool bLoaded = false;
	FString Language = TEXT("ru");
	TArray<FString> MissingTranslations;

	UPROPERTY() FBalanceData Balance;
	UPROPERTY() FSoundData Sound;
	UPROPERTY() FSignalList SignalList;
	UPROPERTY() FLabelData Labels;
	UPROPERTY() FWatchList WatchList;
	UPROPERTY() FUpgradeList UpgradeList;
	UPROPERTY() FItemList ItemList;
	UPROPERTY() FEndingList EndingList;
	UPROPERTY() FSurfaceList SurfaceList;
	UPROPERTY() FLookData Look;
	UPROPERTY() FSeaData Sea;
	UPROPERTY() FSceneList SceneList;
	UPROPERTY() FNoteData Note;
	UPROPERTY() FTutorialData Tutorial;
	UPROPERTY() FMenuData Menu;
};
