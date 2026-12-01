#include "UI/SkillCheck.h"

#include "UI/Painter.h"

namespace
{
	// Всё — в точках кадра 1280x720, углы — градусы по часовой от 12 часов (как у FPainter::Arc).
	const FVector2f Center(640.f, 360.f);
	const float Radius = 58.f;            // круг
	const float Band = 7.f;               // зоны — полоса на круге: на столько точек внутрь и наружу
	const float Line = 2.f;               // толщина линий кольца
	const float NeedleFrom = 25.f;        // стрелка — от значка мыши
	const float NeedleBeyond = 13.f;      // и за круг на столько
	const float WashRadius = 76.f;        // размыв туши под кольцом: кольцо читается на любом кадре
	const float WashEdge = 18.f;
	const float MouseHalf = 11.f;         // значок мыши: капсула 22 x 32 (полукруги радиусом MouseHalf и прямой бок 10)
	const float MouseSide = 5.f;
	const float IconFadeSeconds = 0.25f;  // значок мыши проступает со звоном
	const float AppearDegrees = 12.f;     // кольцо проявляется, пока стрелка проходит столько
	const float ResultSeconds = 0.5f;     // итог виден столько и гаснет
	const float GreatSpread = 18.f;       // Great: от кольца расходится круг на столько точек
	const float ShakePoints = 3.f;        // промах: кольцо вздрагивает вбок на столько и успокаивается
	const float ShakeSeconds = 0.25f;
	const float ShakeHz = 22.f;
	const FLinearColor Wash(0.0024f, 0.0033f, 0.0037f);

	FLinearColor Faded(const FLinearColor& Color, float Opacity)
	{
		return FLinearColor(Color.R, Color.G, Color.B, Color.A * Opacity);
	}

	FVector2f On(const FVector2f& At, float Distance, float Degrees)
	{
		const float Radians = FMath::DegreesToRadians(Degrees);
		return At + Distance * FVector2f(FMath::Sin(Radians), -FMath::Cos(Radians));
	}

	TArray<FVector2f> ArcPoints(const FVector2f& At, float Distance, float FromDegrees, float ToDegrees)
	{
		TArray<FVector2f> Points;
		const int32 Steps = FMath::Max(2, FMath::CeilToInt32(FMath::Abs(ToDegrees - FromDegrees) / 4.f));
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			Points.Add(On(At, Distance, FMath::Lerp(FromDegrees, ToDegrees, float(Step) / Steps)));
		}
		return Points;
	}
}

void SSkillCheck::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
}

int32 SSkillCheck::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!bShown)
	{
		return LayerId;
	}
	const FPainter Back = FPainter::ForFrame(OutDrawElements, AllottedGeometry, LayerId);
	const FPainter Under = Back.OnLayer(1);  // подкладка тушью под каждой линией
	const FPainter Ink = Back.OnLayer(2);
	const bool bDone = Check.Result != ECheckResult::None;
	const float Fade = bDone ? 1.f - FMath::SmoothStep(0.f, 1.f, Check.SinceResult / ResultSeconds) : 1.f;
	const float Icon = FMath::Clamp(Check.Since / IconFadeSeconds, 0.f, 1.f) * Fade;
	const float Ring = (bDone ? 1.f : FMath::Clamp(Check.Needle / AppearDegrees, 0.f, 1.f)) * Fade;
	if (Icon <= 0.01f)
	{
		return LayerId;
	}

	// Промах — кольцо вздрагивает вбок и успокаивается.
	const float Shake = Check.Result == ECheckResult::Miss && Check.SinceResult < ShakeSeconds
		? ShakePoints * (1.f - Check.SinceResult / ShakeSeconds) * FMath::Sin(2 * PI * ShakeHz * Check.SinceResult) : 0.f;
	const FVector2f At = Center + FVector2f(Shake, 0);
	const FLinearColor Lit = Check.Result == ECheckResult::Great ? Chart::Brass : (Check.Result == ECheckResult::Miss ? Chart::Minium : Chart::Bone);

	// Размыв туши: сплошной диск и мягкий край кольцами.
	Back.Arc(At, 0, WashRadius, 0, 360, Faded(Wash, 0.45f * FMath::Max(Icon, Ring)));
	for (int32 Step = 0; Step < 4; ++Step)
	{
		Back.Arc(At, WashRadius + WashEdge * Step / 4, WashRadius + WashEdge * (Step + 1) / 4, 0, 360, Faded(Wash, 0.45f * (1 - (Step + 1) / 5.f) * FMath::Max(Icon, Ring)));
	}

	// Значок мыши: капсула, кнопки разделены, левая — латунью.
	TArray<FVector2f> Body = { At + FVector2f(-MouseHalf, -MouseSide), At + FVector2f(-MouseHalf, MouseSide) };
	Body.Append(ArcPoints(At + FVector2f(0, MouseSide), MouseHalf, 270, 90));
	Body.Add(At + FVector2f(MouseHalf, -MouseSide));
	Body.Append(ArcPoints(At + FVector2f(0, -MouseSide), MouseHalf, 90, -90));
	const float ButtonY = -MouseSide + 1;
	TArray<FVector2f> Left = { At + FVector2f(0, ButtonY), At + FVector2f(-MouseHalf, ButtonY) };
	Left.Append(ArcPoints(At + FVector2f(0, -MouseSide), MouseHalf, 270, 360));
	Ink.Fill(Left, Faded(Chart::Brass, 0.85f * Icon));
	for (const TArray<FVector2f>& Stroke : { Body, TArray<FVector2f>{ At + FVector2f(-MouseHalf, ButtonY), At + FVector2f(MouseHalf, ButtonY) },
		TArray<FVector2f>{ At + FVector2f(0, -MouseSide - MouseHalf), At + FVector2f(0, ButtonY) } })
	{
		Under.Line(Stroke, Faded(Chart::Ink, 0.6f * Icon), 4.f);
		Ink.Line(Stroke, Faded(Chart::Bone, Icon), 1.7f);
	}
	if (Ring <= 0.01f)
	{
		return LayerId + 2;
	}

	// Круг.
	const TArray<FVector2f> Track = ArcPoints(At, Radius, 0, 360);
	Under.Line(Track, Faded(Chart::Ink, 0.6f * Ring), Line + 3);
	Ink.Line(Track, Faded(bDone ? Lit : Chart::Bone, 0.6f * Ring), Line);

	// Белая зона — контур, Great в её начале — залита.
	const float ZoneTo = Check.ZoneFrom + Check.GoodDegrees;
	TArray<FVector2f> Zone = ArcPoints(At, Radius + Band, Check.ZoneFrom, ZoneTo);
	TArray<FVector2f> Inner = ArcPoints(At, Radius - Band, ZoneTo, Check.ZoneFrom);
	Zone.Append(Inner);
	const FVector2f Closing = Zone[0];  // копия: Add со ссылкой на свой же элемент движок не принимает
	Zone.Add(Closing);
	Under.Line(Zone, Faded(Chart::Ink, 0.6f * Ring), Line + 3);
	Ink.Line(Zone, Faded(bDone ? Lit : Chart::Bone, Ring), Line);
	Under.Arc(At, Radius - Band - 1.5f, Radius + Band + 1.5f, Check.ZoneFrom, Check.ZoneFrom + Check.GreatDegrees, Faded(Chart::Ink, 0.6f * Ring));
	Ink.Arc(At, Radius - Band, Radius + Band, Check.ZoneFrom, Check.ZoneFrom + Check.GreatDegrees, Faded(bDone ? Lit : Chart::Bone, Ring));

	// Great — от кольца расходится круг, как от брошенного в воду.
	if (Check.Result == ECheckResult::Great)
	{
		const float Age = FMath::Clamp(Check.SinceResult / ResultSeconds, 0.f, 1.f);
		Ink.Line(ArcPoints(At, Radius + GreatSpread * Age, 0, 360), Faded(Chart::Brass, 0.8f * (1 - Age)), 1.4f);
	}

	// Стрелка: стоит там, где нажали (не нажали — у 12 часов).
	const float Needle = FMath::Clamp(Check.Needle, 0.f, 360.f);
	const TArray<FVector2f> Hand = { On(At, NeedleFrom, Needle), On(At, Radius + NeedleBeyond, Needle) };
	Under.Line(Hand, Faded(Chart::Ink, 0.7f * Ring), 6.f);
	Ink.Line(Hand, Faded(Chart::Minium, Ring), 2.6f);
	return LayerId + 2;
}
