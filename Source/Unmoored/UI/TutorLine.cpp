#include "UI/TutorLine.h"

#include "Framework/Application/SlateApplication.h"
#include "UI/Painter.h"

namespace
{
	// Все размеры — в точках кадра 1280x720.
	const float FrameWidth = 1280.f;
	const float Top = 24.f;               // от верхнего края кадра
	const float MaxTextWidth = 640.f;     // длиннее — строка переносится
	const float PadX = 14.f;
	const float PadY = 9.f;
	const float TagFont = 20.f;
	const int32 TagTracking = 80;
	const float TagPad = 10.f;
	const float TagHeight = 30.f;
	const float CheckWidth = 20.f;        // галочка на плашке сделанного шага
	const float Gap = 12.f;               // от плашки до строки
	const float TextFont = 19.f;
	const float TextLine = 27.f;
	const FLinearColor Band(0.f, 0.f, 0.f, 0.58f);          // полупрозрачная полоса: кабина видна сквозь неё
	const float HairlineAlpha = 0.55f;                     // янтарная волосяная линия по низу полосы
	const FLinearColor Shade(0.f, 0.f, 0.f, 0.85f);         // тёмная кромка букв
	const float CaretBlinkSeconds = 0.45f;
	const float CaretTailSeconds = 1.5f;  // каретка ещё мигает столько после того, как строка допечатана
	const float FadeSeconds = 0.25f;
	// Игрок застрял: полоса дважды наливается янтарём за FlashSeconds — мягко, без вспышки света (12+).
	const float FlashSeconds = 1.4f;
	const float FlashAmber = 0.35f;
}

void STutorLine::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
}

void STutorLine::Show(const FString& InTag, const FString& InText, float InCharsPerSecond)
{
	Tag = InTag;
	Text = InText;
	CharsPerSecond = InCharsPerSecond;
	ShownAt = FSlateApplication::Get().GetCurrentTime();
	bDone = false;
}

void STutorLine::Done()
{
	bDone = true;
}

void STutorLine::Repeat()
{
	ShownAt = FSlateApplication::Get().GetCurrentTime();
	FlashAt = ShownAt;
}

void STutorLine::SetHidden(bool bInHidden)
{
	bHidden = bInHidden;
}

void STutorLine::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SLeafWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	Opacity = FMath::FInterpConstantTo(Opacity, (bHidden || Text.IsEmpty()) ? 0.f : 1.f, InDeltaTime, 1.f / FadeSeconds);
}

int32 STutorLine::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (Opacity <= 0 || Text.IsEmpty())
	{
		return LayerId;
	}
	const double Now = FSlateApplication::Get().GetCurrentTime();
	const FPainter Back = FPainter::ForFrame(OutDrawElements, AllottedGeometry, LayerId);
	const FPainter Ink = Back.OnLayer(1);
	const FPainter Over = Back.OnLayer(2);

	// Полоса по середине кадра — по ширине плашки и строки.
	const float PlateWidth = MeasureText(Tag, EFont::Dot, TagFont, TagTracking) + 2 * TagPad + (bDone ? CheckWidth : 0.f);
	const TArray<FString> Lines = WrapText(Text, EFont::Mono, TextFont, MaxTextWidth);
	float TextWidth = 0;
	for (const FString& Line : Lines)
	{
		TextWidth = FMath::Max(TextWidth, MeasureText(Line, EFont::Mono, TextFont));
	}
	const FVector2f Size(PadX + PlateWidth + Gap + TextWidth + PadX, FMath::Max(TagHeight, Lines.Num() * TextLine) + 2 * PadY);
	const FVector2f Corner((FrameWidth - Size.X) / 2, Top);
	const float Since = float(Now - FlashAt);
	const float Flash = Since < FlashSeconds ? 0.5f - 0.5f * FMath::Cos(4 * PI * Since / FlashSeconds) : 0.f;
	const FLinearColor Base = FMath::Lerp(FLinearColor::Black, Phosphor::Amber, FlashAmber * Flash);
	Back.Box(Corner, Size, Base.CopyWithNewOpacity(Band.A * Opacity));
	Ink.Box(Corner + FVector2f(0, Size.Y - 1), FVector2f(Size.X, 1), Phosphor::Amber.CopyWithNewOpacity(HairlineAlpha * Opacity));

	// Плашка урока: янтарная, сделано — зелёная с галочкой.
	const FVector2f Plate = Corner + FVector2f(PadX, PadY);
	Ink.Box(Plate, FVector2f(PlateWidth, TagHeight), (bDone ? Phosphor::Green : Phosphor::Amber).CopyWithNewOpacity(Opacity));
	float TagX = Plate.X + TagPad;
	if (bDone)
	{
		const FVector2f Check = Plate + FVector2f(TagPad, TagHeight / 2);
		Over.Line({ Check + FVector2f(0, 0), Check + FVector2f(5, 5), Check + FVector2f(13, -6) }, Phosphor::Ink.CopyWithNewOpacity(Opacity), 3.f);
		TagX += CheckWidth;
	}
	Over.Text(Tag, FVector2f(TagX, GetTextTop(Plate.Y, TagHeight, EFont::Dot, TagFont)), EFont::Dot, TagFont, Phosphor::Ink.CopyWithNewOpacity(Opacity), TagTracking);

	// Строка печатается по буквам, в месте печати — каретка. Сделанный шаг — полностью и вполнакала.
	const int32 Typed = bDone ? Text.Len() : FMath::FloorToInt32(float(Now - ShownAt) * CharsPerSecond);
	const FLinearColor Color = (bDone ? Phosphor::Dim : Phosphor::Amber).CopyWithNewOpacity(Opacity);
	const float TextX = Plate.X + PlateWidth + Gap;
	const float TextTop = Corner.Y + (Size.Y - Lines.Num() * TextLine) / 2;
	int32 Last = 0;  // строка, в которой сейчас печать
	while (Last + 1 < Lines.Num() && GetTypedInLine(Lines, Last + 1, Typed) > 0)
	{
		++Last;
	}
	const bool bCaret = !bDone && Typed < Text.Len() + CaretTailSeconds * CharsPerSecond && FMath::Fmod(Now, 2.0 * CaretBlinkSeconds) < CaretBlinkSeconds;
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		const FVector2f At(TextX, GetTextTop(TextTop + Index * TextLine, TextLine, EFont::Mono, TextFont));
		const float Printed = Ink.OutlinedText(Lines[Index].Left(GetTypedInLine(Lines, Index, Typed)), At, EFont::Mono, TextFont, Color, 0, 1,
			Shade.CopyWithNewOpacity(Shade.A * Opacity));
		if (bCaret && Index == Last)
		{
			Ink.Box(FVector2f(At.X + Printed + 2, TextTop + Index * TextLine + 4), FVector2f(0.5f * TextFont, TextLine - 8), Color);
		}
	}
	return LayerId + 2;
}
