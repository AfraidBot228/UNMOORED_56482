#include "UI/MenuFlow.h"

#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/OutputDevice.h"

namespace
{
	const TCHAR* Russian = TEXT("ru");
	const TCHAR* English = TEXT("en");

	// Где в списке выбранное устройство вывода; INDEX_NONE — «Как в системе»: не выбрано, пропало или списка ещё нет.
	int32 FindChosenDevice(const FMenuFlow& Flow)
	{
		return Flow.Devices ? FindOutputDevice(*Flow.Devices, Flow.Settings.OutputDevice) : INDEX_NONE;
	}

	FString GetChosenDeviceName(const FMenuFlow& Flow, const FMenuData& Texts)
	{
		const int32 Chosen = FindChosenDevice(Flow);
		return Chosen != INDEX_NONE ? (*Flow.Devices)[Chosen].Name : Texts.OutputSystem;
	}
}

void FMenuFlow::OpenMain(bool bCalibrate, bool bAdvice)
{
	bPause = false;
	Return = EMenuScreen::Main;
	bCalibrateFromSettings = false;
	bAdviceNext = bAdvice;
	Screen = bCalibrate ? EMenuScreen::Calibrate : (bAdvice ? EMenuScreen::Advice : EMenuScreen::Main);
}

void FMenuFlow::OpenPause()
{
	bPause = true;
	Return = EMenuScreen::Pause;
	bCalibrateFromSettings = false;
	Screen = EMenuScreen::Pause;
}

EMenuCommand FMenuFlow::Press(EMenuItem Item)
{
	switch (Screen)
	{
	case EMenuScreen::Calibrate:
		if (Item == EMenuItem::Done)
		{
			// Яркость подобрана: при следующих запусках калибровки не будет.
			Settings.bCalibrated = true;
			bSettingsChanged = true;
			Screen = bCalibrateFromSettings ? EMenuScreen::Settings : (bAdviceNext ? EMenuScreen::Advice : EMenuScreen::Main);
			bCalibrateFromSettings = false;
		}
		break;

	case EMenuScreen::Advice:
		if (Item == EMenuItem::Done)
		{
			Screen = EMenuScreen::Main;
		}
		break;

	case EMenuScreen::Main:
		if (Item == EMenuItem::Continue && bVoyage)
		{
			Screen = EMenuScreen::Closed;
			return EMenuCommand::Continue;
		}
		if (Item == EMenuItem::NewGame)
		{
			// Рейс есть — сначала спросить: новая игра его сотрёт.
			if (bVoyage)
			{
				Screen = EMenuScreen::ConfirmNew;
				break;
			}
			Screen = EMenuScreen::Closed;
			return EMenuCommand::NewGame;
		}
		if (Item == EMenuItem::Settings)
		{
			Return = EMenuScreen::Main;
			Screen = EMenuScreen::Settings;
		}
		else if (Item == EMenuItem::Quit)
		{
			Screen = EMenuScreen::ConfirmQuit;
		}
		break;

	case EMenuScreen::Pause:
		if (Item == EMenuItem::Resume)
		{
			Screen = EMenuScreen::Closed;
			return EMenuCommand::Resume;
		}
		if (Item == EMenuItem::Settings)
		{
			Return = EMenuScreen::Pause;
			Screen = EMenuScreen::Settings;
		}
		else if (Item == EMenuItem::Leave)
		{
			Screen = EMenuScreen::ConfirmLeave;
		}
		break;

	case EMenuScreen::Settings:
		switch (Item)
		{
		case EMenuItem::Language:
			Language = Language == Russian ? English : Russian;
			bLanguageChanged = true;
			break;
		case EMenuItem::Tutorial:
			bTutorial = !bTutorial;
			bTutorialChanged = true;
			break;
		case EMenuItem::Difficulty:
			Settings.Difficulty = (FMath::Clamp(Settings.Difficulty, 0, DifficultyCount - 1) + 1) % DifficultyCount;  // лёгкая → средняя → тяжёлая → лёгкая
			bSettingsChanged = true;
			break;
		case EMenuItem::Psx:
			Settings.bPsx = !Settings.bPsx;
			bSettingsChanged = true;
			break;
		case EMenuItem::Output:
		{
			// Следующее устройство: «Как в системе» → первое → … → последнее → снова «Как в системе».
			const int32 Next = FindChosenDevice(*this) + 1;
			const FString Chosen = Devices && Devices->IsValidIndex(Next) ? (*Devices)[Next].DeviceId : FString();
			bSettingsChanged |= Chosen != Settings.OutputDevice;
			Settings.OutputDevice = Chosen;
			break;
		}
		case EMenuItem::Calibrate:
			bCalibrateFromSettings = true;
			Screen = EMenuScreen::Calibrate;
			break;
		case EMenuItem::Back:
			Screen = Return;
			break;
		default:
			break;
		}
		break;

	case EMenuScreen::ConfirmNew:
		if (Item == EMenuItem::Yes)
		{
			Screen = EMenuScreen::Closed;
			return EMenuCommand::NewGame;
		}
		Screen = Item == EMenuItem::No ? EMenuScreen::Main : Screen;
		break;

	case EMenuScreen::ConfirmQuit:
		if (Item == EMenuItem::Yes)
		{
			return EMenuCommand::QuitGame;
		}
		Screen = Item == EMenuItem::No ? EMenuScreen::Main : Screen;
		break;

	case EMenuScreen::ConfirmLeave:
		if (Item == EMenuItem::Yes)
		{
			return EMenuCommand::LeaveToMenu;
		}
		Screen = Item == EMenuItem::No ? EMenuScreen::Pause : Screen;
		break;

	default:
		break;
	}
	return EMenuCommand::None;
}

EMenuCommand FMenuFlow::PressDevice(EMenuItem Button)
{
	// Калибровка яркости закрывает прибор целиком: пока она открыта, его кнопки молчат.
	if (!bPause || Screen == EMenuScreen::Closed || Screen == EMenuScreen::Calibrate)
	{
		return EMenuCommand::None;
	}
	switch (Button)
	{
	case EMenuItem::Resume:
		Screen = EMenuScreen::Closed;
		return EMenuCommand::Resume;
	case EMenuItem::Settings:
		Return = EMenuScreen::Pause;
		Screen = Screen == EMenuScreen::Settings ? EMenuScreen::Pause : EMenuScreen::Settings;
		break;
	case EMenuItem::Leave:
		Screen = Screen == EMenuScreen::ConfirmLeave ? EMenuScreen::Pause : EMenuScreen::ConfirmLeave;
		break;
	default:
		break;
	}
	return EMenuCommand::None;
}

void FMenuFlow::Slide(EMenuItem Item, float Share)
{
	if (Screen != EMenuScreen::Settings && Screen != EMenuScreen::Calibrate)
	{
		return;
	}
	float* Value = Item == EMenuItem::Master ? &Settings.Master : Item == EMenuItem::Music ? &Settings.Music : Item == EMenuItem::Effects ? &Settings.Effects
		: Item == EMenuItem::Brightness ? &Settings.Brightness : Item == EMenuItem::LookSpeed ? &Settings.LookSpeed : nullptr;
	const float Set = FMath::Clamp(Share, 0.f, 1.f);
	if (Value && *Value != Set)
	{
		*Value = Set;
		bSettingsChanged = true;
	}
}

EMenuCommand FMenuFlow::Back()
{
	switch (Screen)
	{
	case EMenuScreen::Calibrate:
		// Из настроек калибровку можно закрыть; при первом запуске её проходят.
		return bCalibrateFromSettings ? Press(EMenuItem::Done) : EMenuCommand::None;
	case EMenuScreen::Advice:       return Press(EMenuItem::Done);
	case EMenuScreen::Pause:        return Press(EMenuItem::Resume);
	case EMenuScreen::Settings:     return Press(EMenuItem::Back);
	case EMenuScreen::ConfirmNew:
	case EMenuScreen::ConfirmQuit:
	case EMenuScreen::ConfirmLeave: return Press(EMenuItem::No);
	default:                        return EMenuCommand::None;  // главное меню клавишей не закрыть
	}
}

FMenuPage MakeMenuPage(const FMenuFlow& Flow, const FMenuData& Texts)
{
	FMenuPage Page;
	Page.Screen = Flow.Screen;
	const auto Button = [&Page](EMenuItem Item, const FString& Label) -> FMenuRow&
	{
		FMenuRow Row;
		Row.Item = Item;
		Row.Label = Label;
		return Page.Rows.Add_GetRef(Row);
	};
	const auto Value = [&Button](EMenuItem Item, const FString& Label, const FString& Chosen, bool bOff = false)
	{
		FMenuRow& Row = Button(Item, Label);
		Row.Kind = EMenuRowKind::Value;
		Row.Value = Chosen;
		Row.bOff = bOff;
	};
	const auto Slider = [&Button](EMenuItem Item, const FString& Label, float Share)
	{
		FMenuRow& Row = Button(Item, Label);
		Row.Kind = EMenuRowKind::Slider;
		Row.Share = Share;
		Row.Value = FString::Printf(TEXT("%d"), FMath::RoundToInt32(Share * 100));
	};

	switch (Flow.Screen)
	{
	case EMenuScreen::Main:
		// Есть рейс — большая кнопка «Продолжить» с названием его вахты; нет — большая «Новая игра».
		Page.Title = Texts.Title;
		if (Flow.bVoyage)
		{
			FMenuRow& Continue = Button(EMenuItem::Continue, Texts.Continue);
			Continue.bBig = true;
			Continue.Note = Flow.VoyageTitle;
		}
		Button(EMenuItem::NewGame, Texts.NewGame).bBig = !Flow.bVoyage;
		Button(EMenuItem::Settings, Texts.Settings);
		Button(EMenuItem::Quit, Texts.Quit).bSmall = true;
		break;

	case EMenuScreen::Pause:
		Page.Title = Texts.PauseTitle;
		Page.Body = Texts.PauseNote;
		Button(EMenuItem::Resume, Texts.Resume);
		Button(EMenuItem::Settings, Texts.PauseSettings);
		Button(EMenuItem::Leave, Texts.PauseLeave);
		break;

	case EMenuScreen::Settings:
		Page.Title = Texts.Settings;
		Value(EMenuItem::Language, Texts.Language, Flow.Language == Russian ? Texts.LanguageRu : Texts.LanguageEn);
		// Посреди вахты язык только запоминается: сменится он с началом следующей.
		Page.Rows.Last().Note = Flow.bPause && Flow.Language != Flow.ActiveLanguage ? Texts.LanguageLater : FString();
		Value(EMenuItem::Tutorial, Texts.Tutorial, Flow.bTutorial ? Texts.On : Texts.Off, !Flow.bTutorial);
		Value(EMenuItem::Difficulty, Texts.Difficulty, Texts.DifficultyLevels.IsValidIndex(Flow.Settings.Difficulty) ? Texts.DifficultyLevels[Flow.Settings.Difficulty] : FString());
		Slider(EMenuItem::Master, Texts.Master, Flow.Settings.Master);
		Slider(EMenuItem::Music, Texts.Music, Flow.Settings.Music);
		Slider(EMenuItem::Effects, Texts.Effects, Flow.Settings.Effects);
		Value(EMenuItem::Output, Texts.OutputDevice, GetChosenDeviceName(Flow, Texts));
		Slider(EMenuItem::Brightness, Texts.Brightness, Flow.Settings.Brightness);
		Button(EMenuItem::Calibrate, Texts.Calibrate);
		Value(EMenuItem::Psx, Texts.Psx, Flow.Settings.bPsx ? Texts.On : Texts.Off, !Flow.Settings.bPsx);
		Slider(EMenuItem::LookSpeed, Texts.LookSpeed, Flow.Settings.LookSpeed);
		Button(EMenuItem::Back, Texts.Back);
		break;

	case EMenuScreen::Calibrate:
		Page.Title = Texts.Brightness;
		Page.Body = Texts.CalibrateText;
		Slider(EMenuItem::Brightness, Texts.Brightness, Flow.Settings.Brightness);
		Button(EMenuItem::Done, Texts.Done);
		break;

	case EMenuScreen::ConfirmNew:
		Page.Title = Texts.ConfirmNewTitle;
		Page.Body = Texts.ConfirmNewText;
		Button(EMenuItem::Yes, Texts.ConfirmNewYes);
		Button(EMenuItem::No, Texts.Cancel);
		break;

	case EMenuScreen::ConfirmQuit:
		Page.Title = Texts.ConfirmQuitTitle;
		Page.Body = Flow.bVoyage ? Texts.ConfirmQuitText : FString();
		Button(EMenuItem::Yes, Texts.ConfirmYes);
		Button(EMenuItem::No, Texts.ConfirmNo);
		break;

	case EMenuScreen::ConfirmLeave:
		Page.Title = Texts.ConfirmLeaveTitle;
		Page.Body = Texts.ConfirmLeaveText;
		Button(EMenuItem::Yes, Texts.ConfirmYes);
		Button(EMenuItem::No, Texts.ConfirmNo);
		break;

	default:
		break;
	}
	return Page;
}

#if !UE_BUILD_SHIPPING
EMenuItem ReadMenuItemKey(const TCHAR* Key)
{
	static const TCHAR* Names[] = { TEXT("None"), TEXT("Continue"), TEXT("NewGame"), TEXT("Settings"), TEXT("Quit"), TEXT("Resume"), TEXT("Leave"),
		TEXT("Yes"), TEXT("No"), TEXT("Language"), TEXT("Tutorial"), TEXT("Difficulty"), TEXT("Master"), TEXT("Music"), TEXT("Effects"), TEXT("Output"), TEXT("Brightness"),
		TEXT("Calibrate"), TEXT("Psx"), TEXT("LookSpeed"), TEXT("Back"), TEXT("Done") };
	static_assert(UE_ARRAY_COUNT(Names) == int32(EMenuItem::Done) + 1, "a name for every EMenuItem");
	FString Name;
	if (FParse::Value(FCommandLine::Get(), Key, Name))
	{
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Names); ++Index)
		{
			if (Name == Names[Index])
			{
				return EMenuItem(Index);
			}
		}
	}
	return EMenuItem::None;
}
#endif
