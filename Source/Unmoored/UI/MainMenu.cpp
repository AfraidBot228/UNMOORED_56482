#include "UI/MainMenu.h"

#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "UI/Painter.h"

namespace
{
	const FVector2f FrameSize(1280.f, 720.f);

	// ---- Главное меню: точки кадра 1280x720. Слева сверху — название и легенда карты, слева снизу — столбец клавиш, как
	// у прибора паузы (главная — крупнее, «Выход» — меньше), справа снизу — имя команды. Место клавиши — вместе с лампой.
	const FVector2f TitleAt(58.f, 40.f);
	const float TitleSize = 96.f;
	const int32 TitleTracking = 60;
	const float TitleRuleTop = 148.f;
	const float LegendTop = 158.f;
	const float LegendSize = 13.f;
	const int32 LegendTracking = 360;
	const FVector2f KeysAt(48.f, 462.f);
	const float KeyWidth = 310.f;
	const float KeyGap = 9.f;
	const float BigHeight = 72.f;
	const float BigSize = 26.f;
	const float KeyHeight = 48.f;
	const float KeySize = 19.f;
	const float SmallWidth = 180.f;
	const float SmallHeight = 34.f;
	const float SmallSize = 15.f;
	const float TeamRight = 1222.f;
	const float TeamTop = 668.f;
	const float TeamSize = 14.f;
	const int32 TeamTracking = 340;
	const float ShadeShare = 0.46f;     // слева кадр притемнён до этой доли ширины: буквы читаются и на лунной дорожке
	const float ShadeAlpha = 0.55f;

	// ---- Окна: лист настроек стоит под названием, лист подтверждения — на месте кнопок, низом на их нижней линии.
	const float SheetLeft = 48.f;
	const float SettingsTop = 160.f;
	const float SettingsWidth = 520.f;
	const float ConfirmWidth = 470.f;
	const float ConfirmBottom = 678.f;

	// ---- Калибровка яркости: столбец по середине чёрного кадра. Якоря нарисованы почти чёрным: левый должен быть
	// едва виден, правый — не виден. Цвета — как их видит экран при обычной гамме: 11 и 5 из 255.
	const FLinearColor MarkSeen = FLinearColor(FColor(11, 11, 11));
	const FLinearColor MarkHidden = FLinearColor(FColor(5, 5, 5));
	const float CalibrateTitleTop = 132.f;
	const float MarksTop = 186.f;
	const float MarkHeight = 132.f;
	const float MarksApart = 130.f;     // от середины кадра до середины якоря
	const float MarkCaptionTop = 336.f;
	const float CalibrateTextTop = 392.f;
	const float CalibrateTextWidth = 640.f;
	const float CalibrateTextSize = 21.f;
	const float CalibrateTextLine = 31.f;
	const FVector2f CalibrateTrackAt(460.f, 490.f);
	const FVector2f CalibrateTrackSize(360.f, 44.f);
	const float DoneTop = 562.f;
	const float DoneWidth = 200.f;

	// ---- Время: экран сменяется за ScreenFade; при запуске название проступает с AppearTitleAt за AppearTitleSeconds,
	// кнопки — с AppearRowsAt, каждая следующая позже на RowStagger. Лампа и колпачок клавиши — со скоростями прибора.
	const float ScreenFade = 0.22f;
	const float AppearTitleAt = 1.4f;
	const float AppearTitleSeconds = 2.2f;
	const float AppearRowsAt = 2.8f;
	const float RowStagger = 0.16f;
	const float RowFade = 0.7f;
	const float ClickShare = 0.5f;      // кнопку можно нажать, когда она проявилась на столько

	FLinearColor Faded(const FLinearColor& Color, float Opacity)
	{
		return FLinearColor(Color.R, Color.G, Color.B, Color.A * Opacity);
	}

	float Smooth(float From, float Seconds, float Now)
	{
		return FMath::SmoothStep(0.f, 1.f, (Now - From) / Seconds);
	}

	// Якорь одной заливкой: рым, веретено, шток, рога и лапы. Corner — левый верхний угол, High — высота.
	void PaintAnchor(const FPainter& Brush, const FVector2f& Middle, float Top, float High, const FLinearColor& Color)
	{
		const float Unit = High / 132.f;
		const auto At = [&](float X, float Y) { return FVector2f(Middle.X + X * Unit, Top + Y * Unit); };
		Brush.Arc(At(0, 13), 7 * Unit, 13 * Unit, 0, 360, Color);                       // рым
		Brush.Box(At(-4, 24), FVector2f(8, 96) * Unit, Color);                          // веретено
		Brush.Box(At(-30, 36), FVector2f(60, 7) * Unit, Color);                         // шток
		Brush.Arc(At(0, 74), 42 * Unit, 50 * Unit, 96, 264, Color);                     // рога
		Brush.Fill({ At(-58, 70), At(-36, 84), At(-52, 96) }, Color);                   // лапы
		Brush.Fill({ At(58, 70), At(52, 96), At(36, 84) }, Color);
	}
}

void SMainMenu::Construct(const FArguments& InArgs)
{
	Flow = InArgs._Flow;
	Texts = InArgs._Texts;
	OnCommand = InArgs._OnCommand;
	OnChanged = InArgs._OnChanged;
	OnSound = InArgs._OnSound;
	ShownSince = PaintedAt = FSlateApplication::Get().GetCurrentTime();
#if !UE_BUILD_SHIPPING
	ForcedHover = ReadMenuItemKey(TEXT("MenuHover="));
	ForcedHeld = ReadMenuItemKey(TEXT("MenuHeld="));
#endif
}

void SMainMenu::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
#if !UE_BUILD_SHIPPING
	// Кадры проверки: строка из ключа стоит под курсором (и зажата), куда бы ни ушла мышь.
	if (ForcedHover != EMenuItem::None || ForcedHeld != EMenuItem::None)
	{
		const FArranged Now = Arrange();
		const auto Find = [&Now](EMenuItem Item) { return Now.Page.Rows.IndexOfByPredicate([Item](const FMenuRow& Row) { return Row.Item == Item; }); };
		Held = ForcedHeld != EMenuItem::None ? Find(ForcedHeld) : Held;
		Hover = ForcedHeld != EMenuItem::None ? Held : Find(ForcedHover);
	}
#endif
}

void SMainMenu::Show(const FString& InLegend)
{
	Legend = InLegend;
	AppearAt = LeaveAt = -1;
	Hover = Held = Dragged = INDEX_NONE;
}

void SMainMenu::Leave(float Seconds)
{
	LeaveAt = FSlateApplication::Get().GetCurrentTime();
	LeaveSeconds = FMath::Max(Seconds, 0.01f);
	Hover = Held = Dragged = INDEX_NONE;
}

void SMainMenu::AppearSlowly()
{
	AppearAt = FSlateApplication::Get().GetCurrentTime();
}

float SMainMenu::GetShown() const
{
	return FMath::Clamp(float(FSlateApplication::Get().GetCurrentTime() - ShownSince) / ScreenFade, 0.f, 1.f);
}

SMainMenu::FArranged SMainMenu::Arrange() const
{
	FArranged Now;
	if (!Flow || !Texts)
	{
		return Now;
	}
	// Уходя в игру, автомат меню уже закрыт, а главное меню ещё гаснет на экране.
	FMenuFlow Seen = *Flow;
	if (LeaveAt >= 0)
	{
		Seen.Screen = EMenuScreen::Main;
	}
	Now.Page = MakeMenuPage(Seen, *Texts);
	switch (Seen.Screen)
	{
	case EMenuScreen::Main:
	{
		// Столбец клавиш: главная, под ней остальные, последней — маленький «Выход».
		Now.bRoot = true;
		float Y = KeysAt.Y;
		for (const FMenuRow& Row : Now.Page.Rows)
		{
			const FVector2f Size = Row.bBig ? FVector2f(KeyWidth, BigHeight) : (Row.bSmall ? FVector2f(SmallWidth, SmallHeight) : FVector2f(KeyWidth, KeyHeight));
			Now.Layout.Rows.Add({ FVector2f(KeysAt.X, Y), Size });
			Now.Layout.Tracks.Add({});
			Y += Size.Y + KeyGap;
		}
		break;
	}

	case EMenuScreen::Settings:
		Now.Layout = LayOutMenuPage(Now.Page, GetChartSkin(), FVector2f(SheetLeft, SettingsTop), SettingsWidth);
		break;

	case EMenuScreen::ConfirmNew:
	case EMenuScreen::ConfirmQuit:
	case EMenuScreen::ConfirmLeave:
	{
		// Высоту лист берёт по тексту: сначала меряем, потом ставим низом на линию кнопок.
		const float High = LayOutMenuPage(Now.Page, GetChartSkin(), FVector2f(SheetLeft, 0), ConfirmWidth).Size.Y;
		Now.Layout = LayOutMenuPage(Now.Page, GetChartSkin(), FVector2f(SheetLeft, ConfirmBottom - High), ConfirmWidth);
		break;
	}

	case EMenuScreen::Calibrate:
	{
		// Ползунок и клавиша «Готово» по середине кадра.
		Now.bBlack = true;
		Now.Layout.Rows.Add({ CalibrateTrackAt - FVector2f(24, 0), CalibrateTrackSize + FVector2f(48, 0) });
		Now.Layout.Tracks.Add({ CalibrateTrackAt, CalibrateTrackSize });
		Now.Layout.Rows.Add({ FVector2f(FrameSize.X / 2 - DoneWidth / 2, DoneTop), FVector2f(DoneWidth, KeyHeight) });
		Now.Layout.Tracks.Add({});
		break;
	}

	default:
		Now.Page.Rows.Reset();  // совет и пауза рисуются не здесь
		break;
	}
	return Now;
}

int32 SMainMenu::FindRow(const FArranged& Now, const FVector2f& Point) const
{
	const int32 Row = FindMenuRow(Now.Layout, Point);
	// При запуске кнопка отвечает, когда уже проступила.
	if (Row != INDEX_NONE && Now.bRoot && AppearAt >= 0)
	{
		const float Seconds = float(FSlateApplication::Get().GetCurrentTime() - AppearAt);
		return Smooth(AppearRowsAt + Row * RowStagger, RowFade, Seconds) >= ClickShare ? Row : INDEX_NONE;
	}
	return Now.Page.Rows.IsValidIndex(Row) ? Row : INDEX_NONE;
}

void SMainMenu::Slide(const FArranged& Now, int32 Row, const FVector2f& Point)
{
	const float Share = GetTrackShare(Now.Layout, Row, Point);
	Flow->Slide(Now.Page.Rows[Row].Item, Share);
	// Ползунок прошёл двадцатую долю — щелчок храповика.
	const int32 Step = FMath::RoundToInt32(Share * 20);
	if (Step != SlideStep)
	{
		SlideStep = Step;
		OnSound.ExecuteIfBound(EMenuSound::Slide);
	}
	if (Flow->bSettingsChanged)
	{
		OnChanged.ExecuteIfBound();
	}
}

bool SMainMenu::IsKey(const FArranged& Now, int32 Row)
{
	return Now.bRoot || (Now.bBlack && Row == 1);
}

void SMainMenu::Press(const FArranged& Now, int32 Row, bool bClick)
{
	const EMenuItem Item = Now.Page.Rows[Row].Item;
	const EMenuCommand Command = Flow->Press(Item);
	if (bClick)
	{
		OnSound.ExecuteIfBound(Item == EMenuItem::No || Item == EMenuItem::Back ? EMenuSound::Back : EMenuSound::Press);
	}
	Hover = INDEX_NONE;
	// Дальше — только то, что может закрыть меню (смена языка открывает карту заново): к полям виджета не возвращаемся.
	const FOnMenuCommand Send = OnCommand;
	if (Flow->bSettingsChanged || Flow->bLanguageChanged || Flow->bTutorialChanged)
	{
		OnChanged.ExecuteIfBound();
	}
	if (Command != EMenuCommand::None)
	{
		Send.ExecuteIfBound(Command);
	}
}

void SMainMenu::PressItem(EMenuItem Item)
{
	const FArranged Now = Arrange();
	const int32 Row = Now.Page.Rows.IndexOfByPredicate([Item](const FMenuRow& Each) { return Each.Item == Item; });
	if (Row != INDEX_NONE)
	{
		Press(Now, Row);
	}
}

FReply SMainMenu::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!Flow || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Handled();  // меню забирает нажатия: кабина под ним не отвечает
	}
	const FArranged Now = Arrange();
	const FVector2f Point = GetFramePoint(MyGeometry, MouseEvent);
	const int32 Row = FindRow(Now, Point);
	if (Row == INDEX_NONE)
	{
		return FReply::Handled();
	}
	Held = Row;
	if (IsKey(Now, Row))
	{
		// Клавиша щёлкает, когда её нажали, как у прибора паузы; срабатывает — когда отпустили над ней же.
		OnSound.ExecuteIfBound(EMenuSound::Press);
	}
	if (Now.Page.Rows[Row].Kind == EMenuRowKind::Slider)
	{
		// Ползунок идёт за курсором, пока кнопка зажата, — и за краем его хода.
		Dragged = Row;
		Slide(Now, Row, Point);
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	return FReply::Handled();
}

FReply SMainMenu::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!Flow || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Handled();
	}
	const int32 Was = Held;
	const bool bWasDragging = Dragged != INDEX_NONE;
	Held = Dragged = INDEX_NONE;
	if (bWasDragging)
	{
		return FReply::Handled().ReleaseMouseCapture();
	}
	// Кнопка срабатывает, когда её отпустили над ней же.
	const FArranged Now = Arrange();
	if (Was != INDEX_NONE && FindRow(Now, GetFramePoint(MyGeometry, MouseEvent)) == Was)
	{
		Press(Now, Was, !IsKey(Now, Was));
	}
	return FReply::Handled();
}

FReply SMainMenu::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!Flow)
	{
		return FReply::Unhandled();
	}
	const FArranged Now = Arrange();
	const FVector2f Point = GetFramePoint(MyGeometry, MouseEvent);
	if (Dragged != INDEX_NONE && Now.Page.Rows.IsValidIndex(Dragged))
	{
		Slide(Now, Dragged, Point);
		return FReply::Handled();
	}
	const int32 Row = FindRow(Now, Point);
	if (Row != Hover)
	{
		Hover = Row;
		if (Row != INDEX_NONE)
		{
			OnSound.ExecuteIfBound(EMenuSound::Hover);
		}
	}
	return FReply::Unhandled();
}

void SMainMenu::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	Hover = INDEX_NONE;
}

FCursorReply SMainMenu::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	return Hover != INDEX_NONE ? FCursorReply::Cursor(EMouseCursor::Hand) : FCursorReply::Cursor(EMouseCursor::Default);
}

int32 SMainMenu::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!Flow || !Texts)
	{
		return LayerId;
	}
	const double Time = FSlateApplication::Get().GetCurrentTime();
	if (Flow->Screen != ShownScreen && LeaveAt < 0)
	{
		ShownScreen = Flow->Screen;
		ShownSince = Time;
		Glow.Reset();
		Sink.Reset();
	}
	const FArranged Now = Arrange();
	Glow.SetNumZeroed(Now.Page.Rows.Num());
	Sink.SetNumZeroed(Now.Page.Rows.Num());
	const float Delta = FMath::Min(float(Time - PaintedAt), 0.1f);
	PaintedAt = Time;
	for (int32 Row = 0; Row < Glow.Num(); ++Row)
	{
		Glow[Row] = FMath::FInterpTo(Glow[Row], Hover == Row ? 1.f : 0.f, Delta, RubberKey::LampSpeed);
		Sink[Row] = FMath::FInterpTo(Sink[Row], Held == Row ? 1.f : 0.f, Delta, Held == Row ? RubberKey::SinkInSpeed : RubberKey::SinkOutSpeed);
	}
	const float Leaving = LeaveAt >= 0 ? 1.f - FMath::Clamp(float(Time - LeaveAt) / LeaveSeconds, 0.f, 1.f) : 1.f;
	const float Shown = GetShown() * Leaving;
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const FPainter Whole{ OutDrawElements, AllottedGeometry, LayerId };
	const FPainter Brush = FPainter::ForFrame(OutDrawElements, AllottedGeometry, LayerId + 1);

	if (Now.bBlack)
	{
		// Калибровка: при запуске кадр чёрный с самого начала, из настроек — чернеет за ScreenFade.
		Whole.Box(FVector2f::ZeroVector, Size, FLinearColor(0, 0, 0, Flow->Settings.bCalibrated ? Shown : 1.f));
		PaintCalibration(Brush, Now, Shown);
		return LayerId + 8;
	}
	if (Flow->Screen != EMenuScreen::Main && Now.Page.Rows.IsEmpty())
	{
		return LayerId;
	}

	// Слева кадр притемнён: буквы читаются и на лунной дорожке. Название стоит и над окнами.
	const float Appear = (AppearAt >= 0 ? Smooth(AppearTitleAt, AppearTitleSeconds, float(Time - AppearAt)) : 1.f) * Leaving;
	Whole.Fade(FVector2f::ZeroVector, FVector2f(Size.X * ShadeShare, Size.Y), FLinearColor(0, 0, 0, ShadeAlpha * Appear), FLinearColor::Transparent, false);
	const FPainter Over = Brush.OnLayer(1);
	Over.Text(Texts->Title, TitleAt, EFont::Title, TitleSize, Faded(Chart::Bone, 0.94f * Appear), TitleTracking);
	Over.Box(FVector2f(TitleAt.X + 6, TitleRuleTop), FVector2f(56, 1), Faded(Chart::Bone, 0.5f * Appear));
	if (Flow->Screen != EMenuScreen::Settings)  // лист настроек встаёт на место легенды
	{
		Over.Text(Legend, FVector2f(TitleAt.X + 6, LegendTop), EFont::Caps, LegendSize, Faded(Chart::Bone, 0.5f * Appear), LegendTracking);
	}

	if (Now.bRoot)
	{
		PaintRoot(Brush, Now, Shown);
	}
	else
	{
		PaintMenuPage(Brush.OnLayer(2), Now.Page, Now.Layout, GetChartSkin(), Hover, Held, Shown);
	}
	return LayerId + 6;
}

void SMainMenu::PaintRoot(const FPainter& Brush, const FArranged& Now, float Shown) const
{
	const FPainter Over = Brush.OnLayer(1);
	const float Seconds = AppearAt >= 0 ? float(FSlateApplication::Get().GetCurrentTime() - AppearAt) : 1000.f;
	for (int32 Index = 0; Index < Now.Page.Rows.Num(); ++Index)
	{
		// Клавиша прибора: у главной — приписка вахты рейса.
		const FMenuRow& Row = Now.Page.Rows[Index];
		FKeyLook Look;
		Look.Label = Row.Label;
		Look.Note = Row.Note;
		Look.LabelSize = Row.bBig ? BigSize : (Row.bSmall ? SmallSize : KeySize);
		Look.Lit = Glow.IsValidIndex(Index) ? Glow[Index] : 0.f;
		Look.Sink = Sink.IsValidIndex(Index) ? Sink[Index] : 0.f;
		Look.Shown = Shown * Smooth(AppearRowsAt + Index * RowStagger, RowFade, Seconds);
		PaintKey(Brush, Now.Layout.Rows[Index], Look);
	}
	// Имя команды — справа снизу.
	const float TeamAlpha = Shown * Smooth(AppearRowsAt, RowFade * 2, Seconds);
	const float TeamWide = MeasureText(Texts->Team, EFont::Caps, TeamSize, TeamTracking) - TeamSize * TeamTracking / 1000.f;
	Over.Text(Texts->Team, FVector2f(TeamRight - TeamWide, TeamTop), EFont::Caps, TeamSize, Faded(Chart::Bone, 0.62f * TeamAlpha), TeamTracking);
}

void SMainMenu::PaintCalibration(const FPainter& Brush, const FArranged& Now, float Shown) const
{
	const FPainter Over = Brush.OnLayer(1);
	const float Middle = FrameSize.X / 2;
	const FLinearColor Ink = Faded(Chart::Bone, Shown);
	const auto Centered = [&](const FString& Text, float TopY, EFont Font, float FontSize, const FLinearColor& Color, int32 Tracking, float MiddleX)
	{
		const float Wide = MeasureText(Text, Font, FontSize, Tracking) - FontSize * Tracking / 1000.f;
		Over.Text(Text, FVector2f(MiddleX - Wide / 2, TopY), Font, FontSize, Color, Tracking);
	};
	Centered(Now.Page.Title, CalibrateTitleTop, EFont::Caps, 15, Faded(Ink, 0.6f), 420, Middle);

	// Два якоря: левый должен быть едва виден, правый — не виден совсем. Цвет якорей не проявляется вместе с экраном:
	// он и есть мера.
	PaintAnchor(Brush, FVector2f(Middle - MarksApart, 0), MarksTop, MarkHeight, MarkSeen);
	PaintAnchor(Brush, FVector2f(Middle + MarksApart, 0), MarksTop, MarkHeight, MarkHidden);
	Centered(Texts->CalibrateSeen, MarkCaptionTop, EFont::Caps, 12, Faded(Ink, 0.5f), 260, Middle - MarksApart);
	Centered(Texts->CalibrateHidden, MarkCaptionTop, EFont::Caps, 12, Faded(Ink, 0.5f), 260, Middle + MarksApart);

	const TArray<FString> Lines = WrapText(Now.Page.Body, EFont::Serif, CalibrateTextSize, CalibrateTextWidth);
	for (int32 Line = 0; Line < Lines.Num(); ++Line)
	{
		Centered(Lines[Line], GetTextTop(CalibrateTextTop + Line * CalibrateTextLine, CalibrateTextLine, EFont::Serif, CalibrateTextSize), EFont::Serif, CalibrateTextSize,
			Faded(Ink, 0.86f), 0, Middle);
	}

	// Ползунок — бруски, как в настройках; «Готово» — клавиша прибора, как в главном меню.
	if (Now.Layout.Tracks.Num() > 0 && Now.Page.Rows.Num() > 1)
	{
		const FMenuSkin& Skin = GetChartSkin();
		if (Hover == 0 || Dragged == 0)
		{
			PaintRowMark(Brush, Now.Layout.Rows[0], Skin, Shown);
		}
		PaintBlocks(Over, Now.Layout.Tracks[0], Now.Page.Rows[0].Share, Faded(Skin.Ink, Shown), Faded(Skin.Dim, Shown));
		FKeyLook Done;
		Done.Label = Now.Page.Rows[1].Label;
		Done.LabelSize = KeySize;
		Done.Lit = Glow.IsValidIndex(1) ? Glow[1] : 0.f;
		Done.Sink = Sink.IsValidIndex(1) ? Sink[1] : 0.f;
		Done.Shown = Shown;
		PaintKey(Brush.OnLayer(2), Now.Layout.Rows[1], Done);
	}
}
