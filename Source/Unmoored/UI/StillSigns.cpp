#include "UI/StillSigns.h"

#include "UI/Painter.h"

namespace
{
	// Все размеры — в точках кадра 1280x720. Знаки и гладь — в полосе 360 x 44 над низом кадра.
	const FVector2f FrameSize(1280.f, 720.f);
	const FVector2f StripCorner(460.f, 586.f);
	const float StripMiddle = 180.f;
	const float WaterY = 22.f;
	const float SignXs[] = { 78.f, 146.f, 214.f, 282.f };  // рука, дыхание, глаз, тумблер: середины знаков
	const float SignTop = 8.f;                       // знак — 28 x 28
	const float SignGap = 21.f;                      // у знака гладь разорвана на столько в каждую сторону
	const float HalfWater = 150.f;                   // половина длины глади при полном воздухе

	const float ShowSeconds = 0.4f;                  // знаки проявляются и гаснут
	const float NearShare = 0.5f;                    // пока монстр только подходит или уходит, они вполсилы
	const float LoudNoise = 0.5f;                    // с такого шума гладь и круги краснеют
	const float LowAir = 0.3f;                       // воздуха меньше этого — гладь мерцает
	const float WakeSeconds = 1.5f;                  // круг вокруг горящего знака расходится за столько
	const float GaspWakeSeconds = 0.9f;
	const float RingSeconds = 1.5f;                  // круг от курсора
	const int32 RingCount = 8;
	const float ClickRing = 50.f;                    // щелчок слышнее: его круг шире на столько
	const float KeyFont = 12.f;
	const int32 KeyTracking = 240;
	const FLinearColor Wash(0.0024f, 0.0033f, 0.0037f);

	FLinearColor Faded(const FLinearColor& Color, float Opacity)
	{
		return FLinearColor(Color.R, Color.G, Color.B, Color.A * Opacity);
	}

	// Знак — несколько ломаных в квадрате 28 x 28. Дуги и кривые набираются отрезками.
	using FStrokes = TArray<TArray<FVector2f>>;

	// Дуга: градусы по кадру — 0 вправо, 90 вниз.
	void AddArc(TArray<FVector2f>& Path, const FVector2f& Center, float Radius, float FromDegrees, float ToDegrees)
	{
		const int32 Steps = FMath::Max(2, FMath::CeilToInt32(FMath::Abs(ToDegrees - FromDegrees) / 30.f));
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const float Radians = FMath::DegreesToRadians(FMath::Lerp(FromDegrees, ToDegrees, float(Step) / Steps));
			Path.Add(Center + Radius * FVector2f(FMath::Cos(Radians), FMath::Sin(Radians)));
		}
	}

	// Кривая Безье от последней точки пути через две опорные к To.
	void AddCurve(TArray<FVector2f>& Path, const FVector2f& First, const FVector2f& Second, const FVector2f& To)
	{
		const FVector2f From = Path.Last();
		for (int32 Step = 1; Step <= 8; ++Step)
		{
			const float T = Step / 8.f;
			const float U = 1 - T;
			Path.Add(U * U * U * From + 3 * U * U * T * First + 3 * U * T * T * Second + T * T * T * To);
		}
	}

	// Рука: четыре пальца со скруглёнными кончиками и ладонь с большим пальцем.
	FStrokes MakeHand()
	{
		const auto Finger = [](float X, float From, float Top, float To)
		{
			TArray<FVector2f> Path = { FVector2f(X, From), FVector2f(X, Top) };
			AddArc(Path, FVector2f(X + 1.6f, Top), 1.6f, 180, 360);
			Path.Add(FVector2f(X + 3.2f, To));
			return Path;
		};
		TArray<FVector2f> Palm = Finger(18.1f, 13.5f, 8.6f, 17.5f);
		AddCurve(Palm, FVector2f(21.3f, 22.1f), FVector2f(18.6f, 25.5f), FVector2f(14.4f, 25.5f));
		AddCurve(Palm, FVector2f(11.3f, 25.5f), FVector2f(9.5f, 23.9f), FVector2f(7.9f, 21.3f));
		Palm.Add(FVector2f(4.7f, 16.6f));
		AddCurve(Palm, FVector2f(3.8f, 15.1f), FVector2f(5.6f, 13.7f), FVector2f(6.8f, 14.9f));
		Palm.Append({ FVector2f(8.5f, 16.8f), FVector2f(8.5f, 15.f) });
		return { Finger(8.5f, 15.f, 6.4f, 12.5f), Finger(11.7f, 12.5f, 4.7f, 12.5f), Finger(14.9f, 12.5f, 5.6f, 13.5f), Palm };
	}

	// Дыхание: три струи с завитками на концах.
	FStrokes MakeBreath()
	{
		TArray<FVector2f> Top = { FVector2f(4, 10), FVector2f(16, 10) };
		AddArc(Top, FVector2f(16, 7), 3, 90, -180);
		TArray<FVector2f> Mid = { FVector2f(2.5f, 14.5f), FVector2f(22, 14.5f) };
		AddArc(Mid, FVector2f(22, 17.7f), 3.2f, -90, 180);
		TArray<FVector2f> Low = { FVector2f(5, 19), FVector2f(12.5f, 19) };
		AddArc(Low, FVector2f(12.5f, 21.6f), 2.6f, -90, 180);
		return { Top, Mid, Low };
	}

	// Глаз: миндалина и зрачок.
	FStrokes MakeEye()
	{
		TArray<FVector2f> Lids = { FVector2f(2.5f, 14) };
		AddCurve(Lids, FVector2f(6.5f, 7.6f), FVector2f(21.5f, 7.6f), FVector2f(25.5f, 14));
		AddCurve(Lids, FVector2f(21.5f, 20.4f), FVector2f(6.5f, 20.4f), FVector2f(2.5f, 14));
		TArray<FVector2f> Pupil;
		AddArc(Pupil, FVector2f(14, 14), 3.4f, 0, 360);
		return { Lids, Pupil };
	}

	// Тумблер: плита со скруглёнными углами, рычажок вверх и шарик на его конце.
	FStrokes MakeToggle()
	{
		TArray<FVector2f> Plate = { FVector2f(8, 17.5f), FVector2f(20, 17.5f) };
		AddArc(Plate, FVector2f(20, 20), 2.5f, -90, 0);
		Plate.Add(FVector2f(22.5f, 22));
		AddArc(Plate, FVector2f(20, 22), 2.5f, 0, 90);
		Plate.Add(FVector2f(8, 24.5f));
		AddArc(Plate, FVector2f(8, 22), 2.5f, 90, 180);
		Plate.Add(FVector2f(5.5f, 20));
		AddArc(Plate, FVector2f(8, 20), 2.5f, 180, 270);
		TArray<FVector2f> Knob;
		AddArc(Knob, FVector2f(19.4f, 5.2f), 2.4f, 0, 360);
		return { Plate, { FVector2f(14, 17.5f), FVector2f(18.4f, 7.4f) }, Knob };
	}

	void AddCircle(TArray<FVector2f>& Path, const FVector2f& Center, float Radius)
	{
		for (int32 Angle = 0; Angle <= 360; Angle += 10)
		{
			const float Radians = FMath::DegreesToRadians(float(Angle));
			Path.Add(Center + Radius * FVector2f(FMath::Cos(Radians), FMath::Sin(Radians)));
		}
	}
}

void SStillSigns::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
	SetCanTick(true);
	Rings.SetNum(RingCount);
}

void SStillSigns::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SLeafWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const float Target = State.bListen ? 1.f : (State.bNear ? NearShare : 0.f);
	Shown = FMath::FInterpConstantTo(Shown, Target, InDeltaTime, 1.f / ShowSeconds);
	Phase += InDeltaTime * (1.6f + 5.f * State.Noise);  // чем громче, тем быстрее бежит волна
	Wake += InDeltaTime;

	// Круги по воде от курсора: пока монстр рядом, каждое движение мыши видно; щелчок — круг шире.
	const bool bWet = (State.bListen || State.bNear) && State.bCursor;
	const FVector2f Cursor = State.CursorShare * FrameSize;
	const bool bMoved = FVector2f::Distance(Cursor, LastCursor) > 1.5f;
	LastCursor = Cursor;
	float Extra = -1;  // меньше нуля — круга в этом кадре нет
	if (bWet && (State.bMouse || bMoved))
	{
		NextRing -= InDeltaTime;
		if (NextRing <= 0)
		{
			NextRing = State.bMouse ? 0.13f : 0.26f;
			Extra = 0;
		}
	}
	else
	{
		NextRing = 0;
	}
	if (bWet && State.bListen && State.bClick)
	{
		Extra = ClickRing;
	}
	for (FRing& Ring : Rings)
	{
		if (Ring.Age >= 1 && Extra >= 0)
		{
			Ring = { State.CursorShare, 0.f, Extra };
			Extra = -1;
		}
		Ring.Age = FMath::Min(Ring.Age + InDeltaTime / RingSeconds, 1.f);
	}
}

int32 SStillSigns::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FPainter Back = FPainter::ForFrame(OutDrawElements, AllottedGeometry, LayerId);
	const FPainter Under = Back.OnLayer(1);  // подкладка тушью под каждой линией: знак читается на любом кадре
	const FPainter Ink = Back.OnLayer(2);
	const bool bLoud = State.Noise > LoudNoise;

	// Круги от курсора.
	for (const FRing& Ring : Rings)
	{
		if (Ring.Age < 1)
		{
			const float Spread = 1 - (1 - Ring.Age) * (1 - Ring.Age);
			TArray<FVector2f> Circle;
			AddCircle(Circle, (Ring.Center * AllottedGeometry.GetLocalSize() - Back.Origin) / Back.Scale, 6 + (38 + 60 * State.Noise + Ring.Extra) * Spread);
			Ink.Line(Circle, Faded(bLoud ? Chart::Minium : Chart::Bone, (1 - Ring.Age) * (State.bListen ? 0.9f : 0.4f)), 1.1f + 1.5f * State.Noise);
		}
	}
	if (Shown <= 0.01f)
	{
		return LayerId + 2;
	}

	// Круг тишины: тонкое кольцо гладкой воды. Пока он подходит, кольцо бледное; слушает — ярче, курсор за ним — красное.
	if (State.bCalm)
	{
		TArray<FVector2f> Circle;
		AddCircle(Circle, State.CalmCenter, State.CalmRadius);
		const bool bOut = State.bListen && State.bMouse;
		Under.Line(Circle, Faded(Chart::Ink, 0.5f * Shown), 4.f);
		Ink.Line(Circle, Faded(bOut ? Chart::Minium : Chart::Bone, (State.bListen ? 0.85f : 0.45f) * Shown), bOut ? 2.f : 1.4f);
	}

	// Размыв туши под полосой и разметка: где лежит гладь при полном воздухе.
	Back.Soft(StripCorner + FVector2f(40, 18), FVector2f(280, 12), 26, Faded(Wash, 0.6f * Shown));
	const auto At = [](float X, float Y) { return StripCorner + FVector2f(X, Y); };
	const FLinearColor Track = Faded(Chart::Bone, 0.3f * Shown);
	float TrackFrom = StripMiddle - HalfWater;
	for (const float SignX : SignXs)
	{
		Ink.Line({ At(TrackFrom, WaterY), At(SignX - SignGap, WaterY) }, Track, 1);
		TrackFrom = SignX + SignGap;
	}
	Ink.Line({ At(TrackFrom, WaterY), At(StripMiddle + HalfWater, WaterY) }, Track, 1);
	Ink.Line({ At(StripMiddle - HalfWater, 18), At(StripMiddle - HalfWater, 26) }, Track, 1);
	Ink.Line({ At(StripMiddle + HalfWater, 18), At(StripMiddle + HalfWater, 26) }, Track, 1);

	// Гладь воды: длина — запас воздуха, волна — шум. У знаков линия разорвана.
	const float Half = HalfWater * FMath::Max(State.Air, 0.02f) * State.Grow;
	const float Swell = State.bListen ? 0.5f + 10.5f * State.Noise + (State.bMouse ? 3.f : 0.f) : 0.f;
	const float Flicker = State.bHolding && State.Air < LowAir ? 0.775f + 0.225f * FMath::Cos(2 * PI * Wake / 0.7f) : 1.f;
	const FLinearColor WaterColor = Faded(bLoud ? Chart::Minium : Chart::Bone, Shown * Flicker);
	TArray<FVector2f> Piece;
	const auto Flush = [&]()
	{
		if (Piece.Num() > 1)
		{
			Under.Line(Piece, Faded(Chart::Ink, 0.6f * Shown), 4.5f);
			Ink.Line(Piece, WaterColor, 1.5f);
		}
		Piece.Reset();
	};
	for (float X = -Half; X <= Half; X += 4)
	{
		const float Far = FMath::Abs(X);
		float Gap = HalfWater;
		for (const float SignX : SignXs)
		{
			Gap = FMath::Min(Gap, FMath::Abs(StripMiddle + X - SignX) - SignGap);
		}
		if (Gap < 0)
		{
			Flush();
			continue;
		}
		const float Wave = FMath::Sin(X * 0.085f + Phase) * 0.62f + FMath::Sin(X * 0.19f - Phase * 1.7f) * 0.38f;
		Piece.Add(At(StripMiddle + X, WaterY + Swell * FMath::Min3(1.f, Gap / 14, (Half - Far) / 14) * Wave));
	}
	Flush();

	// Четыре знака. Загорается тот, чем игрок сейчас шумит; шумный вдох — знак дыхания краснеет.
	static const FStrokes Signs[] = { MakeHand(), MakeBreath(), MakeEye(), MakeToggle() };
	const bool bOn[] = { State.bListen && State.bMouse, State.bListen && State.bBreath && !State.bGasp, State.bListen && State.bGaze, State.bDevice };
	for (int32 Index = 0; Index < int32(UE_ARRAY_COUNT(Signs)); ++Index)
	{
		const bool bGasp = Index == 1 && State.bGasp;
		const bool bLit = bOn[Index] || bGasp;
		const FLinearColor Color = Faded(bGasp ? Chart::Minium : (bLit ? Chart::Brass : Chart::Bone), (bLit ? 1.f : 0.5f) * Shown);
		const FVector2f Corner = At(SignXs[Index] - 14, SignTop);
		for (const TArray<FVector2f>& Stroke : Signs[Index])
		{
			TArray<FVector2f> Placed;
			for (const FVector2f& Point : Stroke)
			{
				Placed.Add(Corner + Point);
			}
			Under.Line(Placed, Faded(Chart::Ink, 0.6f * Shown), bLit ? 5.f : 4.f);
			Ink.Line(Placed, Color, bGasp ? 2.6f : (bLit ? 2.2f : 1.4f));
		}
		if (bLit)
		{
			// Круг расходится от горящего знака, как от брошенного в воду.
			const float Age = FMath::Fmod(Wake, bGasp ? GaspWakeSeconds : WakeSeconds) / (bGasp ? GaspWakeSeconds : WakeSeconds);
			TArray<FVector2f> Circle;
			AddCircle(Circle, Corner + FVector2f(14, 14), 17 * FMath::Lerp(0.72f, 1.45f, Age));
			Ink.Line(Circle, Faded(Color, 0.9f * (1 - Age)), 1.2f);
		}
	}

	// Под знаком дыхания — какой кнопкой не дышать, пока игрок дышит; под тумблером — что шумит под током.
	const auto Caption = [&](const FString& Text, float SignX)
	{
		const float Width = MeasureText(Text, EFont::CapsBold, KeyFont, KeyTracking);
		Ink.OutlinedText(Text, At(SignX - (Width - KeyFont * KeyTracking / 1000.f) / 2, GetTextTop(40, KeyFont, EFont::CapsBold, KeyFont)),
			EFont::CapsBold, KeyFont, Faded(Chart::Brass, Shown), KeyTracking, 1, Faded(Chart::Ink, Shown));
	};
	if (State.bListen && !State.bHolding)
	{
		Caption(State.BreathKey, SignXs[1]);
	}
	if (State.bDevice)
	{
		Caption(State.DeviceName, SignXs[3]);
	}
	return LayerId + 2;
}
