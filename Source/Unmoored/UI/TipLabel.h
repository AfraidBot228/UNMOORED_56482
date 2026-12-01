#pragma once

#include "CoreMinimal.h"
#include "Instruments/PanelInstrument.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

// Подпись детали под курсором: что это и что она даёт, установлена ли. У неё два вида — по тому, электронная ли вещь
// (FTip::bElectronic). Электроника (батарея) — «Люминофор»: строка трубки с заголовком инверсией.
// Вещь в ящике (войлок, маслёнка, часы) — «Лоция»: сноска на полях карты — название капителью, линейка, курсив.
// Стоит у курсора и не выходит за кадр. Нажатия мыши не забирает. Показывает контроллер игрока.
class STipLabel : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(STipLabel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	// CursorShare — курсор в долях окна (от 0 до 1 по каждой оси).
	void Show(const FTip& InTip, const FVector2f& InCursorShare);
	void Hide() { bShown = false; }

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1280, 720); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void PaintTube(const struct FPainter& Painter, const FVector2f& Anchor) const;
	void PaintNote(const struct FPainter& Painter, const FVector2f& Anchor) const;

	FTip Tip;
	FVector2f CursorShare = FVector2f::ZeroVector;
	bool bShown = false;
};
