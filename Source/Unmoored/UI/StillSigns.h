#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

// Что видно на знаках замирания: контроллер игрока собирает это из UMonsterSystem каждый кадр.
struct FStillState
{
	bool bNear = false;       // монстр приближается или уходит: знаки вполсилы
	bool bListen = false;     // он слушает: знаки в полную силу
	float Grow = 1;           // насколько вытянулась гладь: пока он подходит — растёт, уходит — тает
	float Noise = 0;          // шум, от 0 до 1
	float Air = 1;            // запас воздуха, от 0 до 1
	bool bMouse = false;      // чем игрок шумит сейчас: двигает мышь,
	bool bBreath = false;     // дышит,
	bool bGaze = false;       // смотрит на него,
	bool bDevice = false;     // под током шумное, которое он слышит (пока он идёт или слушает)
	bool bGasp = false;       // воздух кончился: шумный вдох
	bool bHolding = false;    // не дышит
	bool bClick = false;      // в этом кадре щёлкнул по прибору
	FString BreathKey;        // какой кнопкой не дышать: подпись под знаком дыхания
	FString DeviceName;       // что шумит под током: подпись под знаком тумблера (как на самом тумблере)
	FVector2f CursorShare = FVector2f::ZeroVector;  // курсор в долях окна
	bool bCursor = false;     // курсор в окне
	bool bCalm = false;       // круг тишины (UMonsterSystem::GetCalm): курсор держать в нём
	FVector2f CalmCenter = FVector2f::ZeroVector;    // в точках кадра 1280x720
	float CalmRadius = 0;
};

// Знаки замирания — голос «Лоция»: пока монстр рядом, над низом кадра четыре знака лоции — рука (курсор в круге тишины),
// дыхание (не дыши), глаз (не смотри) и тумблер (шумное под током: лебёдка без дела тиха, а он её слышит — задача 31) —
// над гладью воды. Знак загорается латунью, когда игрок шумит именно этим (тумблер — уже пока он идёт: выключить ещё не поздно);
// длина глади — запас воздуха, волна на ней — шум: громко — она краснеет. От курсора по воде идут круги: каждое
// движение мыши видно, щелчок — круг шире. Круг тишины — тонкое кольцо гладкой воды вокруг места курсора: он плывёт
// и сужается, курсор за ним — кольцо краснеет. Нажатия мыши не забирает. Состояние даёт контроллер игрока.
class SStillSigns : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SStillSigns) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetState(const FStillState& InState) { State = InState; }

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1280, 720); }
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	// Круг по воде от курсора: Age от 0 до 1 — расходится и тает.
	struct FRing
	{
		FVector2f Center = FVector2f::ZeroVector;  // в долях окна
		float Age = 1;
		float Extra = 0;                           // щелчок: круг шире на столько точек
	};

	FStillState State;
	TArray<FRing> Rings;
	float Shown = 0;          // насколько проявились знаки
	float Phase = 0;          // фаза волны на глади
	float Wake = 0;           // фаза кругов вокруг горящего знака
	float NextRing = 0;       // через сколько секунд от курсора пойдёт следующий круг
	FVector2f LastCursor = FVector2f::ZeroVector;
};
