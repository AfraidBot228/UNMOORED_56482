#include "UI/MenuPage.h"

#include "UI/Painter.h"

namespace
{
	// Кнопки подтверждения стоят в ряд: слово в рамке.
	const float ConfirmHeight = 40.f;
	const float ConfirmGap = 16.f;
	const float ConfirmSide = 22.f;    // поле слева и справа от слова
	const float BodyGap = 16.f;        // от текста до строк
	// Строка под курсором: рамка и метка слева.
	const float EdgeWidth = 2.f;
	const float MarkerWidth = 6.f;
	// Ползунок: ряд брусков, справа от хода — число процентами.
	const float NumberRoom = 44.f;
	const int32 Blocks = 12;
	const float BlockGap = 3.f;
	const float BlockHigh = 14.f;
	const float BlockLine = 2.f;       // контур пустого бруска

	// Клавиша прибора, нарисованная кистью (точки макета). Пропорции — как у клавиш самого прибора: лампа — прорезь
	// слева в KeyLampShare высоты клавиши, гнездо видно тонким чёрным кольцом, колпачок стоит над ним на KeyDepth
	// (снизу видна его тёмная боковина), зажатый — уходит в гнездо.
	const float KeyLampWide = 6.f;
	const float KeyLampGap = 8.f;
	const float KeyLampShare = 0.42f;
	const float KeyLampGlow = 10.f;    // ореол горящей лампы
	const float KeyBezel = 3.f;
	const float KeyRadius = 8.f;
	const float KeyDepth = 4.f;
	const float KeySide = 0.45f;       // боковина колпачка темнее его верха во столько раз
	const float KeyShine = 2.4f;       // блик по верхней кромке светлее колпачка во столько раз
	const float NoteShare = 0.5f;      // приписка под надписью — во столько раз мельче
	const int32 NoteTracking = 160;

	FLinearColor Faded(const FLinearColor& Color, float Opacity)
	{
		return FLinearColor(Color.R, Color.G, Color.B, Color.A * Opacity);
	}

	FLinearColor Scaled(const FLinearColor& Color, float Factor)
	{
		return FLinearColor(Color.R * Factor, Color.G * Factor, Color.B * Factor, Color.A);
	}

	bool IsConfirm(EMenuScreen Screen)
	{
		return Screen == EMenuScreen::ConfirmNew || Screen == EMenuScreen::ConfirmQuit || Screen == EMenuScreen::ConfirmLeave;
	}

	float TitleHeight(const FMenuSkin& Skin)
	{
		return Skin.TitleSize * 1.15f;
	}

	// Ширина строки без разрядки после последней буквы: по ней строку ставят по середине.
	float InkWidth(const FString& Text, EFont Font, float Size, int32 Tracking)
	{
		return MeasureText(Text, Font, Size, Tracking) - Size * Tracking / 1000.f;
	}

	// Значение не шире Room точек: длинное (имя устройства) обрезается многоточием.
	FString Fit(const FString& Text, EFont Font, float Size, int32 Tracking, float Room)
	{
		if (MeasureText(Text, Font, Size, Tracking) <= Room)
		{
			return Text;
		}
		FString Cut = Text;
		while (Cut.Len() > 1 && MeasureText(Cut + TEXT("…"), Font, Size, Tracking) > Room)
		{
			Cut.LeftChopInline(1);
		}
		// Без висящей скобки: «Динамики…», а не «Динамики (…».
		Cut.TrimEndInline();
		Cut.RemoveFromEnd(TEXT("("));
		return Cut.TrimEnd() + TEXT("…");
	}
}

const FMenuSkin& GetChartSkin()
{
	static const FMenuSkin Skin = []()
	{
		FMenuSkin Chosen;
		Chosen.RowSize = 17;
		Chosen.ValueSize = 16;
		Chosen.NoteSize = 11;
		Chosen.NumberSize = 16;
		Chosen.RowHeight = 35;  // двенадцать строк настроек под названием игры укладываются в кадр 720
		Chosen.Padding = 28;
		Chosen.TitleGap = 24;
		Chosen.ValueAt = 0.5f;
		Chosen.Ink = RubberKey::Label;
		Chosen.Dim = Faded(RubberKey::Label, 0.42f);
		Chosen.Inverse = Chart::Ink;
		Chosen.Edge = Faded(RubberKey::Label, 0.5f);
		Chosen.Marker = RubberKey::LampOn;
		Chosen.Paper = Chart::Bone;
		Chosen.Sheet = Faded(Chart::Ink, 0.86f);
		Chosen.Frame = Faded(Chart::Bone, 0.26f);
		return Chosen;
	}();
	return Skin;
}

const FMenuSkin& GetLcdSkin()
{
	static const FMenuSkin Skin = []()
	{
		FMenuSkin Chosen;
		Chosen.bLcd = true;
		Chosen.TitleFont = EFont::MonoBold;
		Chosen.TitleSize = 24;
		Chosen.TitleTracking = 160;
		Chosen.BodyFont = EFont::MonoBold;
		Chosen.BodySize = 18;
		Chosen.BodyLine = 26;
		Chosen.RowHeight = 28.5f;  // двенадцать строк настроек укладываются в ЖК 600 × 420
		Chosen.Ink = Lcd::Ink;
		Chosen.Dim = Faded(Lcd::Ink, 0.55f);
		Chosen.Inverse = Lcd::Glass;
		Chosen.Edge = Lcd::Ink;
		Chosen.Marker = Lcd::Ink;
		Chosen.Paper = Lcd::Ink;
		return Chosen;
	}();
	return Skin;
}

FMenuLayout LayOutMenuPage(const FMenuPage& Page, const FMenuSkin& Skin, const FVector2f& Corner, float Width)
{
	FMenuLayout Layout;
	Layout.Corner = Corner;
	Layout.bConfirm = IsConfirm(Page.Screen);
	float Y = Corner.Y + Skin.Padding;
	if (!Page.Title.IsEmpty())
	{
		Layout.TitleTop = Y;
		Y += TitleHeight(Skin) + Skin.TitleGap;
	}
	if (!Page.Body.IsEmpty())
	{
		Layout.BodyLines = WrapText(Page.Body, Skin.BodyFont, Skin.BodySize, Width - 2 * Skin.Padding);
		Layout.BodyTop = Y;
		Y += Layout.BodyLines.Num() * Skin.BodyLine + BodyGap;
	}
	if (Layout.bConfirm)
	{
		// Две кнопки в ряд от левого поля: «да» и «нет».
		float X = Corner.X + Skin.Padding;
		for (const FMenuRow& Row : Page.Rows)
		{
			const float Wide = MeasureText(Row.Label, Skin.ValueFont, Skin.ValueSize + 2, Skin.ValueTracking) + 2 * ConfirmSide;
			Layout.Rows.Add({ FVector2f(X, Y), FVector2f(Wide, ConfirmHeight) });
			Layout.Tracks.Add({});
			X += Wide + ConfirmGap;
		}
		Y += ConfirmHeight;
	}
	else
	{
		for (const FMenuRow& Row : Page.Rows)
		{
			const float High = Skin.RowHeight + (Row.Note.IsEmpty() ? 0.f : Skin.NoteHeight);
			Layout.Rows.Add({ FVector2f(Corner.X + Skin.Padding * 0.4f, Y), FVector2f(Width - Skin.Padding * 0.8f, High) });
			FScreenButton Track;
			if (Row.Kind == EMenuRowKind::Slider)
			{
				const float From = Corner.X + Width * Skin.ValueAt;
				Track.Corner = FVector2f(From, Y);
				Track.Size = FVector2f(Corner.X + Width - Skin.Padding - NumberRoom - From, Skin.RowHeight);
			}
			Layout.Tracks.Add(Track);
			Y += High;
		}
	}
	Layout.Size = FVector2f(Width, Y + Skin.Padding - Corner.Y);
	return Layout;
}

int32 FindMenuRow(const FMenuLayout& Layout, const FVector2f& Point)
{
	return Layout.Rows.IndexOfByPredicate([&Point](const FScreenButton& Row) { return Row.Holds(Point); });
}

float GetTrackShare(const FMenuLayout& Layout, int32 Row, const FVector2f& Point)
{
	if (!Layout.Tracks.IsValidIndex(Row) || Layout.Tracks[Row].Size.X <= 0)
	{
		return 0;
	}
	return FMath::Clamp((Point.X - Layout.Tracks[Row].Corner.X) / Layout.Tracks[Row].Size.X, 0.f, 1.f);
}

void PaintRowMark(const FPainter& Brush, const FScreenButton& Row, const FMenuSkin& Skin, float Shown)
{
	Brush.Frame(Row.Corner, Row.Size, EdgeWidth, Faded(Skin.Edge, Shown));
	Brush.Box(Row.Corner, FVector2f(MarkerWidth, Row.Size.Y), Faded(Skin.Marker, Shown));
}

void PaintBlocks(const FPainter& Brush, const FScreenButton& Track, float Share, const FLinearColor& On, const FLinearColor& Off)
{
	const float Middle = Track.Corner.Y + Track.Size.Y / 2;
	const float Block = (Track.Size.X - BlockGap * (Blocks - 1)) / Blocks;
	const int32 Filled = FMath::RoundToInt32(Share * Blocks);
	for (int32 Each = 0; Each < Blocks; ++Each)
	{
		const FVector2f At(Track.Corner.X + Each * (Block + BlockGap), Middle - BlockHigh / 2);
		if (Each < Filled)
		{
			Brush.Box(At, FVector2f(Block, BlockHigh), On);
		}
		else
		{
			Brush.Frame(At, FVector2f(Block, BlockHigh), BlockLine, Off);
		}
	}
}

void PaintKey(const FPainter& Brush, const FScreenButton& Place, const FKeyLook& Look)
{
	const float Shown = Look.Shown;
	// Лампа — прорезь слева, у середины клавиши; горит — вокруг мягкий ореол.
	const float LampHigh = Place.Size.Y * KeyLampShare;
	const FVector2f LampAt(Place.Corner.X, Place.Corner.Y + (Place.Size.Y - LampHigh) / 2);
	if (Look.Lit > 0.01f)
	{
		Brush.Soft(LampAt, FVector2f(KeyLampWide, LampHigh), KeyLampGlow, Faded(RubberKey::LampOn, 0.3f * Look.Lit * Shown));
	}
	Brush.OnLayer(1).Round(LampAt, FVector2f(KeyLampWide, LampHigh), KeyLampWide / 2, Faded(FMath::Lerp(RubberKey::LampOff, RubberKey::LampOn, Look.Lit), Shown));

	// Гнездо и колпачок над ним: снизу видна боковина колпачка; зажатый колпачок уходит в гнездо и закрывает её.
	const FVector2f SocketAt(Place.Corner.X + KeyLampWide + KeyLampGap, Place.Corner.Y);
	const FVector2f SocketSize(Place.Size.X - KeyLampWide - KeyLampGap, Place.Size.Y);
	Brush.Round(SocketAt, SocketSize, KeyRadius + KeyBezel, Faded(RubberKey::Socket, Shown));
	const float Drop = KeyDepth * Look.Sink;
	const FVector2f CapAt = SocketAt + FVector2f(KeyBezel, KeyBezel + Drop);
	const FVector2f CapSize = SocketSize - FVector2f(2 * KeyBezel, 2 * KeyBezel + KeyDepth);
	const FLinearColor Cap = FMath::Lerp(RubberKey::Cap, RubberKey::CapLit, Look.Lit) * RubberKey::Light;  // какой она под светом прибора
	Brush.OnLayer(1).Round(CapAt + FVector2f(0, KeyDepth - Drop), CapSize, KeyRadius, Faded(Scaled(Cap, KeySide), Shown));
	Brush.OnLayer(2).Round(CapAt, CapSize, KeyRadius, Faded(Cap, Shown));
	// Резина матовая: к низу колпачок темнеет, по верхней кромке — блик; у зажатого блик гаснет.
	const FPainter Face = Brush.OnLayer(3);
	Face.Fade(CapAt + FVector2f(KeyRadius * 0.6f, 2), CapSize - FVector2f(KeyRadius * 1.2f, 4), FLinearColor(0, 0, 0, 0), FLinearColor(0, 0, 0, 0.22f * Shown), true);
	Face.Box(CapAt + FVector2f(KeyRadius, 1), FVector2f(CapSize.X - 2 * KeyRadius, 1.5f), Faded(Scaled(Cap, KeyShine), Shown * (1 - 0.7f * Look.Sink)));

	// Надпись капителью по середине колпачка, приписка — строкой ниже.
	const FPainter Ink = Brush.OnLayer(4);
	const FString Label = FText::FromString(Look.Label).ToUpper().ToString();
	const FString Note = FText::FromString(Look.Note).ToUpper().ToString();
	const float NoteSize = Look.LabelSize * NoteShare;
	const float LabelLine = Look.LabelSize * 1.2f;
	const float NoteLine = Note.IsEmpty() ? 0.f : NoteSize * 1.25f;
	const float Middle = CapAt.X + CapSize.X / 2;
	const float Top = CapAt.Y + (CapSize.Y - LabelLine - NoteLine) / 2;
	Ink.Text(Label, FVector2f(Middle - InkWidth(Label, RubberKey::Font, Look.LabelSize, RubberKey::Tracking) / 2, GetTextTop(Top, LabelLine, RubberKey::Font, Look.LabelSize)),
		RubberKey::Font, Look.LabelSize, Faded(RubberKey::Label, Shown), RubberKey::Tracking);
	if (!Note.IsEmpty())
	{
		Ink.Text(Note, FVector2f(Middle - InkWidth(Note, RubberKey::Font, NoteSize, NoteTracking) / 2, GetTextTop(Top + LabelLine, NoteLine, RubberKey::Font, NoteSize)),
			RubberKey::Font, NoteSize, Faded(RubberKey::Label, 0.6f * Shown), NoteTracking);
	}
}

void PaintMenuPage(const FPainter& Brush, const FMenuPage& Page, const FMenuLayout& Layout, const FMenuSkin& Skin, int32 Hover, int32 Held, float Shown)
{
	const FPainter Over = Brush.OnLayer(1);
	const FLinearColor Ink = Faded(Skin.Ink, Shown);
	const FLinearColor Dim = Faded(Skin.Dim, Shown);
	const FLinearColor Inverse = Faded(Skin.Inverse, Shown);
	const FLinearColor Paper = Faded(Skin.Paper, Shown);
	const float Left = Layout.Corner.X + Skin.Padding;

	// Лист: тёмная подложка в волосяной рамке с засечками по углам, как рамка карты. У ЖК подложка — само стекло.
	if (Skin.Sheet.A > 0)
	{
		Brush.Box(Layout.Corner, Layout.Size, Faded(Skin.Sheet, Shown));
		Over.Frame(Layout.Corner, Layout.Size, 1, Faded(Skin.Frame, Shown));
		const FVector2f Far = Layout.Corner + Layout.Size;
		for (const FVector2f& At : { Layout.Corner, FVector2f(Far.X, Layout.Corner.Y), Far, FVector2f(Layout.Corner.X, Far.Y) })
		{
			Over.Box(At - FVector2f(4, 0.5f), FVector2f(8, 1), Paper);
			Over.Box(At - FVector2f(0.5f, 4), FVector2f(1, 8), Paper);
		}
	}

	// Заголовок: у листа — титульным шрифтом с линейкой, у ЖК — светлым по залитой полосе.
	if (!Page.Title.IsEmpty())
	{
		if (Skin.bLcd)
		{
			Brush.Box(FVector2f(Layout.Corner.X + Skin.Padding * 0.4f, Layout.TitleTop - 3), FVector2f(Layout.Size.X - Skin.Padding * 0.8f, TitleHeight(Skin) + 6), Ink);
			Over.Text(Page.Title, FVector2f(Left, GetTextTop(Layout.TitleTop, TitleHeight(Skin), Skin.TitleFont, Skin.TitleSize)), Skin.TitleFont, Skin.TitleSize, Inverse, Skin.TitleTracking);
		}
		else
		{
			Over.Text(Page.Title, FVector2f(Left, GetTextTop(Layout.TitleTop, TitleHeight(Skin), Skin.TitleFont, Skin.TitleSize)), Skin.TitleFont, Skin.TitleSize, Paper, Skin.TitleTracking);
			Over.Box(FVector2f(Left, Layout.TitleTop + TitleHeight(Skin) + Skin.TitleGap * 0.4f), FVector2f(56, 1), Faded(Paper, 0.42f));
		}
	}
	for (int32 Line = 0; Line < Layout.BodyLines.Num(); ++Line)
	{
		Over.Text(Layout.BodyLines[Line], FVector2f(Left, GetTextTop(Layout.BodyTop + Line * Skin.BodyLine, Skin.BodyLine, Skin.BodyFont, Skin.BodySize)),
			Skin.BodyFont, Skin.BodySize, Faded(Paper, Skin.bLcd ? 1.f : 0.85f));
	}

	for (int32 Index = 0; Index < Page.Rows.Num() && Index < Layout.Rows.Num(); ++Index)
	{
		const FMenuRow& Row = Page.Rows[Index];
		const FScreenButton& Place = Layout.Rows[Index];
		const bool bOver = Hover == Index;
		const bool bDown = Held == Index;
		if (Layout.bConfirm)
		{
			// Слово в рамке; под курсором рамка толще, зажатое — залито (светлые буквы по тёмному на стекле ЖК читаются хуже
			// тёмных, поэтому заливка — только пока кнопка зажата). Первая кнопка — главная: её рамка ярче.
			const bool bFilled = bOver && bDown;
			if (bFilled)
			{
				Brush.Box(Place.Corner, Place.Size, Ink);
			}
			else
			{
				Brush.Frame(Place.Corner, Place.Size, bOver ? 5.f : 2.f, Index == 0 || bOver ? Ink : Dim);
			}
			Over.Text(Row.Label, Place.Corner + FVector2f(ConfirmSide + (Skin.ValueSize + 2) * Skin.ValueTracking / 2000.f, GetTextTop(0, ConfirmHeight, Skin.ValueFont, Skin.ValueSize + 2)),
				Skin.ValueFont, Skin.ValueSize + 2, bFilled ? Inverse : Ink, Skin.ValueTracking);
			continue;
		}

		// Строка под курсором — в рамке с меткой слева, зажатая — инверсией.
		const bool bInverse = bOver && bDown;
		if (bInverse)
		{
			Brush.Box(Place.Corner, FVector2f(Place.Size.X, Skin.RowHeight), Ink);
		}
		else if (bOver)
		{
			PaintRowMark(Brush, { Place.Corner, FVector2f(Place.Size.X, Skin.RowHeight) }, Skin, Shown);
		}
		const FLinearColor Text = bInverse ? Inverse : Ink;
		const FLinearColor Soft = bInverse ? Inverse : Dim;
		const float RowTop = Place.Corner.Y;
		Over.Text(Row.Label, FVector2f(Left, GetTextTop(RowTop, Skin.RowHeight, Skin.RowFont, Skin.RowSize)), Skin.RowFont, Skin.RowSize, Text);
		if (!Row.Note.IsEmpty())
		{
			Over.Text(Row.Note, FVector2f(Left, GetTextTop(RowTop + Skin.RowHeight - 6, Skin.NoteHeight, Skin.NoteFont, Skin.NoteSize)), Skin.NoteFont, Skin.NoteSize,
				Ink, Skin.NoteTracking);
		}

		const float ValueLeft = Layout.Corner.X + Layout.Size.X * Skin.ValueAt;
		if (Row.Kind == EMenuRowKind::Value)
		{
			// Значение в угловых скобках; «выкл» — тусклее. Нажатие — следующее значение.
			const float Room = Layout.Corner.X + Layout.Size.X - Skin.Padding - ValueLeft - MeasureText(TEXT("<  >"), Skin.ValueFont, Skin.ValueSize, Skin.ValueTracking);
			const FString Value = TEXT("< ") + Fit(Row.Value, Skin.ValueFont, Skin.ValueSize, Skin.ValueTracking, Room) + TEXT(" >");
			Over.Text(Value, FVector2f(ValueLeft, GetTextTop(RowTop, Skin.RowHeight, Skin.ValueFont, Skin.ValueSize)), Skin.ValueFont, Skin.ValueSize,
				Row.bOff ? Soft : Text, Skin.ValueTracking);
		}
		else if (Row.Kind == EMenuRowKind::Slider && Layout.Tracks.IsValidIndex(Index))
		{
			const FScreenButton& Track = Layout.Tracks[Index];
			PaintBlocks(Over, Track, Row.Share, Text, Soft);
			Over.Text(Row.Value, FVector2f(Track.Corner.X + Track.Size.X + 12, GetTextTop(RowTop, Skin.RowHeight, Skin.NumberFont, Skin.NumberSize)),
				Skin.NumberFont, Skin.NumberSize, Text);
		}
	}
}
