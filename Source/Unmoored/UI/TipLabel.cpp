#include "UI/TipLabel.h"

#include "UI/Painter.h"

namespace
{
	// Все размеры — в точках кадра 1280x720.
	const FVector2f FrameSize(1280.f, 720.f);
	const FVector2f FromCursor(18.f, 20.f);  // подпись стоит правее и ниже курсора
	const float FrameGap = 8.f;              // и не ближе этого к краю кадра

	// «Люминофор»: строка трубки.
	const float TubeMaxWidth = 330.f;
	const float TubePad = 9.f;
	const float TubeTitleFont = 22.f;
	const float TubeTitleHeight = TubeTitleFont + 6;
	const float TubeFont = 14.f;
	const float TubeLine = 19.6f;
	const float TubeBackAlpha = 0.9f;
	const FLinearColor TubeScan(0.f, 0.f, 0.f, 0.32f);

	// «Лоция»: сноска на полях карты.
	const float NoteWidth = 264.f;
	const FVector2f NotePad(22.f, 14.f);
	const float NoteTitleFont = 17.f;
	const float NoteFont = 18.f;
	const float NoteLine = 23.f;
	const float NoteStateFont = 13.f;
	const float NoteStateLine = 16.3f;
	const FLinearColor Wash(0.0024f, 0.0033f, 0.0037f, 0.8f);

	// Угол подписи: у курсора; не помещается справа или снизу — по другую сторону от него.
	FVector2f Place(const FVector2f& Anchor, const FVector2f& Size)
	{
		FVector2f Corner = Anchor + FromCursor;
		if (Corner.X + Size.X > FrameSize.X - FrameGap)
		{
			Corner.X = Anchor.X - FromCursor.X - Size.X;
		}
		if (Corner.Y + Size.Y > FrameSize.Y - FrameGap)
		{
			Corner.Y = Anchor.Y - FromCursor.Y - Size.Y;
		}
		return FVector2f(FMath::Max(Corner.X, FrameGap), FMath::Max(Corner.Y, FrameGap));
	}
}

void STipLabel::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
}

void STipLabel::Show(const FTip& InTip, const FVector2f& InCursorShare)
{
	Tip = InTip;
	CursorShare = InCursorShare;
	bShown = true;
}

int32 STipLabel::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!bShown || Tip.Title.IsEmpty())
	{
		return LayerId;
	}
	const FPainter Painter = FPainter::ForFrame(OutDrawElements, AllottedGeometry, LayerId);
	const FVector2f Anchor = (CursorShare * AllottedGeometry.GetLocalSize() - Painter.Origin) / Painter.Scale;
	if (Tip.bElectronic)
	{
		PaintTube(Painter, Anchor);
	}
	else
	{
		PaintNote(Painter, Anchor);
	}
	return LayerId + 3;
}

void STipLabel::PaintTube(const FPainter& Painter, const FVector2f& Anchor) const
{
	const FPainter Ink = Painter.OnLayer(1);
	const FPainter Over = Painter.OnLayer(2);
	const FPainter Glass = Painter.OnLayer(3);

	// Ширина — по самой длинной строке, но не шире TubeMaxWidth.
	const float TextWidth = TubeMaxWidth - 2 * TubePad;
	const TArray<FString> Lines = WrapText(Tip.Text, EFont::Mono, TubeFont, TextWidth);
	const TArray<FString> StateLines = Tip.State.IsEmpty() ? TArray<FString>() : WrapText(Tip.State, EFont::Mono, TubeFont, TextWidth - 16);
	float Width = MeasureText(Tip.Title, EFont::Dot, TubeTitleFont, 100);
	for (const FString& Line : Lines)
	{
		Width = FMath::Max(Width, MeasureText(Line, EFont::Mono, TubeFont));
	}
	for (const FString& Line : StateLines)
	{
		Width = FMath::Max(Width, MeasureText(Line, EFont::Mono, TubeFont) + 16);
	}
	const FVector2f Size(FMath::Min(Width + 2 * TubePad, TubeMaxWidth),
		TubeTitleHeight + 6 + Lines.Num() * TubeLine + (StateLines.IsEmpty() ? 0.f : 3 + StateLines.Num() * TubeLine) + 7);
	const FVector2f Corner = Place(Anchor, Size);

	// Название — тёмным по светящейся полосе во всю ширину, под ним — что даёт деталь.
	Painter.Box(Corner, Size, FLinearColor(Phosphor::Tube.R, Phosphor::Tube.G, Phosphor::Tube.B, TubeBackAlpha));
	Ink.Box(Corner, FVector2f(Size.X, TubeTitleHeight), Phosphor::Green);
	Over.Text(Tip.Title, Corner + FVector2f(TubePad, GetTextTop(3, TubeTitleFont, EFont::Dot, TubeTitleFont)), EFont::Dot, TubeTitleFont, Phosphor::Ink, 100);
	float Y = Corner.Y + TubeTitleHeight + 6;
	for (const FString& Line : Lines)
	{
		Ink.Text(Line, FVector2f(Corner.X + TubePad, GetTextTop(Y, TubeLine, EFont::Mono, TubeFont)), EFont::Mono, TubeFont, Phosphor::Green);
		Y += TubeLine;
	}

	// Состояние: квадратик — пустой, пока деталь не установлена, залитый — установлена.
	Y += 3;
	const FLinearColor StateColor = Tip.bInstalled ? Phosphor::Dim : Phosphor::Amber;
	for (int32 Index = 0; Index < StateLines.Num(); ++Index)
	{
		if (Index == 0 && Tip.bInstalled)
		{
			Ink.Box(FVector2f(Corner.X + TubePad, Y + 5), FVector2f(9, 9), StateColor);
		}
		else if (Index == 0)
		{
			Ink.Frame(FVector2f(Corner.X + TubePad, Y + 5), FVector2f(9, 9), 2, StateColor);
		}
		Ink.Text(StateLines[Index], FVector2f(Corner.X + TubePad + 16, GetTextTop(Y, TubeLine, EFont::Mono, TubeFont)), EFont::Mono, TubeFont, StateColor);
		Y += TubeLine;
	}
	for (float Line = 2; Line < Size.Y; Line += 3)
	{
		Glass.Box(Corner + FVector2f(0, Line), FVector2f(Size.X, 1), TubeScan);
	}
}

void STipLabel::PaintNote(const FPainter& Painter, const FVector2f& Anchor) const
{
	const FPainter Ink = Painter.OnLayer(1);
	const float TextWidth = NoteWidth - 2 * NotePad.X;
	const TArray<FString> Lines = WrapText(Tip.Text, EFont::SerifItalic, NoteFont, TextWidth);
	const TArray<FString> StateLines = Tip.State.IsEmpty() ? TArray<FString>() : WrapText(Tip.State, EFont::Caps, NoteStateFont, TextWidth, 120);
	const FVector2f Size(NoteWidth, NotePad.Y + NoteTitleFont + 8 + 1 + 7 + Lines.Num() * NoteLine + (StateLines.IsEmpty() ? 0.f : 7 + StateLines.Num() * NoteStateLine) + 16);
	const FVector2f Corner = Place(Anchor, Size);

	// Размыв туши с мягким краем, по нему — название капителью, волосяная линейка, курсив и состояние.
	Painter.Soft(Corner + FVector2f(18, 12), Size - FVector2f(36, 24), 26, Wash);
	const float X = Corner.X + NotePad.X;
	float Y = Corner.Y + NotePad.Y;
	Ink.OutlinedText(Tip.Title, FVector2f(X, GetTextTop(Y, NoteTitleFont, EFont::CapsBold, NoteTitleFont)), EFont::CapsBold, NoteTitleFont, Chart::Bone, 180, 1, Chart::Ink);
	Y += NoteTitleFont + 8;
	Ink.Box(FVector2f(X, Y), FVector2f(56, 1), FLinearColor(Chart::Bone.R, Chart::Bone.G, Chart::Bone.B, 0.55f));
	Y += 1 + 7;
	for (const FString& Line : Lines)
	{
		Ink.OutlinedText(Line, FVector2f(X, GetTextTop(Y, NoteLine, EFont::SerifItalic, NoteFont)), EFont::SerifItalic, NoteFont, Chart::Bone, 0, 1, Chart::Ink);
		Y += NoteLine;
	}
	Y += 7;
	for (const FString& Line : StateLines)
	{
		Ink.OutlinedText(Line, FVector2f(X, GetTextTop(Y, NoteStateLine, EFont::Caps, NoteStateFont)), EFont::Caps, NoteStateFont,
			Tip.bInstalled ? Chart::Patina : Chart::Brass, 120, 1, Chart::Ink);
		Y += NoteStateLine;
	}
}
