#include "Game/UnmooredPlayerController.h"

#include "Bridge/ApproachSpot.h"
#include "Bridge/BridgePawn.h"
#include "Bridge/BridgeRoom.h"
#include "Bridge/PortholeGlimpse.h"
#include "Camera/PlayerCameraManager.h"
#include "ConvexVolume.h"
#include "Cutscene/CutsceneSystem.h"
#include "Data/GameData.h"
#include "Game/ProgressSave.h"
#include "Game/Voyage.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "EngineUtils.h"
#include "Instruments/ChargeGauge.h"
#include "Instruments/ChoiceTarget.h"
#include "Instruments/HelmControls.h"
#include "Instruments/IgnitionKey.h"
#include "Instruments/InventoryBox.h"
#include "Instruments/PanelInstrument.h"
#include "Instruments/PowerSwitch.h"
#include "Instruments/RadioKnob.h"
#include "Instruments/RepairPanel.h"
#include "Instruments/TaskMonitor.h"
#include "Instruments/UpgradeInstruments.h"
#include "Instruments/WatchGauges.h"
#include "Instruments/WinchControls.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Menu/MenuVoyage.h"
#include "Menu/PauseDevice.h"
#include "Misc/App.h"
#include "Monster/MonsterSystem.h"
#include "Note/NoteSystem.h"
#include "Power/PowerSystem.h"
#include "Radio/RadioSystem.h"
#include "Repair/RepairSystem.h"
#include "SceneView.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Ship/ShipState.h"
#include "Sound/CabinSound.h"
#include "UI/ChoiceWords.h"
#include "UI/EdgeGlow.h"
#include "UI/ExitStrip.h"
#include "UI/GuideArrow.h"
#include "UI/InterfaceStyle.h"
#include "UI/MainMenu.h"
#include "UI/Painter.h"
#include "UI/PixelCursor.h"
#include "UI/SkillCheck.h"
#include "UI/StillSigns.h"
#include "UI/Subtitle.h"
#include "UI/TipLabel.h"
#include "UI/TutorLine.h"
#include "Unmoored.h"
#include "UI/WatchCard.h"
#include "UI/WatchSummary.h"
#include "Upgrades/UpgradeSystem.h"
#include "Watch/WatchDirector.h"

namespace
{
	// Картинка проявляется из темноты: за это время движок успевает подготовить материалы приборов,
	// и игрок не видит, как детали появляются по одной.
	const float FadeInSeconds = 1.f;

	// Экран итога рисуется поверх остального интерфейса и забирает его нажатия.
	const int32 SummaryZOrder = 10;

	// Полоса у каждого края кадра, в долях его ширины или высоты: курсор в ней поворачивает взгляд.
	// Узкая, чтобы приборы у краёв панели не попадали в неё.
	const float EdgeShare = 0.06f;

	// Насколько курсор зашёл в полосу у края: -1 у самого левого (верхнего) края, 1 у правого (нижнего), 0 — вне полос.
	// Position — положение курсора в долях кадра. Скорость растёт от нуля, поэтому взгляд трогается без рывка.
	float GetEdgePush(float Position)
	{
		return FMath::Clamp((Position - (1 - EdgeShare)) / EdgeShare, 0.f, 1.f) - FMath::Clamp((EdgeShare - Position) / EdgeShare, 0.f, 1.f);
	}

	// «В меню» на концовке и выход из паузы в главное меню открывают эту карту заново: мир создаётся с нуля, и вместе
	// с ним — чистые состояние и системы. Параметры говорят новому миру, с чего начать: Continue — сразу продолжить
	// рейс (язык сменили посреди рейса, карта открылась заново на границе вахт), Settings — главное меню сразу с окном
	// настроек (язык сменили в них).
	const FName RestartMap(TEXT("/Game/Maps/Bridge"));
	const TCHAR* ContinueOption = TEXT("Continue");
	const TCHAR* SettingsOption = TEXT("Settings");

	// Главное меню проявляется из темноты за столько секунд — медленнее, чем игра: взгляд успевает найти судно.
	const float MenuRevealSeconds = 2.4f;
	// Название и кнопки меню гаснут быстрее, чем кадр уходит в чёрное (доля LeaveSeconds из menu.json).
	const float MenuLeaveShare = 0.6f;
	// Ключ -MenuAt: рейс главного меню проматывается такими шагами.
	const float MenuSkipStep = 0.05f;

	// Толчок в сцене — дрожь с такой частотой (размах задаёт сцена); качка — крен и кивок с такими периодами,
	// кивок слабее крена.
	const float ShakeHertz = 9.f;
	const float SwayRollSeconds = 6.5f;
	const float SwayPitchSeconds = 4.3f;
	const float SwayPitchShare = 0.4f;

	// Подпись вещи, которую рассматривают, — справа от неё (угол подписи, в долях кадра).
	const FVector2f HeldTipAnchor(0.58f, 0.36f);

	// Свечение края со стороны угрозы проявляется и гаснет за столько секунд: без вспышек (12+).
	const float ThreatFadeSeconds = 0.6f;

	// Совет «в наушниках и в темноте» — один раз за запуск игры: концовка, выход из рейса и смена языка открывают
	// карту снова, и там сразу меню.
	bool bAdviceShown = false;

	// Пробуждение пропускается щелчком не раньше, чем через столько настоящих секунд: двойной щелчок по «Новая игра» не в счёт.
	const double SkipGuardSeconds = 0.6;
}

bool UCabinShake::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	Super::ModifyCamera(DeltaTime, InOutPOV);
	const UCutsceneSystem* Cutscene = CameraOwner ? CameraOwner->GetWorld()->GetSubsystem<UCutsceneSystem>() : nullptr;
	if (!Cutscene)
	{
		return false;
	}
	Time += DeltaTime;
	const float Shake = Cutscene->GetShake();
	const float Sway = Cutscene->GetSway();
	const float Beat = Time * ShakeHertz;
	InOutPOV.Rotation += FRotator(
		Shake * FMath::PerlinNoise1D(Beat) + Sway * SwayPitchShare * FMath::Sin(2.f * PI * Time / SwayPitchSeconds),
		Shake * FMath::PerlinNoise1D(Beat + 17.3f),
		Shake * 0.5f * FMath::PerlinNoise1D(Beat + 41.7f) + Sway * FMath::Sin(2.f * PI * Time / SwayRollSeconds));
	return false;
}

AUnmooredPlayerController::AUnmooredPlayerController()
{
	bShowMouseCursor = true;
}

void AUnmooredPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// Окно не запирает курсор и не прячет его, пока кнопка мыши зажата.
	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	SetInputMode(InputMode);

	PlayerCameraManager->StartCameraFade(1.f, 0.f, FadeInSeconds, FLinearColor::Black);
	PlayerCameraManager->AddNewCameraModifier(UCabinShake::StaticClass());

	GetWorld()->GetSubsystem<UWatchDirector>()->OnWatchFinished.AddUObject(this, &AUnmooredPlayerController::ShowSummary);
	GetWorld()->GetSubsystem<UCutsceneSystem>()->OnFinished.AddUObject(this, &AUnmooredPlayerController::OnSceneFinished);
	Subtitle = SNew(SSubtitle);
	GEngine->GameViewport->AddViewportWidgetContent(Subtitle.ToSharedRef(), SummaryZOrder - 1);
	Arrow = SNew(SGuideArrow);
	GEngine->GameViewport->AddViewportWidgetContent(Arrow.ToSharedRef(), SummaryZOrder - 2);
	Card = SNew(SWatchCard);
	GEngine->GameViewport->AddViewportWidgetContent(Card.ToSharedRef(), SummaryZOrder - 3);
	Tips = SNew(STipLabel);
	GEngine->GameViewport->AddViewportWidgetContent(Tips.ToSharedRef(), SummaryZOrder - 4);
	Still = SNew(SStillSigns);
	GEngine->GameViewport->AddViewportWidgetContent(Still.ToSharedRef(), SummaryZOrder - 5);
	Choice = SNew(SChoiceWords);
	GEngine->GameViewport->AddViewportWidgetContent(Choice.ToSharedRef(), SummaryZOrder - 6);
	Exit = SNew(SExitStrip);
	GEngine->GameViewport->AddViewportWidgetContent(Exit.ToSharedRef(), SummaryZOrder - 7);
	TutorLine = SNew(STutorLine);
	GEngine->GameViewport->AddViewportWidgetContent(TutorLine.ToSharedRef(), SummaryZOrder - 8);
	Glow = SNew(SEdgeGlow);
	GEngine->GameViewport->AddViewportWidgetContent(Glow.ToSharedRef(), SummaryZOrder - 9);
	Lids = SNew(SEyelids);
	GEngine->GameViewport->AddViewportWidgetContent(Lids.ToSharedRef(), SummaryZOrder - 10);
	Ring = SNew(SSkillCheck);
	GEngine->GameViewport->AddViewportWidgetContent(Ring.ToSharedRef(), SummaryZOrder - 11);
	LastActionTime = GetWorld()->GetRealTimeSeconds();
	Sound = Cast<ACabinSound>(UGameplayStatics::GetActorOfClass(this, ACabinSound::StaticClass()));  // режим игры создал его раньше
	Room = Cast<ABridgeRoom>(UGameplayStatics::GetActorOfClass(this, ABridgeRoom::StaticClass()));

	// Меню: главное — название, кнопки и окна поверх вида на судно, паузы — прибор с ЖК (его создал режим игры).
	// Оба ведёт один автомат; виджет главного меню рисует и калибровку яркости — она открывается и поверх паузы.
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	Device = Cast<APauseDevice>(UGameplayStatics::GetActorOfClass(this, APauseDevice::StaticClass()));
	if (Device)
	{
		Device->Setup(&Flow, FOnDeviceCommand::CreateUObject(this, &AUnmooredPlayerController::OnMenuCommand),
			FSimpleDelegate::CreateUObject(this, &AUnmooredPlayerController::OnMenuChanged),
			FSimpleDelegate::CreateUObject(this, &AUnmooredPlayerController::OnPauseClosed));
	}
	MenuWidget = SNew(SMainMenu)
		.Flow(&Flow)
		.Texts(&Data->GetMenu())
		.OnCommand(FOnMenuCommand::CreateUObject(this, &AUnmooredPlayerController::OnMenuCommand))
		.OnChanged(FSimpleDelegate::CreateUObject(this, &AUnmooredPlayerController::OnMenuChanged))
		.OnSound(FOnMenuSound::CreateUObject(this, &AUnmooredPlayerController::OnMenuSound));
	MenuWidget->SetVisibility(EVisibility::Collapsed);
	GEngine->GameViewport->AddViewportWidgetContent(MenuWidget.ToSharedRef(), SummaryZOrder + 1);
	ReadSaved();

	// Игра начинается с главного меню — вида на это же судно снаружи; вахта не идёт, пока не начат рейс.
	// Карта открыта заново посреди рейса (сменился язык) — рейс продолжается сразу, без меню.
	const FString& Options = GetWorld()->GetAuthGameMode()->OptionsString;
	bool bSkipMenu = false;
	bool bOpeningKey = false;
#if !UE_BUILD_SHIPPING
	bSkipMenu = FParse::Param(FCommandLine::Get(), TEXT("SkipMenu"));    // ключи для кадров проверки: сразу первая вахта
	bOpeningKey = FParse::Param(FCommandLine::Get(), TEXT("Opening"));  // или сразу пробуждение, как после «Новая игра»
	float PauseAfter = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("PauseAt="), PauseAfter))
	{
		PauseKeyAt = GetWorld()->GetRealTimeSeconds() + PauseAfter;       // -PauseAt=<секунды>: меню паузы откроется само
	}
#endif
	if (bSkipMenu)
	{
		GetWorld()->GetSubsystem<UWatchDirector>()->StartWatch(0);  // без данных он ничего не начнёт
	}
	else if (Data->IsLoaded())
	{
		if (bOpeningKey)
		{
			PlayOpening();
		}
		else if (UGameplayStatics::HasOption(Options, ContinueOption) && Flow.bVoyage)
		{
			ContinueVoyage();
		}
		else
		{
			ShowMenu(!UGameplayStatics::HasOption(Options, SettingsOption));
		}
	}
}

void AUnmooredPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Экран живёт в окне игры, а не в мире: вместе с миром он сам не исчезнет.
	if (ScreenWidget.IsValid() && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(ScreenWidget.ToSharedRef());
	}
	ScreenWidget.Reset();
	for (const TSharedPtr<SWidget>& Menu : { TSharedPtr<SWidget>(MenuWidget), AdviceWidget })
	{
		if (Menu.IsValid() && GEngine->GameViewport)
		{
			GEngine->GameViewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
		}
	}
	MenuWidget.Reset();
	AdviceWidget.Reset();
	if (Subtitle.IsValid() && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Subtitle.ToSharedRef());
	}
	Subtitle.Reset();
	if (Arrow.IsValid() && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Arrow.ToSharedRef());
	}
	Arrow.Reset();
	if (Card.IsValid() && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Card.ToSharedRef());
	}
	Card.Reset();
	if (Tips.IsValid() && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Tips.ToSharedRef());
	}
	Tips.Reset();
	if (Still.IsValid() && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Still.ToSharedRef());
	}
	Still.Reset();
	if (Choice.IsValid() && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Choice.ToSharedRef());
	}
	Choice.Reset();
	if (Exit.IsValid() && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Exit.ToSharedRef());
	}
	Exit.Reset();
	if (TutorLine.IsValid() && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(TutorLine.ToSharedRef());
	}
	TutorLine.Reset();
	if (Glow.IsValid() && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Glow.ToSharedRef());
	}
	Glow.Reset();
	if (Lids.IsValid() && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Lids.ToSharedRef());
	}
	Lids.Reset();
	if (Ring.IsValid() && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Ring.ToSharedRef());
	}
	Ring.Reset();
	ResetPixelCursors();  // системные курсоры возвращаются: окно (редактор) может жить дальше
	Super::EndPlay(EndPlayReason);
}

double AUnmooredPlayerController::GetIdleSeconds() const
{
	return GetWorld()->GetRealTimeSeconds() - LastActionTime;
}



void AUnmooredPlayerController::HideScreen()
{
	if (ScreenWidget.IsValid())
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(ScreenWidget.ToSharedRef());
		ScreenWidget.Reset();
	}
	Screen = EScreen::None;
}



void AUnmooredPlayerController::ReadSaved()
{
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	const UProgressSave* Progress = GetGameInstance()->GetSubsystem<UProgressSave>();
	Flow.Settings = Progress->GetSettings();
	Flow.Devices = &Progress->GetOutputDevices();
	Flow.Language = Progress->GetLanguage();
	Flow.ActiveLanguage = Data->GetLanguage();
	Flow.bTutorial = Progress->IsTutorial();
	Flow.bVoyage = Progress->HasVoyage() && Data->GetWatches().IsValidIndex(Progress->GetVoyage().WatchIndex);
	Flow.VoyageTitle = Flow.bVoyage ? Data->GetWatches()[Progress->GetVoyage().WatchIndex].Title : FString();
	Flow.bSettingsChanged = Flow.bLanguageChanged = Flow.bTutorialChanged = false;
}

void AUnmooredPlayerController::ShowMenu(bool bFirst)
{
	// Главное меню — вид на буксир снаружи: он идёт по карте на этапе, до которого дошёл игрок (UMenuVoyage, AMenuStage);
	// поверх — название, кнопки и окна (SMainMenu). При первом запуске сначала калибровка яркости, раз за запуск —
	// совет про наушники. Язык сменили в настройках (bFirst — нет) — меню открывается сразу с окном настроек.
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	const UProgressSave* Progress = GetGameInstance()->GetSubsystem<UProgressSave>();
	const FMenuData& Texts = Data->GetMenu();
	HideScreen();
	ReadSaved();
	int32 Stage = UMenuVoyage::ChooseStage(Texts, Flow.bVoyage, Progress->GetVoyage().WatchIndex, Progress->GetLastEnding());
	int32 Seed = FMath::Rand();
	float SkipSeconds = 0;
	FString First;
#if !UE_BUILD_SHIPPING
	// Ключи кадров проверки (Debug/DebugKeys.h): этап меню, какие вещи встретятся, сколько секунд рейса уже прошло,
	// какое окно открыто.
	FString StageId;
	if (FParse::Value(FCommandLine::Get(), TEXT("MenuStage="), StageId))
	{
		const int32 Found = Texts.Stages.IndexOfByPredicate([&StageId](const FMenuStageData& Each) { return Each.Id == StageId; });
		Stage = Found != INDEX_NONE ? Found : Stage;
	}
	FParse::Value(FCommandLine::Get(), TEXT("MenuSeed="), Seed);
	FParse::Value(FCommandLine::Get(), TEXT("MenuAt="), SkipSeconds);
	FParse::Value(FCommandLine::Get(), TEXT("Menu="), First);
#endif
	UMenuVoyage* Voyage = GetWorld()->GetSubsystem<UMenuVoyage>();
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("MenuCreature")))
	{
		Voyage->ForceCreature();
	}
#endif
	Voyage->Show(Stage, Seed);
	for (float Done = 0; Done < SkipSeconds; Done += MenuSkipStep)
	{
		Voyage->Advance(MenuSkipStep);
	}
	GetWorld()->GetSubsystem<UCutsceneSystem>()->HoldDaylight(Texts.Stages[Stage].Daylight);

	Screen = EScreen::Menu;
	Leaving = EMenuCommand::None;
	const bool bKey = !First.IsEmpty();
	Flow.OpenMain((bFirst && !bKey && !Flow.Settings.bCalibrated) || First == TEXT("Calibrate"), (bFirst && !bKey && !bAdviceShown) || First == TEXT("Advice"));
	if (!bFirst || First == TEXT("Settings"))
	{
		Flow.Press(EMenuItem::Settings);
	}
	else if (First == TEXT("ConfirmNew"))
	{
		Flow.bVoyage = true;
		Flow.Press(EMenuItem::NewGame);
	}
	else if (First == TEXT("ConfirmQuit"))
	{
		Flow.Press(EMenuItem::Quit);
	}
	MenuWidget->Show(Texts.Stages[Stage].Legend);
	ShownMenuScreen = EMenuScreen::Closed;
	ShowFlow();
}

void AUnmooredPlayerController::ShowFlow()
{
	// Какое окно меню открыто, решает автомат; здесь виджеты приводятся к нему. Зовётся каждый кадр (и под паузой).
	if (!MenuWidget.IsValid() || (Screen != EScreen::Menu && Screen != EScreen::Pause))
	{
		return;
	}
	// Совет перед меню — свой чёрный экран: щелчок в любом месте — дальше.
	const bool bAdvice = Flow.Screen == EMenuScreen::Advice;
	if (bAdvice && !AdviceWidget.IsValid())
	{
		bAdviceShown = true;
		const FLabelData& Labels = GetGameInstance()->GetSubsystem<UGameData>()->GetLabels();
		AdviceWidget = SNew(SAdviceScreen)
			.Text(Labels.AdviceText)
			.Hint(Labels.AdviceHint)
			.OnClick(FSimpleDelegate::CreateWeakLambda(this, [this]()
			{
				Flow.Press(EMenuItem::Done);
				OnMenuSound(EMenuSound::Press);
			}));
		GEngine->GameViewport->AddViewportWidgetContent(AdviceWidget.ToSharedRef(), SummaryZOrder + 2);
	}
	else if (!bAdvice && AdviceWidget.IsValid())
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(AdviceWidget.ToSharedRef());
		AdviceWidget.Reset();
	}
	// Пока вид на судно закрыт чёрным экраном, рейс меню стоит: первый приход монстра считается от открытия меню.
	GetWorld()->GetSubsystem<UMenuVoyage>()->SetCovered(bAdvice || Flow.Screen == EMenuScreen::Calibrate);
	// Окна главного меню рисует SMainMenu; под паузой — только калибровку яркости: остальное там — на ЖК прибора.
	// Пока меню уходит в затемнение, оно гаснет и щелчков не ловит.
	const bool bSheet = Flow.Screen == EMenuScreen::Calibrate || (!Flow.bPause && Flow.Screen != EMenuScreen::Closed && !bAdvice);
	MenuWidget->SetVisibility(Leaving != EMenuCommand::None ? EVisibility::HitTestInvisible : (bSheet ? EVisibility::Visible : EVisibility::Collapsed));
	if (Flow.Screen != ShownMenuScreen)
	{
		// Главное меню открылось после чёрного кадра (запуск, совет, первая калибровка): вид на судно проявляется
		// из темноты, название и кнопки проступают следом.
		const bool bFromBlack = ShownMenuScreen == EMenuScreen::Closed || ShownMenuScreen == EMenuScreen::Advice || ShownMenuScreen == EMenuScreen::Calibrate;
		if (Flow.Screen == EMenuScreen::Main && !Flow.bPause && bFromBlack && Leaving == EMenuCommand::None)
		{
			PlayerCameraManager->StartCameraFade(1.f, 0.f, MenuRevealSeconds, FLinearColor::Black);
			MenuWidget->AppearSlowly();
		}
		ShownMenuScreen = Flow.Screen;
	}
}

void AUnmooredPlayerController::OnMenuSound(EMenuSound Which)
{
	if (Sound)
	{
		Sound->PlayUi(Which == EMenuSound::Hover ? EUiSound::Hover : (Which == EMenuSound::Press ? EUiSound::Press : (Which == EMenuSound::Back ? EUiSound::Back : EUiSound::Slide)));
	}
	// Щелчок слышит и тот, кто сидит на борту в главном меню.
	if (Which == EMenuSound::Press || Which == EMenuSound::Back)
	{
		GetWorld()->GetSubsystem<UMenuVoyage>()->HearClick();
	}
}

void AUnmooredPlayerController::OnMenuCommand(EMenuCommand Command)
{
	LastActionTime = GetWorld()->GetRealTimeSeconds();
	switch (Command)
	{
	case EMenuCommand::NewGame:
	case EMenuCommand::Continue:
		// Без экрана загрузки: меню уходит в затемнение, из него выходит игра (StartFromMenu — когда кадр почернел).
		Leaving = Command;
		LeavingAt = GetWorld()->GetRealTimeSeconds();
		PlayerCameraManager->StartCameraFade(0.f, 1.f, GetGameInstance()->GetSubsystem<UGameData>()->GetMenu().LeaveSeconds, FLinearColor::Black, false, true);
		MenuWidget->Leave(GetGameInstance()->GetSubsystem<UGameData>()->GetMenu().LeaveSeconds * MenuLeaveShare);
		ShowFlow();
		break;

	case EMenuCommand::QuitGame:
		QuitGame();
		break;

	case EMenuCommand::LeaveToMenu:
		// Из паузы — в главное меню: рейс записан на начало вахты, с неё его и продолжат. Карта открывается заново;
		// язык, выбранный в паузе, включается тут же.
		if (Device)
		{
			Device->Hide();
		}
		GetGameInstance()->GetSubsystem<UProgressSave>()->ApplyLanguage();
		UGameplayStatics::OpenLevel(this, RestartMap, true);
		break;

	default:
		break;
	}
}

void AUnmooredPlayerController::OnMenuChanged()
{
	// Настройки пишутся на диск и включаются сразу. Под паузой мир стоит, поэтому звук и кадр ставятся отсюда.
	UProgressSave* Progress = GetGameInstance()->GetSubsystem<UProgressSave>();
	if (Flow.bSettingsChanged)
	{
		Flow.bSettingsChanged = false;
		Progress->SetSettings(Flow.Settings);
		GetWorld()->GetSubsystem<UWatchDirector>()->SetDifficulty(Flow.Settings.Difficulty);
		if (Sound)
		{
			Sound->SetVolumes(Flow.Settings.Master, Flow.Settings.Music, Flow.Settings.Effects);
		}
		if (ABridgePawn* View = Cast<ABridgePawn>(GetPawn()))
		{
			View->ApplySettings();
		}
	}
	if (Flow.bTutorialChanged)
	{
		Flow.bTutorialChanged = false;
		if (Progress->IsTutorial() != Flow.bTutorial)
		{
			Progress->ToggleTutorial();
		}
	}
	if (Flow.bLanguageChanged)
	{
		Flow.bLanguageChanged = false;
		if (Flow.bPause)
		{
			// Посреди вахты тексты уже разошлись по приборам, системам и судовому журналу: язык запоминается
			// и включится на границе вахт (ReopenInNewLanguage) — прогресс не теряется.
			Progress->SetLanguage(Flow.Language, false);
		}
		else
		{
			// В главном меню рейс ещё не начат: данные перечитываются, карта открывается заново — меню с окном настроек.
			Progress->SetLanguage(Flow.Language, true);
			UGameplayStatics::OpenLevel(this, RestartMap, true, SettingsOption);
			return;
		}
	}
	ShowFlow();
}

void AUnmooredPlayerController::StartFromMenu(EMenuCommand Command)
{
	// Кадр чёрный: меню убрано, камера вернулась в рубку, начинается игра и выходит из темноты.
	UProgressSave* Progress = GetGameInstance()->GetSubsystem<UProgressSave>();
	Leaving = EMenuCommand::None;
	GetWorld()->GetSubsystem<UMenuVoyage>()->Hide();
	GetWorld()->GetSubsystem<UCutsceneSystem>()->ReleaseDaylight();
	MenuWidget->SetVisibility(EVisibility::Collapsed);
	Screen = EScreen::None;
	if (ABridgePawn* View = Cast<ABridgePawn>(GetPawn()))
	{
		View->EndOutsideView();  // сцена меню вернула бы камеру сама, но кадром позже
	}
	if (Command == EMenuCommand::Continue && Progress->HasVoyage())
	{
		ContinueVoyage();
	}
	else
	{
		Progress->ClearVoyage();  // новая игра: прежний рейс стёрт (об этом меню спросило)
		Learned.Reset();
		PlayOpening();
	}
	PlayerCameraManager->StartCameraFade(1.f, 0.f, FadeInSeconds, FLinearColor::Black);
}

void AUnmooredPlayerController::ContinueVoyage()
{
	// «Продолжить»: всё, что пережило вахты, — в состояние и системы; вахта рейса начинается с начала, лицом
	// к большому монитору, как после сцены. Тексты находок и журнала берутся из данных — на языке игры.
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	const FVoyageSave& Saved = GetGameInstance()->GetSubsystem<UProgressSave>()->GetVoyage();
	FVoyageCrew Crew;
	Crew.Ship = GetWorld()->GetSubsystem<UShipState>();
	Crew.Radio = GetWorld()->GetSubsystem<URadioSystem>();
	Crew.Director = GetWorld()->GetSubsystem<UWatchDirector>();
	Crew.Repair = GetWorld()->GetSubsystem<URepairSystem>();
	Crew.Note = GetWorld()->GetSubsystem<UNoteSystem>();
	Crew.Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	ApplyVoyageSave(Saved, Crew, Data->GetWatches(), Learned);
	if (ABridgePawn* View = Cast<ABridgePawn>(GetPawn()))
	{
		View->FaceStation(EStation::Radio);
	}
	LastActionTime = GetWorld()->GetRealTimeSeconds();
	Crew.Director->StartWatch(Saved.WatchIndex);
}

void AUnmooredPlayerController::SaveVoyage(int32 WatchIndex)
{
	FVoyageCrew Crew;
	Crew.Ship = GetWorld()->GetSubsystem<UShipState>();
	Crew.Radio = GetWorld()->GetSubsystem<URadioSystem>();
	Crew.Director = GetWorld()->GetSubsystem<UWatchDirector>();
	Crew.Repair = GetWorld()->GetSubsystem<URepairSystem>();
	Crew.Note = GetWorld()->GetSubsystem<UNoteSystem>();
	Crew.Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	GetGameInstance()->GetSubsystem<UProgressSave>()->SetVoyage(
		MakeVoyageSave(Crew, GetGameInstance()->GetSubsystem<UGameData>()->GetWatches(), WatchIndex, Learned));
}

bool AUnmooredPlayerController::ReopenInNewLanguage(int32 WatchIndex, bool bSaveNow)
{
	UProgressSave* Progress = GetGameInstance()->GetSubsystem<UProgressSave>();
	if (!Progress->IsLanguagePending())
	{
		return false;
	}
	if (bSaveNow)
	{
		SaveVoyage(WatchIndex);
	}
	// Ключи кадров проверки рейс не пишут: продолжать было бы нечего — язык подождёт до главного меню.
	if (!Progress->HasVoyage() || Progress->GetVoyage().WatchIndex != WatchIndex)
	{
		return false;
	}
	Progress->ApplyLanguage();
	UGameplayStatics::OpenLevel(this, RestartMap, true, ContinueOption);
	return true;
}

void AUnmooredPlayerController::HideOverlays(bool bHide)
{
	// Прибор паузы — в самом кадре, а надписи рисуются поверх кадра и закрыли бы его: под паузой их нет.
	const TSharedPtr<SWidget> Overlays[] = { Subtitle, Arrow, Card, Tips, Still, Choice, Exit, TutorLine, Glow, Lids, Ring };
	if (bHide)
	{
		OverlaySeen.Reset();
		for (const TSharedPtr<SWidget>& Overlay : Overlays)
		{
			OverlaySeen.Add(Overlay.IsValid() ? Overlay->GetVisibility() : EVisibility::Collapsed);
			if (Overlay.IsValid())
			{
				Overlay->SetVisibility(EVisibility::Collapsed);
			}
		}
		return;
	}
	for (int32 Index = 0; Index < OverlaySeen.Num(); ++Index)
	{
		if (Overlays[Index].IsValid())
		{
			Overlays[Index]->SetVisibility(OverlaySeen[Index]);
		}
	}
	OverlaySeen.Reset();
}

void AUnmooredPlayerController::OpenPause()
{
	// Мир замирает сразу; из-под кадра поднимается прибор с ЖК (APauseDevice), дальше всё ведёт он. Надписи поверх
	// кадра и обводка приборов убраны. Затемнение камеры и веки сцены закрыли бы и прибор — под паузой мир закрывает
	// завеса в самом кадре (ABridgePawn::ShowPause), а прибор остаётся виден.
	const UCutsceneSystem* Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	ReadSaved();
	Flow.OpenPause();
	Screen = EScreen::Pause;
	ShownMenuScreen = EMenuScreen::Pause;
	SetPause(true);
	HideOverlays(true);
	if (ABridgePawn* View = Cast<ABridgePawn>(GetPawn()))
	{
		View->SetHighlightColors(FLinearColor::Black, FLinearColor::Black, FLinearColor::Black);
	}
	PausedFade = PlayerCameraManager->FadeAmount;
	PausedFadeColor = PlayerCameraManager->FadeColor;
	const float LidsClosed = 1.f - Cutscene->GetLidsShare();
	FLinearColor Veil = PausedFade >= LidsClosed ? PausedFadeColor : FLinearColor::Black;
	Veil.A = FMath::Clamp(FMath::Max(PausedFade, LidsClosed), 0.f, 1.f);
	PlayerCameraManager->SetManualCameraFade(0.f, PausedFadeColor, false);
	const bool bWatch = GetWorld()->GetSubsystem<UShipState>()->GetWatchStarts() > 0;
	Device->Open(bWatch ? GetWorld()->GetSubsystem<UWatchDirector>()->GetWatch().Title : FString(), Veil);
}

void AUnmooredPlayerController::OnPauseClosed()
{
	// Прибор опустился: мир оживает, надписи возвращаются. Затемнение сцены поставит заново PlayerTick; затемнение,
	// с которым кадр выходил из темноты, доходит до конца.
	const UCutsceneSystem* Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	Flow.Screen = EMenuScreen::Closed;
	Screen = EScreen::None;
	HideOverlays(false);
	if (Cutscene->GetFadeShare() > 0)
	{
		ShownFade = -1;
	}
	else if (PausedFade > 0)
	{
		PlayerCameraManager->StartCameraFade(PausedFade, 0.f, PausedFade * FadeInSeconds, PausedFadeColor);
	}
	LastActionTime = GetWorld()->GetRealTimeSeconds();
	SetPause(false);
}





void AUnmooredPlayerController::TogglePause()
{
	// Esc. В игре — меню паузы: только поверх идущей игры (у провала и концовки свои кнопки). Под паузой и в окнах
	// главного меню Esc — «назад»; на самой странице паузы — снять её.
	if (Screen == EScreen::Menu || Screen == EScreen::Pause)
	{
		if (Leaving != EMenuCommand::None || (Screen == EScreen::Pause && (!Device || Device->IsClosing())))
		{
			return;
		}
		const EMenuScreen Was = Flow.Screen;
		const EMenuCommand Command = Flow.Back();
		if (Flow.Screen != Was)
		{
			OnMenuSound(EMenuSound::Back);
		}
		OnMenuChanged();
		if (Command == EMenuCommand::Resume)
		{
			Device->Close();
		}
		return;
	}
	if (Screen == EScreen::None && Device && GetGameInstance()->GetSubsystem<UGameData>()->IsLoaded())
	{
		OpenPause();
	}
}

void AUnmooredPlayerController::ShowSummary()
{
	// Выполненная вахта: итог — на большом мониторе, полноэкранного сообщения нет. Провал — экран смерти или сна, та же вахта заново.
	// Ночь кончилась временем, а квота не выполнена: сначала сцена (SceneTimeUp) — гаснет свет, и он оказывается рядом;
	// экран гибели — когда она кончится (OnSceneFinished).
	const UWatchDirector* Director = GetWorld()->GetSubsystem<UWatchDirector>();
	if (Director->GetEndReason() == EWatchEnd::Failed)
	{
		// Засов не выдержал — своя сцена (SceneDoorFail): дверь открывается, свет гаснет.
		const UShipState* Ship = GetWorld()->GetSubsystem<UShipState>();
		const bool bTimeUp = Director->IsNight() && !Director->IsWhaleCaught() && !Ship->IsCaught();
		const bool bDoor = Ship->GetCatch() == ECatch::Door;
		const FString& Scene = bDoor ? Director->GetWatch().SceneDoorFail : Director->GetWatch().SceneTimeUp;
		const ABridgePawn* Eyes = Cast<ABridgePawn>(GetPawn());
		if ((bTimeUp || bDoor) && GetWorld()->GetSubsystem<UCutsceneSystem>()->Play(Scene, Eyes ? Eyes->GetYaw() : 0.f, Eyes ? Eyes->GetPitch() : 0.f))
		{
			bTimeUpScene = true;
			if (ABridgePawn* View = Cast<ABridgePawn>(GetPawn()); View && View->GetApproach())
			{
				View->Return();  // камера была у предмета: сцена начнётся из середины кабины
			}
			return;
		}
		ShowFail();
		return;
	}
	bSummaryWaiting = true;

	// Пока итог ждёт «Дальше», вахта может кончиться событием без ответа (SceneDone): стук, голос в эфире.
	const ABridgePawn* Eyes = Cast<ABridgePawn>(GetPawn());
	GetWorld()->GetSubsystem<UCutsceneSystem>()->Play(Director->GetWatch().SceneDone, Eyes ? Eyes->GetYaw() : 0.f, Eyes ? Eyes->GetPitch() : 0.f);
}

void AUnmooredPlayerController::ContinueWatch()
{
	// Между вахтами — сцена (если она есть у вахты); следующая вахта начнётся, когда сцена кончится.
	// После последней ночи — финал у чёрной дыры.
	if (!bSummaryWaiting)
	{
		return;
	}
	LastActionTime = GetWorld()->GetRealTimeSeconds();
	bSummaryWaiting = false;
	if (ABridgePawn* View = Cast<ABridgePawn>(GetPawn()); View && View->GetApproach())
	{
		View->Return();  // камера была у монитора: сцена начнётся из середины кабины
	}
	// Событие конца вахты (SceneDone) доигрывает до конца — стук, голос в эфире: сумерки и сцены между вахтами начнёт
	// PlayerTick, когда оно кончится.
	const FString& Done = GetWorld()->GetSubsystem<UWatchDirector>()->GetWatch().SceneDone;
	bBetweenQueued = !Done.IsEmpty() && GetWorld()->GetSubsystem<UCutsceneSystem>()->GetSceneId() == Done;
	if (!bBetweenQueued)
	{
		PlaySceneAfter();
	}
}

void AUnmooredPlayerController::ShowFail(bool bDark)
{
	// Ночью — гибель (монстр нашёл, кракен догнал), днём — сон. Кнопка «Заново» — та же вахта с начала (PressScreenButton).
	const UWatchDirector* Director = GetWorld()->GetSubsystem<UWatchDirector>();
	const FLabelData& Labels = GetGameInstance()->GetSubsystem<UGameData>()->GetLabels();
	const bool bSleep = !Director->IsNight();
	const FString& WatchTitle = Director->GetWatch().Title;
	HideScreen();
	Card->Hide();
	Screen = EScreen::Summary;
	ScreenWidget = SNew(SFailScreen)
		.Sleep(bSleep)
		.Dark(bDark)
		.Tag(bSleep ? WatchTitle : WatchTitle + TEXT(" · ") + Labels.NoSignal)
		.Title(bSleep ? Labels.SleepTitle : Labels.DeathTitle)
		.Body(GetWatchEndText(*GetWorld()->GetSubsystem<UShipState>(), *Director, Labels))
		.ButtonText(Labels.Restart)
		.KeyText(Labels.KeyUse)
		.OnButton(FSimpleDelegate::CreateUObject(this, &AUnmooredPlayerController::PressScreenButton));
	GEngine->GameViewport->AddViewportWidgetContent(ScreenWidget.ToSharedRef(), SummaryZOrder);
}

void AUnmooredPlayerController::ShowEnding(const FString& EndingId)
{
	GetGameInstance()->GetSubsystem<UProgressSave>()->MarkEnding(EndingId);  // при следующем запуске появится записка
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	if (const FEndingData* Ending = Data->GetEndings().FindByPredicate([&EndingId](const FEndingData& Other) { return Other.Id == EndingId; }))
	{
		// Концовка — свой экран (SEndingScreen): «В меню» открывает карту заново (PressScreenButton) — главное меню после
		// концовки выглядит иначе, — «Выход» закрывает игру.
		HideScreen();
		Card->Hide();
		Screen = EScreen::Ending;
		ScreenWidget = SNew(SEndingScreen)
			.Id(EndingId)
			.Title(Ending->Title)
			.Body(Ending->Text)
			.ButtonText(Data->GetMenu().ToMenu)
			.QuitText(Data->GetLabels().Quit)
			.OnButton(FSimpleDelegate::CreateUObject(this, &AUnmooredPlayerController::PressScreenButton))
			.OnQuit(FSimpleDelegate::CreateUObject(this, &AUnmooredPlayerController::QuitGame));
		GEngine->GameViewport->AddViewportWidgetContent(ScreenWidget.ToSharedRef(), SummaryZOrder);
	}
}

void AUnmooredPlayerController::ChooseEnding(const FString& EndingId)
{
	LastActionTime = GetWorld()->GetRealTimeSeconds();
	GetWorld()->GetSubsystem<UCutsceneSystem>()->Stop();
	ShowEnding(EndingId);
}

void AUnmooredPlayerController::PlaySceneAfter()
{
	// Если собраны все необязательные послания, у вахты может быть другая сцена: в финале герой отвечает существу.
	const UWatchDirector* Director = GetWorld()->GetSubsystem<UWatchDirector>();
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	const TArray<FString>& Heard = GetWorld()->GetSubsystem<UShipState>()->GetHeardSignals();
	const bool bAllHeard = !Data->GetSignals().ContainsByPredicate([&Heard](const FSignalData& Signal) { return Signal.Optional && !Heard.Contains(Signal.Id); });
	const FWatchData& Watch = Director->GetWatch();
	FString SceneId = (bAllHeard && !Watch.SceneAfterAllHeard.IsEmpty()) ? Watch.SceneAfterAllHeard : Watch.SceneAfter;
	if (Director->IsLastWatch() && GetWorld()->GetSubsystem<UShipState>()->IsAwakening())
	{
		SceneId = Data->GetNote().AwakeningScene;  // записка выполнена: вместо чёрной дыры — палата
	}

	// Вокруг сцены вахты — сумерки (день уходит в ночь до неё) или рассвет (после сцены ночи).
	BetweenScenes = Data->GetScenesBetween(Director->GetWatchIndex(), SceneId);
	PlayBetweenScene();
}

void AUnmooredPlayerController::PlayBetweenScene()
{
	// Каждая следующая сцена начинается оттуда, куда смотрел игрок, и с того света, на котором кончилась прежняя.
	const ABridgePawn* Eyes = Cast<ABridgePawn>(GetPawn());
	while (!BetweenScenes.IsEmpty())
	{
		const FString SceneId = BetweenScenes[0];
		BetweenScenes.RemoveAt(0);
		if (GetWorld()->GetSubsystem<UCutsceneSystem>()->Play(SceneId, Eyes ? Eyes->GetYaw() : 0.f, Eyes ? Eyes->GetPitch() : 0.f))
		{
			return;
		}
	}
	OnSceneFinished();
}

void AUnmooredPlayerController::PlayOpening()
{
	// Нет сцены в данных — сразу первая вахта.
	const FString& Opening = GetGameInstance()->GetSubsystem<UGameData>()->GetOpening();
	const ABridgePawn* Eyes = Cast<ABridgePawn>(GetPawn());
	bOpening = !Opening.IsEmpty() && GetWorld()->GetSubsystem<UCutsceneSystem>()->Play(Opening, Eyes ? Eyes->GetYaw() : 0.f, Eyes ? Eyes->GetPitch() : 0.f);
	OpeningStartedAt = GetWorld()->GetRealTimeSeconds();
	if (!bOpening)
	{
		GetWorld()->GetSubsystem<UWatchDirector>()->StartWatch(0);
	}
}

bool AUnmooredPlayerController::CanSkipOpening() const
{
	const UProgressSave* Progress = GetGameInstance()->GetSubsystem<UProgressSave>();
	return bOpening && Progress->HasFinished() && !Progress->IsTutorial();
}

void AUnmooredPlayerController::SkipOpening()
{
	// Сцена обрывается без сообщения о конце: вахту начинаем сами, лицом к большому монитору, как после сцены.
	bOpening = false;
	GetWorld()->GetSubsystem<UCutsceneSystem>()->Stop();
	if (ABridgePawn* View = Cast<ABridgePawn>(GetPawn()))
	{
		View->FaceStation(EStation::Radio);
	}
	GetWorld()->GetSubsystem<UWatchDirector>()->StartWatch(0);
}

void AUnmooredPlayerController::PressScreenButton()
{
	LastActionTime = GetWorld()->GetRealTimeSeconds();
	UWatchDirector* Director = GetWorld()->GetSubsystem<UWatchDirector>();
	switch (Screen)
	{
	case EScreen::Summary:
		// «Заново» после провала: та же вахта с начала. Язык сменили в паузе — он включается сейчас: карта открывается
		// заново и продолжает рейс с начала этой вахты (он уже записан).
		HideScreen();
		if (!ReopenInNewLanguage(Director->GetWatchIndex(), false))
		{
			Director->RestartWatch();
		}
		break;

	case EScreen::Ending:
		HideScreen();
		UGameplayStatics::OpenLevel(this, RestartMap, true);
		break;

	case EScreen::Menu:
	case EScreen::Pause:
		break;  // у меню свои кнопки

	default:
		ContinueWatch();  // экрана нет: итог на мониторе (кадры проверки: -AutoNext)
		break;
	}
}

void AUnmooredPlayerController::OnSceneFinished()
{
	LastActionTime = GetWorld()->GetRealTimeSeconds();
	if (bTimeUpScene)
	{
		bTimeUpScene = false;
		ShowFail(true);  // сцена увела кадр в чёрное: экран гибели начинается с чёрного
		return;
	}
	UWatchDirector* Director = GetWorld()->GetSubsystem<UWatchDirector>();
	if (bOpening)
	{
		bOpening = false;  // проснулся: первая вахта, утреннее радио на большом мониторе (сцена кончилась лицом к нему)
		Director->StartWatch(0);
		return;
	}
	if (!BetweenScenes.IsEmpty())
	{
		PlayBetweenScene();  // после сумерек — сцена дня, после сцены ночи — рассвет
		return;
	}
	if (Director->IsLastWatch())
	{
		// Палата кончилась — «Пробуждение»; финал кончился, а игрок так и не шагнул за дверь, — он остался.
		ShowEnding(GetWorld()->GetSubsystem<UShipState>()->IsAwakening() ? TEXT("awakening") : TEXT("infinity"));
		return;
	}
	// Язык сменили в паузе: он включается на границе вахт — карта открывается заново и продолжает рейс со следующей.
	if (ReopenInNewLanguage(Director->GetWatchIndex() + 1, true))
	{
		return;
	}
	Director->StartNextWatch();
}



void AUnmooredPlayerController::QuitGame()
{
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}

bool AUnmooredPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	// Esc — меню паузы: мир замирает сразу. Единственная клавиша без двойника на мыши (решение пользователя).
	if (Params.Key == EKeys::Escape && Params.Event == IE_Pressed)
	{
		TogglePause();
		return true;
	}
	// Пробуждение при повторной игре с выключенным обучением пропускает щелчок.
	if (Params.Key == EKeys::LeftMouseButton && Params.Event == IE_Pressed && Screen == EScreen::None && CanSkipOpening()
		&& GetWorld()->GetRealTimeSeconds() - OpeningStartedAt >= SkipGuardSeconds)
	{
		LastActionTime = GetWorld()->GetRealTimeSeconds();
		SkipOpening();
		return true;
	}
	// Не дышать — правая кнопка мыши; пробел её дублирует. Кнопку и отпущенный прибор игра узнаёт всегда, и под меню
	// по Esc, и в сцене: иначе после них дыхание или прибор остались бы «зажатыми» (задача 14).
	if ((Params.Key == EKeys::RightMouseButton || Params.Key == EKeys::SpaceBar) && (Params.Event == IE_Pressed || Params.Event == IE_Released))
	{
		GetWorld()->GetSubsystem<UMonsterSystem>()->SetHoldingBreath(Params.Event == IE_Pressed);
	}
	if (Params.Key == EKeys::LeftMouseButton && Params.Event == IE_Released)
	{
		bTurning = false;
		if (Grabbed)
		{
			Grabbed->ShowPress(false);
			Grabbed->Released();
			Grabbed = nullptr;
		}
	}
	// Под паузой левая кнопка мыши — прибору паузы: его кнопки и строки на ЖК.
	if (Screen == EScreen::Pause && Params.Key == EKeys::LeftMouseButton && Device)
	{
		if (Params.Event == IE_Pressed)
		{
			Device->MouseDown();
		}
		else if (Params.Event == IE_Released)
		{
			Device->MouseUp();
		}
	}
	// Сцена между вахтами забрала управление: игрок только смотрит. Меню — тоже: под паузой всё стоит, а в главном
	// меню камера снаружи, и щелчок сквозь окно рубки не должен нажимать приборы.
	if (GetWorld()->GetSubsystem<UCutsceneSystem>()->IsBlocking() || Screen == EScreen::Pause || Screen == EScreen::Menu)
	{
		return Super::InputKey(Params);
	}
	// Скилл-чек у двери (задача 42): пока он рвёт дверь, левая кнопка мыши — упереться в засов, где бы ни был курсор;
	// такой щелчок не уходит прибору под курсором и не шумит.
	if (Params.Key == EKeys::LeftMouseButton && Params.Event == IE_Pressed && Screen == EScreen::None
		&& GetWorld()->GetSubsystem<UMonsterSystem>()->PressCheck())
	{
		LastActionTime = GetWorld()->GetRealTimeSeconds();
		return Super::InputKey(Params);
	}
	// Шаг назад из приближения — полоса выхода внизу кадра; клавиши S и «вниз» её дублируют. Щелчок мимо предмета
	// из приближения не выводит: выход всегда в одном месте.
	ABridgePawn* View = Cast<ABridgePawn>(GetPawn());
	UApproachSpot* Near = View ? View->GetApproach() : nullptr;
	if (Near && Params.Event == IE_Pressed && (Params.Key == EKeys::S || Params.Key == EKeys::Down || (Params.Key == EKeys::LeftMouseButton && IsOverExit())))
	{
		LastActionTime = GetWorld()->GetRealTimeSeconds();
		StepBack();
		bLookHold = true;
		return Super::InputKey(Params);
	}
	if (Params.Key == EKeys::LeftMouseButton && Params.Event == IE_Pressed)
	{
		// Нажал: ищем прибор под курсором. Стены, панель и подложки — не приборы, на них нажатие пропадает.
		FHitResult Hit;
		GetHitResultUnderCursor(ECC_Visibility, false, Hit);
		LastActionTime = GetWorld()->GetRealTimeSeconds();
#if !UE_BUILD_SHIPPING
		UE_LOG(LogUnmoored, Display, TEXT("Click: %s"), *GetNameSafe(Hit.GetActor()));  // кадры проверки: куда попал щелчок
#endif
		// Ящик «Инвентаря»: у него щелчок по вещи подносит её к глазам; с вещью в руках щелчок по ней — вертеть, мимо — положить.
		FVector2D Cursor;
		if (Inventory && Near && Near == Inventory->GetSpot() && GetMousePosition(Cursor.X, Cursor.Y))
		{
			if (Inventory->IsInspecting())
			{
				bTurning = Inventory->IsOverHeld(*this, Cursor);
				LastCursor = Cursor;
				if (!bTurning)
				{
					Inventory->PutBack();
				}
				return Super::InputKey(Params);
			}
			if (const int32 Item = Inventory->FindItem(*this, Cursor); Item != INDEX_NONE)
			{
				Inventory->Inspect(Item);
				return Super::InputKey(Params);
			}
		}
		// Подход камеры: щелчок по предмету подводит к нему (и от одного предмета — к другому).
		UApproachSpot* Spot = FindSpot(Hit);
		if (View && Spot && Spot != Near && !IsFaceHeld())
		{
			View->Approach(Spot);
			return Super::InputKey(Params);
		}
		Grabbed = Cast<APanelInstrument>(Hit.GetActor());
		if (Grabbed && Grabbed->GetPressable() == EPressable::Locked)
		{
			ErrorTime = GetWorld()->GetRealTimeSeconds();  // прибор сейчас не ответит: обводка вспыхнет красным
		}
		if (Grabbed)
		{
			GetMousePosition(LastCursor.X, LastCursor.Y);
			if (Grabbed->ShowPress(true))
			{
				GetWorld()->GetSubsystem<UMonsterSystem>()->OnClick();  // щелчок слышит монстр
				bClicked = true;
				if (Sound)
				{
					Sound->PlayClick(Grabbed);
				}
			}
			Grabbed->Pressed();
		}
	}
	return Super::InputKey(Params);
}

void AUnmooredPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (bBetweenQueued && GetWorld()->GetSubsystem<UCutsceneSystem>()->GetSceneId() != GetWorld()->GetSubsystem<UWatchDirector>()->GetWatch().SceneDone)
	{
		bBetweenQueued = false;
		PlaySceneAfter();  // «Дальше» нажата, событие конца вахты доиграло
	}

	// Тянет: прибор получает сдвиг курсора в долях ширины экрана, чтобы ввод не зависел от разрешения.
	FVector2D Cursor;
	int32 Width = 0;
	int32 Height = 0;
	GetViewportSize(Width, Height);

	// Главное меню: тот, кто сидит на борту, слышит мышь — чем быстрее идёт курсор, тем громче.
	if (Screen == EScreen::Menu && Width > 0 && GetMousePosition(Cursor.X, Cursor.Y))
	{
		const float RealDelta = float(FApp::GetDeltaTime());
		GetWorld()->GetSubsystem<UMenuVoyage>()->HearMouse(RealDelta > 0 ? float((Cursor - MenuCursor).Size()) / Width / RealDelta : 0.f);
		MenuCursor = Cursor;
	}
#if !UE_BUILD_SHIPPING
	if (Screen == EScreen::Menu && FParse::Param(FCommandLine::Get(), TEXT("MenuLoud")))
	{
		GetWorld()->GetSubsystem<UMenuVoyage>()->HearMouse(10);  // кадры проверки: будто мышью водят не переставая
	}
#endif
	// Началась вахта (или та же заново) — рейс записывается: «Продолжить» в главном меню начнёт её с начала.
	if (const UShipState* Sailed = GetWorld()->GetSubsystem<UShipState>(); Sailed->GetWatchStarts() != SavedWatchStarts)
	{
		SavedWatchStarts = Sailed->GetWatchStarts();
		SaveVoyage(GetWorld()->GetSubsystem<UWatchDirector>()->GetWatchIndex());
	}

	// Монстру: где курсор (в точках кадра 1280x720, как его рисуют надписи поверх кадра) и смотрит ли игрок на него.
	// Курсор передаётся, только когда он сдвинулся: стоящая мышь не мешает автопилоту вести курсор самому (ключ -AutoPlay).
	UMonsterSystem* Monster = GetWorld()->GetSubsystem<UMonsterSystem>();
	const FBalanceData& Balance = GetGameInstance()->GetSubsystem<UGameData>()->GetBalance();
	if (GetMousePosition(Cursor.X, Cursor.Y) && Cursor != PreviousCursor && Width > 0 && Height > 0)
	{
		Monster->SetCursor(GetFramePoint(FVector2f(Cursor), FVector2f(Width, Height)));
		PreviousCursor = Cursor;
	}
	if (const ABridgePawn* Eyes = Cast<ABridgePawn>(GetPawn()))
	{
		Monster->SetGaze(Monster->IsPresent() && FMath::Abs(FMath::FindDeltaAngleDegrees(Eyes->GetYaw(), Monster->GetYaw())) < Balance.GazeHalfAngle);
	}
	TellDoorView();
	// Существу на палубе днём (задача 33): где глаза, куда смотрят и как широк кадр — оно встанет там, куда игрок вот-вот посмотрит.
	if (PlayerCameraManager && Width > 0 && Height > 0)
	{
		GetWorld()->GetSubsystem<UCutsceneSystem>()->SetSightingView(PlayerCameraManager->GetCameraLocation(), PlayerCameraManager->GetCameraRotation(),
			PlayerCameraManager->GetFOVAngle(), float(Width) / Height);
	}
	if (Grabbed && Width > 0 && GetMousePosition(Cursor.X, Cursor.Y))
	{
		Grabbed->Dragged((Cursor - LastCursor) / Width);
		LastCursor = Cursor;
	}
	bTurning &= Inventory && Inventory->IsInspecting();
	if (bTurning && Width > 0 && GetMousePosition(Cursor.X, Cursor.Y))
	{
		Inventory->Turn((Cursor - LastCursor) / Width);
		LastCursor = Cursor;
	}

	// Знаки замирания: пока монстр рядом, они показывают, чем игрок шумит, сколько воздуха и насколько громко, и круг
	// тишины. Когда он ломится в дверь, знаков нет: он колотит в неё и слышит только лязг засова и щелчки; вместо них —
	// кольцо скилл-чека (SSkillCheck).
	if (Still.IsValid())
	{
		const EMonsterState MonsterState = Monster->GetState();
		const bool bSigns = Screen == EScreen::None && Monster->GetVisitKind() != EMonsterVisit::Door;
		FStillState Signs;
		Signs.bListen = MonsterState == EMonsterState::Listen && bSigns;
		Signs.bNear = (MonsterState == EMonsterState::Approach || MonsterState == EMonsterState::Leave) && bSigns;
		Signs.bCalm = Monster->GetCalm(Signs.CalmCenter, Signs.CalmRadius) && bSigns;
		Signs.Grow = MonsterState == EMonsterState::Approach ? FMath::SmoothStep(0.f, 1.f, Monster->GetStateShare())
			: (MonsterState == EMonsterState::Leave ? 1 - FMath::SmoothStep(0.2f, 1.f, Monster->GetStateShare()) : 1.f);
		Signs.Noise = Monster->GetNoise();
		Signs.Air = Monster->GetAirShare();
		Signs.bHolding = Monster->IsHoldingBreath();
		Signs.bMouse = Monster->IsRestless();
		Signs.bBreath = !Signs.bHolding;
		Signs.bGaze = Monster->IsGazing();
		Signs.bGasp = Monster->IsGasping();
		Signs.bClick = bClicked;
		const FLabelData& Labels = GetGameInstance()->GetSubsystem<UGameData>()->GetLabels();
		Signs.BreathKey = Labels.KeyBreath;
		// Шумное под током: пока он идёт — ещё можно выключить, слушает — он его слышит. Подпись — как на его тумблере.
		EConsumer Loud = EConsumer::Light;
		Signs.bDevice = (MonsterState == EMonsterState::Approach || MonsterState == EMonsterState::Listen) && bSigns && Monster->GetLoudDevice(Loud);
		const FString* SwitchNames[ConsumerCount] = { &Labels.SwitchLight, &Labels.SwitchRadio, &Labels.SwitchEngine, &Labels.SwitchWinch };
		Signs.DeviceName = *SwitchNames[int32(Loud)];
		Signs.bCursor = Width > 0 && Height > 0 && GetMousePosition(Cursor.X, Cursor.Y);
		if (Signs.bCursor)
		{
			Signs.CursorShare = FVector2f(Cursor.X / Width, Cursor.Y / Height);
		}
		Still->SetState(Signs);
	}
	bClicked = false;
	if (Ring.IsValid())
	{
		FDoorCheck Check;
		const bool bCheck = Monster->GetCheck(Check);
		Ring->SetCheck(bCheck && Screen == EScreen::None, Check);
	}

	// Белый свет палаты — заливкой кадра; кто говорит — субтитром внизу кадра, поверх заливки. Ночь кончилась временем —
	// кадр уходит в чёрное.
	const UCutsceneSystem* Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	if (Cutscene->GetFadeShare() != ShownFade)
	{
		ShownFade = Cutscene->GetFadeShare();
		if (Subtitle.IsValid())
		{
			Subtitle->SetOnWhite(ShownFade > 0.5f && !Cutscene->IsFadeBlack());  // на белом кадре палаты субтитр — тушью, без подложки
		}
		if (ShownFade > 0)
		{
			PlayerCameraManager->SetManualCameraFade(ShownFade, Cutscene->IsFadeBlack() ? FLinearColor::Black : FLinearColor::White, false);
		}
		else
		{
			PlayerCameraManager->StopCameraFade();
		}
	}
	// Веки сцены (пробуждение) и подпись, что её можно пропустить.
	if (Lids.IsValid())
	{
		Lids->SetClosed(1.f - Cutscene->GetLidsShare());
		Lids->SetHint(Screen == EScreen::None && CanSkipOpening() ? GetGameInstance()->GetSubsystem<UGameData>()->GetLabels().SkipScene : FString());
	}
	// Началась вахта (или та же заново) — титр в углу кадра: её название и задачи.
	const UShipState* State = GetWorld()->GetSubsystem<UShipState>();
	if (Card.IsValid() && State->GetWatchStarts() != ShownWatchStarts)
	{
		ShownWatchStarts = State->GetWatchStarts();
		const UWatchDirector* Director = GetWorld()->GetSubsystem<UWatchDirector>();
		const FLabelData& Labels = GetGameInstance()->GetSubsystem<UGameData>()->GetLabels();
		const FString* Names[TaskCount] = { &Labels.QuotaSignals, &Labels.QuotaCourses, &Labels.QuotaLifts, &Labels.QuotaRepairs };
		FString Tasks = Labels.MonitorTasks;
		for (int32 Task = 0; Task < TaskCount; ++Task)
		{
			if (const int32 Needed = Director->GetNeeded(ETask(Task)); Needed > 0)
			{
				Tasks += FString::Printf(TEXT(" · %s %d"), **Names[Task], Needed);
			}
		}
		Card->Show(Director->GetWatch().Title, Tasks, Director->IsNight());
	}
	const FString Line = Sound ? Sound->GetSpeaker() + TEXT("|") + Sound->GetSpoken() : FString();
	if (Sound && Subtitle.IsValid() && Line != ShownLine)
	{
		ShownLine = Line;
		Subtitle->SetLine(Sound->GetSpeakerId(), Sound->GetSpeaker(), Sound->GetSpoken(), Sound->GetSpokenWhole());
	}

	ShowTutor();
	ShowFeedback();
	ShowThreat(DeltaTime);

	// Курсор у края кадра поворачивает взгляд: у левого и правого — по кругу, у верхнего и нижнего — наклоняет.
	// Пока тянется прибор, открыт экран поверх кабины, сцена ведёт взгляд или камера подошла к предмету, он стоит.
	// Курсор вне окна — тоже. Открылся экран — камера возвращается от предмета в центр (меню по Esc её не трогает).
	FVector2D Push = FVector2D::ZeroVector;
	if (Width > 0 && Height > 0 && GetMousePosition(Cursor.X, Cursor.Y))
	{
		Push = FVector2D(GetEdgePush(Cursor.X / Width), -GetEdgePush(Cursor.Y / Height));
	}
	// Клавиатура только дублирует: A, D и стрелки влево-вправо, W, S и стрелки вверх-вниз.
	const auto Key = [this](FKey First, FKey Second) { return IsInputKeyDown(First) || IsInputKeyDown(Second) ? 1.f : 0.f; };
	Push.X += Key(EKeys::D, EKeys::Right) - Key(EKeys::A, EKeys::Left);
	Push.Y += Key(EKeys::W, EKeys::Up) - Key(EKeys::S, EKeys::Down);
	Push = Push.ClampAxes(-1, 1);
	// Шаг назад оставил курсор на полосе у нижнего края (или клавишу S нажатой): взгляд стоит, пока курсор не уйдёт
	// с края и клавиша не отпущена, — иначе камера, вернувшись, сразу клюнула бы вниз.
	bLookHold &= !Push.IsZero();
	ABridgePawn* View = Cast<ABridgePawn>(GetPawn());
	if (View && View->GetApproach() && Screen != EScreen::None && Screen != EScreen::Pause)
	{
		View->Return();
	}
	// Монстр тянет руку к лицу: камера в центре, к предметам не подойти. Взгляд — у игрока (задача 48): глаза к нему
	// тянет пешка, пока игрок не повернул сам, и можно повернуться к тумблеру и выключить шумное.
	if (View && View->GetApproach() && IsFaceHeld())
	{
		View->Return();
	}
	if (!View || Grabbed || Screen != EScreen::None || Cutscene->IsBlocking() || View->GetApproach() || bLookHold || View->IsLookingBack())
	{
		LookPush = FVector2D::ZeroVector;
		return;
	}
	if (!Push.IsZero())
	{
		LastActionTime = GetWorld()->GetRealTimeSeconds();  // поворот — действие игрока, подсказка при простое ждёт
	}
	// Взгляд набирает и теряет скорость плавно: курсор ушёл от края — поворот доезжает, а не обрывается.
	LookPush = Balance.LookEaseSeconds > 0 ? FMath::Vector2DInterpTo(LookPush, Push, DeltaTime, 1.f / Balance.LookEaseSeconds) : Push;
	if (!LookPush.IsNearlyZero(0.01f))
	{
		// Скорость поворота — настройка: середина ползунка — как в balance.json, края — вдвое медленнее и вдвое быстрее.
		View->Look(LookPush * GetLookScale(GetGameInstance()->GetSubsystem<UProgressSave>()->GetSettings().LookSpeed), DeltaTime);
	}
}

void AUnmooredPlayerController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Меню живёт и под паузой, когда PlayerTick стоит: окна — по автомату; затемнение, с которым меню уходит в игру.
	ShowFlow();
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (Leaving != EMenuCommand::None && Now - LeavingAt >= GetGameInstance()->GetSubsystem<UGameData>()->GetMenu().LeaveSeconds)
	{
		StartFromMenu(Leaving);
	}
#if !UE_BUILD_SHIPPING
	// -MenuPress=<строка> [-MenuPressAt=<секунды>]: строка главного меню или настроек (и на ЖК паузы) нажимается сама —
	// проверка без мыши.
	float PressAfter = 8;
	FParse::Value(FCommandLine::Get(), TEXT("MenuPressAt="), PressAfter);
	const EMenuItem Press = ReadMenuItemKey(TEXT("MenuPress="));
	if (!bMenuPressed && Press != EMenuItem::None && (Screen == EScreen::Menu || Screen == EScreen::Pause)
		&& (Flow.Screen == EMenuScreen::Main || Flow.Screen == EMenuScreen::Settings) && Now >= PressAfter)
	{
		bMenuPressed = true;
		if (Screen == EScreen::Menu)
		{
			MenuWidget->PressItem(Press);
		}
		else
		{
			Flow.Press(Press);  // как щелчок по строке ЖК (APauseDevice::PressRow)
			OnMenuChanged();
		}
	}
	// -PauseAt=<секунды> [-PausePage=Settings|Leave]: меню паузы открывается само — кадры проверки без клавиатуры.
	if (PauseKeyAt >= 0 && Now >= PauseKeyAt && Screen == EScreen::None && Device)
	{
		PauseKeyAt = -1;
		OpenPause();
		FString Page;
		FParse::Value(FCommandLine::Get(), TEXT("PausePage="), Page);
		if (Page == TEXT("Settings") || Page == TEXT("Leave"))
		{
			Flow.PressDevice(Page == TEXT("Settings") ? EMenuItem::Settings : EMenuItem::Leave);
		}
	}
#endif
}

void AUnmooredPlayerController::ShowFeedback()
{
	ABridgePawn* View = Cast<ABridgePawn>(GetPawn());
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	if (!View || !Data->IsLoaded())
	{
		return;
	}
	const FLookData& Look = Data->GetLook();
	const FBalanceData& Balance = Data->GetBalance();
	const double Now = GetWorld()->GetRealTimeSeconds();
	const bool bFree = Screen == EScreen::None && !GetWorld()->GetSubsystem<UCutsceneSystem>()->IsBlocking();

	// Курсор над полосой выхода (пока камера у предмета) — только она: приборы под ней не обводятся и не нажимаются.
	if (!Inventory)
	{
		Inventory = Cast<AInventoryBox>(UGameplayStatics::GetActorOfClass(this, AInventoryBox::StaticClass()));
	}
	FVector2D Pointer = FVector2D::ZeroVector;
	int32 ViewWidth = 0;
	int32 ViewHeight = 0;
	GetViewportSize(ViewWidth, ViewHeight);
	const bool bPointer = ViewWidth > 0 && ViewHeight > 0 && GetMousePosition(Pointer.X, Pointer.Y);
	const bool bExit = bFree && !Grabbed && !bTurning && IsOverExit();

	// Ящик «Инвентаря» вблизи: вещь под курсором обведена, её можно взять; вещь в руках вертят.
	const bool bAtBox = bFree && Inventory && View->GetApproach() && View->GetApproach() == Inventory->GetSpot();
	const bool bHolding = bAtBox && Inventory->IsInspecting();
	const int32 Item = bAtBox && !bHolding && !bExit && bPointer ? Inventory->FindItem(*this, Pointer) : INDEX_NONE;

	// Прибор под курсором: тот, что держат, или тот, на который он указывает. Прибор, который только показывает, не в счёт.
	// Предмет, к которому можно подойти (дверь, иллюминатор, щиток, ящик), обведён, как кнопка: щелчок подведёт к нему
	// камеру, а не нажмёт то, что на нём.
	APanelInstrument* Hovered = Grabbed;
	UApproachSpot* Spot = nullptr;
	if (!Hovered && bFree && !bExit && !bHolding && Item == INDEX_NONE)
	{
		FHitResult Hit;
		GetHitResultUnderCursor(ECC_Visibility, false, Hit);
		Hovered = Cast<APanelInstrument>(Hit.GetActor());
		Spot = FindSpot(Hit);
		if (Spot == View->GetApproach())
		{
			Spot = nullptr;  // камера уже у этого предмета: щелчок по нему — обычный щелчок
		}
		if (Spot)
		{
			Hovered = nullptr;
		}
	}

	// Подпись под курсором: у прибора — его голосом, у вещи в открытом ящике — «Лоцией».
	// Вещь в руках подписана справа от неё: название и какая она.
	FTip Tip;
	if (Tips.IsValid() && bHolding && Inventory->GetHeldTip(Tip))
	{
		Tips->Show(Tip, HeldTipAnchor);
	}
	else if (Tips.IsValid() && bFree && !Grabbed && !bExit && !bHolding && bPointer
		&& ((Hovered && Hovered->GetTip(*this, Pointer, Tip)) || (Inventory && Inventory->GetTip(*this, Pointer, Tip))))
	{
		Tips->Show(Tip, FVector2f(Pointer.X / ViewWidth, Pointer.Y / ViewHeight));
	}
	else if (Tips.IsValid())
	{
		Tips->Hide();
	}
	const bool bElectronic = Hovered ? Hovered->IsElectronic() : (Spot && Spot->bElectronic);
	const EPressable Pressable = Hovered ? Hovered->GetPressable() : EPressable::No;
	if (Pressable == EPressable::No)
	{
		Hovered = nullptr;
	}
	// Курсор — растровый знак (UI/PixelCursor): рука над кнопкой, полосой выхода и вещью в ящике, ладонь над ручкой
	// и вещью в руках (сжатая, пока их тянут), замок над прибором, который сейчас не ответит, рамка над предметом,
	// к которому можно подойти; у края кадра, где курсор поворачивает взгляд, — шевроны в ту сторону.
	ECursorKind Kind = Spot ? ECursorKind::Approach : (bExit || Item != INDEX_NONE) ? ECursorKind::Hand : ECursorKind::Arrow;
	if (bHolding && bPointer && !bExit && (bTurning || Inventory->IsOverHeld(*this, Pointer)))
	{
		Kind = bTurning ? ECursorKind::Grab : ECursorKind::Palm;
	}
	switch (Pressable)
	{
	case EPressable::Press:  Kind = ECursorKind::Hand; break;
	case EPressable::Drag:   Kind = Grabbed ? ECursorKind::Grab : ECursorKind::Palm; break;
	case EPressable::Locked: Kind = ECursorKind::Locked; break;
	default:
		if (Kind == ECursorKind::Arrow && bFree && !View->GetApproach() && bPointer && !bLookHold)
		{
			const FVector2D Push(GetEdgePush(Pointer.X / ViewWidth), GetEdgePush(Pointer.Y / ViewHeight));
			Kind = Push.X != 0 ? (Push.X < 0 ? ECursorKind::LookLeft : ECursorKind::LookRight)
				: (Push.Y != 0 ? (Push.Y < 0 ? ECursorKind::LookUp : ECursorKind::LookDown) : ECursorKind::Arrow);
		}
		break;
	}
	CurrentMouseCursor = ShowPixelCursor(Kind, ViewHeight);
#if !UE_BUILD_SHIPPING
	if (Hovered != HoverShown)
	{
		UE_LOG(LogUnmoored, Display, TEXT("Hover: %s"), *GetNameSafe(Hovered));  // кадры проверки: что под курсором
	}
#endif

	// Подсказка: что делать дальше и где это. Пока открыт экран или идёт сцена, подсказки нет.
	FGuide Guide;
	if (bFree)
	{
		const UWatchDirector* Director = GetWorld()->GetSubsystem<UWatchDirector>();
		const UShipState* Ship = GetWorld()->GetSubsystem<UShipState>();
		const URepairSystem* Repair = GetWorld()->GetSubsystem<URepairSystem>();
		FGuideMoment Moment;
		Moment.Step = Director->GetNextStep();
		Moment.WatchIndex = Director->GetWatchIndex();
		Moment.GuideWatches = GetGameInstance()->GetSubsystem<UProgressSave>()->IsTutorial() ? Balance.GuideWatches : 0;
		Moment.IdleSeconds = GetIdleSeconds();
		Moment.IdleHintSeconds = Balance.IdleHintSeconds;
		Moment.bMonsterNear = GetWorld()->GetSubsystem<UMonsterSystem>()->IsPresent();
		Moment.bLoud = GetWorld()->GetSubsystem<UMonsterSystem>()->GetLoudDevice(Moment.Loud);
		Moment.bAmplitudeSet = GetWorld()->GetSubsystem<URadioSystem>()->IsKnobOnSignal(ERadioKnob::Amplitude);
		Moment.bSummaryWaiting = bSummaryWaiting;
		for (int32 Index = 0; Index < ConsumerCount; ++Index)
		{
			Moment.bPowered[Index] = Ship->IsPowered(EConsumer(Index));
			Moment.Repair[Index] = Repair->GetStep(EConsumer(Index));
		}
		Moment.bTripped = GetWorld()->GetSubsystem<UPowerSystem>()->IsBreakerTripped();
		Moment.bCourseFree = FindFreeCourse() >= 0;
		Moment.bDialOnCourse = Director->CanAcceptCourse();
		Moment.Tutor = bTutorVisible ? TutorShown : ETutorStep::None;
		Moment.View = View->GetStation();
		Moment.bBoxOpen = Inventory && Inventory->GetMotion() >= 2.f;
		Guide = ChooseGuide(Moment);
	}
	APanelInstrument* Guided = GuideShown;
	if (Guide.Target != ShownGuide.Target || Guide.Consumer != ShownGuide.Consumer)
	{
		ShownGuide = Guide;
		Guided = FindGuideInstrument(Guide);
	}

	// Обводка: под курсором — ярко или тускло (сейчас не ответит), подсказка — пульсом. Под курсором важнее подсказки.
	if (HoverShown && HoverShown != Hovered && HoverShown != Guided)
	{
		HoverShown->ShowHighlight(EHighlight::None);
	}
	if (GuideShown && GuideShown != Guided && GuideShown != Hovered)
	{
		GuideShown->ShowHighlight(EHighlight::None);
	}
	if (Guided)
	{
		Guided->ShowHighlight(EHighlight::Guide);
	}

	// Финал: открыт выбор — пульсируют обе цели (тьма в двери; тело существа обводит фигура сцены), стрелка — к ближней.
	const UCutsceneSystem* Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	const bool bChoice = Screen == EScreen::None && Cutscene->IsChoiceOpen();
	if (bChoice && ChoiceShown.IsEmpty())
	{
		for (TActorIterator<AChoiceTarget> It(GetWorld()); It; ++It)
		{
			ChoiceShown.Add(*It);
		}
	}
	// Слова выбора: цель в кадре — слово над ней, вне кадра — у края со стрелкой в её сторону.
	TArray<FChoiceWord> Words;
	for (APanelInstrument* Target : ChoiceShown)
	{
		Target->ShowHighlight(bChoice ? EHighlight::Guide : EHighlight::None);
		const AChoiceTarget* Goal = Cast<AChoiceTarget>(Target);
		if (bChoice && Goal && ViewWidth > 0 && ViewHeight > 0)
		{
			FChoiceWord Word;
			Word.Text = Goal->EndingId == TEXT("infinity") ? Data->GetLabels().ChoiceStay : Data->GetLabels().ChoiceLeave;
			FVector2D OnScreen;
			Word.bOnScreen = ProjectWorldLocationToScreen(Goal->GetActorLocation(), OnScreen)
				&& OnScreen.X > 0 && OnScreen.Y > 0 && OnScreen.X < ViewWidth && OnScreen.Y < ViewHeight;
			Word.Share = FVector2f(OnScreen.X / ViewWidth, OnScreen.Y / ViewHeight);
			Word.Side = FMath::FindDeltaAngleDegrees(View->GetYaw(), Goal->Yaw) < 0 ? -1 : 1;
			Words.Add(Word);
		}
	}
	if (Choice.IsValid())
	{
		Choice->SetWords(MoveTemp(Words));
	}
	if (!bChoice)
	{
		ChoiceShown.Reset();
	}
	if (Hovered)
	{
		Hovered->ShowHighlight(Pressable == EPressable::Locked ? EHighlight::Locked : EHighlight::Press);
	}
	HoverShown = Hovered;
	GuideShown = Guided;
	// Предмет подхода и вещь в ящике — после приборов: снятая с прибора обводка снимает её со всех его деталей.
	ShowSpot(Spot);
	if (Inventory)
	{
		Inventory->ShowItemHighlight(Item);
	}

	const float Wave = Look.GuidePulseSeconds > 0 ? 0.5f - 0.5f * FMath::Cos(2.f * PI * float(Now) / Look.GuidePulseSeconds) : 1.f;
	const float Pulse = FMath::Lerp(Look.GuidePulseFloor, 1.f, Wave);
	const float Flash = Look.ErrorFlashSeconds > 0 ? FMath::Clamp(1.f - float(Now - ErrorTime) / Look.ErrorFlashSeconds, 0.f, 1.f) : 0.f;
	// Прибор подсказки не в кадре — его цвет не нужен: проход обводки (ABridgePawn) считается, только когда есть что показать.
	const bool bGuideSeen = (Guided && Guided->WasRecentlyRendered(0.2f)) || bChoice;
	View->SetHighlightColors((Hovered || Spot || Item != INDEX_NONE) ? (bElectronic ? Look.HighlightElectronicColor : Look.HighlightColor) : FLinearColor::Black,
		FMath::Lerp(Hovered ? Look.HighlightLockedColor : FLinearColor::Black, Look.HighlightErrorColor, Flash),
		bGuideSeen ? Look.HighlightGuideColor * Pulse : FLinearColor::Black);

	// Стрелка к посту подсказки, если он вне кадра: янтарные шевроны, по которым к краю кадра бежит накал.
	// Камера у предмета взгляд не поворачивает: стрелок нет, а подсказка с другого поста зажигает полосу выхода.
	int32 Side = Guide.Target != EGuideTarget::None ? GetGuideArrow(View->GetYaw(), Guide.Station, Look.GuideArrowDegrees) : 0;
	if (bChoice)
	{
		// Дверь — за спиной (пост «Инвентарь»), существо — у окна поста «Находки»: стрелка, только если обе вне кадра.
		const int32 ToDoor = GetGuideArrow(View->GetYaw(), EStation::Inventory, Look.GuideArrowDegrees);
		const int32 ToCreature = GetGuideArrow(View->GetYaw(), EStation::Finds, Look.GuideArrowDegrees);
		Side = ToDoor != 0 && ToCreature != 0 ? ToCreature : 0;
	}
	if (Exit.IsValid())
	{
		Exit->Show(bFree && View->GetApproach(), bExit, (bTutorVisible && TutorShown == ETutorStep::Leave) || (View->GetApproach() && Side != 0));
		if (Subtitle.IsValid())
		{
			Subtitle->SetLift(Exit->GetCover());
		}
	}
	if (Arrow.IsValid())
	{
		FLinearColor ArrowColor = Phosphor::Amber;
		ArrowColor.A = Look.GuideArrowAlpha;
		Arrow->Show(View->GetApproach() ? 0 : Side, ArrowColor);
	}
}

void AUnmooredPlayerController::TellDoorView()
{
	// Проём двери хоть краем в кадре — по пирамиде взгляда камеры; замечен — его середина в средней доле кадра
	// DoorSeenFrameShare. Не знаем, где камера, — будто проём в кадре: дверь тогда не откроется.
	UCutsceneSystem* Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	const ABridgePawn* Eyes = Cast<ABridgePawn>(GetPawn());
	const ULocalPlayer* Local = GetLocalPlayer();
	FSceneViewProjectionData Projection;
	if (!Room || !Eyes || !Local || !Local->ViewportClient || !Local->GetProjectionData(Local->ViewportClient->Viewport, Projection))
	{
		Cutscene->SetDoorView(false, true, false);
		return;
	}
	const FBox Door = Room->GetDoorway();
	FConvexVolume Frustum;
	GetViewFrustumBounds(Frustum, Projection.ComputeViewProjectionMatrix(), false);
	const bool bInFrame = Frustum.IntersectBox(Door.GetCenter(), Door.GetExtent());
	const FBalanceData& Balance = GetGameInstance()->GetSubsystem<UGameData>()->GetBalance();
	const float Margin = (1 - Balance.DoorSeenFrameShare) / 2;
	int32 Width = 0;
	int32 Height = 0;
	GetViewportSize(Width, Height);
	FVector2D Middle;
	const bool bSeen = bInFrame && Width > 0 && Height > 0 && ProjectWorldLocationToScreen(Door.GetCenter(), Middle)
		&& FMath::IsWithin(Middle.X / Width, Margin, 1 - Margin) && FMath::IsWithin(Middle.Y / Height, Margin, 1 - Margin);

	// Откуда двери не видно (DoorAjarFrom): пост, к которому игрок повёрнут, или щиток под столом любого поста — Hatch.
	// Пока мимо иллюминатора идёт фигура, дверь не открывается: за ней никого не должно быть.
	const UApproachSpot* Spot = Eyes->GetApproach();
	const TCHAR* Names[StationCount] = { TEXT("Radio"), TEXT("Course"), TEXT("Finds"), TEXT("Inventory") };
	FString Place = Names[int32(Eyes->GetStation())];
	for (int32 Station = 0; Station < StationCount; ++Station)
	{
		Place = Spot && Spot == Room->GetHatchSpot(EStation(Station)) ? FString(TEXT("Hatch")) : Place;
	}
	TActorIterator<APortholeGlimpse> Glimpse(GetWorld());
	const bool bBehind = !bInFrame && Balance.DoorAjarFrom.Contains(Place) && !(Glimpse && Glimpse->GetShare() > 0);
	Cutscene->SetDoorView(bBehind, bInFrame, bSeen);

	// Рейс пишется в начале вахты, а это — сразу, посреди неё: одно событие за прохождение.
	UProgressSave* Progress = GetGameInstance()->GetSubsystem<UProgressSave>();
	if (Cutscene->IsDoorNoticed() && !bDoorSeenSaved && Progress->HasVoyage())
	{
		bDoorSeenSaved = true;
		FVoyageSave Voyage = Progress->GetVoyage();
		Voyage.bDoorSeen = true;
		Progress->SetVoyage(Voyage);
	}
}

void AUnmooredPlayerController::ShowThreat(float DeltaTime)
{
	// Подсказка направления — только в обучении: край кадра со стороны угрозы светится красным, пока её не видно
	// (дальше GuideArrowDegrees от взгляда). Потом угрозу выдаёт только звук: он направленный (ACabinSound).
	const ABridgePawn* View = Cast<ABridgePawn>(GetPawn());
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	if (!Glow.IsValid() || !View || !Data->IsLoaded())
	{
		return;
	}
	// Обучение — вахта с уроками (первые два дня), и переключатель «Обучение» в меню включён.
	bool bTutorial = GetWorld()->GetSubsystem<UWatchDirector>()->IsTutorial() && GetGameInstance()->GetSubsystem<UProgressSave>()->IsTutorial();
#if !UE_BUILD_SHIPPING
	bTutorial |= FParse::Param(FCommandLine::Get(), TEXT("ThreatGlow"));  // кадры проверки: подсказка и вне обучения
#endif
	FVector Threat;
	int32 Side = 0;
	if (bTutorial && Screen == EScreen::None && !GetWorld()->GetSubsystem<UCutsceneSystem>()->IsBlocking() && Sound && Sound->GetThreat(Threat))
	{
		const float Turn = FMath::FindDeltaAngleDegrees(View->GetYaw(), (Threat - PlayerCameraManager->GetCameraLocation()).Rotation().Yaw);
		Side = FMath::Abs(Turn) > Data->GetLook().GuideArrowDegrees ? (Turn < 0 ? -1 : 1) : 0;
	}
	GlowShare = FMath::FInterpConstantTo(GlowShare, Side != 0 ? 1.f : 0.f, DeltaTime, 1.f / ThreatFadeSeconds);
	GlowSide = Side != 0 ? Side : GlowSide;
	FLinearColor Color = Phosphor::Red;
	Color.A = Data->GetLook().ThreatGlowAlpha * FMath::SmoothStep(0.f, 1.f, GlowShare);
	Glow->Show(GlowSide, Color);
}

UApproachSpot* AUnmooredPlayerController::FindSpot(const FHitResult& Hit) const
{
	if (!Hit.GetActor())
	{
		return nullptr;
	}
	TArray<UApproachSpot*> Spots;
	Hit.GetActor()->GetComponents<UApproachSpot>(Spots);
	if (Room)
	{
		Spots.Append(Room->GetApproachSpots());
	}
	UApproachSpot* const* Found = Spots.FindByPredicate([&Hit](const UApproachSpot* Spot) { return Spot->IsTrigger(Hit); });
	return Found ? *Found : nullptr;
}

void AUnmooredPlayerController::ShowSpot(UApproachSpot* Spot)
{
	// Детали предмета пишут в трафарет то же число, что и обведённая кнопка (EHighlight::Press).
	if (Spot == SpotShown)
	{
		return;
	}
	const auto Paint = [](const UApproachSpot* Target, bool bOn)
	{
		for (UPrimitiveComponent* Part : Target ? Target->Parts : TArray<TObjectPtr<UPrimitiveComponent>>())
		{
			Part->SetRenderCustomDepth(bOn);
			Part->SetCustomDepthStencilValue(bOn ? uint8(EHighlight::Press) : 0);
		}
	};
	Paint(SpotShown, false);
	Paint(Spot, true);
	SpotShown = Spot;
}

bool AUnmooredPlayerController::IsFaceHeld() const
{
	const UMonsterSystem* Monster = GetWorld()->GetSubsystem<UMonsterSystem>();
	const ABridgePawn* View = Cast<ABridgePawn>(GetPawn());
	return (Monster->GetVisitKind() == EMonsterVisit::Hand && (Monster->GetState() == EMonsterState::Approach || Monster->IsReaching()))
		|| (View && View->IsLookingBack());  // обучение: герой сам оглядывается на ушедшего (задача 39)
}

bool AUnmooredPlayerController::IsOverExit() const
{
	const ABridgePawn* View = Cast<ABridgePawn>(GetPawn());
	FVector2D Cursor;
	int32 Width = 0;
	int32 Height = 0;
	GetViewportSize(Width, Height);
	return View && View->GetApproach() && GetMousePosition(Cursor.X, Cursor.Y) && SExitStrip::Holds(Cursor, FVector2D(Width, Height));
}

void AUnmooredPlayerController::StepBack()
{
	// Вещь в руках — сначала на место, и только потом камера — в центр. Деталь, которая ждёт установки, не кладут:
	// камера возвращается, а деталь остаётся в руке — её несут к гнезду у двери (AUpgradeSocket).
	bTurning = false;
	if (Inventory && Inventory->IsInspecting() && !Inventory->IsHoldingPart())
	{
		Inventory->PutBack();
	}
	else if (ABridgePawn* View = Cast<ABridgePawn>(GetPawn()))
	{
		View->Return();
	}
}

APanelInstrument* AUnmooredPlayerController::FindGuideInstrument(const FGuide& Guide) const
{
	// Колба и шкала шума стоят на каждом столе: обводится та, что на посту подсказки, — ближняя к его направлению.
	if (Guide.Target == EGuideTarget::ChargeGauge || Guide.Target == EGuideTarget::NoiseGauge)
	{
		const FVector Eye = GetPawn() ? GetPawn()->GetActorLocation() : FVector::ZeroVector;
		APanelInstrument* Nearest = nullptr;
		float NearestDegrees = 360;
		for (TActorIterator<APanelInstrument> It(GetWorld(), Guide.Target == EGuideTarget::ChargeGauge ? AChargeGauge::StaticClass() : ANoiseGauge::StaticClass()); It; ++It)
		{
			const float Degrees = FMath::Abs(FMath::FindDeltaAngleDegrees((It->GetActorLocation() - Eye).Rotation().Yaw, GetStationYaw(Guide.Station)));
			if (Degrees < NearestDegrees)
			{
				Nearest = *It;
				NearestDegrees = Degrees;
			}
		}
		return Nearest;
	}
	for (TActorIterator<APanelInstrument> It(GetWorld()); It; ++It)
	{
		APanelInstrument* Instrument = *It;
		const APowerSwitch* Switch = Cast<APowerSwitch>(Instrument);
		const ARepairHatch* Hatch = Cast<ARepairHatch>(Instrument);
		const ARepairFuse* Spare = Cast<ARepairFuse>(Instrument);
		const ARepairLever* RepairLever = Cast<ARepairLever>(Instrument);
		const ARadioKnob* Knob = Cast<ARadioKnob>(Instrument);
		const bool bFound =
			(Guide.Target == EGuideTarget::Monitor && Instrument->IsA<ATaskMonitor>()) ||
			(Guide.Target == EGuideTarget::NextKey && Instrument->IsA<AMonitorButton>()) ||
			(Guide.Target == EGuideTarget::Knob && Knob && Knob->Knob == ERadioKnob::Wave) ||
			(Guide.Target == EGuideTarget::AmplitudeKnob && Knob && Knob->Knob == ERadioKnob::Amplitude) ||
			((Guide.Target == EGuideTarget::Ignition || (Guide.Target == EGuideTarget::PowerSwitch && Guide.Consumer == EConsumer::Engine)) && Instrument->IsA<AIgnitionKey>()) ||
			(Guide.Target == EGuideTarget::Winch && Instrument->IsA<AWinchCrank>()) ||
			(Guide.Target == EGuideTarget::WinchLever && Instrument->IsA<AWinchLever>()) ||
			(Guide.Target == EGuideTarget::Rest && Instrument->IsA<ARestButton>()) ||
			(Guide.Target == EGuideTarget::CourseDial && Instrument->IsA<ACourseDial>()) ||
			(Guide.Target == EGuideTarget::CourseAccept && Instrument->IsA<ACourseAccept>()) ||
			(Guide.Target == EGuideTarget::PowerSwitch && Switch && Switch->Consumer == Guide.Consumer) ||
			(Guide.Target == EGuideTarget::RepairHatch && Hatch && Hatch->Consumer == Guide.Consumer) ||
			(Guide.Target == EGuideTarget::RepairSpare && Spare && Spare->Consumer == Guide.Consumer && Spare->Socket == ARepairFuse::SpareSocket) ||
			(Guide.Target == EGuideTarget::RepairLever && RepairLever && RepairLever->Consumer == Guide.Consumer) ||
			(Guide.Target == EGuideTarget::PathGauge && Instrument->IsA<APathGauge>()) ||
			(Guide.Target == EGuideTarget::Wiper && Instrument->IsA<AWiperButton>()) ||
			(Guide.Target == EGuideTarget::Box && Instrument->IsA<AInventoryBox>()) ||
			(Guide.Target == EGuideTarget::Socket && Instrument->IsA<AUpgradeSocket>());
		if (bFound)
		{
			return Instrument;
		}
	}
	return nullptr;  // None, RepairFault, LookAt и Exit: обводить нечего, ведёт стрелка (полоса выхода пульсирует сама)
}

int32 AUnmooredPlayerController::FindFreeCourse() const
{
	const UWatchDirector* Director = GetWorld()->GetSubsystem<UWatchDirector>();
	for (int32 Index = 0; Director->GetCourseRoute(Index); ++Index)
	{
		if (Director->CanChooseCourse(Director->GetCourseRoute(Index)->Id))
		{
			return Index;
		}
	}
	return -1;
}

bool AUnmooredPlayerController::IsInstallPending() const
{
	// Деталь — находка с FindId (они же улучшения upgrades.json); вещи из прошлого FindId не имеют.
	const UShipState* Ship = GetWorld()->GetSubsystem<UShipState>();
	return Ship->GetFinds().ContainsByPredicate([Ship](const FFind& Find) { return !Find.FindId.IsEmpty() && !Ship->IsInstalled(Find.FindId); });
}

FTutorMoment AUnmooredPlayerController::MakeTutorMoment() const
{
	const UWatchDirector* Director = GetWorld()->GetSubsystem<UWatchDirector>();
	const UShipState* Ship = GetWorld()->GetSubsystem<UShipState>();
	const URepairSystem* Repair = GetWorld()->GetSubsystem<URepairSystem>();
	const UMonsterSystem* Monster = GetWorld()->GetSubsystem<UMonsterSystem>();
	const ABridgePawn* View = Cast<ABridgePawn>(GetPawn());
	const UApproachSpot* Near = View ? View->GetApproach() : nullptr;
	const FWatchData& Watch = Director->GetWatch();
	const auto Done = [Director](ETask Task) { return Director->GetDone(Task) >= Director->GetNeeded(Task); };

	FTutorMoment Moment;
	Moment.Phase = Director->GetPhase();
	Moment.Next = Director->GetNextStep();
	Moment.bSummaryWaiting = bSummaryWaiting;
	Moment.Station = View ? View->GetStation() : EStation::Course;
	Moment.Spot = !Near ? ETutorSpot::None : (Near->GetOwner() && Near->GetOwner()->IsA<ATaskMonitor>()) ? ETutorSpot::Monitor
		: ((Room && Near == Room->GetDoorSpot()) ? ETutorSpot::Door : ETutorSpot::Other);
	for (int32 Index = 0; Index < ConsumerCount; ++Index)
	{
		const EConsumer Consumer = EConsumer(Index);
		Moment.bPowered[Index] = Ship->IsPowered(Consumer);
		Moment.Repair[Index] = Repair->GetStep(Consumer);
		// Поломка посреди вахты: прибор из расписания Breaks сломан, а утром он был цел.
		Moment.bMidwayBreak |= Ship->IsBroken(Consumer) && !Watch.Broken.Contains(Consumer)
			&& Watch.Breaks.ContainsByPredicate([Consumer](const FWatchBreakData& Break) { return Break.Consumer == Consumer; });
	}
	Moment.Charge = Ship->GetCharge();
	Moment.LowCharge = GetGameInstance()->GetSubsystem<UGameData>()->GetBalance().LowChargeWarning;
	Moment.bTripped = GetWorld()->GetSubsystem<UPowerSystem>()->IsBreakerTripped();
	const URadioSystem* Radio = GetWorld()->GetSubsystem<URadioSystem>();
	Moment.bAmplitudeSet = Radio->IsKnobOnSignal(ERadioKnob::Amplitude);
	Moment.bReceiving = Ship->IsReceiving();
	Moment.bShift = Radio->GetShiftLeft() != 0;
	Moment.bAirEmpty = Radio->IsAirEmpty() && Radio->GetStatus() != ERadioStatus::NoPower;
	Moment.bSignalsDone = Done(ETask::Signal);
	Moment.bCourseNeeded = !Done(ETask::Course) && FindFreeCourse() >= 0;
	Moment.bDialOnCourse = Director->CanAcceptCourse();
	Moment.bCourseChosen = !Ship->GetCourse().IsEmpty();
	Moment.bMoving = Director->IsMoving();
	Moment.bArrived = Director->GetNeeded(ETask::Course) > 0 && Done(ETask::Course);
	Moment.bCourseLost = Director->IsCourseLost();
	Moment.bCanLift = Director->CanLift();
	Moment.Hook = Director->GetHook();
	Moment.RopeShare = Director->GetRopeShare();
	Moment.bLiftsDone = Done(ETask::Lift);
	Moment.bInstallPending = IsInstallPending();
	Moment.bPartAtEyes = Inventory && Inventory->IsInspecting() && Inventory->IsHoldingPart();
	Moment.bCarrying = Inventory && Inventory->IsCarrying();
	Moment.bPlugging = Inventory && Inventory->IsPlugging();
	Moment.bWiping = GetWorld()->GetSubsystem<UUpgradeSystem>()->GetWipeShare() < 1;
	Moment.BoxMotion = Inventory ? Inventory->GetMotion() : 0.f;
	Moment.bInspecting = Inventory && Inventory->IsInspecting();
	Moment.Monster = Monster->GetState();
	Moment.Visit = Monster->GetVisit();
	Moment.bHeard = Monster->WasHeard();
	Moment.bSensesGaze = Monster->SensesGaze();
	Moment.GazeFromVisit = Watch.Monster.GazeFromVisit;
	Moment.bChase = Director->IsWhaleChase();
	Moment.bNote = GetWorld()->GetSubsystem<UNoteSystem>()->IsShown();
	TActorIterator<APortholeGlimpse> Glimpse(GetWorld());
	Moment.bGlimpse = Glimpse && Glimpse->GetShare() > 0;
	Moment.bChoice = GetWorld()->GetSubsystem<UCutsceneSystem>()->IsChoiceOpen();
	const bool bComing = Monster->GetState() == EMonsterState::Approach;
	Moment.bBang = Monster->IsBanging();
	Moment.bReach = Monster->IsReaching() || (bComing && Monster->GetVisitKind() == EMonsterVisit::Hand);
	Moment.bGrip = Director->IsGripped();
	Moment.bFinal = Director->IsNightFinal();
	return Moment;
}

void AUnmooredPlayerController::ShowTutor()
{
	TutorText.Reset();
	bTutorVisible = false;
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	const UWatchDirector* Director = GetWorld()->GetSubsystem<UWatchDirector>();
	const bool bStarted = Director->GetPhase() != EWatchPhase::Summary || Director->GetEndReason() != EWatchEnd::None;  // не меню
	if (!TutorLine.IsValid() || !Data->IsLoaded() || !bStarted || !GetGameInstance()->GetSubsystem<UProgressSave>()->IsTutorial())
	{
		if (TutorLine.IsValid())
		{
			TutorLine->Clear();
		}
		TutorShown = ETutorStep::None;
		return;
	}
	const FTutorialData& Tutorial = Data->GetTutorial();
	const double Now = GetWorld()->GetRealTimeSeconds();

	// Сделанный шаг держится с галочкой, потом — следующий.
	if (Now < TutorDoneUntil)
	{
		return;
	}

	// Не говорить поверх сцен и реплик: сцена держит управление (кроме выбора в финале), открыт экран, печатается
	// утреннее объявление, звучит реплика (кроме шёпота монстра: урок замирания нужен именно тогда, а строка — вверху).
	const UCutsceneSystem* Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	const bool bQuiet = Screen != EScreen::None || (Cutscene->IsBlocking() && !Cutscene->IsChoiceOpen()) || Director->GetPhase() == EWatchPhase::Wake;
	const bool bSpeaking = Sound && !Sound->GetSpoken().IsEmpty();
	const FTutorMoment Moment = MakeTutorMoment();

	// Шаг на экране сделан: запомнить, отметить тихим звуком и галочкой. Пояснение — прочитано за ReadSeconds.
	if (TutorShown != ETutorStep::None)
	{
		const ETutorKind Kind = GetTutorKind(TutorShown);
		const bool bDone = Kind == ETutorKind::Info ? TutorShownSeconds >= Tutorial.ReadSeconds : IsTutorStepDone(TutorShown, Moment);
		if (bDone)
		{
			if (Kind != ETutorKind::Again)
			{
				Learned.Add(TutorShown);
			}
			TutorShown = ETutorStep::None;
			if (!bQuiet && !bSpeaking && (Kind == ETutorKind::Action || Kind == ETutorKind::Again))
			{
				TutorLine->Done();
				if (Sound)
				{
					Sound->PlayChime();
				}
				TutorDoneUntil = Now + Tutorial.DoneSeconds;
				return;
			}
		}
	}

#if !UE_BUILD_SHIPPING
	// -TutorFrom=<шаг> — кадры проверки: уроки вахты до этого шага считаются пройденными.
	FString From;
	if (Learned.IsEmpty() && FParse::Value(FCommandLine::Get(), TEXT("TutorFrom="), From))
	{
		for (const ETutorStep Lesson : Director->GetWatch().Lessons)
		{
			if (StaticEnum<ETutorStep>()->GetNameStringByValue(int64(Lesson)) == From)
			{
				break;
			}
			Learned.Add(Lesson);
		}
	}
#endif
	LearnDoneSteps(Tutorial.Notes, Director->GetWatch().Lessons, Moment, Learned);
	ETutorStep Step = FindTutorStep(Tutorial.Notes, Director->GetWatch().Lessons, Moment, Learned);
	// Пояснение на экране дочитывается, даже если его повод прошёл (огонёк в иллюминаторе погас); перебивает его только шаг-состояние (монстр рядом).
	const bool bStateStep = Step != ETutorStep::None && GetTutorKind(Step) == ETutorKind::State;
	if (TutorShown != ETutorStep::None && GetTutorKind(TutorShown) == ETutorKind::Info && !bStateStep)
	{
		Step = TutorShown;
	}
	const ETutorStep LineStep = GetTutorLineStep(Step, Moment);
	const FTutorStepData* Line = Tutorial.Steps.FindByPredicate([LineStep](const FTutorStepData& Other) { return Other.Step == LineStep; });
	if (bQuiet || (bSpeaking && !bStateStep) || !Line)
	{
		TutorLine->SetHidden(true);
		TutorShown = Line ? TutorShown : ETutorStep::None;
		return;
	}
	if (Step != TutorShown || LineStep != TutorLineShown)
	{
		if (Step != TutorShown)
		{
			TutorShownSeconds = 0;
			if (Step == ETutorStep::Passed && Sound)
			{
				Sound->PlayChime();  // замер — и он ушёл: это тоже сделанный шаг
			}
		}
		TutorShown = Step;
		TutorLineShown = LineStep;
		TutorLine->Show(Line->Tag, Line->Text, Tutorial.CharsPerSecond);
#if !UE_BUILD_SHIPPING
		UE_LOG(LogUnmoored, Display, TEXT("Tutor: %s"), *StaticEnum<ETutorStep>()->GetNameStringByValue(int64(LineStep)));  // кадры проверки: ход обучения
#endif
		TutorRepeatedAt = Now;
	}
	TutorLine->SetHidden(false);
	bTutorVisible = true;
	TutorShownSeconds += FApp::GetDeltaTime() * FMath::Min(GetWorldSettings()->GetEffectiveTimeDilation(), 1.f);  // время остановлено (-AutoStop) — строка не дочитывается
	TutorText = Line->Tag + TEXT(": ") + Line->Text;

	// Застрял: дольше IdleHintSeconds ничего не делает — строка вспыхивает и печатается снова (и снова через столько же).
	const float IdleSeconds = Data->GetBalance().IdleHintSeconds;
	const ETutorKind Kind = GetTutorKind(Step);
	if ((Kind == ETutorKind::Action || Kind == ETutorKind::Again) && GetIdleSeconds() >= IdleSeconds && Now - TutorRepeatedAt >= IdleSeconds)
	{
		TutorLine->Repeat();
		TutorRepeatedAt = Now;
	}
}
