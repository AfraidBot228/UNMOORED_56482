#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"
#include "Subsystems/WorldSubsystem.h"
#include "CutsceneSystem.generated.h"

class UShipState;

// Фигура сцены сейчас: где она и видна ли. Направление и расстояние — от игрока, высота — от пола.
struct FStageFigure
{
	FString Name;
	bool bVisible = false;
	float Yaw = 0;
	float Distance = 0;
	float Height = 0;
	float Scale = 1;
	float Pitch = 0;  // наклон назад в градусах, минус — вперёд
	float Crumble = 0;  // рассыпается (шаг Crumble, существо на палубе): 0 — целая, к 1 — рассыпалась, и её уже нет
};

// Существо на палубе днём (задача 33): ждёт своего момента и взгляда к окну, стоит, его увидели, рассыпается; кончилось.
enum class ESighting : uint8
{
	Waiting,
	Standing,
	Seen,
	Crumbling,
	Over,
};

// Частицы сцены сейчас: какие (sparks, dust, drips, spray), где (как у фигуры) и насколько густо (1 — обычно).
struct FStageEmitter
{
	FString Kind;
	float Yaw = 0;
	float Distance = 0;
	float Height = 0;
	float Rate = 1;
};

// Разовый звук сцены: какая запись (Id строки Effects в sound.json), где (как у фигуры; Distance 0 — у самой головы)
// и насколько громко (1 — полная).
struct FStageSound
{
	FString Id;
	float Yaw = 0;
	float Distance = 0;
	float Height = 0;
	float Share = 1;
};

// Дверь открыта (задача 34): закрыта и ждёт окна, открыта и ещё не замечена, замечена, снова закрыта — за рейс больше никогда.
enum class EDoorAjar : uint8
{
	Waiting,
	Open,
	Seen,
	Over,
};

// Сцены: события между вахтами (забирают управление и ведут взгляд) и внутри дней (игрок продолжает работать).
// Сцена — таймлайн шагов из cutscenes.json; в каждый момент её состояние считается заново по времени от начала сцены:
// куда смотрит игрок, где фигуры, яркость лампы и мигает ли она, реплика, засов и дверь, толчки и качка кадра, где сыплются
// частицы, насколько сужен угол обзора, открыты ли веки, мутен ли кадр, подался ли взгляд вперёд, сколько дневного света
// и какие разовые звуки уже прозвучали.
// Разбитое окно остаётся разбитым до конца игры.
//
// Знает только данные и состояние (UShipState: какая вахта, идёт ли она, на ходу ли судно, туман, рядом ли монстр):
// события внутри вахты запускает по её часам, с начала вахты, по времени хода или тумана; пока рядом монстр, событие ждёт.
// Сцену между вахтами запускает контроллер игрока, когда нажата кнопка итога; он же говорит, где дверь в кадре (SetDoorView).
// Кабина, фигуры и взгляд только показывают то, что здесь посчитано.
UCLASS()
class UCutsceneSystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	// Ночь, когда дверь окажется открытой, выбирается здесь же случайно (ChooseDoorNight); рейс из сохранения её заменит.
	void Setup(UShipState* InShip, const TArray<FSceneData>& InScenes, const TArray<FWatchData>& InWatches, const FBalanceData& InBalance = FBalanceData());

	// Начать сцену. ViewYaw и ViewPitch — куда игрок смотрит сейчас: оттуда сцена поворачивает взгляд. false — такой сцены нет.
	bool Play(const FString& SceneId, float ViewYaw = 0, float ViewPitch = 0);

	// Один шаг времени. В игре его делает Tick, в тесте — сам тест.
	void Advance(float DeltaSeconds);

	// Чтение
	bool IsPlaying() const { return Scene != nullptr; }
	const FString& GetSceneId() const;                   // идущая сцена; пусто — сцены нет
	bool IsBlocking() const { return Scene && Scene->Blocking && !bFree; }  // идёт сцена, которая держит управление
	float GetSceneTime() const { return SceneTime; }
	bool GetView(float& OutYaw, float& OutPitch) const;  // true — взглядом сейчас управляет сцена
	const TArray<FStageFigure>& GetFigures() const { return Figures; }  // все фигуры всех сцен, видимые и спрятанные
	float GetLampShare() const { return LampShare; }     // 1 — лампа как обычно, 0 — погашена
	const FString& GetSpeaker() const { return Speaker; }
	const FString& GetText() const { return Text; }      // пусто — реплики нет
	const FString& GetVoice() const { return Voice; }    // голос реплики из sound.json
	const FString& GetClip() const { return Clip; }      // запись реплики; пусто — звучат буквы
	const FString& GetTapeText() const { return TapeText; }
	const FString& GetMusic() const;                     // музыка идущей сцены (Music в cutscenes.json); пусто — как в вахте
	float GetBoltShare() const { return BoltShare; }     // 0 — засов задвинут, 1 — отодвинут
	float GetDoorShare() const { return DoorShare; }     // 0 — дверь закрыта, 1 — открыта
	bool IsWindowBroken(float Yaw) const;                // окно в этом направлении разбито
	int32 GetBrokenWindowCount() const { return BrokenWindowYaws.Num(); }  // сколько окон разбито: выросло — разбилось ещё одно (для звука)
	float GetLastBrokenYaw() const { return BrokenWindowYaws.IsEmpty() ? 0.f : BrokenWindowYaws.Last(); }  // где разбилось последнее (для звука)
	// Рейс из сохранения (Game/Voyage): окна, разбитые в прошлых вахтах, разбиты и теперь.
	const TArray<float>& GetBrokenWindows() const { return BrokenWindowYaws; }
	void BreakWindow(float Yaw) { BrokenWindowYaws.Add(Yaw); }
	float GetDawnShare() const { return DawnShare; }     // 0 — ночь, 1 — рассвет финала
	// Дневной свет: 1 — серый день, 0 — ночь. Вне сцен — свет вахты; сцена начинает со света, который был (во время вахты —
	// с её света), и меняет его только шагом Daylight: сумерки и рассвет между вахтами. Сцена дня после сумерек так и идёт
	// ночью, а следующая вахта начинается с того света, на котором кончились сцены, — без скачка.
	float GetDaylight() const { return HeldDaylight >= 0 ? HeldDaylight : Daylight; }
	// Главное меню — вид на судно снаружи, и свет там свой (этап меню: обычно ночь), с какой бы вахты ни продолжался
	// рейс. Держит его контроллер игрока, пока меню открыто; отпускает под затемнением, с которым начинается игра.
	void HoldDaylight(float Share) { HeldDaylight = FMath::Clamp(Share, 0.f, 1.f); }
	void ReleaseDaylight() { HeldDaylight = -1; }
	float GetDuskShare() const { return DuskShare; }     // закат в сумерки: 0 — нет, 1 — горизонт тлеет в полную силу
	float GetFadeShare() const { return FadeShare; }     // 0 — кадр как есть, 1 — залит белым (или чёрным, IsFadeBlack)
	bool IsFadeBlack() const { return bFadeBlack; }
	float GetShake() const { return Shake; }             // толчок: размах дрожи кадра сейчас, градусы
	float GetSway() const { return Sway; }               // качка: размах медленного качания кадра, градусы
	bool IsFlickering() const { return bFlicker; }       // лампа мигает: провалы считает кабина, как при подходе монстра
	const TArray<FStageEmitter>& GetEmitters() const { return Emitters; }  // частицы, которые сыплются сейчас
	float GetZoom() const { return Zoom; }               // угол обзора — доля обычного (1 — как всегда), пока сцена ведёт взгляд
	bool IsChoiceOpen() const { return Scene && bChoice; }  // финал: можно шагнуть за дверь или взять существо за руку
	float GetLidsShare() const { return LidsShare; }     // 1 — веки открыты, 0 — сомкнуты
	float GetBlurShare() const { return BlurShare; }     // 0 — кадр резкий, 1 — совсем мутный
	FVector GetEyeCm() const { return EyeCm; }          // куда сцена увела глаза от центра кабины на высоте глаз, см (оси кабины)
	float GetStepPhase() const { return StepPhase; }    // шагов (Walk) с начала сцены: дробная часть — нога в воздухе
	// Разовые звуки сцены, которые уже прозвучали, по порядку: новый шаг дописывает свой в конец. Новая сцена начинает
	// список заново и прибавляет GetPlays — звук играет тот, кто помнит, сколько уже сыграл.
	const TArray<FStageSound>& GetSounds() const { return Sounds; }
	int32 GetPlays() const { return Plays; }

	// Дверь открыта (задача 34). Раз за рейс, под конец ночи GetDoorNight — между предпоследним и последним приходом монстра
	// (он ушёл не меньше DoorAjarAfterSeconds назад, тревога перед последним не идёт), а запасное окно — после последнего,
	// пока ночь идёт или итог ждёт «Дальше»; сцены нет — дверь оказывается открытой настежь и засов отодвинут, без движения
	// и звука: только пока игрок стоит там, откуда её не видно (DoorAjarFrom), а проём не в кадре. Увидел — резкий звук
	// (GetDoorStartles), больше ничего; проём ушёл из кадра — дверь тихо закрыта, будто показалось, и больше за рейс не откроется.
	// Пора прийти монстру, а дверь открыта, — приход ждёт (UShipState::IsMonsterDue), пока дверь не закроется, уйдя из кадра.
	// Не заметили до конца ночи — событие переходит на следующую ночь с OpenDoor.
	int32 GetDoorNight() const { return DoorNight; }        // с этой вахты событие ждёт своей ночи; −1 — ни с какой
	void SetDoorNight(int32 Watch) { DoorNight = Watch; }   // рейс из сохранения (Game/Voyage), ключ -OpenDoor
	int32 ChooseDoorNight(int32 FromWatch) const;            // случайная ночь по весам OpenDoor, не раньше FromWatch; −1 — таких нет
	bool IsDoorNoticed() const { return bDoorNoticed; }     // открытую дверь уже заметили: за этот рейс — больше никогда
	void SetDoorNoticed(bool bNoticed) { bDoorNoticed = bNoticed; }  // рейс из сохранения
	// Где дверь для игрока, от контроллера каждый кадр: bHidden — он стоит там, откуда двери не видно, и проём не в кадре;
	// bInFrame — проём хоть краем в кадре; bSeen — середина проёма в кадре (DoorSeenFrameShare).
	void SetDoorView(bool bHidden, bool bInFrame, bool bSeen);
	bool IsDoorAjar() const { return DoorAjar == EDoorAjar::Open || DoorAjar == EDoorAjar::Seen; }  // кабина держит дверь открытой, засов — отодвинутым
	EDoorAjar GetDoorAjar() const { return DoorAjar; }
	bool IsDoorWindowOpen() const { return bDoorWindow; }   // окно события открыто, дверь ждёт, когда её не будет видно (автопилот -AutoDoor)
	int32 GetDoorStartles() const { return DoorStartles; }  // сколько раз открытую дверь заметили: выросло — резкий звук

	// Существо на палубе (задача 33, FSightingData). В вахту с SightingChance, в случайный момент между FromSeconds и ToSeconds
	// и дальше, пока не выпадет случай: после побудки, вне событий и прихода монстра, пока ничего не сломано (ремонт), стекло
	// не залито и мини-игра по расписанию не близко, — существо появляется на месте из Places, которое за краем кадра (не дальше
	// LeadDegrees), когда взгляд поворачивается к нему: игрок вот-вот посмотрит в это окно. Увидели — через BeatSeconds оно
	// рассыпается за CrumbleSeconds (под палубу не уходит). Не увидели за WaitSeconds — уходит, пока его не видно, и ждёт снова.
	// Раз за вахту; пока оно на палубе, события вахты ждут. Его фигура — последняя в GetFigures (SightingFigure): сцены её не трогают.
	// Где глаза и куда смотрят — от контроллера каждый кадр: камера в осях кабины, её поворот, угол обзора по ширине и доля
	// ширины кадра к высоте. Не сказал — будто никуда не смотрит: существо не появится.
	void SetSightingView(const FVector& Eye, const FRotator& View, float FovDegrees, float Aspect);
	ESighting GetSighting() const { return Sighting; }
	float GetSightingTime() const { return SightingTime; }  // сколько секунд идёт нынешнее состояние существа на палубе
	void ForceSighting(int32 Place);  // кадры проверки (-Sighting): в эту вахту, сразу после побудки; на этом месте из Places даже на виду, −1 — где обычно

	// Прервать сцену: игрок сделал выбор в финале. Об окончании не сообщается. Видимые фигуры не пропадают на глазах:
	// существо рассыпается за CrumbleSeconds, остальное ждёт его и прячется вместе с ним (так и в конце сцены).
	void Stop();

	FSimpleMulticastDelegate OnFinished;  // сцена, забиравшая управление, кончилась

	// UTickableWorldSubsystem
	virtual void Tick(float DeltaTime) override { Advance(DeltaTime); }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UCutsceneSystem, STATGROUP_Tickables); }

private:
	void Evaluate();  // состояние сцены в момент SceneTime
	float GetWatchDaylight() const;  // свет вахты: днём 1, ночью 0; до первой вахты — свет первой
	void AdvanceDoor(float DeltaSeconds);
	void AdvanceSighting(float DeltaSeconds);
	void AdvanceLeftover(float DeltaSeconds);
	bool CanSight() const;  // существу на палубе сейчас можно появиться: момент настал, ничто другое не идёт
	bool IsSightingOn() const { return Sighting == ESighting::Standing || Sighting == ESighting::Seen || Sighting == ESighting::Crumbling; }
	int32 GetSceneFigureCount() const { return Figures.Num() - 1; }  // фигуры сцен: все, кроме последней — существа на палубе

	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	TArray<FSceneData> Scenes;
	TArray<FWatchData> Watches;

	const FSceneData* Scene = nullptr;  // идущая сцена
	float SceneTime = 0;
	float SceneLength = 0;
	float StartYaw = 0;
	float StartPitch = 0;

	// События внутри вахты: часы с её начала (EEventClock: вахта, ход, туман) и какие события уже были.
	int32 SeenStarts = -1;
	float Clocks[int32(EEventClock::Fog) + 1] = {};
	TArray<int32> PlayedEvents;

	// То, что показывается сейчас
	TArray<FStageFigure> Figures;
	bool bViewDriven = false;
	float ViewYaw = 0;
	float ViewPitch = 0;
	float LampShare = 1;
	FString Speaker;
	FString Text;
	FString Voice;
	FString Clip;
	FString TapeText;
	float BoltShare = 0;
	float DoorShare = 0;
	float DawnShare = 0;
	float Daylight = 1;
	float HeldDaylight = -1;  // главное меню держит свой свет: доля дневного; меньше нуля — не держит
	float StartDaylight = 1;  // свет в начале идущей сцены
	float DuskShare = 0;
	float FadeShare = 0;
	bool bFadeBlack = false;
	float Shake = 0;
	float Sway = 0;
	bool bFlicker = false;
	TArray<FStageEmitter> Emitters;
	float Zoom = 1;
	bool bFree = false;
	bool bChoice = false;
	float LidsShare = 1;
	float BlurShare = 0;
	FVector EyeCm = FVector::ZeroVector;
	float StepPhase = 0;
	TArray<FStageSound> Sounds;
	int32 Plays = 0;
	TArray<float> BrokenWindowYaws;

	// Дверь открыта: рейс — с какой ночи и заметили ли; вахта — что с дверью и сколько секунд монстра нет рядом; кадр — где проём.
	float DoorAfterSeconds = 0;
	int32 DoorNight = -1;
	bool bDoorNoticed = false;
	EDoorAjar DoorAjar = EDoorAjar::Waiting;
	float DoorQuietSeconds = 0;
	bool bDoorWindow = false;
	bool bDoorHidden = false;
	bool bDoorInFrame = true;  // контроллер не сказал — будто проём в кадре: без него дверь не откроется
	bool bDoorSeen = false;
	int32 DoorStartles = 0;

	// Шаг Crumble: до какого времени сцены рассыпается каждая фигура (по порядку Figures); меньше нуля — не рассыпается.
	TArray<float> CrumbleEnds;
	// Сцена кончилась или прервана при видимых фигурах: сколько секунд они уже рассыпаются; меньше нуля — нет таких.
	float LeftoverSeconds = -1;

	// Существо на палубе: числа, момент этой вахты (меньше нуля — не в эту), место, сколько идёт состояние; взгляд игрока.
	FBalanceData Balance;
	ESighting Sighting = ESighting::Over;
	float SightingAt = -1;
	int32 SightingPlace = INDEX_NONE;
	bool bForced = false;             // кадры проверки (-Sighting): сразу после побудки; на месте ForcedPlace (даже на виду) или, если его нет, как обычно
	int32 ForcedPlace = INDEX_NONE;
	float SightingTime = 0;
	bool bSightView = false;
	FVector SightEye = FVector::ZeroVector;
	FRotator SightView = FRotator::ZeroRotator;
	float SightHalfWidth = 45;   // полуугол кадра по ширине и по высоте, градусы
	float SightHalfHeight = 30;
	float SightLastYaw = 0;
	float SightYawRate = 0;      // как быстро поворачивается взгляд, градусы в секунду (вправо — плюс)
};
