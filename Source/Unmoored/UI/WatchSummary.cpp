#include "UI/WatchSummary.h"

#include "Data/GameData.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Ship/ShipState.h"
#include "Styling/CoreStyle.h"
#include "UI/Painter.h"
#include "Watch/WatchDirector.h"

namespace
{
	// Экраны свёрстаны для кадра 1280x720; на другом разрешении они целиком растягиваются в той же пропорции.
	const FVector2f FrameSize(1280.f, 720.f);

	// ---- Экран провала. Смерть: чёрное за DeathBlackSeconds, строка развёртки сжимается и гаснет за CollapseSeconds,
	// сообщение проявляется с DeathTextSeconds. Сон: веки смыкаются по ключам SleepLids (секунда — насколько закрыты),
	// кадр темнеет вместе с ними, сообщение — с SleepTextSeconds. Резко — только затемнение: вспышек и звука нет.
	const float DeathBlackSeconds = 0.25f;
	const float CollapseSeconds = 1.05f;
	const float CollapseShrinkShare = 0.42f;  // за эту долю строка сжимается в точку
	const float CollapseHoldShare = 0.7f;     // до этой доли точка горит, потом гаснет
	const float DeathTextSeconds = 1.3f;
	const float SleepTextSeconds = 6.2f;
	const float DeathFadeSeconds = 0.24f;
	const float SleepFadeSeconds = 1.1f;
	const FVector2f SleepLids[] = { { 0.f, 0.f }, { 1.4f, 0.55f }, { 2.1f, 0.2f }, { 3.5f, 0.8f }, { 4.1f, 0.6f }, { 5.4f, 1.f } };
	const float SleepDarkShare = 0.7f;   // насколько темнеет кадр, пока веки ещё не сомкнулись
	// Веки: щель между ними — миндалина, к уголкам глаз уже; смыкаются чуть ниже середины кадра, верхнее веко идёт
	// дальше нижнего. Край века мягкий. Дуга века — ломаная из LidStrips отрезков.
	const float LidMeetShare = 0.56f;
	const float LidOpenShare = 1.2f;     // полуоткрытая щель у середины кадра — в долях высоты: открытые веки за краем кадра
	const float LidCornerShare = 1.25f;  // ширина миндалины в долях полуширины кадра: уголки щели — за краем кадра
	const float LowerLidShare = 0.7f;
	const float LidSoftShare = 0.08f;    // мягкий край века в долях высоты кадра
	const int32 LidStrips = 48;
	const FLinearColor LidColor(0.008f, 0.002f, 0.002f);  // изнутри век тёмное тёплое
	const FLinearColor ScanGlow(0.2384f, 0.9301f, 0.3712f, 0.5f);
	const FLinearColor ScanLine(0.82f, 1.f, 0.87f);

	// Сообщение экрана провала: точки кадра 1280x720.
	const FVector2f FailCorner(168.f, 196.f);
	const float FailWidth = 860.f;
	const float FailTagFont = 22.f;
	const float FailTitleFont = 112.f;
	const float FailTitleLine = 0.82f * FailTitleFont;
	const float FailTextFont = 22.f;
	const float FailTextLine = 33.f;
	const float FailTextWidth = 800.f;
	const float FailButtonFont = 30.f;
	const float FailButtonHeight = 44.f;
	const float FailKeyFont = 20.f;
	const float SleepTitleAlpha = 0.85f;

	// ---- Концовка: столбец по середине кадра.
	const float EndingFadeSeconds = 0.7f;
	const float EndingShade = 0.88f;         // насколько тёмен кадр под концовкой
	const FVector2f EmblemSize(320.f, 44.f);
	const float EndingTitleFont = 74.f;
	const float EndingLongTitleFont = 64.f;  // «Бесконечность» — длинное слово: мельче и реже
	const float EndingTextFont = 23.f;
	const float EndingTextLine = 34.5f;
	const float EndingTextWidth = 660.f;
	const float EndingButtonFont = 18.f;
	const int32 EndingButtonTracking = 260;
	const float EndingButtonHeight = 40.f;
	const float EndingButtonGap = 28.f;
	const float EndingQuitAlpha = 0.7f;
	const FLinearColor AwakeningEmblem(0.4452f, 0.0497f, 0.0144f);

	// ---- Совет перед меню: столбец по середине кадра — знак наушников, строка совета, линейка, подсказка.
	const float AdviceFadeSeconds = 1.2f;
	const float AdviceClickShare = 0.3f;     // щелчок принимается, когда совет проявился на столько: случайный не проскочит
	const float AdviceBandRadius = 44.f;     // дуга оголовья наушников
	const float AdviceBandDegrees = 112.f;   // от верха до конца дуги
	const FVector2f AdviceCupSize(15.f, 34.f);
	const float AdviceFont = 34.f;
	const int32 AdviceTracking = 30;
	const float AdviceHintFont = 15.f;
	const int32 AdviceHintTracking = 260;
	const float AdviceHintAlpha = 0.55f;
	const FVector2f SkipHintMargin(56.f, 52.f);  // подпись пропуска сцены (SEyelids): от правого и нижнего края кадра до её строки

	float GetLidClosure(float Seconds)
	{
		for (int32 Index = 1; Index < UE_ARRAY_COUNT(SleepLids); ++Index)
		{
			if (Seconds < SleepLids[Index].X)
			{
				const FVector2f& From = SleepLids[Index - 1];
				const FVector2f& To = SleepLids[Index];
				return FMath::Lerp(From.Y, To.Y, FMath::SmoothStep(0.f, 1.f, (Seconds - From.X) / (To.X - From.X)));
			}
		}
		return 1.f;
	}

	// Веки по кадру: Closed от 0 (открыты) до 1 (сомкнуты). Каждое — сетка: от края кадра сплошное, у кромки по дуге
	// мягко тает. Кадр темнеет вместе с веками (поверх них), веки сомкнулись — чёрное. Рисует экран сна и веки сцены (SEyelids).
	void PaintLids(FSlateWindowElementList& OutDrawElements, const FGeometry& AllottedGeometry, int32 LayerId, float Closed)
	{
		const FVector2f Size = AllottedGeometry.GetLocalSize();
		const float Open = FMath::Pow(1.f - Closed, 0.8f);
		const float Meet = Size.Y * LidMeetShare;
		const float Soft = Size.Y * LidSoftShare;
		const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
		const FSlateRenderTransform& ToWindow = AllottedGeometry.GetAccumulatedRenderTransform();
		const FColor Solid = LidColor.ToFColor(true);
		const FColor Clear(Solid.R, Solid.G, Solid.B, 0);
		for (const bool bUpper : { true, false })
		{
			TArray<FSlateVertex> Vertices;
			TArray<SlateIndex> Indices;
			for (int32 Column = 0; Column <= LidStrips; ++Column)
			{
				// Щель у этого столбца: у середины кадра шире, к уголкам глаз уже.
				const float X = Size.X * Column / LidStrips;
				const float Across = (X - Size.X / 2) / (Size.X / 2 * LidCornerShare);
				const float Gap = Open * Size.Y * LidOpenShare * FMath::Sqrt(FMath::Max(1.f - Across * Across, 0.f));
				const float Edge = bUpper ? Meet - Gap : Meet + Gap * LowerLidShare;
				for (const TPair<float, FColor>& Point : { TPair<float, FColor>(bUpper ? 0.f : float(Size.Y), Solid),
					TPair<float, FColor>(bUpper ? Edge - Soft : Edge + Soft, Solid), TPair<float, FColor>(Edge, Clear) })
				{
					Vertices.Add(FSlateVertex::Make(ToWindow, FVector2f(X, Point.Key), FVector2f(0.5f, 0.5f), Point.Value));
				}
				if (Column > 0)
				{
					// Между соседними столбцами — две полосы: сплошная и мягкая кромка.
					const SlateIndex Left = SlateIndex((Column - 1) * 3);
					const SlateIndex Right = SlateIndex(Column * 3);
					for (SlateIndex Band = 0; Band < 2; ++Band)
					{
						Indices.Append({ SlateIndex(Left + Band), SlateIndex(Left + Band + 1), SlateIndex(Right + Band),
							SlateIndex(Left + Band + 1), SlateIndex(Right + Band + 1), SlateIndex(Right + Band) });
					}
				}
			}
			FSlateDrawElement::MakeCustomVerts(OutDrawElements, LayerId, Handle, Vertices, Indices, nullptr, 0, 0);
		}
		FPainter{ OutDrawElements, AllottedGeometry, LayerId + 1 }.Box(FVector2f::ZeroVector, Size, FLinearColor(0, 0, 0, Closed >= 1.f ? 1.f : SleepDarkShare * Closed));
	}

	FLinearColor Faded(const FLinearColor& Color, float Opacity)
	{
		return FLinearColor(Color.R, Color.G, Color.B, Color.A * Opacity);
	}

}

void SFailScreen::Construct(const FArguments& InArgs)
{
	bSleep = InArgs._Sleep;
	Tag = InArgs._Tag;
	Title = InArgs._Title;
	Lines = WrapText(InArgs._Body, EFont::Mono, FailTextFont, FailTextWidth);
	ButtonText = TEXT("> ") + InArgs._ButtonText;
	KeyText = InArgs._KeyText;
	OnButton = InArgs._OnButton;
	// Сцена уже увела кадр в чёрное: смерть начинается с чёрного, без вспышки кабины перед ним.
	StartTime = FSlateApplication::Get().GetCurrentTime() - (InArgs._Dark && !bSleep ? DeathBlackSeconds : 0.f);

	// Кнопка стоит под текстом; её место нужно и рисованию, и щелчку.
	const float TextTop = FailCorner.Y + (FailTagFont + 6) + 18 + FailTitleLine + 26 + 2 + 22;
	Button.Corner = FVector2f(FailCorner.X, TextTop + Lines.Num() * FailTextLine + 34);
	Button.Size = FVector2f(MeasureText(ButtonText, EFont::Dot, FailButtonFont, 140) + 34, FailButtonHeight);
}

float SFailScreen::GetSeconds() const
{
	return float(FSlateApplication::Get().GetCurrentTime() - StartTime);
}

float SFailScreen::GetShown() const
{
	return FMath::Clamp((GetSeconds() - (bSleep ? SleepTextSeconds : DeathTextSeconds)) / (bSleep ? SleepFadeSeconds : DeathFadeSeconds), 0.f, 1.f);
}

FReply SFailScreen::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Кнопку можно нажать, когда сообщение уже читается; остальные нажатия экран просто забирает.
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && GetShown() > 0.5f && Button.Holds(GetFramePoint(MyGeometry, MouseEvent)))
	{
		OnButton.ExecuteIfBound();
	}
	return FReply::Handled();
}

FReply SFailScreen::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	bHover = GetShown() > 0.5f && Button.Holds(GetFramePoint(MyGeometry, MouseEvent));
	return FReply::Unhandled();
}

FCursorReply SFailScreen::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	return bHover ? FCursorReply::Cursor(EMouseCursor::Hand) : FCursorReply::Unhandled();
}

int32 SFailScreen::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const float Seconds = GetSeconds();
	const FPainter Whole{ OutDrawElements, AllottedGeometry, LayerId };
	if (!bSleep)
	{
		// Смерть: кадр быстро уходит в чёрное и остаётся чёрным. Последней гаснет строка развёртки: она сжимается
		// к середине кадра в точку — так выключается кинескоп.
		Whole.Box(FVector2f::ZeroVector, Size, FLinearColor(0, 0, 0, FMath::Clamp(Seconds / DeathBlackSeconds, 0.f, 1.f)));
		const float Share = Seconds / CollapseSeconds;
		if (Share < 1)
		{
			const float Width = FMath::Lerp(Size.X, Size.X * 0.004f, FMath::SmoothStep(0.f, 1.f, Share / CollapseShrinkShare));
			const float Alpha = Share < CollapseHoldShare ? 1.f : (1 - Share) / (1 - CollapseHoldShare);
			const float Scale = Size.Y / FrameSize.Y;
			const FVector2f Corner((Size.X - Width) / 2, Size.Y / 2 - Scale);
			Whole.OnLayer(1).Soft(Corner, FVector2f(Width, 2 * Scale), 18 * Scale, Faded(ScanGlow, Alpha));
			Whole.OnLayer(2).Box(Corner, FVector2f(Width, 2 * Scale), Faded(ScanLine, Alpha));
		}
	}
	else
	{
		// Сон: веки смыкаются по ключам SleepLids, кадр темнеет вместе с ними.
		PaintLids(OutDrawElements, AllottedGeometry, LayerId, GetLidClosure(Seconds));
	}

	// Сообщение: метка, заголовок, линия, что случилось, кнопка. Проявляется, чуть поднимаясь.
	const float Shown = GetShown();
	if (Shown > 0)
	{
		FPainter Ink = FPainter::ForFrame(OutDrawElements, AllottedGeometry, LayerId + 3);
		Ink.Origin.Y += (1 - Shown) * 4 * Ink.Scale;
		const FPainter Over = Ink.OnLayer(1);
		const FLinearColor Color = Faded(bSleep ? Phosphor::Sleep : Phosphor::Red, Shown);
		const FLinearColor Dark = Faded(Phosphor::Ink, Shown);

		// Метка: у гибели — тёмным по красной плашке, у сна — контуром.
		float Y = FailCorner.Y;
		const FVector2f TagSize(MeasureText(Tag, EFont::Dot, FailTagFont, 120) + 16, FailTagFont + 6);
		if (bSleep)
		{
			Ink.Frame(FVector2f(FailCorner.X, Y), TagSize, 2, Color);
		}
		else
		{
			Ink.Box(FVector2f(FailCorner.X, Y), TagSize, Color);
		}
		Over.Text(Tag, FVector2f(FailCorner.X + 9, GetTextTop(Y + 3, FailTagFont, EFont::Dot, FailTagFont)), EFont::Dot, FailTagFont, bSleep ? Color : Dark, 120);
		Y += TagSize.Y + 18;

		Ink.Text(Title, FVector2f(FailCorner.X, GetTextTop(Y, FailTitleLine, EFont::DotRound, FailTitleFont)), EFont::DotRound, FailTitleFont,
			Faded(Color, bSleep ? SleepTitleAlpha : 1.f), 50);
		Y += FailTitleLine + 26;
		Ink.Box(FVector2f(FailCorner.X, Y), FVector2f(FailWidth, 2), Color);
		Y += 2 + 22;
		for (const FString& Line : Lines)
		{
			Ink.Text(Line, FVector2f(FailCorner.X, GetTextTop(Y, FailTextLine, EFont::Mono, FailTextFont)), EFont::Mono, FailTextFont, Faded(Phosphor::White, Shown));
			Y += FailTextLine;
		}

		// Кнопка: контур; под курсором заливается.
		if (bHover)
		{
			Ink.Box(Button.Corner, Button.Size, Color);
		}
		else
		{
			Ink.Frame(Button.Corner, Button.Size, 2, Color);
		}
		Over.Text(ButtonText, Button.Corner + FVector2f(18, GetTextTop(7, FailButtonFont, EFont::Dot, FailButtonFont)), EFont::Dot, FailButtonFont, bHover ? Dark : Color, 140);
		Over.Text(KeyText, Button.Corner + FVector2f(Button.Size.X + 16, 10.1f), EFont::Dot, FailKeyFont, Faded(Phosphor::Dim, Shown), 100);
	}
	return LayerId + 4;
}

void SEndingScreen::Construct(const FArguments& InArgs)
{
	Id = InArgs._Id;
	Title = InArgs._Title;
	Lines = WrapText(InArgs._Body, EFont::SerifItalic, EndingTextFont, EndingTextWidth);
	ButtonText = InArgs._ButtonText;
	QuitText = InArgs._QuitText;
	OnButton = InArgs._OnButton;
	OnQuit = InArgs._OnQuit;
	StartTime = FSlateApplication::Get().GetCurrentTime();

	// Столбец стоит по середине кадра (чуть выше — низ кадра тяжелее); кнопки — в ряд под текстом.
	const float TitleFont = Id == TEXT("infinity") ? EndingLongTitleFont : EndingTitleFont;
	const float Height = EmblemSize.Y + 26 + TitleFont + 22 + 1 + 24 + Lines.Num() * EndingTextLine + 34 + EndingButtonHeight;
	Top = (FrameSize.Y - 20 - Height) / 2;
	const float Trail = EndingButtonFont * EndingButtonTracking / 1000.f;
	Button.Size = FVector2f(MeasureText(ButtonText, EFont::CapsBold, EndingButtonFont, EndingButtonTracking) + 32 + Trail, EndingButtonHeight);
	Quit.Size = FVector2f(MeasureText(QuitText, EFont::CapsBold, EndingButtonFont, EndingButtonTracking) + 32 + Trail, EndingButtonHeight);
	const float Row = Button.Size.X + EndingButtonGap + Quit.Size.X;
	Button.Corner = FVector2f((FrameSize.X - Row) / 2, Top + Height - EndingButtonHeight);
	Quit.Corner = Button.Corner + FVector2f(Button.Size.X + EndingButtonGap, 0);
}

float SEndingScreen::GetShown() const
{
	return FMath::Clamp(float(FSlateApplication::Get().GetCurrentTime() - StartTime) / EndingFadeSeconds, 0.f, 1.f);
}

FReply SEndingScreen::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && GetShown() > 0.5f)
	{
		const FVector2f Point = GetFramePoint(MyGeometry, MouseEvent);
		if (Button.Holds(Point))
		{
			OnButton.ExecuteIfBound();
		}
		else if (Quit.Holds(Point))
		{
			OnQuit.ExecuteIfBound();
		}
	}
	return FReply::Handled();
}

FReply SEndingScreen::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2f Point = GetFramePoint(MyGeometry, MouseEvent);
	Hover = GetShown() > 0.5f ? (Button.Holds(Point) ? 1 : (Quit.Holds(Point) ? 2 : 0)) : 0;
	return FReply::Unhandled();
}

FCursorReply SEndingScreen::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	return Hover != 0 ? FCursorReply::Cursor(EMouseCursor::Hand) : FCursorReply::Unhandled();
}

int32 SEndingScreen::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// Пробуждение — на белом свете палаты (он уже залил кадр, поэтому фон белый сразу), остальные — на потемневшем кадре.
	const bool bAwake = Id == TEXT("awakening");
	const float Shown = GetShown();
	const FPainter Whole{ OutDrawElements, AllottedGeometry, LayerId };
	Whole.Box(FVector2f::ZeroVector, AllottedGeometry.GetLocalSize(), bAwake ? FLinearColor::White : FLinearColor(0, 0, 0, EndingShade * Shown));

	const FPainter Ink = FPainter::ForFrame(OutDrawElements, AllottedGeometry, LayerId + 1);
	const FPainter Over = Ink.OnLayer(1);
	const FLinearColor Color = Faded(bAwake ? Chart::Ink : Chart::Bone, Shown);
	const FLinearColor Inverse = Faded(bAwake ? Chart::Bone : Chart::Ink, Shown);
	const float Middle = FrameSize.X / 2;

	// Знак концовки — одна линия во всю ширину знака.
	const FVector2f Emblem(Middle - EmblemSize.X / 2, Top);
	const FLinearColor EmblemColor = bAwake ? Faded(AwakeningEmblem, Shown) : Color;
	const auto Stroke = [&](TArray<FVector2f> Points)
	{
		for (FVector2f& Point : Points)
		{
			Point += Emblem;
		}
		Ink.Line(Points, EmblemColor, 1.3f);
	};
	if (Id == TEXT("escape"))
	{
		// Линия разомкнута, над проёмом — свет.
		Stroke({ FVector2f(0, 30), FVector2f(138, 30) });
		Stroke({ FVector2f(182, 30), FVector2f(320, 30) });
		TArray<FVector2f> Light;
		for (int32 Angle = 0; Angle <= 360; Angle += 30)
		{
			Light.Add(FVector2f(160, 14) + 5.f * FVector2f(FMath::Cos(FMath::DegreesToRadians(float(Angle))), FMath::Sin(FMath::DegreesToRadians(float(Angle)))));
		}
		Stroke(Light);
	}
	else if (bAwake)
	{
		// Та же линия — пульс.
		Stroke({ FVector2f(0, 26), FVector2f(126, 26), FVector2f(134, 21), FVector2f(142, 26), FVector2f(150, 26), FVector2f(156, 36), FVector2f(165, 2),
			FVector2f(173, 34), FVector2f(178, 26), FVector2f(192, 26), FVector2f(200, 20), FVector2f(208, 26), FVector2f(320, 26) });
	}
	else
	{
		// Линия замыкается в петлю: четыре дуги (кривые Безье по четыре точки).
		const FVector2f Curve[] = { FVector2f(112, 22), FVector2f(126, 22), FVector2f(134, 8), FVector2f(146, 8), FVector2f(158, 8), FVector2f(160, 36), FVector2f(174, 36),
			FVector2f(188, 36), FVector2f(188, 8), FVector2f(174, 8), FVector2f(160, 8), FVector2f(154, 22), FVector2f(138, 22) };
		TArray<FVector2f> Loop = { FVector2f(-6, 22) };
		for (int32 Arc = 0; Arc + 3 < UE_ARRAY_COUNT(Curve); Arc += 3)
		{
			for (int32 Step = 0; Step <= 10; ++Step)
			{
				const float T = Step / 10.f;
				const float U = 1 - T;
				Loop.Add(U * U * U * Curve[Arc] + 3 * U * U * T * Curve[Arc + 1] + 3 * U * T * T * Curve[Arc + 2] + T * T * T * Curve[Arc + 3]);
			}
		}
		Loop.Add(FVector2f(314, 22));
		Stroke(Loop);
	}

	// Название, линейка, текст. Разрядка стоит и после последней буквы: строка сдвигается на её половину.
	const bool bLong = Id == TEXT("infinity");
	const float TitleFont = bLong ? EndingLongTitleFont : EndingTitleFont;
	const int32 TitleTracking = bLong ? 300 : 240;
	float Y = Top + EmblemSize.Y + 26;
	const float TitleWidth = MeasureText(Title, EFont::Title, TitleFont, TitleTracking);
	Ink.Text(Title, FVector2f(Middle - (TitleWidth - TitleFont * TitleTracking / 1000.f) / 2, GetTextTop(Y, TitleFont, EFont::Title, TitleFont)), EFont::Title, TitleFont, Color, TitleTracking);
	Y += TitleFont + 22;
	Ink.Box(FVector2f(Middle - 28, Y), FVector2f(56, 1), Faded(Color, 0.6f));
	Y += 1 + 24;
	for (const FString& Line : Lines)
	{
		Ink.Text(Line, FVector2f(Middle - MeasureText(Line, EFont::SerifItalic, EndingTextFont) / 2, GetTextTop(Y, EndingTextLine, EFont::SerifItalic, EndingTextFont)),
			EFont::SerifItalic, EndingTextFont, Color);
		Y += EndingTextLine;
	}

	// Кнопки: слово между двумя волосяными линиями; под курсором заливается.
	const TPair<const FScreenButton*, const FString*> Buttons[] = { { &Button, &ButtonText }, { &Quit, &QuitText } };
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FScreenButton& Place = *Buttons[Index].Key;
		const bool bOver = Hover == Index + 1;
		const FLinearColor Tint = Faded(Color, Index == 0 ? 1.f : EndingQuitAlpha);
		if (bOver)
		{
			Ink.Box(Place.Corner, Place.Size, Tint);
		}
		else
		{
			Ink.Box(Place.Corner, FVector2f(Place.Size.X, 1), Tint);
			Ink.Box(Place.Corner + FVector2f(0, Place.Size.Y - 1), FVector2f(Place.Size.X, 1), Tint);
		}
		Over.Text(*Buttons[Index].Value, Place.Corner + FVector2f(16 + EndingButtonFont * EndingButtonTracking / 1000.f, GetTextTop(0, EndingButtonHeight, EFont::CapsBold, EndingButtonFont)),
			EFont::CapsBold, EndingButtonFont, bOver ? Inverse : Tint, EndingButtonTracking);
	}
	return LayerId + 2;
}

void SAdviceScreen::Construct(const FArguments& InArgs)
{
	Text = InArgs._Text;
	Hint = InArgs._Hint;
	OnClick = InArgs._OnClick;
	StartTime = FSlateApplication::Get().GetCurrentTime();
}

float SAdviceScreen::GetShown() const
{
	return FMath::Clamp(float(FSlateApplication::Get().GetCurrentTime() - StartTime) / AdviceFadeSeconds, 0.f, 1.f);
}

FReply SAdviceScreen::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && GetShown() > AdviceClickShare)
	{
		OnClick.ExecuteIfBound();
	}
	return FReply::Handled();
}

FCursorReply SAdviceScreen::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	return FCursorReply::Cursor(EMouseCursor::Hand);  // щелчок в любом месте — дальше
}

int32 SAdviceScreen::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const float Shown = GetShown();
	const FPainter Whole{ OutDrawElements, AllottedGeometry, LayerId };
	Whole.Box(FVector2f::ZeroVector, AllottedGeometry.GetLocalSize(), FLinearColor::Black);  // кабины под советом не видно

	const FPainter Ink = FPainter::ForFrame(OutDrawElements, AllottedGeometry, LayerId + 1);
	const FLinearColor Color = Faded(Chart::Bone, Shown);
	const float Middle = FrameSize.X / 2;
	const float Height = 2 * AdviceBandRadius + AdviceCupSize.Y + 30 + AdviceFont + 22 + 1 + 20 + AdviceHintFont;
	float Y = (FrameSize.Y - 20 - Height) / 2;

	// Наушники одной линией: дуга оголовья и две чашки на её концах.
	const FVector2f Band(Middle, Y + AdviceBandRadius);
	TArray<FVector2f> Arc;
	for (int32 Step = 0; Step <= 32; ++Step)
	{
		const float Angle = FMath::DegreesToRadians(FMath::Lerp(-AdviceBandDegrees, AdviceBandDegrees, Step / 32.f));
		Arc.Add(Band + AdviceBandRadius * FVector2f(FMath::Sin(Angle), -FMath::Cos(Angle)));
	}
	Ink.Line(Arc, Color, 1.3f);
	for (const float Side : { -1.f, 1.f })
	{
		const FVector2f End = Arc[Side < 0 ? 0 : Arc.Num() - 1];
		const FVector2f Corner(End.X - (Side < 0 ? AdviceCupSize.X : 0.f), End.Y);
		Ink.Line({ Corner, Corner + FVector2f(AdviceCupSize.X, 0), Corner + AdviceCupSize, Corner + FVector2f(0, AdviceCupSize.Y), Corner }, Color, 1.3f);
	}
	Y += 2 * AdviceBandRadius + AdviceCupSize.Y + 30;

	// Совет, линейка, подсказка. Разрядка стоит и после последней буквы: строка сдвигается на её половину.
	const float TextWidth = MeasureText(Text, EFont::Serif, AdviceFont, AdviceTracking);
	Ink.Text(Text, FVector2f(Middle - (TextWidth - AdviceFont * AdviceTracking / 1000.f) / 2, GetTextTop(Y, AdviceFont, EFont::Serif, AdviceFont)),
		EFont::Serif, AdviceFont, Color, AdviceTracking);
	Y += AdviceFont + 22;
	Ink.Box(FVector2f(Middle - 28, Y), FVector2f(56, 1), Faded(Color, 0.6f));
	Y += 1 + 20;
	const float HintWidth = MeasureText(Hint, EFont::Caps, AdviceHintFont, AdviceHintTracking);
	Ink.Text(Hint, FVector2f(Middle - (HintWidth - AdviceHintFont * AdviceHintTracking / 1000.f) / 2, GetTextTop(Y, AdviceHintFont, EFont::Caps, AdviceHintFont)),
		EFont::Caps, AdviceHintFont, Faded(Color, AdviceHintAlpha), AdviceHintTracking);
	return LayerId + 1;
}

void SEyelids::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
}

int32 SEyelids::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (Closed > 0)
	{
		PaintLids(OutDrawElements, AllottedGeometry, LayerId, Closed);
	}
	// Подпись пропуска — как подпись совета перед меню, только в углу кадра.
	if (!Hint.IsEmpty())
	{
		const FPainter Ink = FPainter::ForFrame(OutDrawElements, AllottedGeometry, LayerId + 2);
		const float Width = MeasureText(Hint, EFont::Caps, AdviceHintFont, AdviceHintTracking) - AdviceHintFont * AdviceHintTracking / 1000.f;
		Ink.Text(Hint, FVector2f(FrameSize.X - SkipHintMargin.X - Width, GetTextTop(FrameSize.Y - SkipHintMargin.Y, AdviceHintFont, EFont::Caps, AdviceHintFont)),
			EFont::Caps, AdviceHintFont, Faded(Chart::Bone, AdviceHintAlpha), AdviceHintTracking);
	}
	return LayerId + 2;
}

FString GetWatchEndText(const UShipState& Ship, const UWatchDirector& Director, const FLabelData& Labels)
{
	if (Director.GetEndReason() == EWatchEnd::Done)
	{
		return Director.IsQuotaDone() ? Labels.EndDone : Labels.EndDawn;  // учение кончается рассветом и без задачи
	}
	if (!Director.IsNight())
	{
		return Labels.EndSleep;
	}
	switch (Ship.GetCatch())
	{
	case ECatch::Heard: return Labels.EndHeard;
	case ECatch::Door:  return Labels.EndDoor;
	case ECatch::Hand:  return Labels.EndTouched;
	default:            return Director.IsWhaleCaught() ? Labels.EndWhale : Labels.EndCaught;
	}
}
