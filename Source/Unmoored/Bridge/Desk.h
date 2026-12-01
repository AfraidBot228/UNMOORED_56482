#pragma once

#include "CoreMinimal.h"

class AActor;
class USceneComponent;
struct FSurfaceList;

// Стол поста: наклонный стальной пульт на тумбе. Все четыре стола — одно семейство: один профиль сбоку
// (цоколь, тумба, кромка у игрока, наклонная панель, кромка сверху), боковины, крепёж. У каждого своя эмаль и отделка.
// Оси — оси поста: X — к стене поста, Y — вправо вдоль стены, Z — вверх, сантиметры. Ноль — на полу под глазами игрока.

// Плоскость рабочей панели стола, к ней крепятся приборы (ABridgeRoom::GetPanelRoot): середина нижнего края и наклон.
// Стол, отодвинутый к стене на ShiftX, сдвигает и её.
extern const FVector DeskPanelEdge;
extern const float DeskPanelTilt;
extern const double DeskPanelLength;  // от нижнего края панели до верхнего, см

// Перёд тумбы: на нём, под столешницей, — шкаф щитка (ABridgeRoom::GetHatchRoot).
extern const double DeskFrontX;

// Глубина выреза в рабочей панели (FDeskStyle::Well) от её лица, см: в вырез утоплен прибор (модуль лебёдки).
extern const double DeskWellDepth;

// Кромка у игрока: обычная, широкая деревянная столешница («Эфир») или с жёлто-чёрной разметкой («Находки»).
enum class EDeskTrim : uint8
{
	Lip,
	Ledge,
	Hazard,
};

struct FDeskStyle
{
	const TCHAR* Name;          // начало имён деталей и строк surfaces.json: <Name>, <Name>Trim, <Name>Panel
	double FromY;               // стол вдоль стены: от левого конца
	double ToY;                 // до правого
	bool bFromCheek;            // боковина на левом конце; у угла, где столы сходятся, её нет — там стыкуется соседний стол
	bool bToCheek;
	double ShiftX;              // насколько стол отодвинут от игрока к стене
	double PanelY;              // ноль осей рабочей панели вдоль стены
	double PanelFrom;           // края рабочей панели от её нуля
	double PanelTo;
	double HatchY;              // середина щитка под столешницей вдоль стены
	EDeskTrim Trim;
	FLinearColor Enamel;        // цвет, если скан эмали не нашёлся
	FBox2D Well = FBox2D(ForceInit);  // вырез в рабочей панели (её оси: X вверх, Y вправо); пустой — панель целая
};

// Строит стол на посту: тело, боковины, кромки, рабочую панель на PanelRoot, крепёж, швы тумбы вокруг места щитка.
// Тело и боковины ловят щелчок (он пропадает, а не проходит к приборам за столом) и не пускают камеру насквозь.
void AddDesk(AActor* Owner, USceneComponent* StationRoot, USceneComponent* PanelRoot, const FDeskStyle& Style, const FSurfaceList& Surfaces);
