#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

// Строка обучения над серединой верха кадра, голос «Люминофор»: янтарная плашка с меткой урока («ЭФИР», «ЗАМРИ») и
// одно действие узким моноширинным шрифтом на полупрозрачной полосе. Строка печатается по буквам; сделанный шаг —
// плашка зеленеет, на ней галочка, строка гаснет. Игрок застрял — полоса дважды вспыхивает и строка печатается снова.
// Пока идёт сцена, звучит реплика или открыт экран, строка гаснет и ждёт. Нажатий не забирает. Кормит её контроллер игрока.
class STutorLine : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(STutorLine) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	void Show(const FString& InTag, const FString& InText, float InCharsPerSecond);  // новая строка: печатается с начала
	void Done();                           // шаг сделан: отметка
	void Repeat();                         // игрок застрял: вспышка и печать заново
	void SetHidden(bool bInHidden);        // строка гаснет и ждёт, не теряя себя
	void Clear() { Text.Reset(); }         // строки больше нет

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1280, 720); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	FString Tag;
	FString Text;
	float CharsPerSecond = 40;
	double ShownAt = 0;
	double FlashAt = -1000;
	bool bDone = false;
	bool bHidden = false;
	float Opacity = 0;
};
