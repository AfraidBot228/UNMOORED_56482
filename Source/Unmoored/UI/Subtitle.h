#pragma once

#include "CoreMinimal.h"
#include "UI/InterfaceStyle.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

// Субтитр внизу кадра: кто говорит и что. У него два вида — по тому, кто говорит (IsOnAir).
// По радио и в эфире — «Люминофор»: телетайпная строка на полупрозрачной тёмной полосе, метка говорящего инверсией,
// каретка в месте печати; у голоса в эфире непринятый хвост строки — точки шума. Место под всю реплику занято сразу.
// Остальные (шёпот, существо, герой, врач, медсестра) — «Лоция»: имя капителью, волосяная линейка, строка антиквой
// на лёгком размыве туши; у каждого говорящего свой почерк. На белом кадре палаты — тушью по белому, без размыва.
// Читаемость держит тёмная обводка букв, а не плотность фона. Нажатия мыши не забирает — под ним идёт игра.
// Показывает контроллер игрока, реплику берёт у ACabinSound.
class SSubtitle : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SSubtitle) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	// SpeakerId — кто говорит (SpeakerIds), Speaker — его имя на языке игры, Text — уже сказанное,
	// Whole — вся реплика (у печатаемой по буквам она длиннее сказанного). Пустой текст — субтитра нет.
	void SetLine(const FString& InSpeakerId, const FString& InSpeaker, const FString& Text, const FString& Whole);

	// Кадр залит белым светом палаты: реплика — тушью по белому.
	void SetOnWhite(bool bInOnWhite) { bOnWhite = bInOnWhite; }

	// Внизу кадра полоса выхода из приближения (SExitStrip): субтитр стоит выше на столько точек кадра.
	void SetLift(float InLift) { Lift = InLift; }

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1280, 720); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void PaintOnAir(const struct FPainter& Painter) const;
	void PaintInPerson(const struct FPainter& Painter, float Opacity) const;

	FString SpeakerId;
	FString Speaker;
	FString Whole;            // вся реплика
	int32 Typed = 0;          // сколько её букв уже сказано
	TArray<FString> Lines;    // она же по строкам, как стоит на кадре
	float Widest = 0;         // ширина самой длинной строки
	float TagWidth = 0;       // ширина метки говорящего (только «Люминофор»)
	double ShownAt = 0;       // когда реплика появилась: строка тушью проявляется
	bool bOnWhite = false;
	float Lift = 0;
};
