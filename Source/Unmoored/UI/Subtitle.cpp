#include "UI/Subtitle.h"

#include "Framework/Application/SlateApplication.h"
#include "UI/Painter.h"

namespace
{
	// Все размеры — в точках кадра 1280x720; на другом разрешении субтитр растёт в той же пропорции (FPainter::ForFrame).
	const FVector2f FrameSize(1280.f, 720.f);

	// «Люминофор»: строка узким моноширинным шрифтом на тёмной полосе.
	const float AirFont = 22.f;
	const float AirLine = 29.9f;         // высота строки — 1,36 кегля
	const float AirCell = 0.6f * AirFont; // знакоместо моноширинного шрифта
	const float AirMaxWidth = 888.f;     // строка текста не шире
	const float AirPadX = 16.f;
	const float AirPadTop = 8.f;
	const float AirPadBottom = 9.f;
	const float AirBottom = 24.f;        // от низа кадра до полосы
	// Полоса полупрозрачная (решение 24.11.2026: плотный фон под репликой «слишком тёмный»): кадр под ней виден,
	// а буквы держит тёмная обводка.
	const float AirBackAlpha = 0.45f;
	const int32 AirOutline = 2;
	const FLinearColor AirScan(0.f, 0.f, 0.f, 0.32f);  // строки развёртки поверх полосы: каждая третья точка тёмная
	const float TagFont = 20.f;          // метка говорящего: тёмным по светящейся плашке
	const int32 TagTracking = 80;
	const float TagGap = 10.f;
	const float TailDotAlpha = 0.5f;     // точки шума на месте непринятых букв голоса в эфире
	const double CaretBlinkSeconds = 0.5;

	// «Лоция»: имя капителью, линейка, строка антиквой.
	const float InkFont = 26.f;
	const float InkLine = 33.8f;         // 1,3 кегля
	const float InkMaxWidth = 748.f;
	const float InkBottom = 30.f;
	const float InkPadX = 76.f;
	const float InkPadTop = 14.f;
	const float InkPadBottom = 16.f;
	const float WhisperBottom = 22.f;    // шёпот стоит ниже и без имени: над ним знаки замирания
	const float WhisperPadTop = 6.f;
	const float WhoFont = 16.f;
	const int32 WhoTracking = 240;
	const float RuleWidth = 56.f;
	const float RuleAlpha = 0.6f;
	const int32 InkOutline = 2;
	// Размыв туши под репликой: лёгкий (то же решение 24.11), с мягким краем.
	const FLinearColor Wash(0.0024f, 0.0033f, 0.0037f);
	const float WashAlpha = 0.42f;
	const float WashEdge = 40.f;
	const FVector2f WashInset(52.f, 14.f);
	const float FadeSeconds = 0.2f;      // строка тушью проявляется

	const FLinearColor MonsterWho(0.3968f, 0.5029f, 0.5271f);
	const FLinearColor MonsterLine(0.6654f, 0.7157f, 0.7157f);
	const FLinearColor HeroWho(0.4851f, 0.4452f, 0.3515f);

	// Почерк говорящего: шрифт, кегль, высота строки, разрядка, цвета строки и имени, тире перед репликой.
	struct FHand
	{
		EFont Font = EFont::Serif;
		float Size = InkFont;
		float Line = InkLine;
		int32 Tracking = 0;
		FLinearColor Color = Chart::Bone;
		FLinearColor WhoColor = Chart::Bone;
		bool bDash = false;
	};

	FHand GetHand(const FString& SpeakerId)
	{
		FHand Hand;
		if (SpeakerId == SpeakerIds::Monster)
		{
			// Шёпот: разреженный курсив холодного цвета.
			Hand.Font = EFont::SerifItalic;
			Hand.Tracking = 140;
			Hand.Color = MonsterLine;
			Hand.WhoColor = MonsterWho;
		}
		else if (SpeakerId == SpeakerIds::Creature)
		{
			// Существо говорит крупно и светлым начертанием.
			Hand.Font = EFont::SerifLight;
			Hand.Size = InkFont * 1.16f;
			Hand.Line = InkLine * 1.16f;
			Hand.bDash = true;
		}
		else if (SpeakerId == SpeakerIds::Hero)
		{
			// Герой — своей рукой, как в записке.
			Hand.Font = EFont::Hand;
			Hand.Size = InkFont * 1.12f;
			Hand.Line = Hand.Size * 1.36f;
			Hand.WhoColor = HeroWho;
		}
		else if (SpeakerId == SpeakerIds::Nurse)
		{
			Hand.Font = EFont::SerifItalic;
			Hand.bDash = true;
		}
		else if (SpeakerId == SpeakerIds::Doctor)
		{
			Hand.bDash = true;
		}
		return Hand;
	}

	// Строки по словам; первая короче на Indent: в ней стоит метка говорящего.
	TArray<FString> WrapIndented(const FString& Text, float Width, float Indent)
	{
		TArray<FString> Words;
		Text.ParseIntoArray(Words, TEXT(" "), true);
		TArray<FString> Lines;
		FString Line;
		for (const FString& Word : Words)
		{
			const FString Longer = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
			if (!Line.IsEmpty() && MeasureText(Longer, EFont::Mono, AirFont) > Width - (Lines.IsEmpty() ? Indent : 0.f))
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
		return Lines;
	}

	// Строки примерно равной длины: ширина сужается, пока число строк то же.
	TArray<FString> WrapBalanced(const FString& Text, const FHand& Hand)
	{
		const TArray<FString> Lines = WrapText(Text, Hand.Font, Hand.Size, InkMaxWidth, Hand.Tracking);
		if (Lines.Num() > 1)
		{
			for (float Width = MeasureText(Text, Hand.Font, Hand.Size, Hand.Tracking) / Lines.Num(); Width < InkMaxWidth; Width += 16)
			{
				const TArray<FString> Narrow = WrapText(Text, Hand.Font, Hand.Size, Width, Hand.Tracking);
				if (Narrow.Num() == Lines.Num())
				{
					return Narrow;
				}
			}
		}
		return Lines;
	}

	FLinearColor Faded(const FLinearColor& Color, float Opacity)
	{
		return FLinearColor(Color.R, Color.G, Color.B, Color.A * Opacity);
	}
}

void SSubtitle::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
}

void SSubtitle::SetLine(const FString& InSpeakerId, const FString& InSpeaker, const FString& Text, const FString& InWhole)
{
	// Сказанное — начало всей реплики; иначе вся реплика — оно само.
	FString NewWhole = InWhole.StartsWith(Text, ESearchCase::CaseSensitive) ? InWhole : Text;
	const bool bOnAir = IsOnAir(InSpeakerId);
	const FHand Hand = GetHand(InSpeakerId);
	int32 Lead = 0;
	if (!bOnAir && Hand.bDash && !NewWhole.IsEmpty())
	{
		NewWhole = TEXT("— ") + NewWhole;
		Lead = 2;
	}
	Typed = Text.IsEmpty() ? 0 : Text.Len() + Lead;
	if (NewWhole == Whole && InSpeakerId == SpeakerId)
	{
		return;
	}

	// Новая реплика: строки и их ширина считаются один раз.
	SpeakerId = InSpeakerId;
	Speaker = InSpeaker;
	Whole = NewWhole;
	ShownAt = FSlateApplication::Get().GetCurrentTime();
	Widest = 0;
	if (bOnAir)
	{
		TagWidth = MeasureText(Speaker, EFont::Dot, TagFont, TagTracking) + 12;
		Lines = WrapIndented(Whole, AirMaxWidth, TagWidth + TagGap);
		for (int32 Index = 0; Index < Lines.Num(); ++Index)
		{
			Widest = FMath::Max(Widest, MeasureText(Lines[Index], EFont::Mono, AirFont) + (Index == 0 ? TagWidth + TagGap : 0.f));
		}
	}
	else
	{
		Lines = WrapBalanced(Whole, Hand);
		for (const FString& Line : Lines)
		{
			Widest = FMath::Max(Widest, MeasureText(Line, Hand.Font, Hand.Size, Hand.Tracking));
		}
	}
}

int32 SSubtitle::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (Typed <= 0 || Whole.IsEmpty())
	{
		return LayerId;
	}
	const FPainter Painter = FPainter::ForFrame(OutDrawElements, AllottedGeometry, LayerId);
	if (IsOnAir(SpeakerId))
	{
		PaintOnAir(Painter);
	}
	else
	{
		PaintInPerson(Painter, FMath::Clamp(float(FSlateApplication::Get().GetCurrentTime() - ShownAt) / FadeSeconds, 0.f, 1.f));
	}
	return LayerId + 3;
}

void SSubtitle::PaintOnAir(const FPainter& Painter) const
{
	const FPainter Ink = Painter.OnLayer(1);
	const FPainter Over = Painter.OnLayer(2);
	const FPainter Glass = Painter.OnLayer(3);

	// Радио — янтарное, свой голос в эфире — зелёный.
	const bool bSignal = SpeakerId == SpeakerIds::Signal;
	const FLinearColor Color = bSignal ? Phosphor::Green : Phosphor::Amber;
	const FVector2f Size(Widest + 2 * AirPadX, Lines.Num() * AirLine + AirPadTop + AirPadBottom);
	const FVector2f Corner((FrameSize.X - Size.X) / 2, FrameSize.Y - AirBottom - Lift - Size.Y);
	Painter.Box(Corner, Size, Faded(Phosphor::Tube, AirBackAlpha));

	// Метка говорящего стоит в первой строке и приподнята на две точки над её базовой линией.
	const FVector2f TagCorner = Corner + FVector2f(AirPadX, AirPadTop + 3.3f);
	Ink.Box(TagCorner, FVector2f(TagWidth, TagFont + 4), Color);
	Over.Text(Speaker, TagCorner + FVector2f(7, 0.8f), EFont::Dot, TagFont, Phosphor::Ink, TagTracking);

	const bool bDone = Typed >= Whole.Len();
	const bool bCaret = !bDone || FMath::Fmod(FSlateApplication::Get().GetCurrentTime(), 2 * CaretBlinkSeconds) < CaretBlinkSeconds;
	int32 Last = 0;  // строка, в которой сейчас печать
	while (Last + 1 < Lines.Num() && GetTypedInLine(Lines, Last + 1, Typed) > 0)
	{
		++Last;
	}
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		const float LineTop = Corner.Y + AirPadTop + Index * AirLine;
		const FVector2f TextCorner(Corner.X + AirPadX + (Index == 0 ? TagWidth + TagGap : 0.f), GetTextTop(LineTop, AirLine, EFont::Mono, AirFont));
		const int32 Shown = GetTypedInLine(Lines, Index, Typed);
		const float Printed = Ink.OutlinedText(Lines[Index].Left(Shown), TextCorner, EFont::Mono, AirFont, Color, 0, AirOutline, Phosphor::Tube);
		if (Index == Last && bCaret)
		{
			Ink.Box(TextCorner + FVector2f(Printed + 1, 3.f), FVector2f(0.52f * AirFont, 1.02f * AirFont), Color);
		}
		// Голос в эфире проявляется из шума: на месте непринятых букв — точки по знакоместам.
		for (int32 Char = Shown + (Index == Last ? 1 : 0); bSignal && Char < Lines[Index].Len(); ++Char)
		{
			if (Lines[Index][Char] != TEXT(' '))
			{
				Ink.Box(FVector2f(TextCorner.X + (Char + 0.5f) * AirCell - 1.5f, LineTop + 0.58f * AirLine - 1.5f), FVector2f(3, 3), Faded(Phosphor::Green, TailDotAlpha));
			}
		}
	}

	// Растр: строки развёртки поверх полосы и букв.
	for (float Line = 2; Line < Size.Y; Line += 3)
	{
		Glass.Box(Corner + FVector2f(0, Line), FVector2f(Size.X, 1), AirScan);
	}
}

void SSubtitle::PaintInPerson(const FPainter& Painter, float Opacity) const
{
	const FPainter Ink = Painter.OnLayer(1);
	const FHand Hand = GetHand(SpeakerId);
	const bool bWhisper = SpeakerId == SpeakerIds::Monster;
	const float WhoBlock = bWhisper ? 0.f : WhoFont + 7 + 1 + 8;
	const float PadTop = bWhisper ? WhisperPadTop : InkPadTop;
	const FVector2f Size(Widest + 2 * InkPadX, PadTop + WhoBlock + Lines.Num() * Hand.Line + InkPadBottom);
	const FVector2f Corner((FrameSize.X - Size.X) / 2, FrameSize.Y - (bWhisper ? WhisperBottom : InkBottom) - Lift - Size.Y);
	const float Middle = FrameSize.X / 2;

	// На белом кадре палаты — тушью по белому, без размыва и обводки.
	const FLinearColor LineColor = Faded(bOnWhite ? Chart::Ink : Hand.Color, Opacity);
	const FLinearColor WhoColor = Faded(bOnWhite ? (SpeakerId == SpeakerIds::Nurse ? Chart::Sea : Chart::Ink) : Hand.WhoColor, Opacity);
	const FLinearColor Edge = Faded(Chart::Ink, Opacity);
	const int32 Outline = bOnWhite ? 0 : InkOutline;
	if (!bOnWhite)
	{
		Painter.Soft(Corner + WashInset, Size - 2 * WashInset, WashEdge, Faded(Wash, WashAlpha * Opacity));
	}

	// Разрядка стоит и после последней буквы: строка сдвигается на её половину, чтобы стоять по середине.
	const auto Centered = [&](const FString& Text, float LineTop, float LineHeight, EFont Font, float PixelSize, const FLinearColor& Color, int32 Tracking)
	{
		const float Trail = PixelSize * Tracking / 1000.f;
		const float Width = MeasureText(Text, Font, PixelSize, Tracking);
		Ink.OutlinedText(Text, FVector2f(Middle - (Width - Trail) / 2, GetTextTop(LineTop, LineHeight, Font, PixelSize)), Font, PixelSize, Color, Tracking, Outline, Edge);
	};
	float Y = Corner.Y + PadTop;
	if (!bWhisper)
	{
		Centered(Speaker, Y, WhoFont, EFont::Caps, WhoFont, WhoColor, WhoTracking);
		Y += WhoFont + 7;
		Ink.Box(FVector2f(Middle - RuleWidth / 2, Y), FVector2f(RuleWidth, 1), Faded(WhoColor, RuleAlpha));
		Y += 1 + 8;
	}
	for (const FString& Line : Lines)
	{
		Centered(Line, Y, Hand.Line, Hand.Font, Hand.Size, LineColor, Hand.Tracking);
		Y += Hand.Line;
	}
}
