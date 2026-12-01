#pragma once

#include "CoreMinimal.h"
#include "Layout/Geometry.h"
#include "UI/InterfaceStyle.h"

class FSlateWindowElementList;
struct FPointerEvent;

// Кисть для экранов приборов и надписей поверх кадра, которые рисуются вручную (OnPaint): прямоугольник, рамка,
// ломаная, строка шрифтом интерфейса. Все размеры и кегли — в точках макета: у надписей поверх кадра макет —
// кадр 1280x720 (ForFrame вписывает его в окно любого размера), у экрана прибора — его текстура.
struct FPainter
{
	FSlateWindowElementList& Out;
	const FGeometry& Geometry;
	int32 Layer = 0;
	float Scale = 1.f;                         // точка макета в единицах виджета
	FVector2f Origin = FVector2f::ZeroVector;  // левый верхний угол макета в виджете

	// Кисть для макета 1280x720, вписанного в виджет целиком и стоящего по его середине.
	static FPainter ForFrame(FSlateWindowElementList& Out, const FGeometry& Geometry, int32 Layer);

	FPainter OnLayer(int32 Higher) const;      // та же кисть слоем выше

	void Box(const FVector2f& Corner, const FVector2f& Size, const FLinearColor& Color) const;
	void Round(const FVector2f& Corner, const FVector2f& Size, float Radius, const FLinearColor& Color) const;  // углы скруглены, край ровный
	void Frame(const FVector2f& Corner, const FVector2f& Size, float Width, const FLinearColor& Color) const;  // рамка внутрь
	void Line(const TArray<FVector2f>& Points, const FLinearColor& Color, float Thickness) const;
	// Залитый выпуклый многоугольник: веер треугольников из первой точки.
	void Fill(const TArray<FVector2f>& Points, const FLinearColor& Color) const;
	// Дуга кольца между радиусами Inner и Outer: от FromDegrees до ToDegrees по часовой стрелке, ноль — вверх.
	void Arc(const FVector2f& Center, float Inner, float Outer, float FromDegrees, float ToDegrees, const FLinearColor& Color) const;
	// Прямоугольник с мягким краем: внутри цвет сплошной, наружу за Edge точек он сходит на нет (размыв туши под строкой).
	void Soft(const FVector2f& Corner, const FVector2f& Size, float Edge, const FLinearColor& Color) const;
	// Плавный переход цвета сверху вниз (bDown) или слева направо.
	void Fade(const FVector2f& Corner, const FVector2f& Size, const FLinearColor& From, const FLinearColor& To, bool bDown) const;

	// Строка. Corner — левый верхний угол её строчного прямоугольника; возвращает ширину строки.
	float Text(const FString& String, const FVector2f& Corner, EFont Font, float PixelSize, const FLinearColor& Color, int32 Tracking = 0) const;
	// То же с обводкой толщиной OutlinePixels: буквы читаются на любом кадре.
	float OutlinedText(const FString& String, const FVector2f& Corner, EFont Font, float PixelSize, const FLinearColor& Color,
		int32 Tracking, int32 OutlinePixels, const FLinearColor& OutlineColor) const;
};

// Точка макета 1280x720 под курсором: для кнопок экранов, которые рисуются вручную.
FVector2f GetFramePoint(const FGeometry& Geometry, const FPointerEvent& Event);
FVector2f GetFramePoint(const FVector2f& Local, const FVector2f& Size);  // точка Local в виджете или окне размером Size

// Стекло кинескопа поверх экрана прибора: строки развёртки и тень к краям. Size — размер экрана в его точках.
void PaintTubeGlass(const FPainter& Glass, const FVector2f& Size);

// Ширина строки в точках макета вместе с разрядкой (Slate ставит её после каждой буквы).
float MeasureText(const FString& String, EFont Font, float PixelSize, int32 Tracking = 0);

// Текст, разбитый на строки не шире Width точек — по словам; «\n» начинает новую строку. Неразрывный пробел строку не рвёт.
TArray<FString> WrapText(const FString& Text, EFont Font, float PixelSize, float Width, int32 Tracking = 0);

// Сколько букв строки с номером Index показать, если из всего текста напечатано Typed букв. Строки — из WrapText:
// между соседними строками в исходном тексте стоял один знак (пробел или перевод строки).
int32 GetTypedInLine(const TArray<FString>& Lines, int32 Index, int32 Typed);
