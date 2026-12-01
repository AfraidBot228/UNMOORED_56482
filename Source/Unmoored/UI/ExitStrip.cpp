#include "UI/ExitStrip.h"

#include "Framework/Application/SlateApplication.h"
#include "UI/Painter.h"

namespace
{
	// Все размеры — в точках кадра 1280x720.
	const FVector2f FrameSize(1280.f, 720.f);
	const float StripHeight = 46.f;      // полоса во всю ширину кадра у нижнего края
	const float TopAlpha = 0.18f;        // подложка: у верхнего края полосы — едва, к нижнему краю кадра — гуще
	const float ShadeAlpha = 0.62f;
	const float HoverShadeAlpha = 0.8f;
	const float HoverAmber = 0.32f;      // под курсором подложка наливается янтарём на эту долю
	const float LineInset = 140.f;       // волосяная линия по верху полосы — короче кадра на столько с каждой стороны
	const float LineAlpha = 0.5f;
	const float HoverLineAlpha = 0.95f;

	// Двойной шеврон вниз из точек, как у стрелки подсказки: '#' — точка.
	const TCHAR* const Chevron[] = { TEXT("##.....##"), TEXT(".##...##."), TEXT("..##.##.."), TEXT("...###..."), TEXT("....#....") };
	const int32 ChevronColumns = 9;
	const float Dot = 4.f;
	const float ChevronStep = 11.f;      // нижний шеврон — на столько ниже верхнего
	const float DimShare = 0.8f;         // без курсора шеврон чуть тлеет
	const float RunSeconds = 1.1f;       // под курсором по шеврону вниз бежит накал: шеврон горит LitShare круга
	const float LitShare = 0.5f;
	const FLinearColor Shade(0.f, 0.f, 0.f, 0.9f);  // тёмная кромка точки: шеврон виден и на светлом кадре

	const float FadeSeconds = 0.25f;     // полоса проявляется и гаснет вместе с подходом камеры
	const float GlowSeconds = 0.12f;
	const float GuidePulseSeconds = 1.6f;  // урок ведёт к полосе: накал дышит с таким периодом
	const float GuidePulseShare = 0.7f;    // и доходит до этой доли накала под курсором
}

void SExitStrip::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
}

void SExitStrip::Show(bool bInShown, bool bInHover, bool bInGuide)
{
	bShown = bInShown;
	bHover = bInHover;
	bGuide = bInGuide;
}

bool SExitStrip::Holds(const FVector2D& Cursor, const FVector2D& ViewSize)
{
	if (ViewSize.X <= 0 || ViewSize.Y <= 0)
	{
		return false;
	}
	// То же вписывание кадра в окно, что у FPainter::ForFrame.
	const double Scale = FMath::Min(ViewSize.X / FrameSize.X, ViewSize.Y / FrameSize.Y);
	const FVector2D Point = (Cursor - (ViewSize - FVector2D(FrameSize) * Scale) / 2) / Scale;
	return Point.Y >= FrameSize.Y - StripHeight && Point.X >= 0 && Point.X <= FrameSize.X;
}

float SExitStrip::GetCover() const
{
	return StripHeight * Opacity;
}

void SExitStrip::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SLeafWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	Opacity = FMath::FInterpConstantTo(Opacity, bShown ? 1.f : 0.f, InDeltaTime, 1.f / FadeSeconds);
	// Урок ведёт к полосе — накал мягко дышит, как подсказка у приборов; под курсором — полный.
	const float Pulse = GuidePulseShare * (0.5f - 0.5f * FMath::Cos(2.f * PI * float(FMath::Fmod(InCurrentTime, double(GuidePulseSeconds))) / GuidePulseSeconds));
	Glow = FMath::FInterpConstantTo(Glow, bShown ? (bHover ? 1.f : (bGuide ? Pulse : 0.f)) : 0.f, InDeltaTime, 1.f / GlowSeconds);
}

int32 SExitStrip::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (Opacity <= 0)
	{
		return LayerId;
	}
	const FPainter Painter = FPainter::ForFrame(OutDrawElements, AllottedGeometry, LayerId);
	const FPainter Under = Painter.OnLayer(1);
	const FPainter Ink = Painter.OnLayer(2);
	const float Top = FrameSize.Y - StripHeight;

	// Подложка: сверху прозрачная, к нижнему краю гуще; под курсором — с янтарём.
	const FLinearColor Base = FMath::Lerp(FLinearColor::Black, Phosphor::Amber, HoverAmber * Glow);
	Painter.Fade(FVector2f(0, Top), FVector2f(FrameSize.X, StripHeight), Base.CopyWithNewOpacity(TopAlpha * Opacity),
		Base.CopyWithNewOpacity(FMath::Lerp(ShadeAlpha, HoverShadeAlpha, Glow) * Opacity), true);
	Ink.Box(FVector2f(LineInset, Top), FVector2f(FrameSize.X - 2 * LineInset, 1),
		Phosphor::Amber.CopyWithNewOpacity(FMath::Lerp(LineAlpha, HoverLineAlpha, Glow) * Opacity));

	// Двойной шеврон посередине: без курсора тлеет, под курсором по нему вниз бежит накал — верхний загорается первым.
	const FVector2f Corner(FrameSize.X / 2 - ChevronColumns * Dot / 2, FrameSize.Y - StripHeight / 2 - (UE_ARRAY_COUNT(Chevron) * Dot + ChevronStep) / 2);
	const float Time = float(FMath::Fmod(FSlateApplication::Get().GetCurrentTime(), double(RunSeconds)));
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const float Since = FMath::Fmod(Time - Index * RunSeconds / 2 + RunSeconds, RunSeconds);
		const float Lit = FMath::Lerp(DimShare, Since < RunSeconds * LitShare ? 1.f : DimShare, Glow) * Opacity;
		for (int32 Row = 0; Row < UE_ARRAY_COUNT(Chevron); ++Row)
		{
			for (int32 Column = 0; Chevron[Row][Column]; ++Column)
			{
				if (Chevron[Row][Column] == TEXT('#'))
				{
					const FVector2f At = Corner + FVector2f(Column * Dot, Index * ChevronStep + Row * Dot);
					Under.Box(At + FVector2f(1, 1), FVector2f(Dot), Shade.CopyWithNewOpacity(Shade.A * Lit));
					Ink.Box(At, FVector2f(Dot), Phosphor::Amber.CopyWithNewOpacity(Lit));
				}
			}
		}
	}
	return LayerId + 2;
}
