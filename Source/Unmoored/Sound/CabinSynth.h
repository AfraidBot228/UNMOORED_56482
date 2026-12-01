#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "Data/GameData.h"
#include "Sound/MusicChoice.h"
#include <atomic>
#include "CabinSynth.generated.h"

// Записи из Content/Data/Sounds/<имя>.wav (их готовит Tools/prepare_sounds.py; имена — RecordingNames в CabinSynth.cpp).
enum class ERecording : uint8
{
	Water,      // петли
	Wind,
	Creaks,
	Hum,
	EngineIdle,
	EngineMoving,
	Static,
	Winch,
	MusicMenu,  // музыка: дорожки EMusic по порядку
	MusicDay,
	MusicNight,
	MusicChase,
	MonsterBreath,  // петли событий (SetEffect): громкость — доля от ACabinSound и строка Effects в sound.json
	MonsterSteps,
	Rain,
	Teletype,
	LampBuzz,
	Crank,      // скрип ручки лебёдки: доля — скорость ручки
	Switch,     // разовые звуки
	Breaker,
	Spotlight,
	GlassSqueak,    // разовые звуки событий (PlayEffect): громкость — строка Effects в sound.json
	Splash,
	Bubbles,
	KrakenCall,
	HullHit,
	HullGroan,
	TentacleSlap,
	Suction,
	Thunder,
	Foghorn,
	Door,
	Bolt,
	Knock,
	GlassBreak,
	BreathIn,
	Gasp,
	BreathOut,
	Heartbeat,
	Hatch,      // мягкий короткий скрип: дверца щитка, створка ящика «Инвентаря»
	Latch,      // глухой щелчок: дверца щитка закрылась, ящик тронулся из стола или сел в него
	SkillCheck, // звон перед кольцом скилл-чека у двери — свой синтез (Tools/make_skillcheck.py)
};
const int32 RecordingCount = 42;
static_assert(int32(ERecording::MusicChase) - int32(ERecording::MusicMenu) + 1 == MusicCount, "одна запись на дорожку музыки");
static_assert(int32(ERecording::SkillCheck) + 1 == RecordingCount, "RecordingCount — число записей");

// Место голоса: свой у каждой записи (тон и треск эфира — у шума эфира, гудки щитка — у щелчка автомата), и два
// у голосов синтеза без записи. Голос без места звучит посередине: у самой головы (дыхание, сердце) или вокруг (море, дождь).
const int32 StarterPlace = RecordingCount;      // стартер двигателя — у ключа зажигания
const int32 NoticePlace = RecordingCount + 1;   // звук нового на большом мониторе — у монитора
const int32 CrumblePlace = RecordingCount + 2;  // существо рассыпается — там, где оно
const int32 PlaceCount = RecordingCount + 3;

// Звуки меню и прибора паузы. Они идут мимо «глухоты» паузы: мир под ней глохнет, а щелчки меню слышны как есть.
enum class EUiSound : uint8
{
	Hover,       // курсор встал на строку меню: едва слышный щелчок
	Press,       // нажали: тумблер, как у приборов
	Back,        // закрыли окно, отказались: глухой щелчок
	Slide,       // ползунок прошёл деление: храповик
	DeviceUp,    // прибор паузы подняли: шорох руки
	DeviceDown,  // и опустили
	LcdTick,     // ЖК пытается включиться: щелчок реле
	LcdOn,       // включился
	LcdOff,      // погас
	Wave,        // от прибора расходится серость: низкий глухой толчок
	Count,
};

// Запись в памяти: моно, в долях полной шкалы. Читается при запуске и дальше не меняется — аудиопоток её только читает.
struct FRecording
{
	TArray<float> Samples;
	float SampleRate = 0;
};

// Что должно звучать. Главный поток пишет сюда цели, аудиопоток читает их и сам плавно подводит громкости.
// Доли от 0 до 1; во что они превращаются, говорит микс из sound.json (FSoundData).
// Разовые звуки — счётчики: аудиопоток играет звук, когда счётчик вырос.
struct FCabinSoundTargets
{
	std::atomic<float> Noise{ 0 };       // шум эфира
	std::atomic<float> Tone{ 0 };        // тон сигнала
	std::atomic<float> ToneHz{ 0 };
	std::atomic<float> RadioNear{ 1 };   // 1 — игрок лицом к приёмнику, 0 — к другому посту
	std::atomic<float> Engine{ 0 };      // 1 — двигатель работает
	std::atomic<float> EngineLoad{ 0 };  // 0 — холостой ход, 1 — судно идёт
	std::atomic<float> Hum{ 0 };         // гул электрики, уже с поправкой на низкий заряд
	std::atomic<float> Winch{ 0 };       // барабан лебёдки: скорость ручки от наибольшей
	std::atomic<int32> Music{ -1 };      // какая музыка должна звучать (EMusic); -1 — никакая
	std::atomic<float> MusicFade{ 0 };   // за сколько секунд сменить дорожку; 0 — MusicFadeSeconds из sound.json
	std::atomic<int32> Clicks{ 0 };
	std::atomic<int32> Crackles{ 0 };
	std::atomic<int32> Alarms{ 0 };
	std::atomic<int32> Spotlights{ 0 };
	std::atomic<int32> Starters{ 0 };
	std::atomic<int32> Notices{ 0 };
	std::atomic<int32> Chimes{ 0 };
	std::atomic<int32> Startles{ 0 };
	std::atomic<int32> Crumbles{ 0 };
	std::atomic<bool> bCrumbleOutside{ false };

	// Настройки громкости (доли громкости, уже не ползунки): общая, музыка, всё остальное.
	std::atomic<float> VolumeMaster{ 1 };
	std::atomic<float> VolumeMusic{ 1 };
	std::atomic<float> VolumeEffects{ 1 };
	// Пауза: насколько мир оглох (0 — как обычно, 1 — глухо и тихо, как из-под воды); гул ЖК прибора паузы.
	std::atomic<float> Hush{ 0 };
	std::atomic<float> LcdHum{ 0 };
	// Туннель слуха, пока монстр рядом (0 — как обычно, 1 — море, ветер, скрипы, гул, дождь и музыка глухо и тихо).
	std::atomic<float> Tunnel{ 0 };
	// Страх (задача 51): гул на грани слышимости и диссонанс, доли громкости от 0 до 1.
	std::atomic<float> Drone{ 0 };
	std::atomic<float> Discord{ 0 };
	// Главное меню: шторм (ветер и вода громче, порывами), двигатель звучит не вокруг, а там, где судно.
	std::atomic<float> Storm{ 0 };
	std::atomic<bool> bEngineOutside{ false };
	std::atomic<int32> UiShots[int32(EUiSound::Count)] = {};

	// Звуки событий, по записи: петле — доля громкости, разовому — счётчик и доля громкости последнего запроса.
	// Outside — источник снаружи, его слышно через стекло.
	std::atomic<float> EffectShare[RecordingCount] = {};
	std::atomic<int32> EffectShots[RecordingCount] = {};
	std::atomic<bool> EffectOutside[RecordingCount] = {};
	std::atomic<float> EffectRate[RecordingCount];  // скорость разового звука: 1 — как записан (сердце бьётся чаще — удар короче)

	FCabinSoundTargets()
	{
		for (std::atomic<float>& Rate : EffectRate)
		{
			Rate = 1;
		}
	}

	// Где голова игрока и куда она смотрит, где каждый голос (точки в мире, см): звук слышен оттуда, где источник.
	std::atomic<float> ListenerX{ 0 };
	std::atomic<float> ListenerY{ 0 };
	std::atomic<float> ListenerZ{ 0 };
	std::atomic<float> ListenerYaw{ 0 };
	std::atomic<float> PlaceX[PlaceCount] = {};
	std::atomic<float> PlaceY[PlaceCount] = {};
	std::atomic<float> PlaceZ[PlaceCount] = {};
	std::atomic<bool> bPlaced[PlaceCount] = {};

	// Запись реплики: её читает главный поток, аудиопоток забирает под замком, когда вырос счётчик.
	FCriticalSection ClipLock;
	TSharedPtr<FRecording, ESPMode::ThreadSafe> PendingClip;
	std::atomic<int32> Clips{ 0 };
	std::atomic<float> ClipGain{ 0 };
	std::atomic<bool> bClipRadio{ false };
};

// Звук кабины в одном голосе движка: записи и синтез смешиваются здесь, громкости плавно подводятся, сумма мягко ограничена.
// Записи: вода, ветер, скрипы, гул электрики, двигатель на холостом ходу и на ходу, шум эфира, лебёдка, музыка (четыре
// дорожки, одна сменяет другую плавно), тумблер, щиток, прожектор и звуки событий (монстр, кракен, погода, дверь, лента,
// лампа, дыхание и сердце игрока, дверцы щитков и ящик). Звуки снаружи идут через стекло: их верх срезан.
// Синтез — где звук точно следует за механикой: тон сигнала (частота — от расстояния до сигнала, это и свист настройки),
// треск срыва, гудки щитка, стартер двигателя, звук нового на большом мониторе, шорох рассыпающегося существа. Запись реплики (озвучка) читается с диска,
// когда реплика начинается.
// Звук стерео и направленный (для наушников, Sound/SoundSpace): голос с местом слышен оттуда, где его источник, — с
// задержкой и в тени головы у дальнего уха, глуше за спиной, тише вдали; поворот головы поворачивает звук. Море, ветер,
// двигатель, музыка и своё дыхание — посередине. Приёмник ещё и тише, когда игрок к нему спиной.
UCLASS()
class UCabinSynth : public USynthComponent
{
	GENERATED_BODY()

public:
	UCabinSynth(const FObjectInitializer& ObjectInitializer);

	// Микс из sound.json и записи с диска. Зовётся до Start(): аудиопоток получает свою копию.
	// Не нашлась запись — её голос молчит, в логе предупреждение.
	void Prepare(const FSoundData& InMix);

	void SetRadio(float Noise, float Tone, float ToneHz, bool bNear);
	void SetEngine(bool bRunning, bool bMoving);
	void SetHum(bool bOn, bool bLowCharge);
	void SetWinch(float SpeedShare);  // барабан лебёдки: громкость по скорости ручки
	void SetMusic(EMusic Music, float FadeSeconds = 0);  // FadeSeconds — своё время смены дорожки; 0 — MusicFadeSeconds
	void PlayClick();      // тумблер или кнопка
	void PlayCrackle();    // срыв приёма
	void PlayAlarm();      // щиток отключился на нуле заряда
	void PlaySpark();      // искра при ошибке в починке (запись включения прожектора)
	void PlayStarter(const FVector& Where);  // ключ зажигания завёл двигатель
	void PlayNotice(const FVector& Where);   // на большом мониторе новое: сообщение, задача, подсказка
	void PlayChime();      // шаг обучения сделан: два тихих тона вверх (посередине: это отклик самой игры)
	void PlayStartle();    // открытую дверь заметили (задача 34): резкий аккорд, посередине — как музыка, а не звук двери
	void PlayCrumble(const FVector& Where, bool bOutside);  // существо рассыпается (задача 33): тихий шорох осыпания там, где оно

	// Громкости из настроек, уже долями громкости, а не ползунками: общая, музыка, эффекты — всё, кроме музыки.
	void SetVolumes(float Master, float Music, float Effects);
	// Меню и прибор паузы.
	void PlayUi(EUiSound Sound);
	void SetHush(float Share);     // пауза: мир глохнет (1) и оживает (0); звуки меню этого не замечают
	// Монстр рядом (Sound/Heartbeat): море, ветер, скрипы, гул, дождь и музыка глохнут и стихают (1), как в туннеле.
	// Что выдаёт игрока (приёмник, двигатель, лебёдка, щелчки), сам монстр и своё сердце с дыханием слышны как есть.
	void SetTunnel(float Share);
	// Страх (Sound/Heartbeat, задача 51): гул 30–45 Гц с медленным биением и тихий диссонанс — малая секунда и тритон.
	// Доли от 0 до 1; громкость к ним идёт не быстрее DroneRampSeconds из sound.json.
	void SetDread(float Drone, float Discord);
	void SetLcdHum(float Share);   // ЖК прибора паузы гудит, пока светится
	// Главное меню: шторм от 0 до 1; двигатель слышен оттуда, где судно (место — SetPlace(ERecording::EngineIdle)),
	// а не всем корпусом вокруг, как в рубке.
	void SetStorm(float Share);
	void SetEngineOutside(bool bOutside);

	// Голова игрока (камера): откуда и куда он слушает. Зовётся каждый кадр.
	void SetListener(const FVector& Location, float Yaw);
	// Где звучит запись (и синтез при ней: тон и треск эфира — у Static, гудки щитка — у Breaker). Разовому звуку
	// место ставится до PlayEffect, PlayClick и прочих. Места не ставили — звук посередине.
	void SetPlace(ERecording Which, const FVector& Where);

	// Звук события. Петля (MonsterBreath…Crank) звучит с долей громкости Share, пока её не поставят в 0;
	// разовый (GlassSqueak и дальше) играет с начала, новый запрос обрывает прежний. Outside — источник снаружи.
	void SetEffect(ERecording Which, float Share, bool bOutside = false, float Rate = 1);  // у петли Rate — её скорость: ниже — глуше
	void PlayEffect(ERecording Which, float Share = 1, bool bOutside = false, float Rate = 1);  // Rate — скорость записи: выше — короче и выше

	static const TCHAR* GetName(ERecording Which);  // имя файла записи: для строк «Sound: ...» в логе

	// Запись реплики (WAV, 16 бит, моно); новая обрывает прежнюю. Radio — из динамика приёмника (его полоса, тише
	// у других постов). false — файла нет: у реплики только субтитр.
	bool PlayClip(const FString& Path, bool bRadio, float GainDb);

protected:
	virtual bool Init(int32& SampleRate) override;
	virtual ISoundGeneratorPtr CreateSoundGenerator(const FSoundGeneratorInitParams& InParams) override;

private:
	void PlaceVoice(int32 Place, const FVector& Where);

	FSoundData Mix;
	TSharedRef<TArray<FRecording>, ESPMode::ThreadSafe> Recordings = MakeShared<TArray<FRecording>, ESPMode::ThreadSafe>();
	TSharedRef<FCabinSoundTargets, ESPMode::ThreadSafe> Targets = MakeShared<FCabinSoundTargets, ESPMode::ThreadSafe>();
};
