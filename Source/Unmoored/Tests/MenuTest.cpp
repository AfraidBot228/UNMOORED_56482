#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Bridge/ShipHull.h"
#include "Menu/MenuVoyage.h"
#include "Misc/AutomationTest.h"
#include "Sound/OutputDevice.h"
#include "UI/MenuFlow.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const FMenuRow* FindRow(const FMenuPage& Page, EMenuItem Item)
	{
		return Page.Rows.FindByPredicate([Item](const FMenuRow& Row) { return Row.Item == Item; });
	}
}

// Ход меню на настоящих текстах menu.json: запуск (калибровка → совет → меню), новая игра и «Продолжить», подтверждения,
// настройки, меню паузы с кнопками прибора, Esc.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMenuFlowTest, "Unmoored.UI.MenuFlow", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMenuFlowTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Game data loads"), Data->Load()))
	{
		return false;
	}
	const FMenuData& Texts = Data->GetMenu();

	// 1. Первый запуск: калибровка яркости (её не обойти), потом совет, потом меню.
	FMenuFlow Flow;
	Flow.Language = Flow.ActiveLanguage = TEXT("ru");
	Flow.OpenMain(true, true);
	TestTrue(TEXT("The first launch starts with the brightness calibration"), Flow.Screen == EMenuScreen::Calibrate);
	TestTrue(TEXT("Esc does not skip the first calibration"), Flow.Back() == EMenuCommand::None && Flow.Screen == EMenuScreen::Calibrate);
	Flow.Slide(EMenuItem::Brightness, 0.7f);
	TestEqual(TEXT("The slider sets the brightness"), Flow.Settings.Brightness, 0.7f);
	TestTrue(TEXT("The change is reported"), Flow.bSettingsChanged);
	FMenuPage Page = MakeMenuPage(Flow, Texts);
	TestTrue(TEXT("The calibration has a slider and a button"), FindRow(Page, EMenuItem::Brightness) && FindRow(Page, EMenuItem::Done));
	Flow.Press(EMenuItem::Done);
	TestTrue(TEXT("The calibration is remembered"), Flow.Settings.bCalibrated);
	TestTrue(TEXT("The headphones advice goes after the calibration"), Flow.Screen == EMenuScreen::Advice);
	Flow.Press(EMenuItem::Done);
	TestTrue(TEXT("The menu goes after the advice"), Flow.Screen == EMenuScreen::Main);
	Flow.OpenMain(false, false);
	TestTrue(TEXT("The next launch opens the menu at once"), Flow.Screen == EMenuScreen::Main);
	TestTrue(TEXT("Esc does not close the main menu"), Flow.Back() == EMenuCommand::None && Flow.Screen == EMenuScreen::Main);

	// 2. Рейса нет: большая кнопка — «Новая игра», она начинает сразу.
	Page = MakeMenuPage(Flow, Texts);
	TestNull(TEXT("There is no Continue without a voyage"), FindRow(Page, EMenuItem::Continue));
	TestTrue(TEXT("New game is the big button"), FindRow(Page, EMenuItem::NewGame) && FindRow(Page, EMenuItem::NewGame)->bBig);
	TestTrue(TEXT("Quit is the small one"), FindRow(Page, EMenuItem::Quit) && FindRow(Page, EMenuItem::Quit)->bSmall);
	TestTrue(TEXT("New game starts at once"), Flow.Press(EMenuItem::NewGame) == EMenuCommand::NewGame && Flow.Screen == EMenuScreen::Closed);

	// 3. Рейс есть: большая — «Продолжить» с названием вахты; новая игра спрашивает подтверждения.
	Flow.bVoyage = true;
	Flow.VoyageTitle = TEXT("НОЧЬ 2");
	Flow.OpenMain(false, false);
	Page = MakeMenuPage(Flow, Texts);
	TestTrue(TEXT("Continue is the first and the big button"), Page.Rows.Num() > 0 && Page.Rows[0].Item == EMenuItem::Continue && Page.Rows[0].bBig);
	TestEqual(TEXT("Continue names the watch"), Page.Rows[0].Note, FString(TEXT("НОЧЬ 2")));
	TestFalse(TEXT("New game is not the big button any more"), FindRow(Page, EMenuItem::NewGame)->bBig);
	TestTrue(TEXT("New game asks first"), Flow.Press(EMenuItem::NewGame) == EMenuCommand::None && Flow.Screen == EMenuScreen::ConfirmNew);
	Page = MakeMenuPage(Flow, Texts);
	TestEqual(TEXT("The question says the voyage will be erased"), Page.Body, Texts.ConfirmNewText);
	Flow.Press(EMenuItem::No);
	TestTrue(TEXT("No returns to the menu"), Flow.Screen == EMenuScreen::Main);
	Flow.Press(EMenuItem::NewGame);
	TestTrue(TEXT("Yes starts a new game"), Flow.Press(EMenuItem::Yes) == EMenuCommand::NewGame);
	Flow.OpenMain(false, false);
	TestTrue(TEXT("Continue continues"), Flow.Press(EMenuItem::Continue) == EMenuCommand::Continue && Flow.Screen == EMenuScreen::Closed);

	// 4. Выход из игры — с подтверждением; Esc — отказ.
	Flow.OpenMain(false, false);
	Flow.Press(EMenuItem::Quit);
	TestTrue(TEXT("Quit asks first"), Flow.Screen == EMenuScreen::ConfirmQuit);
	TestEqual(TEXT("With a voyage the question says where it is saved"), MakeMenuPage(Flow, Texts).Body, Texts.ConfirmQuitText);
	Flow.Back();
	TestTrue(TEXT("Esc refuses"), Flow.Screen == EMenuScreen::Main);
	Flow.Press(EMenuItem::Quit);
	TestTrue(TEXT("Yes quits the game"), Flow.Press(EMenuItem::Yes) == EMenuCommand::QuitGame);

	// 5. Настройки из главного меню: всё на месте, меняется сразу, ползунки не выходят за края.
	Flow.OpenMain(false, false);
	Flow.bSettingsChanged = false;
	Flow.Press(EMenuItem::Settings);
	TestTrue(TEXT("Settings open"), Flow.Screen == EMenuScreen::Settings);
	Page = MakeMenuPage(Flow, Texts);
	for (const EMenuItem Item : { EMenuItem::Language, EMenuItem::Tutorial, EMenuItem::Difficulty, EMenuItem::Master, EMenuItem::Music, EMenuItem::Effects, EMenuItem::Output,
		EMenuItem::Brightness, EMenuItem::Calibrate, EMenuItem::Psx, EMenuItem::LookSpeed, EMenuItem::Back })
	{
		TestNotNull(TEXT("Settings have every row"), FindRow(Page, Item));
	}
	TestTrue(TEXT("In the main menu the language changes at once: no note"), FindRow(Page, EMenuItem::Language)->Note.IsEmpty());
	Flow.Press(EMenuItem::Language);
	TestTrue(TEXT("The language switches"), Flow.Language == TEXT("en") && Flow.bLanguageChanged);
	Flow.Press(EMenuItem::Language);
	TestEqual(TEXT("And switches back"), Flow.Language, FString(TEXT("ru")));
	const bool bTutorial = Flow.bTutorial;
	Flow.Press(EMenuItem::Tutorial);
	TestTrue(TEXT("The tutorial switches"), Flow.bTutorial != bTutorial && Flow.bTutorialChanged);
	// Сложность: по умолчанию средняя; щелчок — следующая по кругу, страница пишет её название.
	TestEqual(TEXT("The difficulty is medium by default"), Flow.Settings.Difficulty, 1);
	TestEqual(TEXT("The page names the difficulty"), FindRow(Page, EMenuItem::Difficulty)->Value, Texts.DifficultyLevels[1]);
	Flow.Press(EMenuItem::Difficulty);
	TestTrue(TEXT("The difficulty goes up to hard"), Flow.Settings.Difficulty == 2 && Flow.bSettingsChanged);
	Flow.Press(EMenuItem::Difficulty);
	TestEqual(TEXT("After hard comes easy"), Flow.Settings.Difficulty, 0);
	Flow.Press(EMenuItem::Difficulty);
	TestEqual(TEXT("And medium again"), Flow.Settings.Difficulty, 1);
	Flow.bSettingsChanged = false;
	Flow.Press(EMenuItem::Psx);
	TestTrue(TEXT("The PSX filter switches"), !Flow.Settings.bPsx && Flow.bSettingsChanged);
	Page = MakeMenuPage(Flow, Texts);
	TestTrue(TEXT("A switch set to off is marked off: its value is dimmer"), FindRow(Page, EMenuItem::Psx)->bOff && FindRow(Page, EMenuItem::Tutorial)->bOff == !Flow.bTutorial);
	TestFalse(TEXT("The language is never off"), FindRow(Page, EMenuItem::Language)->bOff);
	Flow.Slide(EMenuItem::Master, 0.3f);
	Flow.Slide(EMenuItem::Music, 1.7f);
	Flow.Slide(EMenuItem::LookSpeed, -2.f);
	TestEqual(TEXT("The volume follows the slider"), Flow.Settings.Master, 0.3f);
	TestEqual(TEXT("A slider does not go beyond its right end"), Flow.Settings.Music, 1.f);
	TestEqual(TEXT("Nor beyond its left end"), Flow.Settings.LookSpeed, 0.f);
	TestEqual(TEXT("The page shows the slider"), FindRow(MakeMenuPage(Flow, Texts), EMenuItem::Master)->Share, 0.3f);
	Flow.Press(EMenuItem::Calibrate);
	TestTrue(TEXT("The calibration opens from the settings"), Flow.Screen == EMenuScreen::Calibrate);
	Flow.Back();
	TestTrue(TEXT("And closes back into them"), Flow.Screen == EMenuScreen::Settings);
	Flow.Press(EMenuItem::Back);
	TestTrue(TEXT("Back returns to the menu"), Flow.Screen == EMenuScreen::Main);
	Flow.Slide(EMenuItem::Master, 0.9f);
	TestEqual(TEXT("Sliders do nothing outside the settings"), Flow.Settings.Master, 0.3f);

	// 5б. Устройство вывода: «Как в системе» есть всегда, даже пока списка нет; щелчок — следующее устройство по кругу;
	// выбранное пропало (наушники выдернули) — снова «Как в системе», а следующий щелчок начинает список сначала.
	Flow.Press(EMenuItem::Settings);
	Flow.Settings.OutputDevice.Reset();
	Flow.Devices = nullptr;
	Page = MakeMenuPage(Flow, Texts);
	const FMenuRow* Output = FindRow(Page, EMenuItem::Output);
	TestTrue(TEXT("Without a list the output row is there and plays through the system device"), Output && Output->Kind == EMenuRowKind::Value && Output->Value == Texts.OutputSystem);
	Flow.bSettingsChanged = false;
	Flow.Press(EMenuItem::Output);
	TestTrue(TEXT("Without a list a click keeps the system device"), Flow.Settings.OutputDevice.IsEmpty() && !Flow.bSettingsChanged);
	TArray<FAudioOutputDeviceInfo> Devices;
	for (const TCHAR* Name : { TEXT("Динамики (Realtek(R) Audio)"), TEXT("Headphones (USB Audio Device)") })
	{
		FAudioOutputDeviceInfo& Device = Devices.AddDefaulted_GetRef();
		Device.Name = Name;
		Device.DeviceId = FString::Printf(TEXT("{0.0.0.00000000}.{%d}"), Devices.Num());
	}
	Flow.Devices = &Devices;
	TestEqual(TEXT("Nothing chosen: the system device"), FindRow(MakeMenuPage(Flow, Texts), EMenuItem::Output)->Value, Texts.OutputSystem);
	Flow.Press(EMenuItem::Output);
	TestTrue(TEXT("A click chooses the first device"), Flow.Settings.OutputDevice == Devices[0].DeviceId && Flow.bSettingsChanged);
	TestEqual(TEXT("The row shows its name"), FindRow(MakeMenuPage(Flow, Texts), EMenuItem::Output)->Value, Devices[0].Name);
	Flow.Press(EMenuItem::Output);
	TestEqual(TEXT("The next click chooses the next device"), Flow.Settings.OutputDevice, Devices[1].DeviceId);
	Flow.Press(EMenuItem::Output);
	TestTrue(TEXT("After the last one the system device comes again"), Flow.Settings.OutputDevice.IsEmpty());
	Flow.Press(EMenuItem::Output);
	Flow.Press(EMenuItem::Output);
	Devices.RemoveAt(1);
	TestEqual(TEXT("The chosen device is gone: the row shows the system device"), FindRow(MakeMenuPage(Flow, Texts), EMenuItem::Output)->Value, Texts.OutputSystem);
	TestEqual(TEXT("A gone device is not found: the sound goes to the system device"), FindOutputDevice(Devices, Flow.Settings.OutputDevice), INDEX_NONE);
	TestEqual(TEXT("Nothing chosen is not found either"), FindOutputDevice(Devices, FString()), INDEX_NONE);
	Flow.Press(EMenuItem::Output);
	TestEqual(TEXT("From a gone device a click starts the list from the top"), Flow.Settings.OutputDevice, Devices[0].DeviceId);
	Flow.Settings.OutputDevice.Reset();
	Flow.Devices = nullptr;
	Flow.Press(EMenuItem::Back);

	// 6. Меню паузы: кнопки прибора работают с любой страницы; Esc — назад, со страницы паузы — снять её.
	Flow.OpenPause();
	TestTrue(TEXT("The pause opens"), Flow.Screen == EMenuScreen::Pause && Flow.bPause);
	Flow.PressDevice(EMenuItem::Settings);
	TestTrue(TEXT("The device button opens the settings"), Flow.Screen == EMenuScreen::Settings);
	Flow.Press(EMenuItem::Language);
	Page = MakeMenuPage(Flow, Texts);
	TestEqual(TEXT("In the pause the language waits for the next watch"), FindRow(Page, EMenuItem::Language)->Note, Texts.LanguageLater);
	Flow.Press(EMenuItem::Language);
	TestTrue(TEXT("The same language again: nothing to wait for"), FindRow(MakeMenuPage(Flow, Texts), EMenuItem::Language)->Note.IsEmpty());
	Flow.Press(EMenuItem::Calibrate);
	TestTrue(TEXT("The device is silent under the calibration"), Flow.PressDevice(EMenuItem::Resume) == EMenuCommand::None && Flow.Screen == EMenuScreen::Calibrate);
	Flow.Press(EMenuItem::Done);
	TestTrue(TEXT("The calibration returns to the settings of the pause"), Flow.Screen == EMenuScreen::Settings);
	Flow.PressDevice(EMenuItem::Settings);
	TestTrue(TEXT("The same button closes the settings"), Flow.Screen == EMenuScreen::Pause);
	Flow.PressDevice(EMenuItem::Leave);
	TestTrue(TEXT("Leaving asks first"), Flow.Screen == EMenuScreen::ConfirmLeave);
	TestEqual(TEXT("The question says the progress of the watch is lost"), MakeMenuPage(Flow, Texts).Body, Texts.ConfirmLeaveText);
	TestTrue(TEXT("Esc refuses"), Flow.Back() == EMenuCommand::None && Flow.Screen == EMenuScreen::Pause);
	Flow.PressDevice(EMenuItem::Leave);
	Flow.PressDevice(EMenuItem::Leave);
	TestTrue(TEXT("The same button takes the question away"), Flow.Screen == EMenuScreen::Pause);
	Flow.PressDevice(EMenuItem::Leave);
	TestTrue(TEXT("Yes leaves to the main menu"), Flow.Press(EMenuItem::Yes) == EMenuCommand::LeaveToMenu);
	Flow.OpenPause();
	Flow.PressDevice(EMenuItem::Settings);
	TestTrue(TEXT("Esc in the settings goes back to the pause page"), Flow.Back() == EMenuCommand::None && Flow.Screen == EMenuScreen::Pause);
	TestTrue(TEXT("Esc on the pause page resumes the game"), Flow.Back() == EMenuCommand::Resume && Flow.Screen == EMenuScreen::Closed);
	Flow.OpenPause();
	Flow.PressDevice(EMenuItem::Settings);
	TestTrue(TEXT("Resume works from any page"), Flow.PressDevice(EMenuItem::Resume) == EMenuCommand::Resume && Flow.Screen == EMenuScreen::Closed);
	TestTrue(TEXT("A closed menu ignores the device"), Flow.PressDevice(EMenuItem::Settings) == EMenuCommand::None && Flow.Screen == EMenuScreen::Closed);
	return true;
}

// Главное меню — рейс судна на настоящем menu.json: этап по прогрессу, чем дальше — тем тревожнее; судно идёт по курсу,
// вещи появляются далеко впереди и убираются позади; монстр приходит по порядку (лампа, стоп, темнота), виден только
// без света и на стоящем судне, не перескакивает, появляется и исчезает под водой; слышит мышь; после концовок — своё.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMenuVoyageTest, "Unmoored.Menu.Voyage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMenuVoyageTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Game data loads"), Data->Load()))
	{
		return false;
	}
	const FMenuData& Menu = Data->GetMenu();
	const auto StageOf = [&Menu](const TCHAR* Id) { return Menu.Stages.IndexOfByPredicate([Id](const FMenuStageData& Stage) { return Stage.Id == Id; }); };
	const float Step = 0.05f;

	// 1. Этап — по прогрессу: рейс идёт — по его вахте; рейса нет, а концовка была — её этап.
	TestEqual(TEXT("A new player sees the first stage"), UMenuVoyage::ChooseStage(Menu, false, 0, FString()), StageOf(TEXT("first")));
	TestEqual(TEXT("Day 1 is the first stage"), UMenuVoyage::ChooseStage(Menu, true, 0, FString()), StageOf(TEXT("first")));
	TestEqual(TEXT("Day 2 is uneasy"), UMenuVoyage::ChooseStage(Menu, true, 2, FString()), StageOf(TEXT("uneasy")));
	TestEqual(TEXT("Night 3 is dark"), UMenuVoyage::ChooseStage(Menu, true, 5, FString()), StageOf(TEXT("dark")));
	TestEqual(TEXT("The last night is the last stage"), UMenuVoyage::ChooseStage(Menu, true, 9, FString()), StageOf(TEXT("last")));
	for (const TCHAR* Ending : { TEXT("escape"), TEXT("infinity"), TEXT("awakening") })
	{
		TestEqual(TEXT("After an ending the menu is its own"), UMenuVoyage::ChooseStage(Menu, false, 0, Ending), StageOf(Ending));
	}
	TestEqual(TEXT("A new voyage after an ending is a voyage again"), UMenuVoyage::ChooseStage(Menu, true, 2, TEXT("infinity")), StageOf(TEXT("uneasy")));
	TestEqual(TEXT("An unknown ending changes nothing"), UMenuVoyage::ChooseStage(Menu, false, 0, TEXT("no_such_ending")), StageOf(TEXT("first")));

	// 2. Чем дальше рейс, тем хуже погода, темнее кадр, больше вещей в море и чаще приходит монстр.
	TArray<FMenuStageData> Voyage = Menu.Stages.FilterByPredicate([](const FMenuStageData& Stage) { return Stage.Ending.IsEmpty(); });
	Voyage.Sort([](const FMenuStageData& A, const FMenuStageData& B) { return A.FromWatch < B.FromWatch; });
	for (int32 Index = 1; Index < Voyage.Num(); ++Index)
	{
		const FMenuStageData& Earlier = Voyage[Index - 1];
		const FMenuStageData& Later = Voyage[Index];
		TestTrue(TEXT("The weather gets worse"), Later.Rain >= Earlier.Rain && Later.Wind >= Earlier.Wind && Later.Mist >= Earlier.Mist);
		TestTrue(TEXT("The frame gets darker"), Later.Dark >= Earlier.Dark);
		TestTrue(TEXT("The sea gets more crowded"), Later.PropChance >= Earlier.PropChance && Later.CellCm <= Earlier.CellCm);
		TestTrue(TEXT("The monster comes more often"), Later.BoardFirstSeconds <= Earlier.BoardFirstSeconds && Later.BoardGapSeconds <= Earlier.BoardGapSeconds);
		TestTrue(TEXT("The creature hides behind buoys more often"), Later.CreatureChance >= Earlier.CreatureChance);
		TestFalse(TEXT("Every stage has its legend"), Later.Legend.IsEmpty() || Later.Legend == Earlier.Legend);
	}

	// 3. Курс: наклон — производная отклонения; судно идёт по нему с заданной скоростью, носом вдоль него.
	for (float Along = 0; Along < 90000; Along += 3700)
	{
		const float Numeric = (UMenuVoyage::GetCourseSide(Menu, Along + 5) - UMenuVoyage::GetCourseSide(Menu, Along - 5)) / 10;
		TestEqual(TEXT("The slope is the derivative of the course"), UMenuVoyage::GetCourseSlope(Menu, Along), Numeric, 0.01f);
	}
	UMenuVoyage* Sail = NewObject<UMenuVoyage>();
	Sail->Setup(Menu);
	Sail->Show(StageOf(TEXT("first")), 7);
	TestTrue(TEXT("The menu opens under way: no speeding up to see"), Sail->IsShown() && Sail->GetUnderway() == 1.f && Sail->IsEngineOn());
	FVector2D Before = Sail->GetShipSea();
	TArray<int32> Seen;
	const float FirstBoard = Menu.Stages[StageOf(TEXT("first"))].BoardFirstSeconds;
	for (float Time = 0; Time < FirstBoard - 1; Time += Step)
	{
		for (const FMenuProp& Prop : Sail->GetProps())
		{
			if (!Seen.Contains(Prop.Cell))
			{
				// Вещь появляется далеко впереди, за мглой, — не на глазах (первые стоят с начала).
				Seen.Add(Prop.Cell);
				TestTrue(TEXT("A new thing appears far ahead"), Time == 0 || Prop.Sea.X - Sail->GetShipSea().X > Menu.AheadCm - 2 * Sail->GetStage().CellCm);
			}
			TestTrue(TEXT("A thing is removed only far behind"), Prop.Sea.X - Sail->GetShipSea().X > -Menu.BehindCm - 2 * Sail->GetStage().CellCm);
		}
		Sail->Advance(Step);
		const FVector2D Now = Sail->GetShipSea();
		TestEqual(TEXT("The ship keeps to the course"), float(Now.Y), UMenuVoyage::GetCourseSide(Menu, Now.X), 0.5f);
		TestEqual(TEXT("The ship goes at her speed"), float((Now - Before).Size()), Menu.ShipSpeedCm * Step, 0.2f);
		TestEqual(TEXT("The bow looks along the course"), Sail->GetHeading(), FMath::RadiansToDegrees(FMath::Atan(UMenuVoyage::GetCourseSlope(Menu, Now.X))), 0.01f);
		TestFalse(TEXT("Nobody is aboard while she sails"), Sail->GetFigure().bShown);
		Before = Now;
	}
	TestTrue(TEXT("Things were met on the way"), Seen.Num() > 0);
	UMenuVoyage* Same = NewObject<UMenuVoyage>();
	Same->Setup(Menu);
	Same->Show(StageOf(TEXT("first")), 7);
	UMenuVoyage* Other = NewObject<UMenuVoyage>();
	Other->Setup(Menu);
	Other->Show(StageOf(TEXT("first")), 8);
	const auto Places = [](const UMenuVoyage* From)
	{
		FString All;
		for (const FMenuProp& Prop : From->GetProps())
		{
			All += FString::Printf(TEXT("%d %s %.0f;"), Prop.Cell, *Prop.Kind, Prop.Sea.Y);
		}
		return All;
	};
	Sail->Show(StageOf(TEXT("first")), 7);
	TestEqual(TEXT("The same seed gives the same sea"), Places(Same), Places(Sail));
	TestTrue(TEXT("Another launch gives another sea"), Places(Other) != Places(Sail));
	// Море не повторяется: что стоит на отрезке и с какого борта, не совпадает с отрезком через Period отрезков чаще,
	// чем у случайного моря (там совпадает четверть; с линейным хешем каждый четвёртый отрезок был тем же самым).
	TMap<int32, FString> Things;
	UMenuVoyage* Long = NewObject<UMenuVoyage>();
	Long->Setup(Menu);
	Long->Show(StageOf(TEXT("first")), 7);
	int32 FirstCell = MAX_int32;
	int32 LastCell = MIN_int32;
	for (float Time = 0; Time < 1500 && LastCell - FirstCell < 72; Time += Step)
	{
		for (const FMenuProp& Prop : Long->GetProps())
		{
			Things.Add(Prop.Cell, Prop.Kind + (Prop.Sea.Y < UMenuVoyage::GetCourseSide(Menu, Prop.Sea.X) ? TEXT(" port") : TEXT(" starboard")));
			FirstCell = FMath::Min(FirstCell, Prop.Cell);
			LastCell = FMath::Max(LastCell, Prop.Cell);
		}
		Long->Advance(Step);
	}
	TestTrue(TEXT("A long way was sailed"), LastCell - FirstCell >= 72);
	for (int32 Period = 1; Period <= 12; ++Period)
	{
		int32 Alike = 0;
		for (int32 Cell = FirstCell; Cell + Period <= LastCell; ++Cell)
		{
			Alike += Things.FindRef(Cell) == Things.FindRef(Cell + Period) ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("The sea does not repeat every %d stretches"), Period), Alike < 0.6f * (LastCell - FirstCell - Period + 1));
	}

	// 4. Монстр на борту. Приход идёт по порядку; он виден только без света и на стоящем судне; не перескакивает;
	// появляется и исчезает под водой. bLoud — игрок всё время водит мышью: он слушает и сидит дольше.
	// Без хода судно разворачивает бортом к луне (камера смотрит на неё, ViewYaw): пока он на борту, оно стоит
	// всегда одинаково — ближний план один и тот же; пошло — возвращается на курс. Быстрее буксира оно не вертится.
	const float ViewYaw = -30.f;
	const float TurnDegreesPerSecond = 15.f;
	const auto Board = [this, &Menu, StageOf, Step, ViewYaw, TurnDegreesPerSecond](bool bLoud)
	{
		UMenuVoyage* Ship = NewObject<UMenuVoyage>();
		Ship->Setup(Menu, ViewYaw);
		Ship->Show(StageOf(TEXT("first")), 3);
		TArray<EMenuPhase> Order = { Ship->GetPhase() };
		FVector Last = FVector::ZeroVector;
		float LastHeading = Ship->GetHeading();
		bool bWasShown = false;
		float Shown = 0;
		float Listened = 0;
		const int32 Splashes = Ship->GetSplashCount();
		const int32 Starts = Ship->GetStartCount();
		for (float Time = 0; Time < 200 && Order.Num() < 8; Time += Step)
		{
			if (bLoud)
			{
				Ship->HearMouse(10);
			}
			Ship->Advance(Step);
			if (Ship->GetPhase() != Order.Last())
			{
				Order.Add(Ship->GetPhase());
			}
			TestTrue(TEXT("She does not spin faster than a tug can"), FMath::Abs(FMath::FindDeltaAngleDegrees(LastHeading, Ship->GetHeading())) <= TurnDegreesPerSecond * Step);
			LastHeading = Ship->GetHeading();
			const FMenuFigure Figure = Ship->GetFigure();
			if (Figure.bShown && Figure.Place.Z > -60)
			{
				TestEqual(TEXT("With him on the rail she lies beam-on to the moon, always the same way"), Ship->GetHeading(), ViewYaw + Menu.BoardBowDegrees, 0.5f);
			}
			if (Figure.bShown)
			{
				Shown += Step;
				Listened += Figure.Attention > 0.5f ? Step : 0.f;
				TestEqual(TEXT("He is seen only with the lights out"), Ship->GetLamp(), 0.f);
				TestEqual(TEXT("And only on a stopped ship"), Ship->GetUnderway(), 0.f);
				TestFalse(TEXT("The engine is off while he is aboard"), Ship->IsEngineOn());
				TestFalse(TEXT("The music is off while he is aboard"), Ship->IsMusicOn());
				TestTrue(TEXT("He appears under water"), bWasShown || Figure.Place.Z < -270);
				TestTrue(TEXT("He does not jump from place to place"), !bWasShown || FVector::Dist(Figure.Place, Last) < 60);
				Last = Figure.Place;
			}
			else if (bWasShown)
			{
				TestTrue(TEXT("He disappears under water"), Last.Z < -270);
			}
			bWasShown = Figure.bShown;
		}
		const TArray<EMenuPhase> Expected = { EMenuPhase::Sailing, EMenuPhase::Dread, EMenuPhase::Stopping, EMenuPhase::Hush, EMenuPhase::Aboard,
			EMenuPhase::After, EMenuPhase::Starting, EMenuPhase::Sailing };
		TestTrue(TEXT("The visit goes in order: the lamp, the stop, the dark, he, the silence, the start"), Order == Expected);
		TestEqual(TEXT("He splashes twice: out of the water and back"), Ship->GetSplashCount() - Splashes, 2);
		TestEqual(TEXT("The engine is started once after him"), Ship->GetStartCount() - Starts, 1);
		TestTrue(TEXT("With the lamp on again she sails on"), Ship->GetLamp() == 1.f && Ship->IsEngineOn());
		TestTrue(TEXT("He listens only when there is something to hear"), (Listened > 1) == bLoud);
		for (float Time = 0; Time < Menu.SwingSeconds + 1; Time += Step)
		{
			Ship->Advance(Step);
		}
		TestEqual(TEXT("Under way again she comes back to her course"), Ship->GetHeading(),
			FMath::RadiansToDegrees(FMath::Atan(UMenuVoyage::GetCourseSlope(Menu, Ship->GetShipSea().X))), 0.5f);
		return Shown;
	};
	const float Quiet = Board(false);
	const float Loud = Board(true);
	TestTrue(TEXT("He sits at least his time"), Quiet > Menu.SitSeconds);
	TestTrue(TEXT("Hearing the player he stays longer"), Loud > Quiet + 5);
	TestTrue(TEXT("But not forever"), Loud < Menu.SitMaxSeconds + 25);
	// Он приходит, когда у правого борта пусто: ближний план снимается оттуда, и вещь встала бы у самой камеры.
	// На разных морях первый приход то вовремя, то чуть позже — но не пропадает.
	int32 Late = 0;
	const int32 Seas = 24;
	for (int32 Seed = 1; Seed <= Seas; ++Seed)
	{
		UMenuVoyage* Ship = NewObject<UMenuVoyage>();
		Ship->Setup(Menu);
		Ship->Show(StageOf(TEXT("last")), Seed);
		const float Due = Ship->GetStage().BoardFirstSeconds;
		float Time = 0;
		for (; Time < Due + 60 && Ship->GetPhase() == EMenuPhase::Sailing; Time += Step)
		{
			Ship->Advance(Step);
		}
		TestTrue(TEXT("He comes in his time or soon after"), Ship->GetPhase() == EMenuPhase::Dread && Time >= Due - Step);
		for (const FMenuProp& Prop : Ship->GetProps())
		{
			const float Side = float(Prop.Sea.Y) - UMenuVoyage::GetCourseSide(Menu, float(Prop.Sea.X));
			const float Ahead = float(Prop.Sea.X - Ship->GetShipSea().X);
			TestFalse(TEXT("Nothing is close to starboard when he comes"), Side > 350 && Side < 1200 && Ahead > -250 && Ahead < 1750);
		}
		Late += Time > Due + 1 ? 1 : 0;
	}
	TestTrue(TEXT("Sometimes he waits for a thing to pass, but not on every sea"), Late > 0 && Late < Seas);

	// 5. После концовок: «Побег» — брошенное судно дрейфует без света и курса; «Бесконечность» — круг вокруг существа;
	// «Пробуждение» — стоит у свай. Монстр не приходит.
	const auto After = [this, &Menu, StageOf, Step](const TCHAR* Id)
	{
		UMenuVoyage* Ship = NewObject<UMenuVoyage>();
		Ship->Setup(Menu);
		Ship->Show(StageOf(Id), 5);
		for (float Time = 0; Time < 120; Time += Step)
		{
			Ship->Advance(Step);
			TestFalse(TEXT("After an ending nobody boards the ship"), Ship->GetFigure().bShown);
		}
		return Ship;
	};
	const UMenuVoyage* Escape = After(TEXT("escape"));
	TestTrue(TEXT("The abandoned ship is dark and silent"), Escape->GetLamp() == 0.f && !Escape->IsEngineOn() && !Escape->IsCourseShown());
	TestEqual(TEXT("She drifts slowly"), float(Escape->GetShipSea().X), Menu.ShipSpeedCm * Menu.DriftSpeedShare * 120, 30.f);
	const UMenuVoyage* Infinity = After(TEXT("infinity"));
	TestTrue(TEXT("The endless course is a circle"), Infinity->IsLoop() && Infinity->IsCourseShown());
	TestEqual(TEXT("She keeps to the circle"), float(FVector2D::Distance(Infinity->GetShipSea(), Infinity->GetLoopCenter())), Menu.LoopRadiusCm, 1.f);
	TestTrue(TEXT("The creature stands in the middle of the circle"), Infinity->GetProps().ContainsByPredicate([Infinity](const FMenuProp& Prop)
	{
		return Prop.Kind == MenuPropIds::Creature && Prop.Sea.Equals(Infinity->GetLoopCenter(), 1.0);
	}));
	const UMenuVoyage* Awakening = After(TEXT("awakening"));
	TestTrue(TEXT("The moored ship does not move"), Awakening->GetShipSea().IsNearlyZero() && Awakening->GetUnderway() == 0.f && !Awakening->IsEngineOn());
	TestTrue(TEXT("She stands at the piles with a light"), Awakening->GetProps().ContainsByPredicate([](const FMenuProp& Prop) { return Prop.Kind == MenuPropIds::Lantern; }));
	TestTrue(TEXT("The chart is folded at the mooring and lies on the water at sea"), !Awakening->IsChartShown() && Sail->IsChartShown() && Infinity->IsChartShown());

	// 6. Меню закрыто — рейс стоит.
	Sail->Hide();
	const FVector2D Stopped = Sail->GetShipSea();
	Sail->Advance(5);
	TestTrue(TEXT("A hidden menu does not sail"), !Sail->IsShown() && Sail->GetShipSea() == Stopped && Sail->GetProps().IsEmpty());

	// 7. Вид закрыт чёрным экраном (калибровка, совет) — рейс ждёт зрителя: первый приход считается от открытия меню.
	UMenuVoyage* Covered = NewObject<UMenuVoyage>();
	Covered->Setup(Menu);
	Covered->Show(StageOf(TEXT("first")), 7);
	Covered->SetCovered(true);
	const FVector2D Waiting = Covered->GetShipSea();
	Covered->Advance(FirstBoard * 4);
	TestTrue(TEXT("Behind the black screen the voyage waits"), Covered->GetPhase() == EMenuPhase::Sailing && Covered->GetSeconds() == 0.f && Covered->GetShipSea() == Waiting);
	Covered->SetCovered(false);
	Covered->Advance(1);
	TestTrue(TEXT("The voyage goes on when the menu is seen"), Covered->GetSeconds() == 1.f && Covered->GetShipSea() != Waiting);

	// 8. План кормы (Bridge/ShipHull): углы скруглены, поручень по дуге плавно сходит от высоты бортов к высоте транца;
	// прямые части борта и транца — как были (по ним через поручень лезут фигуры сцен и монстр меню).
	for (const FVector2D& Point : ShipHull::SternEdge(ShipHull::AftCm, 0, 8))
	{
		TestEqual(TEXT("The stern edge runs along the middle of the rail"), ShipHull::Outside(FVector(Point, 0)), 0.f, 0.5f);
	}
	TestTrue(TEXT("Beyond the rounded corner there is water"), ShipHull::Find(FVector(-890, 290, 0)) == ShipHull::EArea::Water
		&& ShipHull::Find(FVector(-890, -290, 0)) == ShipHull::EArea::Water);
	TestTrue(TEXT("Inside the corner there is deck"), ShipHull::Find(FVector(-780, 180, 0)) == ShipHull::EArea::Deck);
	TestTrue(TEXT("The rail keeps its heights at the sides and at the transom"), ShipHull::RailZ(FVector(-440, -283, 0)) == ShipHull::SideRailZ
		&& ShipHull::RailZ(FVector(-880, 25, 0)) == ShipHull::SternRailZ);
	const FVector MidArc(ShipHull::SternCorner().X - ShipHull::SternRoundCm * 0.7071f, ShipHull::SternCorner().Y + ShipHull::SternRoundCm * 0.7071f, 0);
	TestEqual(TEXT("Half way round the corner the rail is half way down"), ShipHull::RailZ(MidArc), (ShipHull::SideRailZ + ShipHull::SternRailZ) / 2, 0.5f);
	FVector Rail;
	FVector Outward;
	TestTrue(TEXT("At the corner the nearest rail is on the arc"), ShipHull::NearestRail(MidArc + FVector(-20, 20, 0), Rail, Outward)
		&& FMath::IsNearlyEqual(float(FVector2D::Distance(FVector2D(Rail), ShipHull::SternCorner())), ShipHull::SternRoundCm, 0.5f)
		&& FMath::IsNearlyEqual(float(Rail.Z), ShipHull::RailZ(MidArc), 0.5f) && Outward.X < 0 && Outward.Y > 0);
	return true;
}

#endif
