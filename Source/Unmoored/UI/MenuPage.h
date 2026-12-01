#pragma once

#include "CoreMinimal.h"
#include "UI/InterfaceStyle.h"
#include "UI/MenuFlow.h"
#include "UI/WatchSummary.h"

struct FPainter;

// Как выглядит страница меню (FMenuPage). Кнопки и переключатели у всех страниц — как у прибора паузы: строка под
// курсором — в рамке с меткой слева, зажатая — инверсией; значение — в угловых скобках, «выкл» — тусклее; ползунок —
// ряд брусков; кнопки подтверждения — слова в рамке. Шкуры две, отличаются они листом и красками: ЖК прибора (тёмные
// точки по зелёному стеклу) и лист главного меню (тёмный лист в волосяной рамке, строки — краской надписей клавиш
// прибора, метка под курсором — янтарём его ламп). Размеры — в точках макета: у листа это кадр 1280x720, у ЖК — точки
// его текстуры.
struct FMenuSkin
{
	bool bLcd = false;  // заголовок — светлым по залитой полосе, как на ЖК; иначе — титульным шрифтом с линейкой
	EFont TitleFont = EFont::Title;
	float TitleSize = 34;
	int32 TitleTracking = 80;
	EFont BodyFont = EFont::SerifItalic;
	float BodySize = 19;
	float BodyLine = 28;
	EFont RowFont = EFont::MonoBold;
	float RowSize = 18;
	EFont ValueFont = EFont::MonoBold;
	float ValueSize = 17;
	int32 ValueTracking = 40;
	EFont NoteFont = EFont::MonoBold;
	float NoteSize = 12;
	int32 NoteTracking = 0;
	EFont NumberFont = EFont::MonoBold;
	float NumberSize = 17;
	float RowHeight = 31;
	float NoteHeight = 13;
	float Padding = 16;
	float TitleGap = 12;
	float ValueAt = 0.52f;  // значения и ползунки начинаются с этой доли ширины листа
	FLinearColor Ink = FLinearColor::White;      // текст, бруски, рамки кнопок
	FLinearColor Dim = FLinearColor::Gray;       // второстепенное: пустые бруски, «выкл», вторая кнопка подтверждения
	FLinearColor Inverse = FLinearColor::Black;  // текст на залитой плашке
	FLinearColor Edge = FLinearColor::White;     // рамка строки под курсором
	FLinearColor Marker = FLinearColor::White;   // метка слева у строки под курсором
	FLinearColor Paper = FLinearColor::White;    // заголовок, текст и засечки по углам листа
	FLinearColor Sheet = FLinearColor::Transparent;  // подложка листа; прозрачная — её нет
	FLinearColor Frame = FLinearColor::Transparent;  // волосяная рамка листа
};

const FMenuSkin& GetChartSkin();
const FMenuSkin& GetLcdSkin();

// Где на листе что лежит: по этому страница рисуется и по этому же ловит курсор.
struct FMenuLayout
{
	FVector2f Corner = FVector2f::ZeroVector;
	FVector2f Size = FVector2f::ZeroVector;  // высоту лист берёт по содержимому
	float TitleTop = 0;
	float BodyTop = 0;
	TArray<FString> BodyLines;
	TArray<FScreenButton> Rows;    // по строке страницы: где она ловит курсор
	TArray<FScreenButton> Tracks;  // ход ползунка строки; у остальных строк — пустой
	bool bConfirm = false;         // подтверждение: две кнопки в ряд под текстом
};

// Лист шириной Width с левым верхним углом Corner.
FMenuLayout LayOutMenuPage(const FMenuPage& Page, const FMenuSkin& Skin, const FVector2f& Corner, float Width);

// Hover — строка под курсором, Held — строка, на которой зажата кнопка мыши (-1 — нет); Shown — насколько лист проявился.
void PaintMenuPage(const FPainter& Brush, const FMenuPage& Page, const FMenuLayout& Layout, const FMenuSkin& Skin, int32 Hover, int32 Held, float Shown);

// Строка под точкой макета; -1 — мимо.
int32 FindMenuRow(const FMenuLayout& Layout, const FVector2f& Point);

// Доля ползунка строки Row, если курсор в точке Point: за краями хода — 0 или 1.
float GetTrackShare(const FMenuLayout& Layout, int32 Row, const FVector2f& Point);

// Строка Row под курсором: рамка и метка слева (у листа — янтарём ламп прибора).
void PaintRowMark(const FPainter& Brush, const FScreenButton& Row, const FMenuSkin& Skin, float Shown);

// Ползунок прибора: ряд брусков по середине хода Track, залитые — до доли Share, остальные — контуром.
void PaintBlocks(const FPainter& Brush, const FScreenButton& Track, float Share, const FLinearColor& On, const FLinearColor& Off);

// Клавиша прибора паузы, нарисованная кистью (кнопки главного меню): слева лампа, правее — колпачок в чёрном гнезде,
// на нём надпись капителью (RubberKey), под ней — мелкая приписка (Note, например вахта рейса у «Продолжить»).
struct FKeyLook
{
	FString Label;
	FString Note;
	float LabelSize = 20;
	float Lit = 0;    // курсор на клавише: лампа горит, колпачок светлее (плавно, от 0 до 1)
	float Sink = 0;   // насколько колпачок ушёл в гнездо (зажат)
	float Shown = 1;  // насколько клавиша проявилась
};
// Place — всё место клавиши вместе с лампой: им же клавиша ловит курсор.
void PaintKey(const FPainter& Brush, const FScreenButton& Place, const FKeyLook& Look);
