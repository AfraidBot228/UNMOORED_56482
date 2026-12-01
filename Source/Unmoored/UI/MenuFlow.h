#pragma once

#include "CoreMinimal.h"
#include "Data/GameData.h"
#include "Game/ProgressSave.h"

// Экран меню. Главное меню со своими окнами и меню паузы — один автомат (FMenuFlow): окно настроек у них общее.
enum class EMenuScreen : uint8
{
	Closed,        // меню нет: идёт игра
	Calibrate,     // калибровка яркости: при первом запуске и из настроек
	Advice,        // совет перед меню: наушники и темнота
	Main,          // главное меню
	Pause,         // меню паузы: ЖК прибора
	Settings,      // настройки: из главного меню или из паузы
	ConfirmNew,    // новая игра, когда есть рейс: он будет стёрт
	ConfirmQuit,   // выход из игры
	ConfirmLeave,  // выход из паузы в главное меню: прогресс с начала вахты пропадёт
};

// Строка меню: то, что можно нажать или потянуть.
enum class EMenuItem : uint8
{
	None,
	Continue, NewGame, Settings, Quit,  // главное меню (Settings — и в паузе)
	Resume, Leave,                      // пауза
	Yes, No,                            // подтверждения
	Language, Tutorial, Difficulty, Master, Music, Effects, Output, Brightness, Calibrate, Psx, LookSpeed, Back,  // настройки
	Done,                               // калибровка готова; щелчок по совету
};

// Что меню просит сделать игру.
enum class EMenuCommand : uint8
{
	None,
	NewGame,      // начать рейс заново: пробуждение, день 1
	Continue,     // продолжить рейс с начала сохранённой вахты
	QuitGame,     // закрыть игру
	LeaveToMenu,  // из паузы — в главное меню
	Resume,       // закрыть паузу, мир оживает
};

enum class EMenuRowKind : uint8
{
	Button,  // нажали — действие
	Value,   // нажали — значение сменилось (язык, вкл/выкл)
	Slider,  // тянут: доля от 0 до 1
};

// Строка страницы меню — уже с текстом на языке игры.
struct FMenuRow
{
	EMenuItem Item = EMenuItem::None;
	EMenuRowKind Kind = EMenuRowKind::Button;
	FString Label;
	FString Value;     // у Value — что выбрано; у Slider — число процентами
	float Share = 0;   // у Slider
	FString Note;      // мелкая строка под названием: вахта рейса у «Продолжить», «сменится со следующей вахты» у языка
	bool bOff = false;    // у Value — выбрано «выкл»: значение тусклее
	bool bBig = false;    // главная кнопка главного меню
	bool bSmall = false;  // «Выход»: тише остальных
};

// Страница меню: что нарисовать и что на ней можно нажать. Как она выглядит, решает тот, кто рисует (UI/MainMenu).
struct FMenuPage
{
	EMenuScreen Screen = EMenuScreen::Closed;
	FString Title;
	FString Body;
	TArray<FMenuRow> Rows;
};

// Ход меню — чистый автомат: какой экран открыт, что на нём выбрано и что делает нажатие. Игры он не знает: о том,
// что пора начать рейс, выйти или снять паузу, говорит командой, а что изменилось в настройках — флажками, которые
// забирает контроллер игрока (он пишет их в сохранение и включает). Тест — Unmoored.UI.MenuFlow.
//
// Запуск игры: калибровка яркости (только пока её не делали) → совет про наушники (раз за запуск) → главное меню.
// Esc (Back) закрывает верхнее окно; на главном меню ничего не делает, на паузе — снимает её.
struct FMenuFlow
{
	EMenuScreen Screen = EMenuScreen::Closed;
	bool bPause = false;        // меню открыто из игры клавишей Esc, а не главное
	bool bVoyage = false;       // есть рейс: в главном меню — «Продолжить», новая игра спросит подтверждения
	FString VoyageTitle;        // название его вахты: подпись под «Продолжить»
	FGameSettings Settings;     // то, что стоит на ползунках
	const TArray<FAudioOutputDeviceInfo>* Devices = nullptr;  // устройства вывода звука, из которых выбирают (их держит UProgressSave)
	FString Language;           // выбранный язык: ru или en
	FString ActiveLanguage;     // язык, на котором игра идёт сейчас: в паузе он сменится только со следующей вахты
	bool bTutorial = true;

	// Что изменилось с прошлого раза: контроллер пишет в сохранение и применяет, потом сбрасывает.
	bool bSettingsChanged = false;
	bool bLanguageChanged = false;
	bool bTutorialChanged = false;

	// Главное меню при запуске: bCalibrate — яркость ещё не подбирали, bAdvice — совет в этом запуске ещё не показан.
	void OpenMain(bool bCalibrate, bool bAdvice);
	void OpenPause();

	EMenuCommand Press(EMenuItem Item);
	// Кнопка корпуса прибора паузы — работает с любой его страницы: «Вернуться» (Resume) снимает паузу, «Настройки»
	// (Settings) открывают настройки и закрывают их, «Выйти» (Leave) спрашивает подтверждение и снимает вопрос.
	EMenuCommand PressDevice(EMenuItem Button);
	void Slide(EMenuItem Item, float Share);
	EMenuCommand Back();  // Esc

private:
	EMenuScreen Return = EMenuScreen::Main;  // куда возвращают «Назад» в настройках и отказ в подтверждении
	bool bCalibrateFromSettings = false;     // калибровку открыли из настроек: «Готово» вернёт туда
	bool bAdviceNext = false;                // после калибровки при запуске — совет
};

// Страница экрана Flow.Screen на языке игры (тексты — menu.json). У совета страницы нет: его рисует свой экран.
FMenuPage MakeMenuPage(const FMenuFlow& Flow, const FMenuData& Texts);

#if !UE_BUILD_SHIPPING
// Строка меню по имени из ключа командной строки Key (кадры проверки: -MenuHover=Settings); нет ключа или имени — None.
EMenuItem ReadMenuItemKey(const TCHAR* Key);
#endif
