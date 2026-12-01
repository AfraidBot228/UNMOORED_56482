#include "UI/EdgeGlow.h"

#include "UI/Painter.h"

namespace
{
	// Свечение — два слоя: широкий слабый и узкий у самого края, вместе они сходят на нет мягко, без видимой границы.
	// Ширина — в долях ширины кадра.
	const float WideShare = 0.2f;
	const float NarrowShare = 0.06f;
}

void SEdgeGlow::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
}

void SEdgeGlow::Show(int32 InSide, const FLinearColor& InColor)
{
	Side = InSide;
	Color = InColor;
}

int32 SEdgeGlow::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (Side == 0 || Color.A <= 0)
	{
		return LayerId;
	}
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const FPainter Glow{ OutDrawElements, AllottedGeometry, LayerId };
	const FLinearColor Edge(Color.R, Color.G, Color.B, Color.A / 2);
	const FLinearColor None(Color.R, Color.G, Color.B, 0.f);
	for (const float Share : { WideShare, NarrowShare })
	{
		const float Width = Size.X * Share;
		Glow.Fade(FVector2f(Side < 0 ? 0.f : Size.X - Width, 0.f), FVector2f(Width, Size.Y), Side < 0 ? Edge : None, Side < 0 ? None : Edge, false);
	}
	return LayerId;
}
