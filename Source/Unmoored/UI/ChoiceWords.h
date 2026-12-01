#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

// Слово у цели выбора в финале: где цель на кадре или с какой стороны от него она осталась.
struct FChoiceWord
{
	FString Text;
	FVector2f Share = FVector2f::ZeroVector;  // цель на кадре, в долях окна
	bool bOnScreen = false;
	int32 Side = 0;                           // цель вне кадра: -1 — слева, 1 — справа
};

// Выбор финала — голос «Лоция»: два слова курсивом тушью. «Остаться» стоит над рукой существа, «Уйти» — у двери;
// цель вне кадра — её слово у края кадра со стрелкой в её сторону. Щёлкают не по словам, а по самим вещам
// (AChoiceTarget): слова только подписывают их. Нажатия мыши не забирает. Слова даёт контроллер игрока.
class SChoiceWords : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SChoiceWords) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetWords(TArray<FChoiceWord>&& InWords) { Words = MoveTemp(InWords); }  // пусто — выбор закрыт

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1280, 720); }
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TArray<FChoiceWord> Words;
	float Shown = 0;  // насколько слова проявились
};
