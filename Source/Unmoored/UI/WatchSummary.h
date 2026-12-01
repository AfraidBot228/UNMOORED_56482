#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"

class UShipState;
class UWatchDirector;
struct FLabelData;

// Кнопка экрана, который рисуется вручную: её место в точках кадра 1280x720.
struct FScreenButton
{
	FVector2f Corner = FVector2f::ZeroVector;
	FVector2f Size = FVector2f::ZeroVector;

	bool Holds(const FVector2f& Point) const
	{
		return Point.X >= Corner.X && Point.Y >= Corner.Y && Point.X <= Corner.X + Size.X && Point.Y <= Corner.Y + Size.Y;
	}
};

// Экран провала вахты: смерть (ночь — монстр нашёл, кракен догнал) или сон (день — не успел). Голос «Люминофор»:
// сигнал потерян. Смерть: кадр резко уходит в чёрное, строка развёртки сжимается в точку и гаснет, как у выключенного
// кинескопа; потом проявляются метка «вахта · нет сигнала», заголовок крупными точечными буквами, строка о том, что
// случилось, и кнопка «Заново». Сон: веки тяжелеют и смыкаются (дважды приоткрываются, как когда очень хочется спать),
// кадр плавно темнеет, потом то же сообщение приглушённым зелёным. Всё время экран забирает нажатия: приборы под ним
// не срабатывают. Подробностей гибели нет (12+).
class SFailScreen : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SFailScreen) : _Sleep(false), _Dark(false) {}
		SLATE_ARGUMENT(bool, Sleep)
		SLATE_ARGUMENT(bool, Dark)          // кадр уже ушёл в чёрное (сцена, когда ночь кончилась временем): смерть — сразу с чёрного
		SLATE_ARGUMENT(FString, Tag)         // метка над заголовком: вахта и «нет сигнала»
		SLATE_ARGUMENT(FString, Title)
		SLATE_ARGUMENT(FString, Body)
		SLATE_ARGUMENT(FString, ButtonText)
		SLATE_ARGUMENT(FString, KeyText)     // какой кнопкой мыши нажимать — рядом с кнопкой
		SLATE_EVENT(FSimpleDelegate, OnButton)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1280, 720); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

private:
	float GetSeconds() const;
	float GetShown() const;  // насколько проявилось сообщение, от 0 до 1

	bool bSleep = false;
	FString Tag;
	FString Title;
	TArray<FString> Lines;   // строка о том, что случилось, — по строкам кадра
	FString ButtonText;
	FString KeyText;
	FSimpleDelegate OnButton;
	FScreenButton Button;
	double StartTime = 0;
	bool bHover = false;
};

// Экран концовки — голос «Лоция»: шмуцтитул главы. Знак концовки одной линией (свет в разомкнутом проёме, петля
// бесконечности, пульс), название титульным шрифтом, линейка, текст курсивом и кнопки «В меню» и «Выход».
// Побег и бесконечность — костью по тёмному кадру, пробуждение — тушью по белому свету палаты.
class SEndingScreen : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SEndingScreen) {}
		SLATE_ARGUMENT(FString, Id)          // escape, infinity или awakening (endings.json)
		SLATE_ARGUMENT(FString, Title)
		SLATE_ARGUMENT(FString, Body)
		SLATE_ARGUMENT(FString, ButtonText)
		SLATE_ARGUMENT(FString, QuitText)
		SLATE_EVENT(FSimpleDelegate, OnButton)
		SLATE_EVENT(FSimpleDelegate, OnQuit)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1280, 720); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

private:
	float GetShown() const;

	FString Id;
	FString Title;
	TArray<FString> Lines;
	FString ButtonText;
	FString QuitText;
	FSimpleDelegate OnButton;
	FSimpleDelegate OnQuit;
	FScreenButton Button;
	FScreenButton Quit;
	float Top = 0;           // верх столбца концовки: он стоит по середине кадра
	double StartTime = 0;
	int32 Hover = 0;         // под курсором: 1 — «В меню», 2 — «Выход», 0 — ничего
};

// Совет перед главным меню при запуске: играть в наушниках и в темноте — звук подсказывает, откуда опасность.
// Голос «Лоция», как концовка: чёрный кадр, знак наушников одной линией, строка совета, под линейкой тихое «щелчок —
// дальше». Проявляется плавно; щелчок в любом месте — меню. Нажатия забирает: кабина под ним не отвечает.
class SAdviceScreen : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SAdviceScreen) {}
		SLATE_ARGUMENT(FString, Text)
		SLATE_ARGUMENT(FString, Hint)
		SLATE_EVENT(FSimpleDelegate, OnClick)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1280, 720); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

private:
	float GetShown() const;

	FString Text;
	FString Hint;
	FSimpleDelegate OnClick;
	double StartTime = 0;
};

// Веки сцены (шаг Lids, пробуждение в открывающей сцене) — те же, что у экрана сна: кадр темнеет вместе с ними.
// Внизу справа — тихая подпись «Лоцией», если сцену можно пропустить. Нажатий не забирает: щелчок ловит контроллер.
class SEyelids : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SEyelids) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetClosed(float InClosed) { Closed = InClosed; }   // 0 — веки открыты (их не видно), 1 — сомкнуты
	void SetHint(const FString& InHint) { Hint = InHint; }  // пусто — подписи нет
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1280, 720); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	float Closed = 0;
	FString Hint;
};

// Чем кончилась вахта, одной строкой: квота выполнена; не успел днём — уснул; ночью — нашёл монстр или догнал кракен.
FString GetWatchEndText(const UShipState& Ship, const UWatchDirector& Director, const FLabelData& Labels);
