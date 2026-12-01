#include "Sound/CabinSound.h"

#include "AudioMixerBlueprintLibrary.h"
#include "Algo/AnyOf.h"
#include "Bridge/ApproachSpot.h"
#include "Bridge/BridgePawn.h"
#include "Bridge/BridgeRoom.h"
#include "Bridge/WhaleChase.h"
#include "Bridge/MonsterFigure.h"
#include "Camera/PlayerCameraManager.h"
#include "Containers/Ticker.h"
#include "Cutscene/CutsceneSystem.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/ProgressSave.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"
#include "Instruments/IgnitionKey.h"
#include "Instruments/InventoryBox.h"
#include "Instruments/NoteSheet.h"
#include "Instruments/RepairPanel.h"
#include "Instruments/TaskMonitor.h"
#include "Instruments/WinchControls.h"
#include "Kismet/GameplayStatics.h"
#include "Menu/MenuStage.h"
#include "Menu/MenuVoyage.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Monster/MonsterSystem.h"
#include "Power/PowerSystem.h"
#include "Radio/RadioSystem.h"
#include "Repair/RepairSystem.h"
#include "Ship/ShipState.h"
#include "Sound/CabinSynth.h"
#include "Sound/EffectMix.h"
#include "Sound/RadioMix.h"
#include "Unmoored.h"
#include "Upgrades/UpgradeSystem.h"
#include "Watch/WatchDirector.h"
#include "UI/InterfaceStyle.h"

namespace
{
	const float ToneBaseHz = 640.f;         // тон сигнала, когда ручка точно на нём
	const float ToneHzPerDivision = 18.f;   // ручка в стороне от сигнала — тон выше или ниже: настройка слышна на слух

	const float SignalHoldSeconds = 3.f;    // субтитр расшифровки держится столько после последней буквы
	const float MonsterHushNoise = 0.5f;    // шкала шума выше этой доли — монстр шепчет «Тише»

	// Звуки событий: когда звучат относительно того, что видно
	const float TapeHoldSeconds = 0.3f;     // лента стрекочет столько после последней буквы
	const float SceneTapeSeconds = 1.2f;    // текст сцены появляется на ленте сразу, стрекот — столько
	const float RatchetToothDegrees = 30.f;  // храповик ручки лебёдки: щелчок на каждый зуб, проскользнувший мимо барабана
	const float RatchetShare = 0.8f;
	const float FunnelThudShare = 0.35f;     // находка упала в воронку у окна: глухо, за стеклом
	const float HatchCreakShare = 0.02f;    // дверца щитка тронулась: открыта больше чем на эту долю; закрылась — меньше
	const float StrikeLandSeconds = 0.3f;   // щупальце долетает до борта (StrikeHitSeconds в Bridge/WhaleChase.cpp)
	const float GroanAfterSeconds = 0.9f;   // после удара корпус стонет
	const FVector BowPoint(450, 0, 40);     // нос буксира за передним окном: там хватка кракена
	const float FirstRareShare = 0.3f;      // первый редкий звук (гром, гудок, зов) — раньше обычного: туман пришёл — скоро гудок
	const float WaterLineCm = -50.f;        // фигура сцены прошла эту высоту — поднялась из воды (из-под пола) или ушла туда
	const float CabinRadiusCm = 300.f;      // ближе — фигура в кабине: из-под пола не всплеск, а пузыри
	const float WaterRepeatSeconds = 0.6f;  // толпа поднимается из воды не очередью всплесков: следующий — не раньше
	const TCHAR* WaterFigures[] = { TEXT("monster"), TEXT("crowd"), TEXT("shade"), TEXT("creature"), TEXT("man"), TEXT("tentacle"), TEXT("hand") };
	const TCHAR* KrakenFigure = TEXT("kraken");
	const TCHAR* CreatureFigure = TEXT("creature");  // существо сцен и на палубе: рассыпается с шорохом
	const float CrumbleAboveCm = 80.f;   // шорох — от середины тела, выше узла фигуры
	const float CabinWallCm = 200.f;     // стены рубки: дальше — снаружи, через стекло

	// Где источники звука (для направления в наушниках)
	const float PanelMiddleCm = 25.f;       // середина рабочей панели поста (X панели — от 0 до 50 вверх по ней)
	const float WindowCm = 205.f;           // стекло окна — у стены рубки, в 2 м от игрока...
	const float WindowZ = 145.f;            // ...на середине проёма (от 100 до 189 см)
	const float FarAwayCm = 3000.f;         // гром и гудок — далеко в море
	const float ThreatHoldSeconds = 2.5f;   // тревожный звук подсказка направления показывает столько

	// Перед приходом (UMonsterSystem::GetDread): первый звук — сразу, второй — когда нарастание дошло до этой доли,
	// третий — глухой стук в борт (в кабине — снизу, в пол) перед самым подходом.
	// Снаружи он плещет у борта под окном (на ArrivalRailCm), к двери — у кормового фальшборта, в кабине — под полом поста.
	const float DreadSecondCue = 0.55f;
	const float DreadKnockCue = 0.85f;
	const float DreadKnockShare = 0.45f;
	// Подходя снаружи, он переступает через фальшборт на палубу — она скрипит под его весом (на этой доле подхода).
	const float CreakAtShare = 0.45f;
	const float CreakShare = 0.7f;
	const float ArrivalRailCm = 290.f;
	const float ArrivalSternCm = 880.f;
	const float ArrivalUnderCm = 145.f;
	const float ArrivalZ = -80.f;
	// Своё дыхание от страха: пока он идёт или рядом, а игрок дышит, — от редкого и тихого к частому и громче.
	const float FearBreathSlowSeconds = 2.4f;
	const float FearBreathFastSeconds = 1.1f;
	const float FearBreathQuiet = 0.35f;
	const float FearBreathLoud = 0.7f;
	const float DoorHitShare = 0.6f;        // удар в дверь — запись удара в борт, тише

	// Главное меню — вид на судно снаружи (громкости — sound.json, здесь — когда и откуда)
	const FVector MenuWheelhouse(0, 0, 150);     // рубка: оттуда шёпот помех приёмника
	const FVector MenuEngineRoom(-150, 0, 40);   // машина — под рубкой, ближе к корме
	const float MenuWhisperSeconds = 9.f;        // шёпот помех наплывает и стихает с таким периодом...
	const float MenuToneSeconds = 31.f;          // ...а раз в столько в нём проступает чей-то тон
	const float MenuStepCmPerSecond = 45.f;      // монстр идёт по палубе быстрее этого — шаги в полную силу
	const float MenuStepShare = 0.6f;
	const float MenuBreathShare = 0.35f;         // его дыхание: сидит тихо — едва слышно, услышал игрока — громче
	const float MenuBreathHeard = 0.8f;
	const float MenuSplashShare = 0.55f;
	const float MenuBuzzShare = 0.5f;            // лампа жужжит, пока мигает перед его приходом

#if !UE_BUILD_SHIPPING
	const double LogMixEverySeconds = 1.0;  // смесь пишется в лог не чаще, чем раз в столько секунд, и только если изменилась
	const TCHAR* MusicNames[] = { TEXT("none"), TEXT("menu"), TEXT("day"), TEXT("night"), TEXT("chase") };  // EMusic + 1
	const TCHAR* UiNames[] = { TEXT("hover"), TEXT("press"), TEXT("back"), TEXT("slide"), TEXT("device up"), TEXT("device down"),
		TEXT("lcd tick"), TEXT("lcd on"), TEXT("lcd off"), TEXT("grey wave") };  // EUiSound
#endif
}

ACabinSound::ACabinSound()
{
	PrimaryActorTick.bCanEverTick = true;
	Synth = CreateDefaultSubobject<UCabinSynth>(TEXT("Synth"));
	// Под паузой движок глушит звуки игры; этот голос играет и тогда: мир под паузой глохнет сам (SetPause), а щелчки
	// прибора паузы и гул его ЖК должны быть слышны.
	Synth->bIsUISound = true;
	RootComponent = Synth;
}

void ACabinSound::BeginPlay()
{
	Super::BeginPlay();
	Ship = GetWorld()->GetSubsystem<UShipState>();
	Radio = GetWorld()->GetSubsystem<URadioSystem>();
	Power = GetWorld()->GetSubsystem<UPowerSystem>();
	Director = GetWorld()->GetSubsystem<UWatchDirector>();
	Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	Monster = GetWorld()->GetSubsystem<UMonsterSystem>();
	Radio->OnReceptionBroken.AddUObject(this, &ACabinSound::OnReceptionBroken);
	GetWorld()->GetSubsystem<URepairSystem>()->OnSpark.AddUObject(this, &ACabinSound::OnRepairSpark);
	Chase = Cast<AWhaleChase>(UGameplayStatics::GetActorOfClass(this, AWhaleChase::StaticClass()));  // режим игры создал его раньше
	NightFigure = Cast<AMonsterFigure>(UGameplayStatics::GetActorOfClass(this, AMonsterFigure::StaticClass()));
	Box = Cast<AInventoryBox>(UGameplayStatics::GetActorOfClass(this, AInventoryBox::StaticClass()));
	WinchDrum = Cast<AWinchDrum>(UGameplayStatics::GetActorOfClass(this, AWinchDrum::StaticClass()));
	Room = Cast<ABridgeRoom>(UGameplayStatics::GetActorOfClass(this, ABridgeRoom::StaticClass()));
	TaskMonitor = Cast<ATaskMonitor>(UGameplayStatics::GetActorOfClass(this, ATaskMonitor::StaticClass()));
	Ignition = Cast<AIgnitionKey>(UGameplayStatics::GetActorOfClass(this, AIgnitionKey::StaticClass()));
	Menu = GetWorld()->GetSubsystem<UMenuVoyage>();
	MenuStage = Cast<AMenuStage>(UGameplayStatics::GetActorOfClass(this, AMenuStage::StaticClass()));
	for (TActorIterator<ARepairHatch> It(GetWorld()); It; ++It)
	{
		Hatches.Add(*It);
	}
	HatchSeen.SetNumZeroed(Hatches.Num());

	// Микс из sound.json. Файлы данных не прочитались — молчим: громкость по умолчанию 0 дБ, то есть полная шкала.
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	if (!Data->IsLoaded())
	{
		return;
	}
	Synth->Prepare(Data->GetSound());
	const FGameSettings& Settings = GetGameInstance()->GetSubsystem<UProgressSave>()->GetSettings();
	SetVolumes(Settings.Master, Settings.Music, Settings.Effects);  // дальше их ставит контроллер игрока, когда меняются
	Synth->Start();

#if !UE_BUILD_SHIPPING
	LogSound(FString::Printf(TEXT("cabin synth started: %s"), Synth->IsPlaying() ? TEXT("playing") : TEXT("NOT playing (no audio device)")));

	// -RecordSound=<секунды>: всё, что играет игра, с начала и столько настоящих секунд пишется
	// в Saved/BouncedWavFiles/Sound.wav. Звук кадром не снять — так его меряют (Tools/measure_sound.ps1).
	float RecordSeconds = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("RecordSound="), RecordSeconds))
	{
		UAudioMixerBlueprintLibrary::StartRecordingOutput(this, RecordSeconds);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
		{
			UAudioMixerBlueprintLibrary::StopRecordingOutput(this, EAudioRecordingExportType::WavFile, TEXT("Sound"), FString());
			LogSound(TEXT("recording saved: Saved/BouncedWavFiles/Sound.wav"));
			return false;
		}), RecordSeconds);
	}
#endif
}

void ACabinSound::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Главное меню звучит по-своему: это вид снаружи, и слышно оттуда же.
	if (Menu && Menu->IsShown())
	{
		PlayMenu();
		return;
	}
	if (bMenuHeard)
	{
		bMenuHeard = false;
		bWasEngine = false;
		Synth->SetStorm(0);
		Synth->SetEngineOutside(false);
	}

	// В меню и на экране итога вахта стоит: эфир и двигатель молчат, слышно только море.
	const bool bScreen = Director->GetPhase() == EWatchPhase::Summary;

	// Эфир: шум и тон по точности настройки. Ручка длины волны в стороне от сигнала — тон выше или ниже.
	// Звучит динамик приёмника: игрок лицом к другому посту — его слышно тише.
	const FBalanceData& Balance = GetGameInstance()->GetSubsystem<UGameData>()->GetBalance();
	const float Clarity = Radio->GetClarity();
	const FRadioMix Mix = bScreen ? FRadioMix{} : MixRadio(Radio->GetStatus(), Clarity, Radio->IsTuned());
	const float ToneHz = ToneBaseHz + Radio->GetSignalOffset() * ToneHzPerDivision;
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const ABridgePawn* View = Player ? Cast<ABridgePawn>(Player->GetPawn()) : nullptr;
	const bool bNear = !View || View->GetStation() == EStation::Radio;
	Synth->SetRadio(Mix.Noise, Mix.Tone, ToneHz, bNear);

	// Голова игрока — камера (и когда она подошла к предмету): звук слышен оттуда, где источник, и поворачивается с ней.
	// Петли, которые звучат на месте: эфир — из приёмника, лебёдка — у «Находок», лента — у большого монитора,
	// монстр — где его фигура.
	if (Player && Player->PlayerCameraManager)
	{
		Synth->SetListener(Player->PlayerCameraManager->GetCameraLocation(), Player->PlayerCameraManager->GetCameraRotation().Yaw);
	}
	if (Room)
	{
		Synth->SetPlace(ERecording::Static, GetPanelPoint(EStation::Radio));
		Synth->SetPlace(ERecording::Winch, GetPanelPoint(EStation::Finds));
		Synth->SetPlace(ERecording::Crank, GetPanelPoint(EStation::Finds));
	}
	if (TaskMonitor)
	{
		Synth->SetPlace(ERecording::Teletype, TaskMonitor->GetActorLocation());
	}
	if (NightFigure && Monster->IsPresent())
	{
		Synth->SetPlace(ERecording::MonsterBreath, NightFigure->GetSoundPoint());
		Synth->SetPlace(ERecording::MonsterSteps, NightFigure->GetSoundPoint());
	}

	// Двигатель запитан — работает на холостом ходу; судно идёт — на ходу.
	const bool bEngine = !bScreen && Ship->IsWorking(EConsumer::Engine);
	const bool bMoving = !bScreen && Director->IsMoving();
	Synth->SetEngine(bEngine, bMoving);

	// Ключ зажигания завёл двигатель — стартер проворачивает вал, пока запись двигателя набирает громкость.
	if (bEngine && !bWasEngine)
	{
		Synth->PlayStarter(Ignition ? Ignition->GetActorLocation() : GetActorLocation());
#if !UE_BUILD_SHIPPING
		LogSound(TEXT("starter"));
#endif
	}
	bWasEngine = bEngine;

	// Гул электрики — пока запитан свет; при низком заряде тише, как тускнеет лампа.
	// Лебёдка: барабан гремит и ручка скрипит тем громче, чем быстрее её крутят; рычаг захвата лязгает.
	Synth->SetHum(!bScreen && Ship->IsWorking(EConsumer::Light), Ship->GetCharge() < Balance.LowChargeWarning);
	const float Winch = bScreen ? 0.f : Director->GetCrankSpeedShare();
	Synth->SetWinch(Winch);
	Synth->SetEffect(ERecording::Crank, Winch);
	if (int32(Director->GetHook()) != HookSeen && Room)
	{
		HookSeen = int32(Director->GetHook());
		PlayAt(ERecording::Bolt, GetPanelPoint(EStation::Finds));
	}
	// Ручку крутят быстрее, чем идёт барабан: храповик проскальзывает и трещит — щелчок на каждый зуб.
	if (Director->GetCrankSlip() < SlipSeen || Director->GetCrankSlip() >= SlipSeen + RatchetToothDegrees)
	{
		const bool bClick = Director->GetCrankSlip() > SlipSeen && Room && !bScreen;
		SlipSeen = Director->GetCrankSlip();
		if (bClick)
		{
			PlayAt(ERecording::Latch, GetPanelPoint(EStation::Finds), RatchetShare);
		}
	}
	// Стрела опустила находку в воронку у окна, захват раскрылся: глухой стук за стеклом.
	if (WinchDrum && WinchDrum->GetDropCount() != DropsSeen)
	{
		DropsSeen = WinchDrum->GetDropCount();
		PlayAt(ERecording::HullHit, WinchDrum->GetFunnelPoint(), FunnelThudShare, true);
	}

	// Музыка — по тому, что сейчас в игре: меню, день, ночь, погоня кита или своя у сцены (Sound/MusicChoice).
	FMusicMoment Moment;
	Moment.bScene = Cutscene->IsPlaying();
	Moment.SceneMusic = Cutscene->GetMusic();
	Moment.bWatch = !bScreen;
	Moment.bNight = Director->IsNight();
	Moment.bWhaleChase = Director->IsWhaleChase();
	// Задача 39: он появился — музыка обрывается за MonsterMusicStopSeconds; уходя, закинул руку на поручень — входит снова
	// (с того места, где стояла, за обычное MusicFadeSeconds).
	Moment.bMonsterNear = NightFigure ? NightFigure->IsNear() : Monster->IsPresent();
	const EMusic Music = ChooseMusic(Moment);
	const bool bMonsterStop = Music == EMusic::None && Moment.bMonsterNear && Moment.bNight && !Moment.bScene;
	Synth->SetMusic(Music, bMonsterStop ? GetGameInstance()->GetSubsystem<UGameData>()->GetSound().MonsterMusicStopSeconds : 0.f);

	// Звуки событий: петли — по тому, что сейчас в игре (Sound/EffectMix), разовые — по переменам в состоянии и системах.
	const FSoundData& SoundMix = GetGameInstance()->GetSubsystem<UGameData>()->GetSound();
	FEffectMoment Events;
	Events.bWatch = !bScreen;
	Events.bNight = Director->IsNight();
	Events.bFog = Ship->IsFog();
	Events.bRainInFog = SoundMix.RainInFog;
	Events.bRainAtNight = SoundMix.RainAtNight;
	Events.Monster = Monster->GetState();
	Events.MonsterShare = Monster->GetStateShare();
	Events.bMonsterInside = Monster->IsInside();
	Events.Noise = Monster->GetNoise();
	Events.bLight = Ship->IsWorking(EConsumer::Light);
	Events.SceneLamp = Cutscene->GetLampShare();
	Events.bPrinting = IsTapePrinting();
	const FEffectMix Effects = MixEffects(Events);
	// Ползун (финальная стадия) дышит ниже и хриплее, а шаги у него — по лапам (PlayMonster), петля шагов молчит.
	const bool bCrawler = NightFigure && NightFigure->IsCrawler();
	const FCrawlerSoundData& CrawlerMix = SoundMix.Crawler;
	Synth->SetEffect(ERecording::MonsterBreath, Effects.Breath, Effects.bBreathOutside, bCrawler ? CrawlerMix.BreathRate : 1.f);
	Synth->SetEffect(ERecording::MonsterSteps, bCrawler ? 0.f : Effects.Steps, true);
	Synth->SetEffect(ERecording::Rain, Effects.Rain);
	Synth->SetEffect(ERecording::LampBuzz, Effects.LampBuzz);
	Synth->SetEffect(ERecording::Teletype, Effects.Teletype);
	PlayMonster(DeltaSeconds, bScreen);
	PlayWeather(bScreen);
	PlayKraken();
	PlayScene();
	PlayFurniture();
	PlayNews();
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 Index = 0; Index < Delayed.Num();)
	{
		if (Delayed[Index].At <= Now)
		{
			PlayAt(Delayed[Index].Which, Delayed[Index].Where);
			NoteThreat(Delayed[Index].Where);
			Delayed.RemoveAt(Index);
		}
		else
		{
			++Index;
		}
	}

	// Щиток отключился на нуле заряда — тихий сигнал, один раз.
	const bool bTripped = Power->IsBreakerTripped();
	if (bTripped && !bWasTripped)
	{
		Synth->PlayAlarm();
#if !UE_BUILD_SHIPPING
		LogSound(TEXT("breaker alarm"));
#endif
	}
	bWasTripped = bTripped;

#if !UE_BUILD_SHIPPING
	const FString Line = FString::Printf(TEXT("radio noise %.1f tone %.1f at %.0f Hz %s, engine %s"), Mix.Noise, Mix.Tone, ToneHz,
		bNear ? TEXT("near") : TEXT("away"), bMoving ? TEXT("moving") : (bEngine ? TEXT("idle") : TEXT("off")))
		+ (Winch > 0 ? FString::Printf(TEXT(", winch %.1f"), Winch) : FString())
		+ TEXT(", music ") + MusicNames[int32(Music) + 1]
		+ FString::Printf(TEXT(", breath %.1f%s steps %.1f tension %.1f rain %.0f lamp %.0f tape %.0f"), Effects.Breath,
			Effects.bBreathOutside ? TEXT(" outside") : TEXT(""), Effects.Steps, Heart.GetTension(), Effects.Rain, Effects.LampBuzz, Effects.Teletype);
	const double RealNow = FPlatformTime::Seconds();
	if (Line != LoggedMix && RealNow - LoggedMixTime >= LogMixEverySeconds)
	{
		LoggedMix = Line;
		LoggedMixTime = RealNow;
		LogSound(Line);
	}
#endif

	Speak();
}

void ACabinSound::PlayMenu()
{
	// Главное меню — судно в шторм, вид снаружи: ветер порывами и вода громче, дождь — без стекла; двигатель слышен
	// оттуда, где судно; из рубки шепчут помехи приёмника; вдали гудок; корпус стонет. Монстр на борту: шаги по мокрой
	// палубе, дыхание, всплеск. Двигатель глохнет и музыка стихает, пока он здесь, — его должно быть слышно.
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	const FSoundData& Mix = Data->GetSound();
	const FMenuStageData& Stage = Menu->GetStage();
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (Player && Player->PlayerCameraManager)
	{
		Synth->SetListener(Player->PlayerCameraManager->GetCameraLocation(), Player->PlayerCameraManager->GetCameraRotation().Yaw);
	}
	if (!bMenuHeard)
	{
		// Меню только открылось: что было до него, не звучит; редкие звуки отсчитываются заново.
		bMenuHeard = true;
		MenuStartsSeen = Menu->GetStartCount();
		MenuSplashesSeen = Menu->GetSplashCount();
		NextMenuHorn = NextMenuGroan = 0;
		Speaker.Reset();
		Spoken.Reset();
		SpeakerId.Reset();
		SpokenWhole.Reset();
		for (const ERecording Loop : { ERecording::Teletype, ERecording::Crank, ERecording::MonsterBreath, ERecording::MonsterSteps, ERecording::LampBuzz })
		{
			Synth->SetEffect(Loop, 0);
		}
		Synth->SetHum(false, false);
		Synth->SetWinch(0);
	}
	Synth->SetStorm(Stage.Wind);
	Synth->SetEffect(ERecording::Rain, Stage.Rain);
	Synth->SetEngineOutside(true);
	Synth->SetPlace(ERecording::EngineIdle, MenuEngineRoom);
	Synth->SetEngine(Menu->IsEngineOn(), Menu->GetUnderway() > 0.5f);
	if (Menu->GetStartCount() != MenuStartsSeen)
	{
		MenuStartsSeen = Menu->GetStartCount();
		Synth->PlayStarter(MenuEngineRoom);
#if !UE_BUILD_SHIPPING
		LogSound(TEXT("menu starter"));
#endif
	}
	Synth->SetMusic(Menu->IsMusicOn() ? EMusic::Menu : EMusic::None);

	// Шёпот помех: приёмник в рубке включён — эфир наплывает и стихает, изредка в нём чей-то тон. Свет погас — молчит и он.
	const float Time = float(GetWorld()->GetTimeSeconds());
	const float Swell = 0.5f + 0.5f * FMath::Sin(UE_TWO_PI * Time / MenuWhisperSeconds);
	const float Voice = FMath::SmoothStep(0.86f, 1.f, FMath::Sin(UE_TWO_PI * Time / MenuToneSeconds));
	const float Lamp = Menu->GetLamp();
	Synth->SetPlace(ERecording::Static, MenuWheelhouse);
	Synth->SetRadio(Mix.MenuStaticShare * (0.3f + 0.7f * Swell * Swell) * Lamp, Mix.MenuToneShare * Voice * Lamp,
		ToneBaseHz + 6 * ToneHzPerDivision * FMath::Sin(Time * 0.23f), true);
	Synth->SetEffect(ERecording::LampBuzz, Menu->IsFlickering() ? MenuBuzzShare : 0.f);

	// Монстр на борту: идёт — шаги, сидит — дыхание; услышал игрока (мышь, щелчок) — дышит громче.
	const FMenuFigure Figure = Menu->GetFigure();
	const FVector FigurePoint = MenuStage ? MenuStage->GetFigurePoint() : FVector::ZeroVector;
	const float Dt = FMath::Max(GetWorld()->GetDeltaSeconds(), 0.001f);
	const float Speed = Figure.bShown ? float(FVector::Dist(FigurePoint, MenuFigureSeen)) / Dt : 0.f;
	MenuFigureSeen = FigurePoint;
	Synth->SetPlace(ERecording::MonsterSteps, FigurePoint);
	Synth->SetPlace(ERecording::MonsterBreath, FigurePoint);
	Synth->SetEffect(ERecording::MonsterSteps, Figure.bShown ? MenuStepShare * FMath::Clamp(Speed / MenuStepCmPerSecond, 0.f, 1.f) : 0.f);
	Synth->SetEffect(ERecording::MonsterBreath, Figure.bShown ? FMath::Lerp(MenuBreathShare, MenuBreathHeard, Figure.Attention) : 0.f);
	if (Menu->GetSplashCount() != MenuSplashesSeen)
	{
		MenuSplashesSeen = Menu->GetSplashCount();
		PlayAt(ERecording::Splash, MenuStage ? MenuStage->GetSplashPoint() : FVector::ZeroVector, MenuSplashShare);
	}

	// Редкое: далёкий гудок и стон корпуса. Пока монстр на борту, корпус молчит: слышно его.
	if (IsDue(NextMenuHorn, true, Mix.MenuHornMinSeconds, Mix.MenuHornMaxSeconds))
	{
		PlayAt(ERecording::Foghorn, GetFarPoint(), FMath::FRandRange(0.35f, 0.6f));
	}
	if (IsDue(NextMenuGroan, !Figure.bShown, Mix.MenuGroanMinSeconds, Mix.MenuGroanMaxSeconds))
	{
		PlayAt(ERecording::HullGroan, MenuEngineRoom, FMath::FRandRange(0.4f, 0.8f));
	}

#if !UE_BUILD_SHIPPING
	const FString Line = FString::Printf(TEXT("menu storm %.1f rain %.1f, engine %s, radio %s, music %s, steps %.1f breath %.1f"), Stage.Wind, Stage.Rain,
		Menu->IsEngineOn() ? (Menu->GetUnderway() > 0.5f ? TEXT("moving") : TEXT("idle")) : TEXT("off"), Lamp > 0 ? TEXT("whispers") : TEXT("off"),
		Menu->IsMusicOn() ? TEXT("menu") : TEXT("none"), Figure.bShown ? MenuStepShare * FMath::Clamp(Speed / MenuStepCmPerSecond, 0.f, 1.f) : 0.f,
		Figure.bShown ? FMath::Lerp(MenuBreathShare, MenuBreathHeard, Figure.Attention) : 0.f);
	const double RealNow = FPlatformTime::Seconds();
	if (Line != LoggedMix && RealNow - LoggedMixTime >= LogMixEverySeconds)
	{
		LoggedMix = Line;
		LoggedMixTime = RealNow;
		LogSound(Line);
	}
#endif
}

void ACabinSound::PlayUi(EUiSound Which)
{
	Synth->PlayUi(Which);
#if !UE_BUILD_SHIPPING
	LogSound(FString::Printf(TEXT("ui %s"), UiNames[int32(Which)]));
#endif
}

void ACabinSound::SetPause(float Hush, float Lcd)
{
	Synth->SetHush(Hush);
	Synth->SetLcdHum(Lcd);
#if !UE_BUILD_SHIPPING
	if ((Hush > 0.5f) != bHushLogged)
	{
		bHushLogged = Hush > 0.5f;
		LogSound(bHushLogged ? TEXT("pause: the world is hushed") : TEXT("pause is over: the world sounds again"));
	}
#endif
}

void ACabinSound::SetVolumes(float Master, float Music, float Effects)
{
	Synth->SetVolumes(GetVolumeGain(Master), GetVolumeGain(Music), GetVolumeGain(Effects));
}

void ACabinSound::Speak()
{
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	const FLabelData& Labels = Data->GetLabels();
	const double Now = GetWorld()->GetTimeSeconds();

	// Побудку печатает лента с начала вахты. Расшифровка сигнала держит субтитр, пока меняется, и ещё SignalHoldSeconds.
	const bool bRadio = Director->GetPhase() == EWatchPhase::Wake && !Director->IsNight();
	const FString WakeText = bRadio ? Director->GetWakeText() : FString();
	const bool bWakeBegun = WakeSeen > 0;  // побудка печаталась и в прошлом кадре
	WakeSeen = WakeText.Len();
	const FString Decoded = Radio->GetDecodedText();
	if (Decoded.Len() != DecodedSeen)
	{
		DecodedSeen = Decoded.Len();
		DecodedChangedAt = Now;
	}

	// Кто говорит — по старшинству: сцена, монстр, утреннее радио, голос в эфире.
	FString Key;
	FString VoiceId;
	FString Clip;
	Speaker.Reset();
	Spoken.Reset();
	SpeakerId.Reset();
	SpokenWhole.Reset();
	if (!Cutscene->GetText().IsEmpty())
	{
		Speaker = Cutscene->GetSpeaker();
		Spoken = Cutscene->GetText();
		VoiceId = Cutscene->GetVoice();
		// Голос героя звучит и в эфире, и вживую: по радио реплика или нет, говорит имя говорящего.
		SpeakerId = Speaker == Labels.SpeakerSignal ? SpeakerIds::Signal : (Speaker == Labels.SpeakerRadio ? SpeakerIds::Radio : VoiceId);
		Clip = Cutscene->GetClip();
		Key = TEXT("scene ") + Speaker + Spoken;
	}
	else if (Monster->GetState() == EMonsterState::Listen && Monster->GetVisitKind() == EMonsterVisit::Calm && Labels.MonsterPhrases.Num() > 0)
	{
		// По фразе на приход, по кругу через все ночи; шум за порогом — «Тише» до конца прихода. Ломясь в дверь и протягивая
		// руку, он молчит: слышны удары и дыхание, а пояснение мини-игры (обучение) не перебивается репликой.
		const int32 Count = Labels.MonsterPhrases.Num();
		const int32 Visit = Ship->GetWatchStarts() * 100 + Monster->GetVisit();
		if (Monster->GetNoise() > MonsterHushNoise)
		{
			HushVisit = Visit;
		}
		Speaker = Labels.SpeakerMonster;
		SpeakerId = SpeakerIds::Monster;
		Spoken = HushVisit == Visit ? Labels.MonsterHush : Labels.MonsterPhrases[(Director->GetWatchIndex() + Monster->GetVisit() + Count - 1) % Count];
	}
	else if (bRadio)
	{
		Speaker = Labels.SpeakerRadio;
		SpeakerId = SpeakerIds::Radio;
		Spoken = WakeText;
		SpokenWhole = Director->GetWatch().WakeText;
		VoiceId = VoiceIds::Radio;
		Clip = bWakeBegun ? FString() : Director->GetWatch().WakeClip;  // радио после перебившей его реплики запись не повторяет
		Key = FString::Printf(TEXT("radio %d"), Ship->GetWatchStarts());
	}
	else if (!Decoded.IsEmpty() && Now - DecodedChangedAt < SignalHoldSeconds)
	{
		Speaker = Labels.SpeakerSignal;
		SpeakerId = SpeakerIds::Signal;
		Spoken = Decoded;
		SpokenWhole = Radio->GetSignalText();
	}
	if (SpokenWhole.IsEmpty())
	{
		SpokenWhole = Spoken;
	}

	// Новая реплика звучит записью, если она есть на языке игры; нет — у неё только субтитр.
	if (Key == LineKey)
	{
		return;
	}
	LineKey = Key;
	const FVoiceData* Voice = Data->GetSound().Voices.FindByPredicate([&VoiceId](const FVoiceData& Each) { return Each.Id == VoiceId; });
	if (Voice && !Clip.IsEmpty() && Synth->PlayClip(Data->GetClipPath(Clip), Voice->Radio, Data->GetSound().VoiceClipDb))
	{
#if !UE_BUILD_SHIPPING
		LogSound(TEXT("voice recording ") + Data->GetClipPath(Clip));
#endif
	}
}

bool ACabinSound::IsTapePrinting()
{
	// Лента печатает побудку и расшифровку по букве, а текст сцены — сразу весь.
	const double Now = GetWorld()->GetTimeSeconds();
	const int32 Printed = (Director->GetPhase() == EWatchPhase::Wake ? Director->GetWakeText().Len() : 0) + Radio->GetDecodedText().Len();
	if (Printed > TapePrinted)
	{
		PrintedUntil = Now + TapeHoldSeconds;
	}
	const FString& SceneTape = Cutscene->GetTapeText();
	if (SceneTape != SceneTapeSeen && !SceneTape.IsEmpty())
	{
		PrintedUntil = Now + SceneTapeSeconds;
	}
	TapePrinted = Printed;
	SceneTapeSeen = SceneTape;
	return Now < PrintedUntil;
}

void ACabinSound::PlayMonster(float DeltaSeconds, bool bScreen)
{
	// Приход: в кабине он поднимается из-под пола и уходит под пол — пузыри (пока его ещё не видно);
	// за окном встал у стекла — скрип ладони по стеклу. Шаги и дыхание — петли (Sound/EffectMix).
	const EMonsterState State = Monster->GetState();
	const FVector Figure = NightFigure ? NightFigure->GetSoundPoint() : GetActorLocation();
	if (State != MonsterSeen)
	{
		if (Monster->IsInside() && (State == EMonsterState::Approach || State == EMonsterState::Leave))
		{
			PlayAt(ERecording::Bubbles, Figure);
			NoteThreat(Figure);
		}
		else if (!Monster->IsInside() && State == EMonsterState::Listen)
		{
			PlayAt(ERecording::GlassSqueak, Figure);
			NoteThreat(Figure);
		}
		MonsterSeen = State;
		bCreakSeen = false;
	}
	// Ползун: каждая лапа, встав, стучит когтями, задняя — ещё и глухо, весом; звук — оттуда, где лапа.
	if (NightFigure && NightFigure->IsCrawler() && NightFigure->GetSteps() != CrawlerStepsSeen)
	{
		const FCrawlerSoundData& Mix = GetGameInstance()->GetSubsystem<UGameData>()->GetSound().Crawler;
		const bool bOutside = !Monster->IsInside();
		PlayAt(ERecording::Latch, NightFigure->GetLastStep(), Mix.StepShare, bOutside, FMath::FRandRange(Mix.StepRateMin, Mix.StepRateMax));
		if (NightFigure->IsLastStepHind())
		{
			PlayAt(ERecording::HullHit, NightFigure->GetLastStep(), Mix.ThudShare, bOutside, Mix.ThudRate);
		}
	}
	CrawlerStepsSeen = NightFigure ? NightFigure->GetSteps() : 0;
	// Снаружи, подходя, он переступает с фальшборта на палубу: она скрипит под его весом там, где он.
	if (State == EMonsterState::Approach && !Monster->IsInside() && !bCreakSeen && Monster->GetStateShare() >= CreakAtShare)
	{
		bCreakSeen = true;
		PlayAt(ERecording::Hatch, Figure, CreakShare, true);
	}

	// Снаружи он лезет из воды по борту и уходит в воду через фальшборт — всплеск за бортом, когда это случилось у фигуры.
	if (NightFigure && NightFigure->GetSplashCount() != SplashesSeen)
	{
		SplashesSeen = NightFigure->GetSplashCount();
		PlayAt(ERecording::Splash, Figure, 1, true);
		NoteThreat(Figure);
	}

	// Перед приходом слышно, откуда он идёт: снаружи — плеск у борта, потом стон корпуса; к двери — так же у кормы;
	// в кабине — стон корпуса под полом поста, потом пузыри; перед самым подходом — глухой стук оттуда же.
	const float Dread = bScreen ? 0.f : Monster->GetDread();
	const int32 Cue = Dread <= 0 ? 0 : (Dread < DreadSecondCue ? 1 : (Dread < DreadKnockCue ? 2 : 3));
	if (Cue > DreadCuesSeen)
	{
		const bool bOutside = !Monster->IsInside();
		const ERecording Cues[3] = { bOutside ? ERecording::Splash : ERecording::HullGroan, bOutside ? ERecording::HullGroan : ERecording::Bubbles, ERecording::Knock };
		const float Shares[3] = { 0.7f, 0.5f, DreadKnockShare };
		PlayAt(Cues[Cue - 1], GetArrivalPoint(), Shares[Cue - 1], bOutside || Cue == 3);  // стук — сквозь железо: глухо
		NoteThreat(GetArrivalPoint());
	}
	DreadCuesSeen = Cue;
	PlayDoor();

	// Дыхание игрока ночью: задержал — вдох, отпустил — выдох, воздух кончился — резкий вдох.
	const bool bHolding = !bScreen && Director->IsNight() && Monster->IsHoldingBreath();
	if (bHolding != bWasHolding)
	{
		if (!bScreen)
		{
			Play(bHolding ? ERecording::BreathIn : (Monster->GetAirShare() <= 0 ? ERecording::Gasp : ERecording::BreathOut));
		}
		bWasHolding = bHolding;
	}

	// Своё дыхание от страха: он идёт или рядом, а игрок дышит — вдох и выдох по очереди, чем ближе, тем чаще.
	const double Now = GetWorld()->GetTimeSeconds();
	const float Fear = Monster->IsPresent() ? 1.f : Monster->GetDread();
	if (bScreen || !Director->IsNight() || Fear <= 0 || bHolding || Monster->IsGasping())
	{
		NextFearBreath = Now + FearBreathFastSeconds;  // отпустил дыхание — сначала выдох (он уже прозвучал), потом по кругу
		bFearInhale = true;
	}
	else if (Now >= NextFearBreath)
	{
		Play(bFearInhale ? ERecording::BreathIn : ERecording::BreathOut, FMath::Lerp(FearBreathQuiet, FearBreathLoud, Fear));
		bFearInhale = !bFearInhale;
		NextFearBreath = Now + FMath::Lerp(FearBreathSlowSeconds, FearBreathFastSeconds, Fear);
	}

	// Своё сердце (Sound/Heartbeat): с предвестия — тихо и медленно, на подходе чаще и громче, пока он слушает — громко
	// и быстро (не дышишь — ещё чаще, шум у предела — бег); ушёл — успокаивается за TensionReleaseSeconds. Тем же
	// напряжением мир вокруг глохнет, как в туннеле: море, ветер и скрипы отступают, слышны только сердце, дыхание, он
	// и то, что тебя выдаёт.
	const FSoundData& Mix = GetGameInstance()->GetSubsystem<UGameData>()->GetSound();
	FHeartMoment Moment;
	Moment.bNight = !bScreen && Director->IsNight() && Ship->IsWatchActive();
	Moment.Monster = State;
	// Фигура уходит своим временем, дольше системы: пока он не закинул руку на поручень, для сердца он ещё уходит (задача 39).
	Moment.bLingering = NightFigure && NightFigure->IsNear() && (State == EMonsterState::Leave || State == EMonsterState::Away);
	if (Moment.bLingering)
	{
		Moment.Monster = EMonsterState::Leave;
	}
	Moment.MonsterShare = Monster->GetStateShare();
	Moment.Dread = Dread;
	Moment.Noise = Monster->GetNoise();
	if (Heart.Advance(DeltaSeconds, GetTensionGoal(Moment, Mix), bHolding, Mix))
	{
		Synth->PlayEffect(ERecording::Heartbeat, Heart.GetLoudness(Mix), false, Heart.GetRate(Mix));
#if !UE_BUILD_SHIPPING
		LogSound(FString::Printf(TEXT("heartbeat %.2f at %.0f bpm"), Heart.GetLoudness(Mix), Heart.GetBpm(Mix)));
#endif
	}
	Synth->SetTunnel(Heart.GetTunnel());
	// Тем же напряжением — гул на грани слышимости и диссонанс (задача 51); под красным таймером до рассвета они тихо держатся.
	const bool bUnderTimer = Moment.bNight && Director->IsNightFinal();
	Synth->SetDread(Heart.GetDrone(bUnderTimer, Mix), Heart.GetDiscord(bUnderTimer, Mix));
}

float ACabinSound::GetHeartPulse() const
{
	const UGameData* Data = GetGameInstance() ? GetGameInstance()->GetSubsystem<UGameData>() : nullptr;
	return Data && Data->IsLoaded() ? Heart.GetPulse(Data->GetSound()) : 0.f;
}

void ACabinSound::PlayWeather(bool bScreen)
{
	// Ночью изредка далёкий гром — но не пока монстр слушает: его должно быть слышно. В тумане — далёкий гудок.
	const FSoundData& Mix = GetGameInstance()->GetSubsystem<UGameData>()->GetSound();
	const bool bThunder = !bScreen && Director->IsNight() && Monster->GetState() != EMonsterState::Listen;
	if (IsDue(NextThunder, bThunder, Mix.ThunderMinSeconds, Mix.ThunderMaxSeconds))
	{
		PlayAt(ERecording::Thunder, GetFarPoint(), FMath::FRandRange(0.5f, 1.f), true);
	}
	if (IsDue(NextFoghorn, !bScreen && Ship->IsFog(), Mix.FoghornMinSeconds, Mix.FoghornMaxSeconds))
	{
		PlayAt(ERecording::Foghorn, GetFarPoint(), FMath::FRandRange(0.6f, 1.f), true);
	}
}

void ACabinSound::PlayKraken()
{
	// Погоня: зов кракена — тем громче, чем он ближе. Удар (новая поломка, AWhaleChase) — шлепок по стеклу и присоски
	// или удар в борт, следом стон корпуса; звук — когда щупальце долетает.
	const FSoundData& Mix = GetGameInstance()->GetSubsystem<UGameData>()->GetSound();
	const bool bChase = Director->IsWhaleChase() && Director->GetPhase() == EWatchPhase::Work;
	const float StartGap = Director->GetWatch().Whale.StartDistance;
	const float Closeness = StartGap > 0 ? 1 - FMath::Clamp(Director->GetWhaleGap() / StartGap, 0.f, 1.f) : 1.f;
	if (Chase && IsDue(NextKrakenCall, bChase, Mix.KrakenCallMinSeconds, Mix.KrakenCallMaxSeconds))
	{
		PlayAt(ERecording::KrakenCall, Chase->GetBodyPoint(), FMath::Lerp(0.4f, 1.f, Closeness), true);
		NoteThreat(Chase->GetBodyPoint());
	}
	if (Chase && Chase->GetStrikeCount() != StrikesSeen)
	{
		StrikesSeen = Chase->GetStrikeCount();
		const FVector Hit = Chase->GetStrikePoint();
		PlayLater(StrikeLandSeconds, ERecording::HullHit, Hit);
		PlayLater(StrikeLandSeconds + GroanAfterSeconds, ERecording::HullGroan, Hit);
	}
	// Мини-игра рывка: хватка сжалась — стон корпуса; завёл не вовремя — стартер вхолостую.
	if (Director->GetGripSqueezes() > GripSqueezesSeen)
	{
		PlayAt(ERecording::HullGroan, BowPoint, 1.f, true);
	}
	GripSqueezesSeen = Director->GetGripSqueezes();
	if (Director->GetGripFails() > GripFailsSeen)
	{
		Synth->PlayStarter(Ignition ? Ignition->GetActorLocation() : GetActorLocation());
	}
	GripFailsSeen = Director->GetGripFails();
}

void ACabinSound::PlayFurniture()
{
	// Мебель звучит мягко и тихо: короткий глухой скрип и щелчок, без визга (Hatch и Latch — мягкие записи).
	// Ящик «Инвентаря»: щелчок — когда он тронулся из стола и когда сел обратно, скрип — когда пошла створка.
	if (Box)
	{
		const float Motion = Box->GetMotion();
		if ((BoxSeen == 0) != (Motion == 0))
		{
			PlayAt(ERecording::Latch, Box->GetActorLocation());
		}
		if ((BoxSeen > 1) != (Motion > 1))
		{
			PlayAt(ERecording::Hatch, Box->GetActorLocation());
		}
		BoxSeen = Motion;
		// Деталь села в устье гнезда у двери — глухой щелчок там же.
		if (Box->GetPlugCount() != PlugSeen)
		{
			PlugSeen = Box->GetPlugCount();
			PlayAt(ERecording::Latch, Box->GetPlugMouth());
		}
	}
	// Дверца щитка под столом: открылась — скрип, закрылась — щелчок.
	for (int32 Index = 0; Index < Hatches.Num(); ++Index)
	{
		const float Share = Hatches[Index]->GetDoorShare();
		if ((Share > HatchCreakShare) != (HatchSeen[Index] > HatchCreakShare))
		{
			PlayAt(Share > HatchCreakShare ? ERecording::Hatch : ERecording::Latch, Hatches[Index]->GetActorLocation());
		}
		HatchSeen[Index] = Share;
	}
}

void ACabinSound::PlayScene()
{
	// Засов и дверь звучат, когда начинают двигаться; окно — когда разбилось.
	const float Bolt = Cutscene->GetBoltShare();
	const float Door = Cutscene->GetDoorShare();
	const FVector DoorPoint = Room ? Room->GetDoorSpot()->GetComponentLocation() : GetActorLocation();
	if (Bolt != BoltSeen && !bBoltMoved)
	{
		PlayAt(ERecording::Bolt, DoorPoint);
	}
	if (Door != DoorSeen && !bDoorMoved)
	{
		PlayAt(ERecording::Door, DoorPoint);
	}
	bBoltMoved = Bolt != BoltSeen;
	bDoorMoved = Door != DoorSeen;
	BoltSeen = Bolt;
	DoorSeen = Door;
	// Дверь, которая оказалась открытой (задача 34), открывается и закрывается беззвучно; заметили её — резкий аккорд.
	if (Cutscene->GetDoorStartles() != StartlesSeen)
	{
		StartlesSeen = Cutscene->GetDoorStartles();
		Synth->PlayStartle();
#if !UE_BUILD_SHIPPING
		LogSound(TEXT("door startle"));
#endif
	}
	if (Cutscene->GetBrokenWindowCount() > WindowsSeen)
	{
		const FVector Window = FRotator(0, Cutscene->GetLastBrokenYaw(), 0).Vector() * WindowCm + FVector(0, 0, WindowZ);
		PlayAt(ERecording::GlassBreak, Window);
		NoteThreat(Window);
	}
	WindowsSeen = Cutscene->GetBrokenWindowCount();

	// Фигура поднялась из воды или ушла под воду — всплеск за окном; в кабине, из-под пола, — пузыри.
	// Кракен показался — далёкий зов: он ещё глубоко под водой, его слышно раньше, чем видно.
	const double Now = GetWorld()->GetTimeSeconds();
	const TArray<FStageFigure>& Figures = Cutscene->GetFigures();
	FigureHeights.SetNum(Figures.Num());
	FigureShown.SetNum(Figures.Num());
	FigureCrumbling.SetNum(Figures.Num());
	for (int32 Index = 0; Index < Figures.Num(); ++Index)
	{
		const FStageFigure& Figure = Figures[Index];
		const bool bCrossed = Figure.bVisible && FigureShown[Index] && (FigureHeights[Index] < WaterLineCm) != (Figure.Height < WaterLineCm);
		const bool bWater = Algo::AnyOf(WaterFigures, [&Figure](const TCHAR* Prefix) { return Figure.Name.StartsWith(Prefix); });
		if (bCrossed && bWater && Now - WaterPlayedAt >= WaterRepeatSeconds)
		{
			const bool bInside = Figure.Distance < CabinRadiusCm;
			PlayAt(bInside ? ERecording::Bubbles : ERecording::Splash, GetFigurePoint(Figure), 1, !bInside);
			NoteThreat(GetFigurePoint(Figure));
			WaterPlayedAt = Now;
		}
		if (Figure.bVisible && !FigureShown[Index] && Figure.Name.StartsWith(KrakenFigure))
		{
			PlayAt(ERecording::KrakenCall, GetFigurePoint(Figure), 1, true);
		}
		// Существо рассыпается — тихий шорох осыпания оттуда, где оно; снаружи — через стекло. Появление звуком не отмечается.
		const bool bCrumbling = Figure.bVisible && Figure.Crumble > 0 && Figure.Name.StartsWith(CreatureFigure);
		if (bCrumbling && !FigureCrumbling[Index])
		{
			const FVector Point = GetFigurePoint(Figure) + FVector(0, 0, CrumbleAboveCm);
			Synth->PlayCrumble(Point, FMath::Max(FMath::Abs(Point.X), FMath::Abs(Point.Y)) > CabinWallCm);
#if !UE_BUILD_SHIPPING
			LogSound(FString::Printf(TEXT("crumble %s"), *Figure.Name));
#endif
		}
		FigureHeights[Index] = Figure.Height;
		FigureShown[Index] = Figure.bVisible;
		FigureCrumbling[Index] = bCrumbling;
	}

	// Разовые звуки сцены (шаг Sound): каждый — один раз, когда начался, своей громкостью; без расстояния — у самой головы
	// (вдох героя), иначе — из своей точки (как фигура сцены), снаружи — через стекло.
	if (Cutscene->GetPlays() != ScenePlaysSeen)
	{
		ScenePlaysSeen = Cutscene->GetPlays();
		SceneSoundsPlayed = 0;
	}
	const TArray<FStageSound>& Sounds = Cutscene->GetSounds();
	for (; SceneSoundsPlayed < Sounds.Num(); ++SceneSoundsPlayed)
	{
		const FStageSound& Each = Sounds[SceneSoundsPlayed];
		if (Each.Id == SceneSoundIds::Crackle)
		{
			Synth->PlayCrackle();  // помеха в эфире: треск из динамика приёмника, даже выключенного
#if !UE_BUILD_SHIPPING
			LogSound(TEXT("crackle: scene"));
#endif
			continue;
		}
		for (int32 Index = 0; Index < RecordingCount; ++Index)
		{
			if (Each.Id != UCabinSynth::GetName(ERecording(Index)))
			{
				continue;
			}
			if (Each.Distance > 0)
			{
				PlayAt(ERecording(Index), FRotator(0, Each.Yaw, 0).Vector() * Each.Distance + FVector(0, 0, Each.Height), Each.Share, Each.Distance > CabinRadiusCm);
			}
			else
			{
				Play(ERecording(Index), Each.Share);
			}
		}
	}
}

void ACabinSound::Play(ERecording Which, float Share, bool bOutside, float Rate)
{
	Synth->PlayEffect(Which, Share, bOutside, Rate);
#if !UE_BUILD_SHIPPING
	LogSound(FString::Printf(TEXT("effect %s %.2f%s%s"), UCabinSynth::GetName(Which), Share, bOutside ? TEXT(" outside") : TEXT(""),
		Rate != 1 ? *FString::Printf(TEXT(" rate %.2f"), Rate) : TEXT("")));
#endif
}

void ACabinSound::PlayAt(ERecording Which, const FVector& Where, float Share, bool bOutside, float Rate)
{
	Synth->SetPlace(Which, Where);
	Play(Which, Share, bOutside, Rate);
}

void ACabinSound::PlayLater(float Delay, ERecording Which, const FVector& Where)
{
	Delayed.Add({ GetWorld()->GetTimeSeconds() + Delay, Which, Where });
}

void ACabinSound::NoteThreat(const FVector& Where)
{
	ThreatPoint = Where;
	ThreatAt = GetWorld()->GetTimeSeconds();
}

bool ACabinSound::GetThreat(FVector& Where) const
{
	// Монстр рядом — он; иначе — недавний тревожный звук.
	if (Monster && Monster->IsPresent() && NightFigure)
	{
		Where = NightFigure->GetSoundPoint();
		return true;
	}
	Where = ThreatPoint;
	return GetWorld()->GetTimeSeconds() - ThreatAt < ThreatHoldSeconds;
}

void ACabinSound::PlayNews()
{
	// Новое на большом мониторе (сообщение, задача, подсказка) — короткий мягкий тон у монитора, чтобы игрок заметил.
	// Не чаще NoticeMinSeconds; пока монстр рядом — молчит (подсказка «замри» не звенит), на экране провала — тоже.
	if (!TaskMonitor || TaskMonitor->GetNewsCount() == NewsSeen)
	{
		return;
	}
	NewsSeen = TaskMonitor->GetNewsCount();
	const double Now = GetWorld()->GetRealTimeSeconds();
	const bool bFailed = Director->GetPhase() == EWatchPhase::Summary && Director->GetEndReason() == EWatchEnd::Failed;  // до первой вахты (открывающая сцена) — звенит
	if (bFailed || Monster->IsPresent() || Now - NoticeAt < GetGameInstance()->GetSubsystem<UGameData>()->GetSound().NoticeMinSeconds)
	{
		return;
	}
	NoticeAt = Now;
	Synth->PlayNotice(TaskMonitor->GetActorLocation());
#if !UE_BUILD_SHIPPING
	LogSound(TEXT("monitor notice"));
#endif
}

FVector ACabinSound::GetPanelPoint(EStation Station) const
{
	return Room->GetPanelRoot(Station)->GetComponentTransform().TransformPosition(FVector(PanelMiddleCm, 0, 0));
}

FVector ACabinSound::GetFigurePoint(const FStageFigure& Figure) const
{
	// Как ставит фигуру AStage: направление и расстояние от игрока, высота от пола (сцена стоит в середине кабины).
	return FRotator(0, Figure.Yaw, 0).Vector() * Figure.Distance + FVector(0, 0, Figure.Height);
}

FVector ACabinSound::GetFarPoint() const
{
	return FRotator(0, FMath::FRandRange(0.f, 360.f), 0).Vector() * FarAwayCm;
}

FVector ACabinSound::GetArrivalPoint() const
{
	const FVector Direction = FRotator(0, Monster->GetYaw(), 0).Vector();
	const float Distance = Monster->GetVisitKind() == EMonsterVisit::Door ? ArrivalSternCm : (Monster->IsInside() ? ArrivalUnderCm : ArrivalRailCm);
	return Direction * Distance + FVector(0, 0, ArrivalZ);
}

void ACabinSound::PlayDoor()
{
	// Он ломится в дверь, каждый рывок — скилл-чек (задача 42). Звон — предупреждение скилл-чека, посередине: это отклик самой
	// игры; тогда же у двери скрипит полотно — он взялся за ручку (ползун скребёт когтями). Рывок — глухой удар у двери;
	// промах — лязг засова, Great — засов сел в гнездо, щелчок.
	if (!Room)
	{
		return;
	}
	const FVector DoorPoint = Room->GetDoorSpot()->GetComponentLocation();
	const bool bCrawler = NightFigure && NightFigure->IsCrawler();
	const FCrawlerSoundData& Mix = GetGameInstance()->GetSubsystem<UGameData>()->GetSound().Crawler;
	const bool bCheck = Monster->IsCheckOpen();
	if (bCheck && !bCheckSeen)
	{
		Play(ERecording::SkillCheck);
		if (bCrawler)
		{
			PlayAt(ERecording::GlassSqueak, DoorPoint, Mix.ScrapeShare, true, Mix.ScrapeRate);
		}
		else
		{
			PlayAt(ERecording::Hatch, DoorPoint);
		}
	}
	bCheckSeen = bCheck;
	if (Monster->GetStrikeCount() > DoorStrikesSeen)
	{
		PlayAt(ERecording::HullHit, DoorPoint, DoorHitShare);
		if (bCrawler)
		{
			PlayAt(ERecording::Bolt, DoorPoint, Mix.RattleShare);  // ползун бьёт резче: засов дребезжит в скобах
		}
		NoteThreat(DoorPoint);
#if !UE_BUILD_SHIPPING
		FDoorCheck Check;
		const TCHAR* Results[] = { TEXT("none"), TEXT("Great"), TEXT("Good"), TEXT("Miss") };
		LogSound(FString::Printf(TEXT("door check %s"), Monster->GetCheck(Check) ? Results[int32(Check.Result)] : Results[0]));  // кадры и проверки: итог рывка
#endif
	}
	DoorStrikesSeen = Monster->GetStrikeCount();
	if (Monster->GetMissCount() > MissesSeen)
	{
		PlayAt(ERecording::Bolt, DoorPoint);
	}
	MissesSeen = Monster->GetMissCount();
	if (Monster->GetGreatCount() > GreatsSeen)
	{
		PlayAt(ERecording::Latch, DoorPoint);
	}
	GreatsSeen = Monster->GetGreatCount();
}

bool ACabinSound::IsDue(double& At, bool bActive, float MinSeconds, float MaxSeconds) const
{
	// Редкий звук — через случайные промежутки. Пока его быть не должно, отсчёт стоит; с началом — заново,
	// и первый раз раньше обычного.
	const double Now = GetWorld()->GetTimeSeconds();
	if (!bActive)
	{
		At = 0;
		return false;
	}
	if (At == 0)
	{
		At = Now + FirstRareShare * FMath::FRandRange(MinSeconds, MaxSeconds);
		return false;
	}
	if (Now < At)
	{
		return false;
	}
	At = Now + FMath::FRandRange(MinSeconds, MaxSeconds);
	return true;
}

void ACabinSound::PlayChime()
{
	// Шаг обучения отмечен звуком: следующий шаг на мониторе (через DoneSeconds) второй раз не звенит.
	NoticeAt = GetWorld()->GetRealTimeSeconds();
	Synth->PlayChime();
#if !UE_BUILD_SHIPPING
	LogSound(TEXT("chime"));
#endif
}

void ACabinSound::PlayClick(const AActor* Pressed)
{
	if (Pressed && Pressed->IsA<ADoorKnocker>())
	{
		PlayAt(ERecording::Knock, Pressed->GetActorLocation());
		return;
	}
	if (Pressed)
	{
		Synth->SetPlace(ERecording::Switch, Pressed->GetActorLocation());  // щёлкает прибор под рукой
	}
	Synth->PlayClick();
#if !UE_BUILD_SHIPPING
	LogSound(TEXT("click"));
#endif
}

void ACabinSound::OnRepairSpark()
{
	// Искра в щитке: ошибка в починке или рубильник замкнул цепь. Звучит у открытого щитка — там, где чинят.
	const ARepairHatch* Open = nullptr;
	for (const ARepairHatch* Hatch : Hatches)
	{
		Open = !Open || Hatch->GetDoorShare() > Open->GetDoorShare() ? Hatch : Open;
	}
	if (Open)
	{
		Synth->SetPlace(ERecording::Spotlight, Open->GetActorLocation());
	}
	Synth->PlaySpark();
#if !UE_BUILD_SHIPPING
	LogSound(TEXT("repair spark"));
#endif
}

void ACabinSound::OnReceptionBroken()
{
	Synth->PlayCrackle();
#if !UE_BUILD_SHIPPING
	LogSound(TEXT("crackle: reception broken"));
#endif
}

#if !UE_BUILD_SHIPPING
void ACabinSound::LogSound(const FString& What)
{
	UE_LOG(LogUnmoored, Display, TEXT("Sound: %s"), *What);
}
#endif
