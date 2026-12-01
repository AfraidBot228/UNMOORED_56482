#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"

// Вид интерфейса — в одном месте: шрифты и цвета двух его голосов.
//
// «Люминофор» — всё электронное: речь по радио и в эфире, экраны мониторов, подписи электронных приборов, ремонт,
// титр вахты, экраны гибели и сна. Светится, как на трубке кинескопа: точечный Handjet и узкий Martian Mono.
// «Лоция» — всё живое и вещественное: остальные реплики, гравировка на приборах, экран курса, подписи вещей,
// замирание, выбор финала и концовки. Тушь и латунь: антиква Spectral, титульный Oranienbaum.
// Кто чем говорит, решают два признака: кто говорит (IsOnAir) и электронный ли прибор (APanelInstrument::IsElectronic).
//
// Файлы шрифтов лежат в Content/Data/Fonts (кладёт Tools/import_fonts.py), все — SIL Open Font License.
enum class EFont : uint8
{
	Dot,          // Handjet SemiBold: метки и заголовки люминофора
	DotRound,     // он же с круглой точкой: крупные цифры и титры
	Mono,         // Martian Mono, узкий: речь радио, текст экранов
	MonoMedium,
	MonoBold,
	SerifLight,   // Spectral: реплики, подписи, гравировка
	Serif,
	SerifItalic,
	SerifBold,
	Caps,         // Spectral SC: имена говорящих, названия вещей, кнопки
	CapsBold,
	Title,        // Oranienbaum: титры концовок, шильдики постов
	Scale,        // Old Standard TT, курсив: цифры картушки и курс судна
	Hand,         // Bad Script: рука героя — его реплика и записка
	Count
};

// Шрифт интерфейса. PixelSize — кегль в точках кадра 1280x720 (на экранах приборов — в точках текстуры экрана),
// как в макете интерфейса; Tracking — разрядка в тысячных кегля (80 — восемь процентов).
FSlateFontInfo GetFont(EFont Font, float PixelSize, int32 Tracking = 0);

// Тот же шрифт с обводкой: буквы читаются на любом кадре без плотной подложки.
FSlateFontInfo GetOutlinedFont(EFont Font, float PixelSize, int32 Tracking, int32 OutlinePixels, const FLinearColor& OutlineColor);

// Верх строки шрифта, если она стоит в строке высотой LineHeight с верхом LineTop (всё в точках макета): шрифт
// встаёт в строку по середине, как в вёрстке. Так строки разных шрифтов ложатся на общие линии.
float GetTextTop(float LineTop, float LineHeight, EFont Font, float PixelSize);

// Файл шрифта: тест проверяет, что каждый лежит на месте (без файла Slate молча взял бы шрифт движка).
FString GetFontFile(EFont Font);

// Кто говорит (ACabinSound::GetSpeakerId): от этого зависит вид субтитра.
namespace SpeakerIds
{
	inline const FString Radio = TEXT("radio");        // утреннее радио
	inline const FString Signal = TEXT("signal");      // голос в эфире: расшифровка сигнала
	inline const FString Monster = TEXT("monster");    // шёпот монстра, пока он слушает
	inline const FString Creature = TEXT("creature");  // существо в финале
	inline const FString Hero = TEXT("hero");          // сам герой
	inline const FString Doctor = TEXT("doctor");
	inline const FString Nurse = TEXT("nurse");
}

// Говорит ли этот голос по радио: субтитр такой реплики — «Люминофор», остальные — «Лоция».
bool IsOnAir(const FString& SpeakerId);

// Цвета «Люминофора».
namespace Phosphor
{
	extern const FLinearColor Tube;   // чёрно-зелёный фон трубки
	extern const FLinearColor Green;  // система, приборы, свой голос в эфире
	extern const FLinearColor Dim;    // он же вполнакала: сетка, сделанное, второстепенное
	extern const FLinearColor Amber;  // радио, подсказка, внимание
	extern const FLinearColor White;  // нейтральные знаки
	extern const FLinearColor Red;    // тревога, ошибка, гибель
	extern const FLinearColor Ink;    // тёмное на инверсии (текст на светящейся плашке)
	extern const FLinearColor Sleep;  // приглушённый зелёный экрана сна
}

// Цвета «Лоции».
namespace Chart
{
	extern const FLinearColor Bone;    // бумага цвета кости: текст на кадре
	extern const FLinearColor Ink;     // тушь: подкладка букв и линий, текст на светлом
	extern const FLinearColor Sea;     // глубокая морская зелень
	extern const FLinearColor Patina;  // патина: «установлено»
	extern const FLinearColor Brass;   // латунь на свету: подсказка у вещи
	extern const FLinearColor Minium;  // сурик: громко, опасно
	extern const FLinearColor Engrave; // чернёная гравировка на латунной пластинке
}

// Цвета ЖК прибора паузы: тёмные точки по зелёному стеклу с подсветкой.
namespace Lcd
{
	extern const FLinearColor Glass;  // стекло с подсветкой
	extern const FLinearColor Dark;   // стекло без подсветки: прибор выключен
	extern const FLinearColor Ink;    // точка горит (тёмная)
	extern const FLinearColor Ghost;  // точка не горит: едва темнее стекла
}

// Резиновые клавиши прибора паузы: колпачок в чёрном гнезде, надпись — жирный узкий моно капителью, слева — лампа,
// под курсором она загорается янтарём и колпачок светлеет; зажатый колпачок уходит в гнездо. Тот же вид — у кнопок
// главного меню: прибор строит клавиши сетками (Menu/PauseDevice), меню рисует их кистью (PaintKey в UI/MenuPage).
namespace RubberKey
{
	extern const FLinearColor Cap;      // колпачок (краска детали)
	extern const FLinearColor CapLit;   // колпачок под курсором
	extern const FLinearColor Light;    // свой свет прибора, холодный: кистью колпачок рисуется таким, каким он под ним
	extern const FLinearColor Label;    // надпись — такой, какой её видно
	extern const FLinearColor Socket;   // гнездо
	extern const FLinearColor LampOff;
	extern const FLinearColor LampOn;   // янтарь: внимание — как у подсказок игры
	inline constexpr EFont Font = EFont::MonoBold;
	inline constexpr int32 Tracking = 60;
	// Скорости (FInterpTo): лампа разгорается и гаснет, колпачок уходит в гнездо и возвращается.
	inline constexpr float LampSpeed = 14.f;
	inline constexpr float SinkInSpeed = 26.f;
	inline constexpr float SinkOutSpeed = 9.f;
}
