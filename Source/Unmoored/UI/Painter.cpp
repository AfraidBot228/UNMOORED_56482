#include "UI/Painter.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontCache.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

namespace
{
	const FVector2f FrameSize(1280.f, 720.f);
}

FPainter FPainter::ForFrame(FSlateWindowElementList& Out, const FGeometry& Geometry, int32 Layer)
{
	const FVector2f Size = Geometry.GetLocalSize();
	FPainter Painter{ Out, Geometry, Layer };
	Painter.Scale = FMath::Min(Size.X / FrameSize.X, Size.Y / FrameSize.Y);
	Painter.Origin = (Size - FrameSize * Painter.Scale) / 2;
	return Painter;
}

FPainter FPainter::OnLayer(int32 Higher) const
{
	FPainter Painter = *this;
	Painter.Layer = Layer + Higher;
	return Painter;
}

void FPainter::Box(const FVector2f& Corner, const FVector2f& Size, const FLinearColor& Color) const
{
	FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(Size * Scale, FSlateLayoutTransform(Origin + Corner * Scale)),
		FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, Color);
}

void FPainter::Round(const FVector2f& Corner, const FVector2f& Size, float Radius, const FLinearColor& Color) const
{
	if (Color.A <= 0)
	{
		return;
	}
	const FSlateRoundedBoxBrush Rounded(FLinearColor::White, Radius * Scale);
	FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(Size * Scale, FSlateLayoutTransform(Origin + Corner * Scale)), &Rounded, ESlateDrawEffect::None, Color);
}

void FPainter::Frame(const FVector2f& Corner, const FVector2f& Size, float Width, const FLinearColor& Color) const
{
	Box(Corner, FVector2f(Size.X, Width), Color);
	Box(Corner + FVector2f(0, Size.Y - Width), FVector2f(Size.X, Width), Color);
	Box(Corner + FVector2f(0, Width), FVector2f(Width, Size.Y - 2 * Width), Color);
	Box(Corner + FVector2f(Size.X - Width, Width), FVector2f(Width, Size.Y - 2 * Width), Color);
}

void FPainter::Line(const TArray<FVector2f>& Points, const FLinearColor& Color, float Thickness) const
{
	TArray<FVector2f> Placed;
	Placed.Reserve(Points.Num());
	for (const FVector2f& Point : Points)
	{
		Placed.Add(Origin + Point * Scale);
	}
	FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), MoveTemp(Placed), ESlateDrawEffect::None, Color, true, Thickness * Scale);
}

void FPainter::Fill(const TArray<FVector2f>& Points, const FLinearColor& Color) const
{
	if (Points.Num() < 3 || Color.A <= 0)
	{
		return;
	}
	// Свои треугольники Slate рисует в координатах окна: точки переводятся его же преобразованием виджета.
	const FSlateRenderTransform& ToWindow = Geometry.GetAccumulatedRenderTransform();
	const FColor Tint = Color.ToFColor(true);
	TArray<FSlateVertex> Vertices;
	TArray<SlateIndex> Indices;
	for (const FVector2f& Point : Points)
	{
		Vertices.Add(FSlateVertex::Make(ToWindow, Origin + Point * Scale, FVector2f(0.5f, 0.5f), Tint));
	}
	for (int32 Index = 2; Index < Points.Num(); ++Index)
	{
		Indices.Append({ SlateIndex(0), SlateIndex(Index - 1), SlateIndex(Index) });
	}
	const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
	FSlateDrawElement::MakeCustomVerts(Out, Layer, Handle, Vertices, Indices, nullptr, 0, 0);
}

void FPainter::Arc(const FVector2f& Center, float Inner, float Outer, float FromDegrees, float ToDegrees, const FLinearColor& Color) const
{
	// Дуга — полоска из четырёхугольников, не длиннее ArcStepDegrees каждый.
	const float ArcStepDegrees = 4.f;
	const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FMath::Abs(ToDegrees - FromDegrees) / ArcStepDegrees));
	const auto At = [&Center](float Degrees, float Radius)
	{
		const float Radians = FMath::DegreesToRadians(Degrees);
		return Center + Radius * FVector2f(FMath::Sin(Radians), -FMath::Cos(Radians));
	};
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		const float From = FMath::Lerp(FromDegrees, ToDegrees, float(Step) / Steps);
		const float To = FMath::Lerp(FromDegrees, ToDegrees, float(Step + 1) / Steps);
		Fill({ At(From, Inner), At(From, Outer), At(To, Outer), At(To, Inner) }, Color);
	}
}

void FPainter::Soft(const FVector2f& Corner, const FVector2f& Size, float Edge, const FLinearColor& Color) const
{
	if (Color.A <= 0)
	{
		return;
	}
	// Сетка 4 x 4: по краю точки прозрачные, внутренние четыре — цвета Color. Углы — веера, чтобы край был круглым.
	const FSlateRenderTransform& ToWindow = Geometry.GetAccumulatedRenderTransform();
	const FColor Solid = Color.ToFColor(true);
	const FColor Clear(Solid.R, Solid.G, Solid.B, 0);
	TArray<FSlateVertex> Vertices;
	TArray<SlateIndex> Indices;
	const auto Add = [&](const FVector2f& Point, const FColor& Tint)
	{
		Vertices.Add(FSlateVertex::Make(ToWindow, Origin + Point * Scale, FVector2f(0.5f, 0.5f), Tint));
		return SlateIndex(Vertices.Num() - 1);
	};
	const auto Quad = [&](SlateIndex A, SlateIndex B, SlateIndex C, SlateIndex D)
	{
		Indices.Append({ A, B, C, A, C, D });
	};
	const FVector2f Far = Corner + Size;
	const SlateIndex TopLeft = Add(Corner, Solid);
	const SlateIndex TopRight = Add(FVector2f(Far.X, Corner.Y), Solid);
	const SlateIndex BottomRight = Add(Far, Solid);
	const SlateIndex BottomLeft = Add(FVector2f(Corner.X, Far.Y), Solid);
	Quad(TopLeft, TopRight, BottomRight, BottomLeft);
	// Стороны: сплошное ребро и прозрачное, отодвинутое наружу.
	const SlateIndex Inner[] = { TopLeft, TopRight, BottomRight, BottomLeft };
	const FVector2f Out2[] = { FVector2f(0, -Edge), FVector2f(Edge, 0), FVector2f(0, Edge), FVector2f(-Edge, 0) };
	const FVector2f Points[] = { Corner, FVector2f(Far.X, Corner.Y), Far, FVector2f(Corner.X, Far.Y) };
	for (int32 Side = 0; Side < 4; ++Side)
	{
		const int32 Next = (Side + 1) % 4;
		Quad(Inner[Side], Add(Points[Side] + Out2[Side], Clear), Add(Points[Next] + Out2[Side], Clear), Inner[Next]);
	}
	// Углы: четверть круга веером из угла.
	const int32 FanSteps = 6;
	for (int32 CornerIndex = 0; CornerIndex < 4; ++CornerIndex)
	{
		const float Start = -180.f + CornerIndex * 90.f;  // левый верхний угол смотрит влево-вверх
		SlateIndex Previous = 0;
		for (int32 Step = 0; Step <= FanSteps; ++Step)
		{
			const float Radians = FMath::DegreesToRadians(Start + 90.f * Step / FanSteps);
			const SlateIndex Rim = Add(Points[CornerIndex] + Edge * FVector2f(FMath::Cos(Radians), FMath::Sin(Radians)), Clear);
			if (Step > 0)
			{
				Indices.Append({ Inner[CornerIndex], Previous, Rim });
			}
			Previous = Rim;
		}
	}
	const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
	FSlateDrawElement::MakeCustomVerts(Out, Layer, Handle, Vertices, Indices, nullptr, 0, 0);
}

void FPainter::Fade(const FVector2f& Corner, const FVector2f& Size, const FLinearColor& From, const FLinearColor& To, bool bDown) const
{
	// У Slate «горизонтальный» градиент — полосы горизонтальные: цвет меняется сверху вниз.
	const FVector2f Extent = Size * Scale;
	const TArray<FSlateGradientStop> Stops = { FSlateGradientStop(FVector2D::ZeroVector, From), FSlateGradientStop(FVector2D(Extent), To) };
	FSlateDrawElement::MakeGradient(Out, Layer, Geometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Origin + Corner * Scale)),
		Stops, bDown ? Orient_Horizontal : Orient_Vertical, ESlateDrawEffect::None);
}

float FPainter::Text(const FString& String, const FVector2f& Corner, EFont Font, float PixelSize, const FLinearColor& Color, int32 Tracking) const
{
	return OutlinedText(String, Corner, Font, PixelSize, Color, Tracking, 0, FLinearColor::Transparent);
}

float FPainter::OutlinedText(const FString& String, const FVector2f& Corner, EFont Font, float PixelSize, const FLinearColor& Color,
	int32 Tracking, int32 OutlinePixels, const FLinearColor& OutlineColor) const
{
	if (String.IsEmpty())
	{
		return 0;
	}
	// Обводка в точках макета; на крупном кадре она растёт вместе с буквой.
	const int32 Outline = OutlinePixels > 0 ? FMath::Max(1, FMath::RoundToInt32(OutlinePixels * Scale)) : 0;
	const FSlateFontInfo Info = GetOutlinedFont(Font, PixelSize * Scale, Tracking, Outline, OutlineColor);
	// Строка раскладывается по буквам заранее (MakeShapedText): только так Slate ставит разрядку.
	const FShapedGlyphSequenceRef Shaped = FSlateApplication::Get().GetRenderer()->GetFontCache()->ShapeBidirectionalText(
		String, Info, Geometry.Scale, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::Auto);
	const float Width = Shaped->GetMeasuredWidth() / Geometry.Scale;
	if (Color.A > 0)
	{
		const FVector2f Extent(Width, PixelSize * Scale * 2);
		FSlateDrawElement::MakeShapedText(Out, Layer, Geometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Origin + Corner * Scale)),
			Shaped, ESlateDrawEffect::None, Color, OutlineColor);
	}
	return Width / Scale;
}

FVector2f GetFramePoint(const FGeometry& Geometry, const FPointerEvent& Event)
{
	return GetFramePoint(FVector2f(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())), Geometry.GetLocalSize());
}

FVector2f GetFramePoint(const FVector2f& Local, const FVector2f& Size)
{
	// То же вписывание макета в виджет, что у FPainter::ForFrame, только в обратную сторону.
	const float Scale = FMath::Min(Size.X / FrameSize.X, Size.Y / FrameSize.Y);
	const FVector2f Origin = (Size - FrameSize * Scale) / 2;
	return (Local - Origin) / Scale;
}

void PaintTubeGlass(const FPainter& Glass, const FVector2f& Size)
{
	// Каждые восемь точек три тёмные; к краям стекло темнеет на пятую часть размера.
	const FLinearColor ScanLine(0.f, 0.f, 0.f, 0.32f);
	const FLinearColor EdgeShade(0.f, 0.f, 0.f, 0.5f);
	for (float Line = 5; Line < Size.Y; Line += 8)
	{
		Glass.Box(FVector2f(0, Line), FVector2f(Size.X, 3), ScanLine);
	}
	const FVector2f Edge = Size * 0.2f;
	Glass.Fade(FVector2f::ZeroVector, FVector2f(Edge.X, Size.Y), EdgeShade, FLinearColor::Transparent, false);
	Glass.Fade(FVector2f(Size.X - Edge.X, 0), FVector2f(Edge.X, Size.Y), FLinearColor::Transparent, EdgeShade, false);
	Glass.Fade(FVector2f::ZeroVector, FVector2f(Size.X, Edge.Y), EdgeShade, FLinearColor::Transparent, true);
	Glass.Fade(FVector2f(0, Size.Y - Edge.Y), FVector2f(Size.X, Edge.Y), FLinearColor::Transparent, EdgeShade, true);
}

float MeasureText(const FString& String, EFont Font, float PixelSize, int32 Tracking)
{
	if (String.IsEmpty())
	{
		return 0;
	}
	// Та же раскладка по буквам, что и при рисовании: ширина — вместе с разрядкой после каждой буквы.
	const FShapedGlyphSequenceRef Shaped = FSlateApplication::Get().GetRenderer()->GetFontCache()->ShapeBidirectionalText(
		String, GetFont(Font, PixelSize, Tracking), 1.f, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::Auto);
	return float(Shaped->GetMeasuredWidth());
}

TArray<FString> WrapText(const FString& Text, EFont Font, float PixelSize, float Width, int32 Tracking)
{
	TArray<FString> Paragraphs;
	Text.ParseIntoArray(Paragraphs, TEXT("\n"), false);
	TArray<FString> Lines;
	for (const FString& Paragraph : Paragraphs)
	{
		TArray<FString> Words;
		Paragraph.ParseIntoArray(Words, TEXT(" "), true);
		FString Line;
		for (const FString& Word : Words)
		{
			const FString Longer = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
			if (!Line.IsEmpty() && MeasureText(Longer, Font, PixelSize, Tracking) > Width)
			{
				Lines.Add(Line);
				Line = Word;
			}
			else
			{
				Line = Longer;
			}
		}
		Lines.Add(Line);
	}
	return Lines;
}

int32 GetTypedInLine(const TArray<FString>& Lines, int32 Index, int32 Typed)
{
	int32 Before = 0;
	for (int32 Line = 0; Line < Index; ++Line)
	{
		Before += Lines[Line].Len() + 1;
	}
	return FMath::Clamp(Typed - Before, 0, Lines[Index].Len());
}
