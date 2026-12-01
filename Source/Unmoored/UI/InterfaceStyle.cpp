#include "UI/InterfaceStyle.h"

#include "Fonts/CompositeFont.h"
#include "Misc/Paths.h"

namespace
{
	// Slate считает кегль в пунктах при 96 точках на дюйм: кегль 12 — это 16 точек кадра.
	const float PointsPerPixel = 72.f / 96.f;

	const TCHAR* Files[int32(EFont::Count)] =
	{
		TEXT("Handjet-SemiBold.ttf"),
		TEXT("Handjet-SemiBoldRound.ttf"),
		TEXT("MartianMono-Condensed.ttf"),
		TEXT("MartianMono-CondensedMedium.ttf"),
		TEXT("MartianMono-CondensedSemiBold.ttf"),
		TEXT("Spectral-Light.ttf"),
		TEXT("Spectral-Regular.ttf"),
		TEXT("Spectral-Italic.ttf"),
		TEXT("Spectral-SemiBold.ttf"),
		TEXT("SpectralSC-Medium.ttf"),
		TEXT("SpectralSC-SemiBold.ttf"),
		TEXT("Oranienbaum-Regular.ttf"),
		TEXT("OldStandard-Italic.ttf"),
		TEXT("BadScript-Regular.ttf"),
	};

	// Высота строки каждого шрифта в долях кегля (верхний и нижний выносные вместе), из самих файлов.
	const float LineHeights[int32(EFont::Count)] =
	{
		1.117f, 1.117f,
		1.2f, 1.2f, 1.2f,
		1.522f, 1.522f, 1.522f, 1.522f,
		1.522f, 1.522f,
		1.155f,
		1.0f,
		1.972f,
	};

	// Цвет из макета: там он записан, как на экране (sRGB), а Slate ждёт линейный.
	FLinearColor Hex(uint32 Rgb)
	{
		return FLinearColor(FColor((Rgb >> 16) & 0xFF, (Rgb >> 8) & 0xFF, Rgb & 0xFF));
	}
}

float GetTextTop(float LineTop, float LineHeight, EFont Font, float PixelSize)
{
	return LineTop + (LineHeight - LineHeights[int32(Font)] * PixelSize) / 2;
}

FString GetFontFile(EFont Font)
{
	return FPaths::ProjectContentDir() / TEXT("Data/Fonts") / Files[int32(Font)];
}

FSlateFontInfo GetFont(EFont Font, float PixelSize, int32 Tracking)
{
	// Файл шрифта читается один раз: дальше Slate берёт его из своего кэша по этому же объекту.
	static TSharedPtr<FCompositeFont> Faces[int32(EFont::Count)];
	TSharedPtr<FCompositeFont>& Face = Faces[int32(Font)];
	if (!Face.IsValid())
	{
		Face = MakeShared<FCompositeFont>(TEXT("Regular"), GetFontFile(Font), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
	}
	FSlateFontInfo Info(Face, PixelSize * PointsPerPixel);
	Info.LetterSpacing = Tracking;
	return Info;
}

FSlateFontInfo GetOutlinedFont(EFont Font, float PixelSize, int32 Tracking, int32 OutlinePixels, const FLinearColor& OutlineColor)
{
	FSlateFontInfo Info = GetFont(Font, PixelSize, Tracking);
	Info.OutlineSettings = FFontOutlineSettings(OutlinePixels, OutlineColor);
	return Info;
}

bool IsOnAir(const FString& SpeakerId)
{
	return SpeakerId == SpeakerIds::Radio || SpeakerId == SpeakerIds::Signal;
}

namespace Phosphor
{
	const FLinearColor Tube = Hex(0x040A07);
	const FLinearColor Green = Hex(0x86F7A4);
	const FLinearColor Dim = Hex(0x2F8A52);
	const FLinearColor Amber = Hex(0xFFB648);
	const FLinearColor White = Hex(0xDFE8E0);
	const FLinearColor Red = Hex(0xFF5F3A);
	const FLinearColor Ink = Hex(0x06100B);
	const FLinearColor Sleep = Hex(0x6FBF8A);
}

namespace Chart
{
	const FLinearColor Bone = Hex(0xE8DFCA);
	const FLinearColor Ink = Hex(0x14181A);
	const FLinearColor Sea = Hex(0x1F4A47);
	const FLinearColor Patina = Hex(0x86C5AE);
	const FLinearColor Brass = Hex(0xD9A94E);
	const FLinearColor Minium = Hex(0xD4532F);
	const FLinearColor Engrave = Hex(0x17120A);
}

namespace Lcd
{
	const FLinearColor Glass = Hex(0x8FA54A);
	const FLinearColor Dark = Hex(0x2A3320);
	const FLinearColor Ink = Hex(0x141F0C);
	const FLinearColor Ghost = Hex(0x849A45);
}

// Цвета — линейные, как у материала деталей прибора (M_Shape): ими красятся и сетки клавиш, и кнопки меню.
namespace RubberKey
{
	const FLinearColor Cap(0.040f, 0.043f, 0.040f);
	const FLinearColor CapLit(0.075f, 0.080f, 0.072f);
	const FLinearColor Light(0.80f, 0.86f, 1.0f);
	const FLinearColor Label(0.465f, 0.495f, 0.39f);
	const FLinearColor Socket(0.008f, 0.008f, 0.008f);  // чернёный металл, как гнёзда приборов (Finishes::Black)
	const FLinearColor LampOff(0.020f, 0.014f, 0.006f);
	const FLinearColor LampOn(1.0f, 0.62f, 0.12f);
}
