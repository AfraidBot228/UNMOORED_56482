#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

// Полоса выхода из приближения, голос «Люминофор»: пока камера подведена к предмету (UApproachSpot), вдоль нижнего края
// кадра лежит широкая полупрозрачная полоса с двойным шевроном вниз. Навёл — полоса наливается янтарём и по шеврону вниз
// бежит накал; щёлкнул — шаг назад: вещь из ящика ложится на место, иначе камера плавно возвращается в центр.
// Нажатий сама не забирает: попадание сверяет контроллер игрока (Holds), он же её показывает.
class SExitStrip : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SExitStrip) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	void Show(bool bInShown, bool bInHover, bool bInGuide = false);  // bInGuide — урок обучения ведёт к ней: полоса мягко пульсирует

	// Курсор (точки окна размером ViewSize) над полосой: низ кадра 1280x720, вписанного в окно, и всё, что ниже.
	static bool Holds(const FVector2D& Cursor, const FVector2D& ViewSize);

	// Сколько точек кадра снизу полоса закрывает сейчас, пока проявляется: на столько поднят субтитр.
	float GetCover() const;

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1280, 720); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	bool bShown = false;
	bool bHover = false;
	bool bGuide = false;
	float Opacity = 0;  // полоса проявляется и гаснет
	float Glow = 0;     // накал под курсором
};
