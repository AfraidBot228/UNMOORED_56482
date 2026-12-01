#pragma once

#include "CoreMinimal.h"
#include "Monster/MonsterSystem.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

// Кольцо скилл-чека у двери (задача 42) — голос «Лоция»: посреди кадра на размыве туши круг цвета кости, на нём белая
// зона — контур, в её начале залитая малая зона Great, красная стрелка (сурик) идёт от 12 часов по часовой. В середине —
// значок мыши с левой кнопкой латунью: щёлкать левой. Пока звучит звон, проступает только значок. Итог: Great — кольцо
// латунью и расходится круг, Good — кость, промах — сурик и кольцо вздрагивает; потом гаснет. Всё — по FDoorCheck в
// игровом времени (UMonsterSystem::GetCheck): остановленное время останавливает и кольцо. Нажатий не забирает.
class SSkillCheck : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSkillCheck) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetCheck(bool bInShown, const FDoorCheck& InCheck) { bShown = bInShown; Check = InCheck; }

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1280, 720); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	bool bShown = false;
	FDoorCheck Check;
};
