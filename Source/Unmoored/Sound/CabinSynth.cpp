#include "Sound/CabinSynth.h"

#include "Audio.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Sound/SoundSpace.h"
#include "Unmoored.h"
#include <cmath>

namespace
{
	// Файлы записей в Content/Data/Sounds — в порядке ERecording.
	const TCHAR* RecordingNames[RecordingCount] = {
		TEXT("water"), TEXT("wind"), TEXT("creaks"), TEXT("hum"), TEXT("engine_idle"), TEXT("engine_moving"), TEXT("static"), TEXT("winch"),
		TEXT("music_menu"), TEXT("music_day"), TEXT("music_night"), TEXT("music_chase"),
		TEXT("monster_breath"), TEXT("monster_steps"), TEXT("rain"), TEXT("teletype"), TEXT("lamp_buzz"), TEXT("crank"),
		TEXT("switch"), TEXT("breaker"), TEXT("spotlight"),
		TEXT("glass_squeak"), TEXT("splash"), TEXT("bubbles"), TEXT("kraken_call"), TEXT("hull_hit"), TEXT("hull_groan"),
		TEXT("tentacle_slap"), TEXT("suction"), TEXT("thunder"), TEXT("foghorn"), TEXT("door"), TEXT("bolt"), TEXT("knock"),
		TEXT("glass_break"), TEXT("breath_in"), TEXT("gasp"), TEXT("breath_out"), TEXT("heartbeat"), TEXT("hatch"), TEXT("latch"), TEXT("skillcheck") };
	const int32 FirstOneShot = int32(ERecording::Switch);  // до него петли, с него разовые звуки
	const int32 FirstEffectLoop = int32(ERecording::MonsterBreath);  // петли событий — от неё до FirstOneShot
	const int32 FirstEffectShot = int32(ERecording::GlassSqueak);    // разовые звуки событий — от него до конца

	// Громкости, полосы и времена нарастания — микс, они в sound.json. Здесь — то, чем звучит синтез: частоты и формы.
	// Сумма голосов мягко ограничена PeakLimitDb, громкость голоса меняется не быстрее GainRampSeconds — резких
	// и громких звуков нет (рейтинг 12+).
	const float ToneGlide = 0.002f;          // тон сигнала скользит к новой частоте, а не прыгает

	const float RadioFadePeriodA = 4.3f;     // шум эфира плывёт: два медленных колебания, периоды в секундах некратны —
	const float RadioFadePeriodB = 7.1f;     // повтор на слух не ловится

	const float CrackleSeconds = 0.5f;
	const float CracklePopChance = 0.003f;   // на какой доле сэмплов начинается разряд
	const int32 CracklePopSamples = 90;      // длина одного разряда

	const float AlarmHz = 520.f;
	const float AlarmBeepSeconds = 0.25f;    // два гудка с паузой той же длины
	const float AlarmEdgeSeconds = 0.05f;    // гудок нарастает и спадает, а не включается рывком

	// Стартер: мотор гудит и проворачивает вал — гул с толчками сжатия, пока двигатель не схватит (дальше — его запись).
	const float StarterSeconds = 0.9f;
	const float StarterHz = 95.f;
	const float StarterStrokesHz = 7.f;      // толчков сжатия в секунду
	const float StarterEdgeSeconds = 0.08f;  // нарастает и спадает, а не включается рывком

	// Шаг обучения сделан: два мягких тона вверх (квинта), каждый с плавным началом и долгим затуханием, как стекло.
	const float ChimeHz[2] = { 784.f, 1175.f };
	const float ChimeNoteSeconds = 0.11f;     // второй тон вступает через столько
	const float ChimeDecaySeconds = 0.32f;    // тон затухает за столько
	const float ChimeEdgeSeconds = 0.01f;     // и нарастает за столько: без щелчка

	// Новое на большом мониторе: короткий мягкий «динь» — тон с тихой октавой ниже, плавное начало, быстрое затухание.
	const float NoticeHz = 1318.5f;          // ми третьей октавы
	const float NoticeLowShare = 0.35f;      // октава ниже: звук теплее, не пищит
	const float NoticeDecaySeconds = 0.11f;  // тон затихает в e раз за столько
	const float NoticeEdgeSeconds = 0.006f;  // нарастает за столько: без щелчка
	const float NoticeSeconds = 0.7f;

	// Открытую дверь заметили (задача 34): резкий аккорд струнных, как в хоррорах, когда что-то заметил, — кластер ля, си-бемоль,
	// ми, фа (малые секунды и тритон), у каждой ноты обертоны с долей 1/номер, как у смычка. Удар — и тут же гаснет до
	// StartleHoldShare, дальше дрожит тремоло и затихает к StartleSeconds. Снизу — глухой удар (тон падает), сверху — шорох смычка.
	// Резкий, но не крик: пик — не громче своего сердца (StartleDb в sound.json, рейтинг 12+).
	const int32 StartleNotes = 4;
	const float StartleHz[StartleNotes] = { 440.f, 466.16f, 659.26f, 698.46f };
	const int32 StartleOvertones = 4;
	const float StartleAttackSeconds = 0.006f;  // нарастает за столько: резко, но без щелчка
	const float StartleStabSeconds = 0.18f;     // удар смычка гаснет в e раз за столько
	const float StartleHoldShare = 0.3f;
	const float StartleSeconds = 2.4f;
	const float StartleTremoloHz = 12.f;
	const float StartleTremoloDepth = 0.4f;
	const float StartleLowHz[2] = { 70.f, 40.f };  // удар низа: тон падает с первого до второго за StartleLowSeconds
	const float StartleLowSeconds = 0.5f;
	const float StartleLowShare = 0.8f;
	const float StartleScrapeHz = 1800.f;       // шорох смычка — шум выше этого, гаснет в e раз за StartleScrapeSeconds
	const float StartleScrapeSeconds = 0.07f;
	const float StartleScrapeShare = 0.25f;
	// Существо рассыпается (задача 33): шорох осыпания — частые мелкие крупинки (короткие щелчки шума, к концу реже) поверх
	// тихого шуршания, в полосе без гула внизу и без резкого верха (снаружи стекло срежет и её верх: оно пропускает до 900 Гц).
	// Нарастает за CrumbleAttackSeconds — без удара в начале, и стихает к CrumbleSeconds; громкость — CrumbleDb в sound.json.
	const float CrumbleSeconds = 1.9f;
	const float CrumbleAttackSeconds = 0.15f;
	const float CrumbleGrainChance = 0.012f;  // на какой доле сэмплов в начале падает крупинка
	const int32 CrumbleGrainSamples = 48;     // крупинка гаснет за столько сэмплов
	const float CrumbleHissShare = 0.3f;
	// Страх (задача 51). Гул: два близких низких тона то складываются, то гасят друг друга — медленное давящее биение;
	// чем сильнее страх, тем ниже гул и чаще биение (от первого числа ко второму). Над ним, тише, — такая же пара на две
	// октавы выше (130–170 Гц) с той же разницей частот: она бьётся в такт с гулом, и его слышно и в маленьких динамиках,
	// которые 30–45 Гц не играют, а низ не раздут и не съедает запас громкости. Диссонанс: тихий пад из малой
	// секунды и тритона (до-диез, соль, соль-диез второй октавы — мимо звона скилл-чека в 1–2 кГц), у каждой ноты двойник
	// чуть выше — нота плывёт; ноты по очереди проступают и тают, а чем сильнее страх, тем глубже тремоло, как у смычка.
	const float DroneHz[2] = { 42.f, 33.f };
	const float DroneBeatHz[2] = { 0.5f, 1.6f };
	const float DroneUpper = 4.f;
	const float DroneUpperShare = 0.8f;
	// Страх уступает громкому: громкость остального звука гул и диссонанс слышат за столько и отпускают за столько. Быстрее
	// 20 мс нельзя: громкость гула шла бы за каждой волной удара, и он хрипел бы в 60–500 Гц.
	const float YieldAttackSeconds = 0.02f;
	const float YieldReleaseSeconds = 0.3f;
	const int32 DiscordNotes = 3;
	const float DiscordHz[DiscordNotes] = { 554.37f, 783.99f, 830.61f };
	const float DiscordTwinHz = 1.1f;
	const float DiscordOctaveShare = 0.15f;  // октава выше — тихо: пад без писка
	const float DiscordSwellSeconds[DiscordNotes] = { 7.3f, 9.7f, 12.1f };
	const float DiscordSwellFloor = 0.3f;    // тающая нота не пропадает совсем
	const float DiscordTremoloHz = 9.f;
	const float DiscordTremoloDepth = 0.5f;  // на пределе страха
	const float CrumbleHighpassHz = 300.f;
	const float CrumbleLowpassHz = 2500.f;

	// Направление (Sound/SoundSpace): так голова глушит верх у дальнего уха, а ушная раковина — у звука сзади.
	const float ShadowHz = 1500.f;
	const float BehindHz = 2500.f;
	// Моно-звук движок раскладывал на два канала по половине (MonoChannelUpmixMethod по умолчанию — Linear): стерео
	// идёт в той же доле, и громкость прежняя.
	const float StereoShare = 0.5f;

	const float Inactive = -1.f;  // разовый звук не звучит

	// Звуки меню: запись (со своей скоростью — выше скорость, выше и короче щелчок) или синтез (Recording -1).
	// Громкость каждого — из sound.json (FCabinVoices::UiGain).
	struct FUiSoundKind
	{
		int32 Recording;
		float Rate;
	};
	const FUiSoundKind UiSounds[int32(EUiSound::Count)] = {
		{ int32(ERecording::Latch), 1.3f },    // Hover
		{ int32(ERecording::Switch), 1.f },    // Press
		{ int32(ERecording::Latch), 0.9f },    // Back
		{ int32(ERecording::Latch), 1.6f },    // Slide
		{ -1, 1.f },                           // DeviceUp: шорох
		{ -1, 1.f },                           // DeviceDown
		{ int32(ERecording::Switch), 1.7f },   // LcdTick
		{ int32(ERecording::Latch), 1.1f },    // LcdOn
		{ int32(ERecording::Switch), 0.8f },   // LcdOff
		{ -1, 1.f },                           // Wave: низкий толчок
	};
	const float DeviceDownShare = 0.7f;       // опускают прибор тише, чем поднимают
	const int32 UiVoiceCount = 6;             // столько щелчков меню могут звучать разом
	const float RustleSeconds = 0.32f;        // шорох руки: шум без верха, нарастает за RustleAttack и стихает
	const float RustleAttack = 0.06f;
	const float RustleLowpassHz = 650.f;
	const float WaveSeconds = 0.9f;           // толчок серой волны: два низких тона и шум, плавное начало
	const float WaveAttack = 0.09f;
	const float WaveHz[2] = { 55.f, 82.5f };
	const float WaveLowpassHz = 220.f;
	// Гул ЖК: едва слышные сеть и её гармоники.
	const float LcdHumHz = 100.f;
	// Пауза: мир глохнет — срез верха опускается с HushOpenHz до PauseLowpassHz из sound.json, громкость падает.
	// Туннель слуха (монстр рядом) — так же, от HushOpenHz до TunnelLowpassHz; доля туннеля идёт к цели за TunnelRampSeconds:
	// ритм напряжения задаёт ACabinSound, здесь только без ступенек.
	const float HushOpenHz = 18000.f;
	const float TunnelRampSeconds = 0.3f;
	// Шторм (главное меню): ветер и вода громче (sound.json), ветер порывами — два медленных колебания.
	const float GustPeriodA = 7.3f;
	const float GustPeriodB = 11.9f;
	const float GustDepth = 0.4f;

	float DbToGain(float Db)
	{
		return FMath::Pow(10.f, Db / 20.f);
	}

	// Белый шум после фильтра тише: от него остаётся только полоса пропущенных частот.
	// Множитель возвращает шуму громкость, которая была до фильтра.
	float NoiseMakeup(float BandHz, float SampleRate)
	{
		return FMath::Sqrt(SampleRate / 2 / BandHz);
	}

	// Запись WAV: 16 бит, моно. Нет файла или формат другой — пустая запись, голос молчит.
	FRecording LoadRecording(const FString& Path)
	{
		FRecording Recording;
		TArray<uint8> Bytes;
		FWaveModInfo Wave;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent) || !Wave.ReadWaveInfo(Bytes.GetData(), Bytes.Num())
			|| *Wave.pChannels != 1 || *Wave.pBitsPerSample != 16)
		{
			UE_LOG(LogUnmoored, Warning, TEXT("Sound %s: not found or not a 16-bit mono WAV, its voice stays silent"), *Path);
			return Recording;
		}
		const int16* Samples = reinterpret_cast<const int16*>(Wave.SampleDataStart);
		Recording.Samples.SetNumUninitialized(Wave.SampleDataSize / sizeof(int16));
		for (int32 Index = 0; Index < Recording.Samples.Num(); ++Index)
		{
			Recording.Samples[Index] = Samples[Index] / 32768.f;
		}
		Recording.SampleRate = *Wave.pSamplesPerSec;
		return Recording;
	}

	// Громкость записи события из строки Effects в sound.json; строки нет — 0, запись молчит.
	float EffectGain(const FSoundData& Mix, int32 Index)
	{
		const FEffectData* Effect = Mix.Effects.FindByPredicate([Index](const FEffectData& Each) { return Each.Id == RecordingNames[Index]; });
		return Effect ? DbToGain(Effect->Db) : 0.f;
	}

	// Простейший фильтр: пропускает частоты ниже среза, выше гасит по 6 дБ на октаву. Два подряд гасят вдвое круче.
	struct FLowpass
	{
		float Coef = 1;
		float Value = 0;

		FLowpass() = default;
		FLowpass(float Hz, float SampleRate) : Coef(1 - FMath::Exp(-UE_TWO_PI * Hz / SampleRate)) {}

		float Process(float In)
		{
			Value += Coef * (In - Value);
			return Value;
		}
	};

	// Срез низа второго порядка (Баттерворт): выше среза звук почти не тронут, ниже гаснет по 12 дБ на октаву.
	// Числа — в двойной точности: у среза в 25 Гц полюса фильтра у самой единицы.
	struct FHighpass
	{
		double B0 = 1;
		double B1 = 0;
		double B2 = 0;
		double A1 = 0;
		double A2 = 0;
		double Z1 = 0;
		double Z2 = 0;

		FHighpass() = default;
		FHighpass(float Hz, float SampleRate)
		{
			const double W = UE_DOUBLE_TWO_PI * Hz / SampleRate;
			const double Alpha = FMath::Sin(W) / UE_DOUBLE_SQRT_2;  // добротность 1/√2: без горба у среза
			const double A0 = 1 + Alpha;
			B0 = B2 = (1 + FMath::Cos(W)) / 2 / A0;
			B1 = -2 * B0;
			A1 = -2 * FMath::Cos(W) / A0;
			A2 = (1 - Alpha) / A0;
		}

		float Process(float In)
		{
			const double Out = B0 * In + Z1;
			Z1 = B1 * In - A1 * Out + Z2;
			Z2 = B2 * In - A2 * Out;
			return float(Out);
		}
	};

	// Голос с местом в рубке: из одного звука — два уха (числа места — Sound/SoundSpace). Снаружи — через стекло;
	// за спиной — глуше; дальнее ухо слышит позже, тише и без верха; громкость — по расстоянию. Место за блок
	// переходит от прежнего к новому плавно: поворот головы не щёлкает.
	struct FPlacedVoice
	{
		static const int32 RingSize = 128;  // задержка дальнего уха — до 0,7 мс: хватает и на 176 кГц

		void Tune(float GlassHz, float SampleRate)
		{
			Glass[0] = Glass[1] = FLowpass(GlassHz, SampleRate);
			Behind = FLowpass(BehindHz, SampleRate);
			Shadow[0] = Shadow[1] = FLowpass(ShadowHz, SampleRate);
			Rate = SampleRate;
		}

		// Где голос к концу блока; Snap — звук только начался: сразу там, без перехода от прежнего места.
		void Aim(const FEarMix& Now, bool bSnap)
		{
			From = bSnap ? Now : To;
			To = Now;
		}

		// Along — доля пройденного блока: место переходит от From к To.
		void Mix(float In, float Along, bool bOutside, float (&Ears)[2])
		{
			// Голос молчит, а задержка и фильтры уже пусты — считать нечего.
			Quiet = In == 0 ? FMath::Min(Quiet + 1, RingSize + 1) : 0;
			if (Quiet > RingSize)
			{
				return;
			}
			float Sample = bOutside ? Glass[1].Process(Glass[0].Process(In)) : In;
			Sample += FMath::Lerp(From.Behind, To.Behind, Along) * (Behind.Process(Sample) - Sample);
			Ring[Write] = Sample;
			for (int32 Ear = 0; Ear < 2; ++Ear)
			{
				float Heard = Read(FMath::Lerp(From.Delay[Ear], To.Delay[Ear], Along) * Rate);
				Heard += FMath::Lerp(From.Shade[Ear], To.Shade[Ear], Along) * (Shadow[Ear].Process(Heard) - Heard);
				Ears[Ear] += FMath::Lerp(From.Gain[Ear], To.Gain[Ear], Along) * Heard;
			}
			Write = (Write + 1) % RingSize;
		}

	private:
		// Звук Delay сэмплов назад; между сэмплами — по прямой.
		float Read(float Delay) const
		{
			float At = Write - Delay;
			At += At < 0 ? RingSize : 0;
			const int32 Older = int32(At);
			return FMath::Lerp(Ring[Older % RingSize], Ring[(Older + 1) % RingSize], At - Older);
		}

		float Ring[RingSize] = {};
		int32 Write = 0;
		int32 Quiet = 0;
		float Rate = 48000;
		FLowpass Glass[2];
		FLowpass Behind;
		FLowpass Shadow[2];
		FEarMix From;
		FEarMix To;
	};

	// Генератор живёт в аудиопотоке и про акторы не знает: только цели из FCabinSoundTargets, копия микса и записи.
	class FCabinVoices : public ISoundGenerator
	{
	public:
		FCabinVoices(float InSampleRate, const TSharedRef<FCabinSoundTargets, ESPMode::ThreadSafe>& InTargets,
			const TSharedRef<TArray<FRecording>, ESPMode::ThreadSafe>& InRecordings, const FSoundData& Mix)
			: SampleRate(InSampleRate)
			, Targets(InTargets)
			, Recordings(InRecordings)
			, FadeInSeconds(Mix.MasterFadeInSeconds)
			, GainRampSeconds(Mix.GainRampSeconds)
			, EngineRampSeconds(Mix.EngineRampSeconds)
			, MusicFadeSeconds(Mix.MusicFadeSeconds)
			, Limit(DbToGain(Mix.PeakLimitDb))
			, WaterGain(DbToGain(Mix.WaterDb))
			, WindGain(DbToGain(Mix.WindDb))
			, CreaksGain(DbToGain(Mix.CreaksDb))
			, HumGain(DbToGain(Mix.HumDb))
			, NoiseGain(DbToGain(Mix.RadioNoiseDb))
			, ToneGain(DbToGain(Mix.RadioToneDb))
			, CrackleGain(DbToGain(Mix.CrackleDb) * NoiseMakeup(UE_PI / 4 * Mix.RadioLowpassHz - UE_PI / 2 * Mix.RadioHighpassHz, InSampleRate))  // полоса динамика
			, RadioFadeDip(1 - DbToGain(-Mix.RadioFadeDb))
			, RadioAwayGain(DbToGain(-Mix.RadioAwayDb))
			, EngineIdleGain(DbToGain(Mix.EngineIdleDb))
			, EngineMovingGain(DbToGain(Mix.EngineMovingDb))
			, WinchGain(DbToGain(Mix.WinchDb))
			, ClickGain(DbToGain(Mix.ClickDb))
			, BreakerGain(DbToGain(Mix.BreakerDb))
			, AlarmGain(DbToGain(Mix.AlarmDb))
			, SpotlightGain(DbToGain(Mix.SpotlightDb))
			, StarterGain(DbToGain(Mix.StarterDb))
			, NoticeGain(DbToGain(Mix.NoticeDb))
			, ChimeGain(DbToGain(Mix.ChimeDb))
			, StartleGain(DbToGain(Mix.StartleDb))
			, CrumbleGain(DbToGain(Mix.CrumbleDb) * NoiseMakeup(UE_PI / 4 * CrumbleLowpassHz - UE_PI / 2 * CrumbleHighpassHz, InSampleRate))
			, NearCm(Mix.NearCm)
			, FarGain(DbToGain(Mix.FarDb))
			, LcdHumGain(DbToGain(Mix.LcdHumDb))
			, HushGain(DbToGain(-Mix.PauseHushDb))
			, HushShutHz(FMath::Max(Mix.PauseLowpassHz, 20.f))
			, HushSeconds(FMath::Max(Mix.PauseHushSeconds, 0.01f))
			, TunnelGain(DbToGain(-Mix.TunnelDuckDb))
			, TunnelShutHz(FMath::Max(Mix.TunnelLowpassHz, 20.f))
			, StormWindGain(DbToGain(Mix.StormWindDb))
			, StormWaterGain(DbToGain(Mix.StormWaterDb))
			, DroneGain(DbToGain(Mix.DroneDb))
			, DiscordGain(DbToGain(Mix.DiscordDb))
			, DreadRampSeconds(Mix.DroneRampSeconds)
			, YieldLevel(DbToGain(Mix.DreadYieldDb))
			, DreadCeiling(DbToGain(Mix.DreadCeilingDb))
			, YieldAttack(1 - FMath::Exp(-1 / (YieldAttackSeconds * InSampleRate)))
			, YieldRelease(1 - FMath::Exp(-1 / (YieldReleaseSeconds * InSampleRate)))
			, SpeakerHigh(Mix.RadioHighpassHz, InSampleRate)
			, SpeakerLow1(Mix.RadioLowpassHz, InSampleRate)
			, SpeakerLow2(Mix.RadioLowpassHz, InSampleRate)
		{
			for (int32 Index = 0; Index < RecordingCount; ++Index)
			{
				Step[Index] = (*Recordings)[Index].SampleRate / SampleRate;  // запись и вывод могут идти с разной частотой
				Rate[Index] = 1;
				Position[Index] = Index < FirstOneShot ? 0 : Inactive;
				Gain[Index] = EffectGain(Mix, Index);
			}
			for (FPlacedVoice& Voice : Voices)
			{
				Voice.Tune(Mix.GlassLowpassHz, SampleRate);
			}
			const float UiDb[int32(EUiSound::Count)] = { Mix.UiHoverDb, Mix.UiPressDb, Mix.UiBackDb, Mix.UiSlideDb, Mix.DeviceRustleDb,
				Mix.DeviceRustleDb, Mix.LcdTickDb, Mix.LcdOnDb, Mix.LcdOffDb, Mix.GreyWaveDb };
			for (int32 Sound = 0; Sound < int32(EUiSound::Count); ++Sound)
			{
				UiGain[Sound] = DbToGain(UiDb[Sound]);
			}
			UiGain[int32(EUiSound::DeviceDown)] *= DeviceDownShare;
			RustleFilter = FLowpass(RustleLowpassHz, SampleRate);
			WaveFilter = FLowpass(WaveLowpassHz, SampleRate);
			RustleMakeup = NoiseMakeup(RustleLowpassHz, SampleRate);
			ScrapeFilter = FLowpass(StartleScrapeHz, SampleRate);
			CrumbleHigh = FLowpass(CrumbleHighpassHz, SampleRate);
			CrumbleLow = FLowpass(CrumbleLowpassHz, SampleRate);
			SubsonicFilter = FHighpass(Mix.SubsonicHz, SampleRate);
			const float MusicDb[MusicCount] = { Mix.MusicMenuDb, Mix.MusicDayDb, Mix.MusicNightDb, Mix.MusicChaseDb };
			for (int32 Track = 0; Track < MusicCount; ++Track)
			{
				MusicGain[Track] = DbToGain(MusicDb[Track]);
			}
		}

		virtual int32 OnGenerateAudio(float* OutAudio, int32 NumSamples) override
		{
			const int32 Frames = NumSamples / 2;  // стерео: сэмплы левого и правого уха по очереди
			const float Dt = 1.f / SampleRate;
			const float Ramp = Dt / GainRampSeconds;
			const float EngineRamp = Dt / EngineRampSeconds;
			const float NoiseTarget = Targets->Noise.load();
			const float ToneTarget = Targets->Tone.load();
			const float ToneHzTarget = Targets->ToneHz.load();
			const float NearTarget = Targets->RadioNear.load();
			const float EngineTarget = Targets->Engine.load();
			const float LoadTarget = Targets->EngineLoad.load();
			const float HumTarget = Targets->Hum.load();
			const float WinchTarget = Targets->Winch.load();
			const int32 MusicTarget = Targets->Music.load();
			const float MusicFadeTarget = Targets->MusicFade.load();
			const float MusicStep = Dt / (MusicFadeTarget > 0 ? MusicFadeTarget : MusicFadeSeconds);
			const float MasterTarget = Targets->VolumeMaster.load();
			const float MusicVolumeTarget = Targets->VolumeMusic.load();
			const float EffectsTarget = Targets->VolumeEffects.load();
			const float HushTarget = Targets->Hush.load();
			const float TunnelTarget = Targets->Tunnel.load();
			const float LcdTarget = Targets->LcdHum.load();
			const float StormTarget = Targets->Storm.load();
			const float DroneTarget = Targets->Drone.load();
			const float DiscordTarget = Targets->Discord.load();
			const float DreadRamp = Dt / DreadRampSeconds;
			const bool bEngineOutside = Targets->bEngineOutside.load();
			// Звуки меню: каждый новый занимает следующий голос.
			for (int32 Sound = 0; Sound < int32(EUiSound::Count); ++Sound)
			{
				if (!StartIfAsked(Targets->UiShots[Sound], UiPlayed[Sound]))
				{
					continue;
				}
				const FUiSoundKind& Kind = UiSounds[Sound];
				if (Kind.Recording < 0)
				{
					UiTime[Sound] = 0;
					continue;
				}
				FUiVoice& Voice = UiVoices[NextUiVoice];
				NextUiVoice = (NextUiVoice + 1) % UiVoiceCount;
				Voice.Recording = Kind.Recording;
				Voice.At = 0;
				Voice.Step = Step[Kind.Recording] * Kind.Rate;
				Voice.Gain = UiGain[Sound];
			}
			// Разовый звук начался — его голос сразу там, где источник: Snap.
			bool Snap[PlaceCount] = {};
			if (StartIfAsked(Targets->Clicks, Clicks))
			{
				Position[int32(ERecording::Switch)] = 0;
				Snap[int32(ERecording::Switch)] = true;
			}
			if (StartIfAsked(Targets->Crackles, Crackles))
			{
				CrackleTime = 0;
			}
			if (StartIfAsked(Targets->Alarms, Alarms))
			{
				AlarmTime = 0;
				Position[int32(ERecording::Breaker)] = 0;
				Snap[int32(ERecording::Breaker)] = true;
			}
			if (StartIfAsked(Targets->Spotlights, Spotlights))
			{
				Position[int32(ERecording::Spotlight)] = 0;
				Snap[int32(ERecording::Spotlight)] = true;
			}
			if (StartIfAsked(Targets->Starters, Starters))
			{
				StarterTime = 0;
				Snap[StarterPlace] = true;
			}
			if (StartIfAsked(Targets->Notices, Notices))
			{
				NoticeTime = 0;
				Snap[NoticePlace] = true;
			}
			if (StartIfAsked(Targets->Chimes, Chimes))
			{
				ChimeTime = 0;
			}
			if (StartIfAsked(Targets->Crumbles, Crumbles))
			{
				CrumbleTime = 0;
				bCrumbleOutside = Targets->bCrumbleOutside.load();
				Snap[CrumblePlace] = true;
			}
			if (StartIfAsked(Targets->Startles, Startles))
			{
				StartleTime = 0;
				for (int32 Note = 0; Note < StartleNotes; ++Note)
				{
					StartlePhase[Note] = Note * 0.25f;  // ноты вступают в разных фазах: удар без пика от совпавших гребней
				}
			}
			// Звуки событий: петли идут к своей доле, разовые, которые попросили, начинаются с начала.
			float LoopTarget[RecordingCount] = {};
			for (int32 Effect = FirstEffectLoop; Effect < FirstOneShot; ++Effect)
			{
				LoopTarget[Effect] = Targets->EffectShare[Effect].load();
				bOutside[Effect] = Targets->EffectOutside[Effect].load();
				Rate[Effect] = Targets->EffectRate[Effect].load();
			}
			for (int32 Effect = FirstEffectShot; Effect < RecordingCount; ++Effect)
			{
				if (StartIfAsked(Targets->EffectShots[Effect], Shots[Effect]))
				{
					Position[Effect] = 0;
					Rate[Effect] = Targets->EffectRate[Effect].load();
					Share[Effect] = Targets->EffectShare[Effect].load();
					bOutside[Effect] = Targets->EffectOutside[Effect].load();
					Snap[Effect] = true;
				}
			}
			// Где каждый голос относительно головы к концу блока: голова могла повернуться, источник — сдвинуться.
			const FVector Listener(Targets->ListenerX.load(), Targets->ListenerY.load(), Targets->ListenerZ.load());
			const float ListenerYaw = Targets->ListenerYaw.load();
			for (int32 Place = 0; Place < PlaceCount; ++Place)
			{
				const FVector Where(Targets->PlaceX[Place].load(), Targets->PlaceY[Place].load(), Targets->PlaceZ[Place].load());
				Voices[Place].Aim(Targets->bPlaced[Place].load() ? PlaceSound(Listener, ListenerYaw, Where, NearCm, FarGain) : FEarMix(), Snap[Place]);
			}
			if (StartIfAsked(Targets->Clips, Clips))
			{
				FScopeLock Lock(&Targets->ClipLock);
				Clip = Targets->PendingClip;
				ClipAt = 0;
				ClipStep = Clip.IsValid() ? Clip->SampleRate / SampleRate : 1.f;
				ClipGain = Targets->ClipGain.load();
				bClipRadio = Targets->bClipRadio.load();
			}

			for (int32 Frame = 0; Frame < Frames; ++Frame)
			{
				// Mid — посередине (море, двигатель, музыка); у голосов с местом — каждому уху своё (Ears).
				float Ears[2] = { 0, 0 };
				const float Along = (Frame + 1.f) / Frames;
				const auto Place = [this, &Ears, Along](int32 Voice, float In, bool bBehindGlass = false)
				{
					Voices[Voice].Mix(In, Along, bBehindGlass, Ears);
				};
				Master = FMath::Min(1.f, Master + Dt / FadeInSeconds);
				VolumeMaster = MoveTowards(VolumeMaster, MasterTarget, Ramp);
				VolumeMusic = MoveTowards(VolumeMusic, MusicVolumeTarget, Ramp);
				VolumeEffects = MoveTowards(VolumeEffects, EffectsTarget, Ramp);
				Hush = MoveTowards(Hush, HushTarget, Dt / HushSeconds);
				Tunnel = MoveTowards(Tunnel, TunnelTarget, Dt / TunnelRampSeconds);
				LcdHum = MoveTowards(LcdHum, LcdTarget, Dt / 0.05f);
				Storm = MoveTowards(Storm, StormTarget, Ramp * 0.25f);
				Noise = MoveTowards(Noise, NoiseTarget, Ramp);
				Tone = MoveTowards(Tone, ToneTarget, Ramp);
				Near = MoveTowards(Near, NearTarget, Ramp);
				Hum = MoveTowards(Hum, HumTarget, Ramp);
				Winch = MoveTowards(Winch, WinchTarget, Ramp);
				Engine = MoveTowards(Engine, EngineTarget, EngineRamp);
				EngineLoad = MoveTowards(EngineLoad, LoadTarget, EngineRamp);
				ToneHz = ToneHz > 0 ? ToneHz + (ToneHzTarget - ToneHz) * ToneGlide : ToneHzTarget;

				// Фон: вода о борт, ветер, скрипы корпуса — всегда; гул электрики — пока запитан свет. В шторм (главное меню)
				// ветер и вода громче, ветер — порывами. Фон, дождь и музыка — окружение (Surround): его глушит туннель слуха.
				const float Gust = 1 + GustDepth * Storm * (0.6f * Oscillate(GustPhaseA, 1 / GustPeriodA, Dt) + 0.4f * Oscillate(GustPhaseB, 1 / GustPeriodB, Dt));
				float Surround = WaterGain * FMath::Lerp(1.f, StormWaterGain, Storm) * Play(ERecording::Water)
					+ WindGain * FMath::Lerp(1.f, StormWindGain, Storm) * Gust * Play(ERecording::Wind) + CreaksGain * Play(ERecording::Creaks)
					+ HumGain * Hum * Play(ERecording::Hum);
				float Mid = 0;

				// Запись реплики. Голос из приёмника идёт в эфир — через его динамик, остальной — прямо в кабину.
				const float ClipSample = PlayClip();
				Mid += bClipRadio ? 0.f : ClipSample;

				// Эфир. Шум медленно плывёт; треск срыва — редкие разряды в затухающем шуме.
				const float Fade = 1 - RadioFadeDip * (0.5f + 0.25f * Oscillate(FadePhaseA, 1 / RadioFadePeriodA, Dt) + 0.25f * Oscillate(FadePhaseB, 1 / RadioFadePeriodB, Dt));
				float Air = Noise * NoiseGain * Fade * Play(ERecording::Static) + (bClipRadio ? ClipSample : 0.f);
				if (CrackleTime >= 0)
				{
					if (PopLeft == 0 && Random.FRand() < CracklePopChance)
					{
						PopLeft = CracklePopSamples;
					}
					PopLeft = FMath::Max(PopLeft - 1, 0);
					Air += CrackleGain * (1 - CrackleTime / CrackleSeconds) * (PopLeft > 0 ? 1.f : 0.2f) * Random.FRandRange(-1.f, 1.f);
					Finish(CrackleTime, CrackleSeconds, Dt);
				}
				// Динамик приёмника маленький: эфир звучит только в его полосе — без гула внизу и шипения вверху.
				const float Speaker = SpeakerLow2.Process(SpeakerLow1.Process(Air - SpeakerHigh.Process(Air)));
				const float Radio = Speaker + Tone * ToneGain * Oscillate(TonePhase, ToneHz, Dt);
				Place(int32(ERecording::Static), FMath::Lerp(RadioAwayGain, 1.f, Near) * Radio);

				// Двигатель (под полом, слышен всем корпусом): холостой ход плавно переходит в ход — две записи одного
				// судна; лебёдка — пока идёт подъём
				const float EngineSample = Engine * ((1 - EngineLoad) * EngineIdleGain * Play(ERecording::EngineIdle) + EngineLoad * EngineMovingGain * Play(ERecording::EngineMoving));
				if (bEngineOutside)
				{
					Place(int32(ERecording::EngineIdle), EngineSample);  // главное меню: двигатель — там, где судно
				}
				else
				{
					Mid += EngineSample;
				}
				Place(int32(ERecording::Winch), WinchGain * Winch * Play(ERecording::Winch));

				// Музыка: дорожки сменяют друг друга плавно, за MusicFadeSeconds. Молчащая стоит на месте и потом продолжает.
				// Она идёт отдельно от остального: у неё своя громкость в настройках.
				float Music = 0;
				for (int32 Track = 0; Track < MusicCount; ++Track)
				{
					MusicShare[Track] = MoveTowards(MusicShare[Track], Track == MusicTarget ? 1.f : 0.f, MusicStep);
					if (MusicShare[Track] > 0)
					{
						Music += MusicShare[Track] * MusicGain[Track] * Play(ERecording(int32(ERecording::MusicMenu) + Track));
					}
				}

				// Разовые звуки: тумблер, прожектор; щелчок автомата щитка и два тихих гудка за ним
				Place(int32(ERecording::Switch), ClickGain * Play(ERecording::Switch));
				Place(int32(ERecording::Spotlight), SpotlightGain * Play(ERecording::Spotlight));
				float Breaker = BreakerGain * Play(ERecording::Breaker);
				if (AlarmTime >= 0)
				{
					const float Local = FMath::Fmod(AlarmTime, 2 * AlarmBeepSeconds);
					const float Edge = FMath::Min(Local, AlarmBeepSeconds - Local) / AlarmEdgeSeconds;
					const float Beep = Local < AlarmBeepSeconds ? FMath::Clamp(Edge, 0.f, 1.f) : 0.f;
					Breaker += AlarmGain * Beep * Oscillate(AlarmPhase, AlarmHz, Dt);
					Finish(AlarmTime, 3 * AlarmBeepSeconds, Dt);
				}
				Place(int32(ERecording::Breaker), Breaker);

				// Звуки событий. Петля доходит до своей доли за GainRampSeconds — без рывка; молчащая стоит на месте.
				// Снаружи (шаги на палубе, гром, гудок, кракен) — через стекло: верх срезан, как за толстым окном.
				for (int32 Effect = FirstEffectLoop; Effect < FirstOneShot; ++Effect)
				{
					Share[Effect] = MoveTowards(Share[Effect], LoopTarget[Effect], Ramp);
					const float Loop = Share[Effect] > 0 ? Share[Effect] * Gain[Effect] * Play(ERecording(Effect)) : 0.f;
					if (Effect == int32(ERecording::Rain))
					{
						Surround += Loop;  // дождь — вокруг, без места: часть окружения
					}
					else
					{
						Place(Effect, Loop, bOutside[Effect]);
					}
				}
				for (int32 Effect = FirstEffectShot; Effect < RecordingCount; ++Effect)
				{
					Place(Effect, Position[Effect] >= 0 ? Share[Effect] * Gain[Effect] * Play(ERecording(Effect)) : 0.f, bOutside[Effect]);
				}

				// Стартер: гул мотора (синус с половиной меандра — жужжит, но не режет), толчки сжатия и шорох щёток.
				float Starter = 0;
				if (StarterTime >= 0)
				{
					const float Edge = FMath::Clamp(FMath::Min(StarterTime, StarterSeconds - StarterTime) / StarterEdgeSeconds, 0.f, 1.f);
					const float Stroke = 0.55f + 0.45f * Oscillate(StrokePhase, StarterStrokesHz, Dt);
					const float Whine = Oscillate(StarterPhase, StarterHz, Dt);
					Starter = StarterGain * Edge * Stroke * (0.5f * Whine + 0.5f * FMath::Sign(Whine) + 0.2f * Random.FRandRange(-1.f, 1.f));
					Finish(StarterTime, StarterSeconds, Dt);
				}
				Place(StarterPlace, Starter);

				// Новое на мониторе: тон и тихая октава ниже, нарастают за NoticeEdgeSeconds и затихают.
				float Notice = 0;
				if (NoticeTime >= 0)
				{
					const float Envelope = FMath::Min(NoticeTime / NoticeEdgeSeconds, 1.f) * FMath::Exp(-NoticeTime / NoticeDecaySeconds);
					Notice = NoticeGain * Envelope * (Oscillate(NoticePhase[0], NoticeHz, Dt) + NoticeLowShare * Oscillate(NoticePhase[1], NoticeHz / 2, Dt));
					Finish(NoticeTime, NoticeSeconds, Dt);
				}
				Place(NoticePlace, Notice);

				// Шаг обучения: два тона, второй вступает чуть позже. Посередине: это отклик самой игры, а не прибора.
				if (ChimeTime >= 0)
				{
					for (int32 Note = 0; Note < 2; ++Note)
					{
						const float Local = ChimeTime - Note * ChimeNoteSeconds;
						const float Envelope = Local < 0 ? 0.f : FMath::Min(Local / ChimeEdgeSeconds, 1.f) * FMath::Exp(-Local / ChimeDecaySeconds * 3.f);
						Mid += ChimeGain * Envelope * Oscillate(ChimePhase[Note], ChimeHz[Note], Dt);
					}
					Finish(ChimeTime, ChimeNoteSeconds + ChimeDecaySeconds * 2, Dt);
				}

				// Открытую дверь заметили: аккорд со смычковым ударом, удар низа и шорох. Посередине: это отклик самой игры.
				if (StartleTime >= 0)
				{
					const float Attack = FMath::Min(StartleTime / StartleAttackSeconds, 1.f);
					const float Stab = FMath::Exp(-StartleTime / StartleStabSeconds);
					const float Body = Attack * (StartleHoldShare + (1 - StartleHoldShare) * Stab) * FMath::Square(1 - StartleTime / StartleSeconds);
					const float Tremolo = 1 - StartleTremoloDepth * (1 - Stab) * (0.5f + 0.5f * Oscillate(StartleTremoloPhase, StartleTremoloHz, Dt));
					float Chord = 0;
					for (int32 Note = 0; Note < StartleNotes; ++Note)
					{
						Oscillate(StartlePhase[Note], StartleHz[Note], Dt);
						for (int32 Overtone = 1; Overtone <= StartleOvertones; ++Overtone)
						{
							Chord += FMath::Sin(UE_TWO_PI * StartlePhase[Note] * Overtone) / Overtone;
						}
					}
					Chord /= StartleNotes;
					const float LowHz = FMath::Lerp(StartleLowHz[0], StartleLowHz[1], FMath::Min(StartleTime / StartleLowSeconds, 1.f));
					const float Low = Attack * FMath::Exp(-2 * StartleTime / StartleLowSeconds) * Oscillate(StartleLowPhase, LowHz, Dt);
					const float Hiss = Random.FRandRange(-1.f, 1.f);
					const float Scrape = Attack * FMath::Exp(-StartleTime / StartleScrapeSeconds) * (Hiss - ScrapeFilter.Process(Hiss));
					Mid += StartleGain * (Body * Tremolo * Chord + StartleLowShare * Low + StartleScrapeShare * Scrape);
					Finish(StartleTime, StartleSeconds, Dt);
				}

				// Страх: гул на грани слышимости и диссонанс. Посередине и мимо туннеля слуха: это не мир вокруг, а то, что внутри.
				float Dread = 0;
				Drone = MoveTowards(Drone, DroneTarget, DreadRamp);
				Discord = MoveTowards(Discord, DiscordTarget, DreadRamp);
				if (Drone > 0)
				{
					const float LowHz = FMath::Lerp(DroneHz[0], DroneHz[1], Drone);
					const float BeatHz = FMath::Lerp(DroneBeatHz[0], DroneBeatHz[1], Drone);
					const float Low = Oscillate(DronePhase[0], LowHz, Dt) + Oscillate(DronePhase[1], LowHz + BeatHz, Dt);
					const float High = Oscillate(DronePhase[2], DroneUpper * LowHz, Dt) + Oscillate(DronePhase[3], DroneUpper * LowHz + BeatHz, Dt);
					Dread += DroneGain * Drone * (Low + DroneUpperShare * High) / (2 * (1 + DroneUpperShare));
				}
				if (Discord > 0)
				{
					const float Tremolo = 1 - DiscordTremoloDepth * Discord * (0.5f + 0.5f * Oscillate(DiscordTremoloPhase, DiscordTremoloHz, Dt));
					float Pad = 0;
					for (int32 Note = 0; Note < DiscordNotes; ++Note)
					{
						const float Swell = FMath::Lerp(DiscordSwellFloor, 1.f, 0.5f + 0.5f * Oscillate(DiscordSwellPhase[Note], 1 / DiscordSwellSeconds[Note], Dt));
						float Voice = 0;
						for (int32 Twin = 0; Twin < 2; ++Twin)
						{
							Voice += Oscillate(DiscordPhase[Note][Twin], DiscordHz[Note] + Twin * DiscordTwinHz, Dt);
							Voice += DiscordOctaveShare * FMath::Sin(2 * UE_TWO_PI * DiscordPhase[Note][Twin]);
						}
						Pad += Swell * Voice;
					}
					Dread += DiscordGain * Discord * Tremolo * Pad / (2 * DiscordNotes);
				}

				// Существо рассыпается: крупинки шума поверх тихого шуршания, в полосе от CrumbleHighpassHz до CrumbleLowpassHz.
				float Crumble = 0;
				if (CrumbleTime >= 0)
				{
					const float Left = 1 - CrumbleTime / CrumbleSeconds;
					if (GrainLeft == 0 && Random.FRand() < CrumbleGrainChance * Left)
					{
						GrainLeft = CrumbleGrainSamples;
						GrainGain = Random.FRandRange(0.3f, 1.f);
					}
					const float Grain = GrainLeft > 0 ? GrainGain * GrainLeft / float(CrumbleGrainSamples) : 0.f;
					GrainLeft = FMath::Max(GrainLeft - 1, 0);
					const float Hiss = Random.FRandRange(-1.f, 1.f);
					const float Band = CrumbleLow.Process(Hiss - CrumbleHigh.Process(Hiss));
					Crumble = CrumbleGain * FMath::Min(CrumbleTime / CrumbleAttackSeconds, 1.f) * Left * (Grain + CrumbleHissShare * Left) * Band;
					Finish(CrumbleTime, CrumbleSeconds, Dt);
				}
				Place(CrumblePlace, Crumble, bCrumbleOutside);

				// Меню и прибор паузы: щелчки (записи со своей скоростью), шорох руки, толчок серой волны, гул ЖК.
				// Они посередине и мимо глухоты паузы.
				float Ui = 0;
				for (FUiVoice& Voice : UiVoices)
				{
					if (Voice.At < 0)
					{
						continue;
					}
					const TArray<float>& Samples = (*Recordings)[Voice.Recording].Samples;
					const int32 Whole = int32(Voice.At);
					if (Whole + 1 >= Samples.Num())
					{
						Voice.At = Inactive;
						continue;
					}
					Ui += Voice.Gain * FMath::Lerp(Samples[Whole], Samples[Whole + 1], float(Voice.At - Whole));
					Voice.At += Voice.Step;
				}
				for (const EUiSound Rustle : { EUiSound::DeviceUp, EUiSound::DeviceDown })
				{
					float& Time = UiTime[int32(Rustle)];
					if (Time >= 0)
					{
						const float Envelope = FMath::Min(Time / RustleAttack, 1.f) * FMath::Square(1 - Time / RustleSeconds);
						Ui += UiGain[int32(Rustle)] * Envelope * RustleMakeup * RustleFilter.Process(Random.FRandRange(-1.f, 1.f));
						Finish(Time, RustleSeconds, Dt);
					}
				}
				if (float& Time = UiTime[int32(EUiSound::Wave)]; Time >= 0)
				{
					const float Envelope = FMath::Min(Time / WaveAttack, 1.f) * FMath::Square(1 - Time / WaveSeconds);
					Ui += UiGain[int32(EUiSound::Wave)] * Envelope
						* (Oscillate(WavePhase[0], WaveHz[0], Dt) + 0.6f * Oscillate(WavePhase[1], WaveHz[1], Dt) + 0.5f * RustleMakeup * WaveFilter.Process(Random.FRandRange(-1.f, 1.f)));
					Finish(Time, WaveSeconds, Dt);
				}
				if (LcdHum > 0)
				{
					Ui += LcdHumGain * LcdHum * (Oscillate(LcdPhase[0], LcdHumHz, Dt) + 0.5f * Oscillate(LcdPhase[1], LcdHumHz * 2, Dt) + 0.25f * Oscillate(LcdPhase[2], LcdHumHz * 4, Dt));
				}

				// Туннель слуха: окружение (фон, дождь, музыка) без верха и тише — оно посередине, фильтр один на оба уха.
				float Around = Surround * VolumeEffects + Music * VolumeMusic;
				if (Tunnel > 0)
				{
					TunnelFilter[0].Coef = TunnelFilter[1].Coef = 1 - FMath::Exp(-UE_TWO_PI * HushOpenHz * FMath::Pow(TunnelShutHz / HushOpenHz, Tunnel) / SampleRate);
					Around = FMath::Lerp(1.f, TunnelGain, Tunnel) * TunnelFilter[1].Process(TunnelFilter[0].Process(Around));
				}
				else
				{
					TunnelFilter[0].Value = TunnelFilter[1].Value = Around;  // фильтр идёт следом: туннель начнётся без щелчка
				}

				// Пауза: мир глохнет — верх срезан, громкость ниже. Потом — громкости из настроек и мягкое ограничение
				// каждого уха: громче Limit не бывает ничего, и звук не обрезается ступенькой.
				const float HushCoef = Hush > 0 ? 1 - FMath::Exp(-UE_TWO_PI * HushOpenHz * FMath::Pow(HushShutHz / HushOpenHz, Hush) / SampleRate) : 1.f;
				// Страх уступает громкому (задача 51): пока остальной звук громче DreadYieldDb, гул и диссонанс во столько же раз
				// тише — сердце, звон скилл-чека и шумный прибор слышны поверх (пики держит потолок ниже).
				const float Loud = FMath::Max(FMath::Abs((Mid + Ears[0]) * VolumeEffects + Around), FMath::Abs((Mid + Ears[1]) * VolumeEffects + Around));
				Yield += (Loud > Yield ? YieldAttack : YieldRelease) * (Loud - Yield);
				// Ниже SubsonicHz у страха срезано: низ гула не съедает запас громкости. На всём звуке срез поднимал пики ударов
				// записей (у двери на 0,7 дБ: удар несимметричен, и его самый низ гасил пик), поэтому он только здесь.
				Dread = SubsonicFilter.Process(Dread) * YieldLevel / FMath::Max(Yield, YieldLevel);
				for (int32 Ear = 0; Ear < 2; ++Ear)
				{
					// Страху остаётся только запас до DreadCeilingDb: громче потолка он сумму не поднимает, а где остальной звук
					// громче, его нет — пики игры прежние (одно уступание прибавляло к ударам у двери 0,5 дБ).
					const float Other = (Mid + Ears[Ear]) * VolumeEffects + Around;
					const float Room = FMath::Max(DreadCeiling - FMath::Abs(Other), 0.f);
					float World = Other + FMath::Clamp(Dread * VolumeEffects, -Room, Room);
					if (Hush > 0)
					{
						HushFilter[Ear][0].Coef = HushFilter[Ear][1].Coef = HushCoef;
						World = FMath::Lerp(1.f, HushGain, Hush) * HushFilter[Ear][1].Process(HushFilter[Ear][0].Process(World));
					}
					else
					{
						HushFilter[Ear][0].Value = HushFilter[Ear][1].Value = World;  // фильтр идёт следом: пауза начнётся без щелчка
					}
					OutAudio[2 * Frame + Ear] = StereoShare * Master * VolumeMaster * Limit * std::tanh((World + Ui * VolumeEffects) / Limit);
				}
			}
			return NumSamples;
		}

	private:
		// Следующий сэмпл записи реплики; кончилась — молчит.
		float PlayClip()
		{
			if (!Clip.IsValid() || ClipAt < 0 || Clip->Samples.Num() < 2)
			{
				return 0;
			}
			const int32 Whole = int32(ClipAt);
			if (Whole + 1 >= Clip->Samples.Num())
			{
				ClipAt = Inactive;
				return 0;
			}
			const float Value = FMath::Lerp(Clip->Samples[Whole], Clip->Samples[Whole + 1], float(ClipAt - Whole));
			ClipAt += ClipStep;
			return ClipGain * Value;
		}

		// Следующий сэмпл записи. Между сэмплами записи — по прямой: запись и вывод могут идти с разной частотой.
		// Петля с конца переходит в начало (скрипт подготовки склеил их без щелчка); разовый звук доигрывает и молчит.
		float Play(ERecording Which)
		{
			const int32 Index = int32(Which);
			const TArray<float>& Samples = (*Recordings)[Index].Samples;
			double& At = Position[Index];
			if (Samples.Num() < 2 || At < 0)
			{
				return 0;
			}
			const int32 Whole = int32(At);
			const float Value = FMath::Lerp(Samples[Whole], Samples[(Whole + 1) % Samples.Num()], float(At - Whole));
			At += Step[Index] * Rate[Index];
			if (At >= Samples.Num())
			{
				At = Index < FirstOneShot ? At - Samples.Num() : Inactive;
			}
			return Value;
		}

		static float MoveTowards(float Value, float Target, float StepSize)
		{
			return Value + FMath::Clamp(Target - Value, -StepSize, StepSize);
		}

		// Синус с фазой в долях периода: фаза копится, поэтому частоту можно менять без щелчков.
		static float Oscillate(float& Phase, float Hz, float Dt)
		{
			Phase = FMath::Frac(Phase + Hz * Dt);
			return FMath::Sin(UE_TWO_PI * Phase);
		}

		// true, если главный поток попросил разовый звук с прошлого раза.
		static bool StartIfAsked(const std::atomic<int32>& Asked, int32& Played)
		{
			const int32 Count = Asked.load();
			const bool bAsked = Count != Played;
			Played = Count;
			return bAsked;
		}

		static void Finish(float& Time, float Length, float Dt)
		{
			Time += Dt;
			if (Time >= Length)
			{
				Time = Inactive;
			}
		}

		float SampleRate;
		TSharedRef<FCabinSoundTargets, ESPMode::ThreadSafe> Targets;
		TSharedRef<TArray<FRecording>, ESPMode::ThreadSafe> Recordings;
		FRandomStream Random{ 1 };

		// Микс из sound.json, уже в долях громкости
		float FadeInSeconds;
		float GainRampSeconds;
		float EngineRampSeconds;
		float MusicFadeSeconds;
		float MusicGain[MusicCount];
		float Limit;
		float WaterGain;
		float WindGain;
		float CreaksGain;
		float HumGain;
		float NoiseGain;
		float ToneGain;
		float CrackleGain;
		float RadioFadeDip;
		float RadioAwayGain;
		float EngineIdleGain;
		float EngineMovingGain;
		float WinchGain;
		float ClickGain;
		float BreakerGain;
		float AlarmGain;
		float SpotlightGain;
		float StarterGain;
		float NoticeGain;
		float ChimeGain;
		float StartleGain;
		float CrumbleGain;
		float NearCm;
		float FarGain;
		float LcdHumGain;
		float HushGain;
		float HushShutHz;
		float HushSeconds;
		float TunnelGain;
		float TunnelShutHz;
		float StormWindGain;
		float StormWaterGain;
		float DroneGain;
		float DiscordGain;
		float DreadRampSeconds;
		float YieldLevel;
		float DreadCeiling;
		float YieldAttack;   // доля пути к громкости остального звука за сэмпл: растёт быстро...
		float YieldRelease;  // ...спадает медленно
		float UiGain[int32(EUiSound::Count)];

		FLowpass SpeakerHigh;  // срезает низы: из сигнала вычитается то, что пропускает этот фильтр
		FLowpass SpeakerLow1;
		FLowpass SpeakerLow2;

		FPlacedVoice Voices[PlaceCount];  // голоса с местом: по одному на запись, стартер, звук монитора и шорох существа

		double Position[RecordingCount];  // где в записи играем, в сэмплах записи; Inactive — разовый звук молчит
		double Step[RecordingCount];      // на сколько сэмплов записи сдвигаемся за сэмпл вывода
		double Rate[RecordingCount];      // скорость разового звука из запроса: 1 — как записан
		float Gain[RecordingCount];       // громкость звука события из sound.json (Effects); у остальных записей не нужна
		float Share[RecordingCount] = {}; // доля громкости звука события: у петли плавно идёт к цели, у разового — из запроса
		bool bOutside[RecordingCount] = {};
		int32 Shots[RecordingCount] = {};

		// Меню и прибор паузы
		struct FUiVoice
		{
			int32 Recording = 0;
			double At = Inactive;
			double Step = 1;
			float Gain = 0;
		};
		FUiVoice UiVoices[UiVoiceCount];
		int32 NextUiVoice = 0;
		int32 UiPlayed[int32(EUiSound::Count)] = {};
		float UiTime[int32(EUiSound::Count)] = { Inactive, Inactive, Inactive, Inactive, Inactive, Inactive, Inactive, Inactive, Inactive, Inactive };
		FLowpass RustleFilter;
		FLowpass WaveFilter;
		FLowpass ScrapeFilter;  // шорох смычка: из шума вычитается то, что пропускает этот фильтр
		FLowpass CrumbleHigh;   // шорох осыпания: низ вычитается, верх срезан
		FLowpass CrumbleLow;
		float RustleMakeup = 1;
		float WavePhase[2] = {};
		float LcdPhase[3] = {};
		FLowpass HushFilter[2][2];
		FLowpass TunnelFilter[2];  // два подряд: туннель гасит верх круче
		FHighpass SubsonicFilter;  // срез низа у страха
		float Drone = 0;
		float Discord = 0;
		float DronePhase[4] = {};  // две пары тонов: фазы стоят и идут вместе — пары бьются в такт
		float DiscordPhase[DiscordNotes][2] = {};
		float DiscordSwellPhase[DiscordNotes] = { 0.f, 0.33f, 0.67f };  // ноты проступают по очереди
		float DiscordTremoloPhase = 0;
		float Yield = 0;  // громкость остального звука, за которой следит страх
		float GustPhaseA = 0;
		float GustPhaseB = 0.3f;
		float VolumeMaster = 1;
		float VolumeMusic = 1;
		float VolumeEffects = 1;
		float Hush = 0;
		float Tunnel = 0;
		float LcdHum = 0;
		float Storm = 0;

		float Master = 0;
		float Noise = 0;
		float Tone = 0;
		float ToneHz = 0;
		float Near = 1;
		float Hum = 0;
		float Winch = 0;
		float MusicShare[MusicCount] = {};  // доля громкости каждой дорожки: плавно идёт к 1 у звучащей и к 0 у остальных
		float Engine = 0;
		float EngineLoad = 0;
		float FadePhaseA = 0;
		float FadePhaseB = 0;
		float TonePhase = 0;
		float AlarmPhase = 0;
		float StarterPhase = 0;
		float ChimePhase[2] = {};
		float StrokePhase = 0;
		float NoticePhase[2] = {};
		float StartlePhase[StartleNotes] = {};
		float StartleTremoloPhase = 0;
		float StartleLowPhase = 0;
		int32 PopLeft = 0;
		int32 GrainLeft = 0;
		float GrainGain = 0;
		bool bCrumbleOutside = false;

		int32 Clicks = 0;
		int32 Crackles = 0;
		int32 Alarms = 0;
		int32 Spotlights = 0;
		int32 Starters = 0;
		int32 Notices = 0;
		int32 Chimes = 0;
		int32 Startles = 0;
		int32 Crumbles = 0;
		float CrackleTime = Inactive;
		float AlarmTime = Inactive;
		float StarterTime = Inactive;
		float NoticeTime = Inactive;
		float ChimeTime = Inactive;
		float StartleTime = Inactive;
		float CrumbleTime = Inactive;

		// Запись реплики
		int32 Clips = 0;
		TSharedPtr<FRecording, ESPMode::ThreadSafe> Clip;  // последняя запрошенная запись; новая обрывает старую
		double ClipAt = Inactive;
		double ClipStep = 1;
		float ClipGain = 0;
		bool bClipRadio = false;
	};
}

UCabinSynth::UCabinSynth(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bAllowSpatialization = false;
}

void UCabinSynth::Prepare(const FSoundData& InMix)
{
	Mix = InMix;
	Recordings->Reset();
	for (const TCHAR* Name : RecordingNames)
	{
		Recordings->Add(LoadRecording(FPaths::ProjectContentDir() / TEXT("Data") / TEXT("Sounds") / FString(Name) + TEXT(".wav")));
	}
	for (int32 Index = FirstEffectLoop; Index < RecordingCount; ++Index)
	{
		if ((Index < FirstOneShot || Index >= FirstEffectShot) && EffectGain(Mix, Index) == 0)
		{
			UE_LOG(LogUnmoored, Warning, TEXT("Sound %s: no line in Effects of sound.json, its voice stays silent"), RecordingNames[Index]);
		}
	}
}

bool UCabinSynth::Init(int32& SampleRate)
{
	NumChannels = 2;  // стерео: у каждого уха своё (направление звука)
	return true;
}

ISoundGeneratorPtr UCabinSynth::CreateSoundGenerator(const FSoundGeneratorInitParams& InParams)
{
	return MakeShared<FCabinVoices, ESPMode::ThreadSafe>(InParams.SampleRate, Targets, Recordings, Mix);
}

void UCabinSynth::SetRadio(float Noise, float Tone, float ToneHz, bool bNear)
{
	Targets->Noise = Noise;
	Targets->Tone = Tone;
	Targets->ToneHz = ToneHz;
	Targets->RadioNear = bNear ? 1.f : 0.f;
}

void UCabinSynth::SetEngine(bool bRunning, bool bMoving)
{
	Targets->Engine = bRunning ? 1.f : 0.f;
	Targets->EngineLoad = bMoving ? 1.f : 0.f;
}

void UCabinSynth::SetHum(bool bOn, bool bLowCharge)
{
	Targets->Hum = bOn ? (bLowCharge ? DbToGain(-Mix.HumLowChargeDb) : 1.f) : 0.f;
}

void UCabinSynth::SetWinch(float SpeedShare)
{
	Targets->Winch = FMath::Clamp(SpeedShare, 0.f, 1.f);
}

void UCabinSynth::PlayClick()
{
	++Targets->Clicks;
}

void UCabinSynth::PlayCrackle()
{
	++Targets->Crackles;
}

void UCabinSynth::PlayAlarm()
{
	++Targets->Alarms;
}

void UCabinSynth::PlayStarter(const FVector& Where)
{
	PlaceVoice(StarterPlace, Where);
	++Targets->Starters;
}

void UCabinSynth::PlayNotice(const FVector& Where)
{
	PlaceVoice(NoticePlace, Where);
	++Targets->Notices;
}

void UCabinSynth::PlayChime()
{
	++Targets->Chimes;
}

void UCabinSynth::PlayStartle()
{
	++Targets->Startles;
}

void UCabinSynth::PlayCrumble(const FVector& Where, bool bOutside)
{
	PlaceVoice(CrumblePlace, Where);
	Targets->bCrumbleOutside = bOutside;
	++Targets->Crumbles;
}

void UCabinSynth::SetListener(const FVector& Location, float Yaw)
{
	Targets->ListenerX = Location.X;
	Targets->ListenerY = Location.Y;
	Targets->ListenerZ = Location.Z;
	Targets->ListenerYaw = Yaw;
}

void UCabinSynth::SetPlace(ERecording Which, const FVector& Where)
{
	PlaceVoice(int32(Which), Where);
}

void UCabinSynth::PlaceVoice(int32 Place, const FVector& Where)
{
	// Место — до счётчика разового звука: аудиопоток читает его, когда увидит новый счётчик.
	Targets->PlaceX[Place] = Where.X;
	Targets->PlaceY[Place] = Where.Y;
	Targets->PlaceZ[Place] = Where.Z;
	Targets->bPlaced[Place] = true;
}

bool UCabinSynth::PlayClip(const FString& Path, bool bRadio, float GainDb)
{
	// Записи есть не у всех реплик: нет файла — тихо вернуть false, без предупреждения.
	if (!FPaths::FileExists(Path))
	{
		return false;
	}
	TSharedPtr<FRecording, ESPMode::ThreadSafe> Loaded = MakeShared<FRecording, ESPMode::ThreadSafe>(LoadRecording(Path));
	if (Loaded->Samples.Num() < 2)
	{
		return false;
	}
	{
		FScopeLock Lock(&Targets->ClipLock);
		Targets->PendingClip = Loaded;
	}
	Targets->ClipGain = DbToGain(GainDb);
	Targets->bClipRadio = bRadio;
	++Targets->Clips;
	return true;
}

void UCabinSynth::SetMusic(EMusic Music, float FadeSeconds)
{
	Targets->Music = int32(Music);
	Targets->MusicFade = FadeSeconds;
}

void UCabinSynth::SetVolumes(float Master, float Music, float Effects)
{
	Targets->VolumeMaster = FMath::Clamp(Master, 0.f, 1.f);
	Targets->VolumeMusic = FMath::Clamp(Music, 0.f, 1.f);
	Targets->VolumeEffects = FMath::Clamp(Effects, 0.f, 1.f);
}

void UCabinSynth::PlayUi(EUiSound Sound)
{
	++Targets->UiShots[int32(Sound)];
}

void UCabinSynth::SetHush(float Share)
{
	Targets->Hush = FMath::Clamp(Share, 0.f, 1.f);
}

void UCabinSynth::SetTunnel(float Share)
{
	Targets->Tunnel = FMath::Clamp(Share, 0.f, 1.f);
}

void UCabinSynth::SetDread(float Drone, float Discord)
{
	Targets->Drone = FMath::Clamp(Drone, 0.f, 1.f);
	Targets->Discord = FMath::Clamp(Discord, 0.f, 1.f);
}

void UCabinSynth::SetLcdHum(float Share)
{
	Targets->LcdHum = FMath::Clamp(Share, 0.f, 1.f);
}

void UCabinSynth::SetStorm(float Share)
{
	Targets->Storm = FMath::Clamp(Share, 0.f, 1.f);
}

void UCabinSynth::SetEngineOutside(bool bOutside)
{
	Targets->bEngineOutside = bOutside;
}

void UCabinSynth::PlaySpark()
{
	++Targets->Spotlights;
}

const TCHAR* UCabinSynth::GetName(ERecording Which)
{
	return RecordingNames[int32(Which)];
}

void UCabinSynth::SetEffect(ERecording Which, float Share, bool bOutside, float Rate)
{
	Targets->EffectShare[int32(Which)] = FMath::Clamp(Share, 0.f, 1.f);
	Targets->EffectOutside[int32(Which)] = bOutside;
	Targets->EffectRate[int32(Which)] = FMath::Max(Rate, 0.1f);
}

void UCabinSynth::PlayEffect(ERecording Which, float Share, bool bOutside, float Rate)
{
	SetEffect(Which, Share, bOutside, Rate);  // доля, место и скорость — до счётчика: аудиопоток читает их, когда увидит новый счётчик
	++Targets->EffectShots[int32(Which)];
}
