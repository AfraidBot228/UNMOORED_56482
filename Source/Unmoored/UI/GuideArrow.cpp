#include "UI/GuideArrow.h"

#include "Framework/Application/SlateApplication.h"
#include "UI/Painter.h"

namespace
{
	// Размеры — в точках кадра высотой 720; на другом разрешении стрелка растёт в той же пропорции.
	const float DesignHeight = 720.f;

	// Шеврон из точек, остриём влево (у правого края он рисуется зеркально): '#' — точка.
	const TCHAR* const Chevron[] = { TEXT("...##"), TEXT("..##."), TEXT(".##.."), TEXT("##..."), TEXT(".##.."), TEXT("..##."), TEXT("...##") };
	const float Dot = 3.f;             // сторона точки
	const int32 ChevronCount = 3;
	const float ChevronStep = 13.f;    // от шеврона до шеврона
	const float EdgeGap = 18.f;        // от края кадра до ближнего шеврона: стрелка лежит в полосе поворота взгляда

	// Накал бежит к краю кадра: шеврон горит LitShare круга, остальное время тлеет на DimShare яркости.
	const float RunSeconds = 1.5f;
	const float LitShare = 0.34f;
	const float DimShare = 0.25f;
	const FLinearColor Shade(0.f, 0.f, 0.f, 0.9f);  // тёмная кромка точки: стрелка видна и на светлом кадре
}

void SGuideArrow::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
}

void SGuideArrow::Show(int32 InSide, const FLinearColor& InColor)
{
	Side = InSide;
	Color = InColor;
}

int32 SGuideArrow::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (Side == 0 || Color.A <= 0)
	{
		return LayerId;
	}
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const float Scale = Size.Y / DesignHeight;
	const FPainter Under{ OutDrawElements, AllottedGeometry, LayerId };
	const FPainter Ink{ OutDrawElements, AllottedGeometry, LayerId + 1 };
	const float Top = Size.Y / 2 - UE_ARRAY_COUNT(Chevron) * Dot * Scale / 2;
	const float Time = float(FMath::Fmod(FSlateApplication::Get().GetCurrentTime(), double(RunSeconds)));
	for (int32 Index = 0; Index < ChevronCount; ++Index)
	{
		// Дальний от края шеврон загорается первым, ближний — последним.
		const float Since = FMath::Fmod(Time - (ChevronCount - 1 - Index) * RunSeconds / ChevronCount + RunSeconds, RunSeconds);
		const float Lit = Since < RunSeconds * LitShare ? 1.f : DimShare;
		const FLinearColor Tint(Color.R, Color.G, Color.B, Color.A * Lit);
		const FLinearColor Edge(Shade.R, Shade.G, Shade.B, Shade.A * Color.A * Lit);
		for (int32 Row = 0; Row < UE_ARRAY_COUNT(Chevron); ++Row)
		{
			for (int32 Column = 0; Chevron[Row][Column]; ++Column)
			{
				if (Chevron[Row][Column] != TEXT('#'))
				{
					continue;
				}
				// У левого края точки считаются от него, у правого — зеркально от правого.
				const float FromEdge = (EdgeGap + Index * ChevronStep + Column * Dot) * Scale;
				const FVector2f Corner(Side < 0 ? FromEdge : Size.X - FromEdge - Dot * Scale, Top + Row * Dot * Scale);
				Under.Box(Corner + FVector2f(Scale, Scale), FVector2f(Dot * Scale), Edge);
				Ink.Box(Corner, FVector2f(Dot * Scale), Tint);
			}
		}
	}
	return LayerId + 1;
}
