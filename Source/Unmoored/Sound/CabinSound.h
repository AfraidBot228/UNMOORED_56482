#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sound/CabinSynth.h"
#include "Sound/Heartbeat.h"
#include "CabinSound.generated.h"

class ABridgeRoom;
class AIgnitionKey;
class AInventoryBox;
class ARepairHatch;
class ATaskMonitor;
class AWhaleChase;
class AWinchDrum;
class AMenuStage;
class AMonsterFigure;
class UCutsceneSystem;
class UMenuVoyage;
class UMonsterSystem;
class UPowerSystem;
class URadioSystem;
class UShipState;
class UWatchDirector;
struct FStageFigure;
enum class EMonsterState : uint8;
enum class EStation : uint8;

// Звук кабины: каждый кадр читает состояние и системы и говорит синтезатору, что должно звучать и откуда: голова
// игрока — камера, у каждого звука — место его источника (монстр у окна, в двери или в луже, удар щупальца, лебёдка,
// щиток, дверь, прибор под рукой), и в наушниках слышно, где он.
// Он же решает, кто сейчас говорит — реплика сцены, шёпот монстра, утреннее радио, голос в эфире: это субтитр,
// а если у реплики есть запись — и её звук. Записей сейчас нет: реплики идут только субтитрами.
// Как приборы, только показывает: в состояние и системы ничего не пишет.
UCLASS()
class ACabinSound : public AActor
{
	GENERATED_BODY()

public:
	ACabinSound();

	virtual void Tick(float DeltaSeconds) override;

	// Щелчок тумблера или кнопки: его просит контроллер игрока, когда нажат прибор. Дверь (ADoorKnocker) отвечает стуком.
	void PlayClick(const AActor* Pressed = nullptr);
	void PlayChime();  // шаг обучения сделан

	// Меню и прибор паузы: щелчки строк, шорох прибора, щелчки и гул его ЖК. Их просят контроллер игрока и прибор
	// паузы — и под паузой: синтезатор играет и тогда, а сам этот актор стоит вместе с миром.
	void PlayUi(EUiSound Which);
	// Пауза: мир глохнет (Hush от 0 до 1 — тише и без верха), ЖК прибора гудит (Lcd от 0 до 1).
	void SetPause(float Hush, float Lcd);
	// Громкости из настроек (ползунки от 0 до 1): общая, музыка, эффекты.
	void SetVolumes(float Master, float Music, float Effects);

	// Кто и что говорит сейчас: субтитр внизу кадра. Пустой текст — никто не говорит.
	const FString& GetSpeaker() const { return Speaker; }
	const FString& GetSpoken() const { return Spoken; }
	// Кто говорит — идентификатором (SpeakerIds в UI/InterfaceStyle): по нему субтитр выбирает вид.
	const FString& GetSpeakerId() const { return SpeakerId; }
	// Реплика целиком: радио и голос в эфире печатаются по буквам (GetSpoken — уже сказанная часть), а место под
	// всю строку субтитр занимает сразу.
	const FString& GetSpokenWhole() const { return SpokenWhole; }

	// Откуда грозит (подсказка направления в обучении): монстр рядом или тревожный звук за последние
	// ThreatHoldSeconds (всплеск, скрип по стеклу, удар, разбитое окно). false — ниоткуда.
	bool GetThreat(FVector& Where) const;

	// Своё сердце (Sound/Heartbeat): кадр бьётся в такт — от 0 до 1 после каждого удара (его читает ABridgePawn).
	float GetHeartPulse() const;

protected:
	virtual void BeginPlay() override;

private:
	void OnReceptionBroken();
	void OnRepairSpark();  // искра в щитке: ошибка в починке или рубильник замкнул цепь
	void Speak();  // субтитр реплики и её запись, если она есть

	// Звуки событий: разовые — по переменам в состоянии и системах, петли — Sound/EffectMix.
	bool IsTapePrinting();                    // лента печатает: текст на ней растёт или сцена дала новый
	void PlayMonster(float DeltaSeconds, bool bScreen);  // приход монстра, дыхание и сердце игрока, туннель слуха
	void PlayWeather(bool bScreen);           // гром ночью, гудок в тумане
	void PlayKraken();                        // зов и удары кракена в погоне
	void PlayScene();                         // засов, дверь, разбитое окно, фигуры из воды, кракен в сцене
	void PlayFurniture();                     // ящик «Инвентаря» и дверцы щитков под столами
	void PlayNews();                          // новое на большом мониторе
	void PlayMenu();                          // главное меню: шторм снаружи, судно, монстр на борту
	void Play(ERecording Which, float Share = 1, bool bOutside = false, float Rate = 1);  // у самой головы: своё дыхание, сердце
	void PlayAt(ERecording Which, const FVector& Where, float Share = 1, bool bOutside = false, float Rate = 1);
	void PlayLater(float Delay, ERecording Which, const FVector& Where);
	void NoteThreat(const FVector& Where);    // тревожный звук: подсказка направления в обучении покажет, откуда он
	bool IsDue(double& At, bool bActive, float MinSeconds, float MaxSeconds) const;  // редкий звук: пора ли

	// Где источники звука (точки в мире).
	FVector GetPanelPoint(EStation Station) const;      // середина рабочей панели поста
	FVector GetFigurePoint(const FStageFigure& Figure) const;
	FVector GetFarPoint() const;                        // далеко в море, в случайной стороне: гром, гудок
	FVector GetArrivalPoint() const;                    // откуда придёт монстр: у борта, у кормы или под полом поста
	void PlayDoor();                                    // монстр ломится в дверь: удары, скрип перед ними, засов

	UPROPERTY()
	TObjectPtr<UCabinSynth> Synth;

	UPROPERTY()
	TObjectPtr<UShipState> Ship;

	UPROPERTY()
	TObjectPtr<URadioSystem> Radio;

	UPROPERTY()
	TObjectPtr<UPowerSystem> Power;

	UPROPERTY()
	TObjectPtr<UWatchDirector> Director;

	UPROPERTY()
	TObjectPtr<UCutsceneSystem> Cutscene;

	UPROPERTY()
	TObjectPtr<UMonsterSystem> Monster;

	UPROPERTY()
	TObjectPtr<AWhaleChase> Chase;    // удары кракена в погоне: GetStrikeCount

	// Главное меню: что там сейчас (UMenuVoyage) и где это в мире (AMenuStage).
	UPROPERTY()
	TObjectPtr<UMenuVoyage> Menu;

	UPROPERTY()
	TObjectPtr<AMenuStage> MenuStage;
	bool bMenuHeard = false;          // в прошлом кадре звучало главное меню
	int32 MenuStartsSeen = 0;         // стартер и всплески меню, которые уже прозвучали
	int32 MenuSplashesSeen = 0;
	FVector MenuFigureSeen = FVector::ZeroVector;  // где монстр на борту был в прошлом кадре: идёт — слышны шаги
	double NextMenuHorn = 0;          // когда следующий далёкий гудок и стон корпуса
	double NextMenuGroan = 0;

	UPROPERTY()
	TObjectPtr<AMonsterFigure> NightFigure;  // монстр ночи вошёл в воду или вышел из неё: GetSplashCount
	int32 SplashesSeen = 0;

	UPROPERTY()
	TObjectPtr<AInventoryBox> Box;    // ход ящика: GetMotion

	UPROPERTY()
	TArray<TObjectPtr<ARepairHatch>> Hatches;  // дверцы щитков: GetDoorShare

	UPROPERTY()
	TObjectPtr<ABridgeRoom> Room;     // где посты, дверь

	UPROPERTY()
	TObjectPtr<ATaskMonitor> TaskMonitor;  // новое на большом мониторе: GetNewsCount

	UPROPERTY()
	TObjectPtr<AIgnitionKey> Ignition;  // стартер звучит у ключа зажигания

	float BoxSeen = 0;
	int32 PlugSeen = 0;  // сколько раз деталь садилась в гнездо (AInventoryBox::GetPlugCount)
	TArray<float> HatchSeen;
	int32 NewsSeen = 0;
	double NoticeAt = -1e9;           // настоящее время последнего звука нового на мониторе
	FVector ThreatPoint = FVector::ZeroVector;
	double ThreatAt = -1e9;           // когда прозвучал последний тревожный звук

	bool bWasTripped = false;         // щиток был отключён в прошлом кадре
	bool bWasEngine = false;          // двигатель работал в прошлом кадре

	FString Speaker;
	FString Spoken;
	FString SpeakerId;
	FString SpokenWhole;
	FString LineKey;                  // какая реплика звучит; сменилась — играет запись новой, если она есть
	int32 WakeSeen = 0;               // длина побудки и расшифровки в прошлом кадре
	int32 DecodedSeen = 0;
	double DecodedChangedAt = -1e9;   // когда менялась расшифровка: её субтитр держится ещё SignalHoldSeconds
	int32 HushVisit = -1;             // приход, в котором шум перевалил за порог: до его конца монстр шикает
	int32 DreadCuesSeen = 0;          // сколько звуков перед приходом уже прозвучало (0–3)
	bool bCreakSeen = false;          // палуба уже скрипнула под ним в этот подход
	double NextFearBreath = 0;        // когда следующий вдох или выдох от страха
	bool bFearInhale = true;
	int32 DoorStrikesSeen = 0;        // рывки двери, промахи и Great скилл-чека за приход
	int32 CrawlerStepsSeen = 0;       // шаги ползуна (финальная стадия): выросло — лапа встала
	int32 MissesSeen = 0;
	int32 GreatsSeen = 0;
	bool bCheckSeen = false;          // звон перед этим рывком уже прозвучал

	// Что было в прошлом кадре: разовый звук играет, когда это изменилось
	EMonsterState MonsterSeen{};
	bool bWasHolding = false;         // игрок задерживал дыхание
	int32 TapePrinted = 0;            // сколько букв побудки и расшифровки на ленте
	FString SceneTapeSeen;
	double PrintedUntil = 0;          // до этого времени лента стрекочет
	FHeart Heart;                     // своё сердце: напряжение, ритм и кадр в такт
	double NextThunder = 0;           // когда следующий редкий звук; 0 — отсчёт не начат
	double NextFoghorn = 0;
	double NextKrakenCall = 0;
	int32 StrikesSeen = 0;
	int32 GripSqueezesSeen = 0;  // хватка кракена сжалась — корпус стонет у носа
	int32 GripFailsSeen = 0;     // заводил, пока хватка сжата: стартер провернул вхолостую
	float BoltSeen = 0;
	float DoorSeen = 0;
	bool bBoltMoved = false;
	bool bDoorMoved = false;
	int32 StartlesSeen = 0;  // открытую дверь заметили (UCutsceneSystem::GetDoorStartles): выросло — резкий аккорд
	int32 WindowsSeen = 0;
	int32 HookSeen = 0;               // захват лебёдки (EWinchHook): сменился — рычаг лязгнул
	float SlipSeen = 0;               // храповик ручки лебёдки: на сколько градусов уже прощёлкал (GetCrankSlip)

	UPROPERTY()
	TObjectPtr<AWinchDrum> WinchDrum; // находка упала в воронку у окна: GetDropCount
	int32 DropsSeen = 0;
	TArray<float> FigureHeights;      // фигуры сцен (UCutsceneSystem::GetFigures): высота и видна ли
	TArray<bool> FigureShown;
	TArray<bool> FigureCrumbling;     // существо рассыпается: шорох — один раз, когда началось
	int32 ScenePlaysSeen = 0;         // разовые звуки сцен (UCutsceneSystem::GetSounds): чья сцена и сколько уже сыграно
	int32 SceneSoundsPlayed = 0;
	double WaterPlayedAt = -1e9;      // когда фигура сцены последний раз плеснула

	struct FDelayedEffect
	{
		double At;
		ERecording Which;
		FVector Where;
	};
	TArray<FDelayedEffect> Delayed;   // удар щупальца звучит, когда оно долетает

#if !UE_BUILD_SHIPPING
	// Звук кадром не снять: что и с какой громкостью играет, пишется в лог строками «Sound: ...».
	void LogSound(const FString& What);
	FString LoggedMix;
	double LoggedMixTime = 0;
	bool bHushLogged = false;
#endif
};
