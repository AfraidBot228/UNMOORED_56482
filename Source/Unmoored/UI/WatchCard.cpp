#include "UI/WatchCard.h"

#include "Framework/Application/SlateApplication.h"
#include "UI/Painter.h"

namespace
{
	// Размеры — в точках кадра 1280x720.
	const FVector2f Corner(60.f, 46.f);
	const float TitleFont = 84.f;
	const int32 TitleTracking = 40;
	const float TitleLine = 0.8f * TitleFont;  // строка ниже кегля: буквы стоят плотно к линии
	const float SubFont = 15.f;
	const int32 SubTracking = 60;
	const float RuleHeight = 2.f;

	// Титр держится ShownSeconds: проявляется за первую долю, гаснет за последнюю; линия вытягивается слева направо.
	const float ShownSeconds = 4.5f;
	const float FadeInShare = 0.05f;
	const float FadeOutShare = 0.14f;
	const float RuleGrowShare = 0.1f;
	const FLinearColor Edge(0.f, 0.f, 0.f, 0.6f);  // тёмная кромка букв: титр читается и на светлом кадре
}

void SWatchCard::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
}

void SWatchCard::Show(const FString& InTitle, const FString& InSub, bool bInNight)
{
	Title = InTitle;
	Sub = InSub;
	bNight = bInNight;
	ShownAt = FSlateApplication::Get().GetCurrentTime();
}

int32 SWatchCard::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const float Share = float(FSlateApplication::Get().GetCurrentTime() - ShownAt) / ShownSeconds;
	if (Share < 0 || Share >= 1)
	{
		return LayerId;
	}
	const float Opacity = Share < FadeInShare ? Share / FadeInShare : (Share > 1 - FadeOutShare ? (1 - Share) / FadeOutShare : 1.f);
	FLinearColor Color = bNight ? Phosphor::White : Phosphor::Green;
	Color.A = Opacity;
	const FLinearColor Shade(Edge.R, Edge.G, Edge.B, Edge.A * Opacity);

	const FPainter Painter = FPainter::ForFrame(OutDrawElements, AllottedGeometry, LayerId);
	const float Width = Painter.OutlinedText(Title, FVector2f(Corner.X, GetTextTop(Corner.Y, TitleLine, EFont::DotRound, TitleFont)),
		EFont::DotRound, TitleFont, Color, TitleTracking, 2, Shade);
	const float RuleTop = Corner.Y + TitleLine + 12;
	Painter.Box(FVector2f(Corner.X, RuleTop), FVector2f(Width * FMath::Min(Share / RuleGrowShare, 1.f), RuleHeight), Color);
	Painter.OutlinedText(Sub, FVector2f(Corner.X, RuleTop + RuleHeight + 8), EFont::Mono, SubFont, Color, SubTracking, 1, Shade);
	return LayerId;
}
