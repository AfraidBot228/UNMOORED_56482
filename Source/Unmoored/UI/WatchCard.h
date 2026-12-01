#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

// Титр начала вахты: «ДЕНЬ 1», «НОЧЬ 3» — как номер канала на экране телевизора: в углу кадра, на несколько секунд.
// Голос «Люминофор»: крупные точечные буквы, под ними линия и строка задач вахты. Днём титр зелёный, ночью бледно-белый.
// Нажатия мыши не забирает. Показывает контроллер игрока, когда началась вахта.
class SWatchCard : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SWatchCard) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	// Title — название вахты, Sub — строка под линией (задачи вахты).
	void Show(const FString& InTitle, const FString& InSub, bool bInNight);
	void Hide() { ShownAt = -1000; }

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1280, 720); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	FString Title;
	FString Sub;
	bool bNight = false;
	double ShownAt = -1000;
};
