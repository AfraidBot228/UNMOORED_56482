#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

// Свечение края кадра со стороны угрозы — подсказка направления в обучении (красный — опасность): мягкая полоса
// у левого или правого края, сходящая на нет к середине кадра. Не мигает: проявляется и гаснет плавно (долю ведёт
// контроллер игрока). Нажатий мыши не забирает.
class SEdgeGlow : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SEdgeGlow) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	// Side: -1 — у левого края, 1 — у правого. Color — цвет у самого края с его непрозрачностью: 0 — свечения нет.
	void Show(int32 InSide, const FLinearColor& InColor);

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	int32 Side = 0;
	FLinearColor Color = FLinearColor::Transparent;
};
