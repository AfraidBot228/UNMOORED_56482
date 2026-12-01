#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

// Стрелка у края кадра к посту, где ждёт следующий шаг (ChooseGuide в UI/Guide) — голос «Люминофор»: три шеврона
// из точек посередине высоты, остриём наружу — туда, куда повернуть взгляд курсором. По шевронам к краю кадра бежит
// накал: стрелка не мигает, а зовёт в сторону. Нажатия мыши не забирает. Показывает контроллер игрока.
class SGuideArrow : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SGuideArrow) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	// Side: -1 — у левого края, 1 — у правого, 0 — стрелки нет. Color — цвет горящего шеврона с его непрозрачностью.
	void Show(int32 InSide, const FLinearColor& InColor);

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	int32 Side = 0;
	FLinearColor Color = FLinearColor::Transparent;
};
