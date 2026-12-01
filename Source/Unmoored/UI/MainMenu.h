#pragma once

#include "CoreMinimal.h"
#include "UI/MenuPage.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

// Звук меню: что случилось под курсором (играет ACabinSound).
enum class EMenuSound : uint8
{
	Hover,  // курсор встал на строку
	Press,  // нажали
	Back,   // закрыли окно, отказались
	Slide,  // ползунок прошёл деление
};

DECLARE_DELEGATE_OneParam(FOnMenuCommand, EMenuCommand);
DECLARE_DELEGATE_OneParam(FOnMenuSound, EMenuSound);

// Главное меню поверх вида на судно — голос «Лоция»: слева сверху название титульным шрифтом и строка легенды карты,
// слева снизу — большая кнопка-плашка («Продолжить» с названием вахты рейса или «Новая игра»), под ней строки и тихий
// «Выход», справа снизу — имя команды. Всё живое — справа: кнопки его не закрывают. Окна — лист в волосяной рамке
// на месте кнопок: настройки (язык, обучение, громкость, яркость, фильтр PSX, поворот взгляда) и подтверждения.
// Калибровка яркости — свой чёрный кадр: два якоря, один должен быть едва виден, другой — нет, и ползунок.
// Она же открывается поверх игры из настроек паузы.
//
// Что на экране и что делает нажатие, решает автомат FMenuFlow (он живёт у контроллера игрока); виджет рисует его
// страницу и передаёт ему мышь. Кнопки нарисованы: щелчок сверяется с их местом в точках кадра 1280x720.
class SMainMenu : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SMainMenu) : _Flow(nullptr), _Texts(nullptr) {}
		SLATE_ARGUMENT(FMenuFlow*, Flow)
		SLATE_ARGUMENT(const FMenuData*, Texts)
		SLATE_EVENT(FOnMenuCommand, OnCommand)    // игре пора что-то сделать: начать рейс, выйти
		SLATE_EVENT(FSimpleDelegate, OnChanged)   // настройки, язык или обучение изменились
		SLATE_EVENT(FOnMenuSound, OnSound)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1280, 720); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	// Меню появляется не сразу: название и кнопки проступают после того, как кадр вышел из темноты (запуск игры).
	void AppearSlowly();

	// Меню открыто заново: строка легенды карты под названием — своя у этапа меню; прежнее затухание забыто.
	void Show(const FString& InLegend);

	// Меню уходит в игру: название и кнопки гаснут за Seconds (кадр под ними уводит в чёрное контроллер игрока).
	void Leave(float Seconds);

	// Строка под курсором нажата кодом (кадры проверки): как щелчок по ней.
	void PressItem(EMenuItem Item);

private:
	struct FArranged
	{
		FMenuPage Page;
		FMenuLayout Layout;   // у главного меню Rows — плашка и строки, у окон — лист
		bool bRoot = false;   // главное меню: название, плашка, строки
		bool bBlack = false;  // калибровка: свой чёрный кадр
	};
	FArranged Arrange() const;  // что сейчас на экране и где
	int32 FindRow(const FArranged& Now, const FVector2f& Point) const;
	static bool IsKey(const FArranged& Now, int32 Row);  // клавиша прибора (щёлкает при нажатии), а не строка листа
	void Press(const FArranged& Now, int32 Row, bool bClick = true);  // bClick — щёлкнуть (клавиша уже щёлкнула при нажатии)
	void Slide(const FArranged& Now, int32 Row, const FVector2f& Point);
	void PaintRoot(const struct FPainter& Brush, const FArranged& Now, float Shown) const;
	void PaintCalibration(const struct FPainter& Brush, const FArranged& Now, float Shown) const;
	float GetShown() const;  // насколько проявился нынешний экран

	FMenuFlow* Flow = nullptr;
	const FMenuData* Texts = nullptr;
	FString Legend;
	FOnMenuCommand OnCommand;
	FSimpleDelegate OnChanged;
	FOnMenuSound OnSound;

	int32 Hover = INDEX_NONE;
	int32 Held = INDEX_NONE;       // строка, на которой зажата кнопка мыши
	int32 Dragged = INDEX_NONE;    // ползунок, который тянут
	int32 SlideStep = 0;           // на каком делении ползунок: прошёл деление — звук
	mutable EMenuScreen ShownScreen = EMenuScreen::Closed;
	mutable double ShownSince = 0; // когда нынешний экран открылся
	double AppearAt = -1;          // когда меню начало проступать при запуске; меньше нуля — проступает сразу
	double LeaveAt = -1;           // когда меню начало гаснуть, уходя в игру; меньше нуля — не уходит
	float LeaveSeconds = 0;
	mutable TArray<float> Glow;    // по строке: насколько она под курсором (плавно) — у клавиши так горит лампа
	mutable TArray<float> Sink;    // по строке: насколько она зажата — у клавиши так колпачок уходит в гнездо
	mutable double PaintedAt = 0;
#if !UE_BUILD_SHIPPING
	EMenuItem ForcedHover = EMenuItem::None;  // ключи кадров -MenuHover и -MenuHeld: строка под курсором и зажатая — без мыши
	EMenuItem ForcedHeld = EMenuItem::None;
#endif
};
