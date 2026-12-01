#include "UI/ChoiceWords.h"

#include "UI/Painter.h"

namespace
{
	// Размеры — в точках кадра 1280x720.
	const FVector2f FrameSize(1280.f, 720.f);
	const float WordFont = 24.f;
	const float AboveTarget = 46.f;  // слово стоит на столько выше цели
	const float EdgeGap = 96.f;      // слово цели вне кадра — на столько от края
	const float EdgeY = 336.f;
	const float ArrowLength = 51.f;
	const float ArrowGap = 12.f;
	const float ShowSeconds = 0.4f;
}

void SChoiceWords::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
	SetCanTick(true);
}

void SChoiceWords::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SLeafWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	Shown = FMath::FInterpConstantTo(Shown, Words.IsEmpty() ? 0.f : 1.f, InDeltaTime, 1.f / ShowSeconds);
}

int32 SChoiceWords::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (Shown <= 0.01f)
	{
		return LayerId;
	}
	const FPainter Under = FPainter::ForFrame(OutDrawElements, AllottedGeometry, LayerId);
	const FPainter Ink = Under.OnLayer(1);
	const FLinearColor Color(Chart::Bone.R, Chart::Bone.G, Chart::Bone.B, Shown);
	const FLinearColor Edge(Chart::Ink.R, Chart::Ink.G, Chart::Ink.B, Shown);
	for (const FChoiceWord& Word : Words)
	{
		const float Width = MeasureText(Word.Text, EFont::SerifItalic, WordFont);
		if (Word.bOnScreen)
		{
			const FVector2f Target = (Word.Share * AllottedGeometry.GetLocalSize() - Under.Origin) / Under.Scale;
			Ink.OutlinedText(Word.Text, FVector2f(Target.X - Width / 2, Target.Y - AboveTarget), EFont::SerifItalic, WordFont, Color, 0, 2, Edge);
			continue;
		}
		// Цель вне кадра: слово у края и стрелка тушью в её сторону.
		const float Side = Word.Side < 0 ? -1.f : 1.f;
		const float TextX = Side > 0 ? FrameSize.X - EdgeGap - ArrowLength - ArrowGap - Width : EdgeGap + ArrowLength + ArrowGap;
		Ink.OutlinedText(Word.Text, FVector2f(TextX, GetTextTop(EdgeY, WordFont, EFont::SerifItalic, WordFont)), EFont::SerifItalic, WordFont, Color, 0, 2, Edge);
		const FVector2f Tail(Side > 0 ? TextX + Width + ArrowGap : TextX - ArrowGap, EdgeY + WordFont / 2 + 2);
		const FVector2f Tip = Tail + FVector2f(Side * ArrowLength, 0);
		const TArray<FVector2f> Shaft = { Tail, Tip };
		const TArray<FVector2f> Head = { Tip + FVector2f(-Side * 10, -7), Tip, Tip + FVector2f(-Side * 10, 7) };
		Under.Line(Shaft, FLinearColor(Edge.R, Edge.G, Edge.B, 0.7f * Shown), 4.5f);
		Under.Line(Head, FLinearColor(Edge.R, Edge.G, Edge.B, 0.7f * Shown), 4.5f);
		Ink.Line(Shaft, Color, 1.75f);
		Ink.Line(Head, Color, 1.75f);
	}
	return LayerId + 1;
}
