#pragma once

#include "CoreMinimal.h"

class AActor;
class UPrimitiveComponent;
class UProceduralMeshComponent;
class USceneComponent;
class UStaticMeshComponent;

// Детали приборов со своей формой: точёные (тела вращения — ручки, колпачки кнопок, ободки, гайки, линзы ламп)
// и накладки со скруглёнными углами и фаской (плиты тумблеров, рамки шкал). Сетку строит код (UProceduralMeshComponent),
// как рамы окон. Материал — M_Shape, как у базовых фигур: цвет и шероховатость, яркий цвет светится сам;
// перекрашивает деталь SetBasicShapeColor. Тени и коллизии у деталей нет.
//
// Щелчок ловят невидимые фигуры прибора (AddHitBox) — там же и того же размера, что прежние детали из базовых фигур,
// поэтому клики попадают туда же, куда раньше. Невидимая фигура нажимаемой детали — это PressPart прибора.
//
// Оси — как у панели: X — вверх, Y — вправо, Z — к игроку, сантиметры. Ось тела вращения — Z.

// Отделка детали: цвет и шероховатость в материале M_Shape. Металл без отражений окружения выглядел бы чёрным
// (в кабине их нет), поэтому латунь и хром — гладкие цветные поверхности: их выдаёт блик ламп.
struct FFinish
{
	FLinearColor Color;
	float Roughness;
};

namespace Finishes
{
	extern const FFinish Bakelite;  // тёмно-коричневый блестящий пластик: ручки, рукоятки
	extern const FFinish Brass;     // латунь: рамки шкал, ступица рычага, винты
	extern const FFinish Chrome;    // никель и хром: ободки кнопок, рычажки тумблеров, скобы
	extern const FFinish Paint;     // тёмная краска пульта: накладки тумблеров и кнопок
	extern const FFinish Black;     // чернёный металл: прорезь кулисы, гнёзда
	extern const FFinish Ivory;     // слоновая кость: деления и указатели
}

// Точка контура детали: Offset — отступ наружу от сердцевины (у круглой детали — радиус), Height — высота над началом
// детали, см. Контур идёт снаружи снизу вверх, по верху — к оси (или вниз по внутренней стенке кольца). Дно деталь
// закрывает сама (FPartMesh::Add): её видно и снизу, и сзади — вещь в руках вертят.
// bKnurl — у отрезка, который начинается в этой точке, рифление.
struct FPartPoint
{
	double Offset;
	double Height;
	bool bKnurl = false;
};

// Форма детали: контур обходит ось Z детали.
struct FPartShape
{
	TArray<FPartPoint> Profile;
	FVector2D Core = FVector2D::ZeroVector;  // половины сторон прямоугольной сердцевины по X и Y; ноль — деталь круглая
	int32 Sides = 32;                        // граней по кругу у круглой детали; до 12 — грани плоские (гайка, гранёная линза)
	double KnurlDepth = 0;                   // глубина рифления, см
};

namespace PartShapes
{
	// Диск с фаской по верхнему краю (Chamfer) и чуть выпуклым верхом (Dome).
	FPartShape Disc(double Radius, double Height, double Chamfer, double Dome = 0, int32 Sides = 32);
	// Кольцо: ободок кнопки или лампы. Фаска — снаружи по верху.
	FPartShape Ring(double Inner, double Outer, double Height, double Chamfer);
	// Накладка Size.X на Size.Y со скруглёнными углами (Corner) и фаской по верху (Chamfer, не больше Corner), высотой Height.
	FPartShape Plate(const FVector2D& Size, double Height, double Corner, double Chamfer);
	// Рамка вокруг окна Inner шириной Width и высотой Height: наружные углы скруглены, по верху фаски.
	FPartShape Frame(const FVector2D& Inner, double Width, double Height);
	// Шар радиуса Radius, низ — в начале детали: кончик рычажка, рукоять рычага.
	FPartShape Ball(double Radius);
}

// Несколько форм в одной сетке: одна деталь — один вызов отрисовки, сколько бы в ней ни было делений или винтов.
struct FPartMesh
{
	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<int32> Triangles;

	// Where — где начало формы и как она повёрнута относительно детали (без масштаба).
	void Add(const FPartShape& Shape, const FTransform& Where = FTransform::Identity);

private:
	void AddQuad(const FVector (&Corners)[4], const FVector (&CornerNormals)[4]);
	void AddTriangle(int32 A, int32 B, int32 C);
};

// Деталь из готовой сетки в точке Location (координаты Parent).
UProceduralMeshComponent* AddPartMesh(AActor* Owner, USceneComponent* Parent, const FVector& Location, const FPartMesh& Mesh, const FFinish& Finish);

// Деталь из одной формы.
UProceduralMeshComponent* AddPart(AActor* Owner, USceneComponent* Parent, const FVector& Location, const FPartShape& Shape, const FFinish& Finish);

// Невидимая фигура движка (Cube, Cylinder), которая ловит щелчок. Центр и размер — как у прежней видимой детали.
UStaticMeshComponent* AddHitBox(AActor* Owner, USceneComponent* Parent, const TCHAR* Shape, const FVector& Center, const FVector& Size);

// Деталь утапливается вместе с PressPart. ShowPress сжимает PressPart вокруг его середины (по Z вдвое), а деталь висит
// на нём со своим постоянным размером: она не сжимается, а опускается к середине PressPart на половину высоты своего
// начала над ней. Поэтому начало колпачка ставится выше середины PressPart на два хода кнопки.
void AttachToPress(USceneComponent* Part, UStaticMeshComponent* PressPart);

// Кнопка: накладка, хромированный ободок и колпачок, который при нажатии уходит в ободок.
// Невидимые фигуры — прежние гнездо (SocketSize) и цилиндр кнопки (Diameter, высота 1,2 см над гнездом).
struct FPushButton
{
	UStaticMeshComponent* Hit = nullptr;      // невидимый цилиндр кнопки: ловит щелчок, это PressPart
	UProceduralMeshComponent* Cap = nullptr;  // колпачок: его цвет — доступность кнопки
};
FPushButton AddPushButton(AActor* Owner, USceneComponent* Parent, const FVector2D& Center, const FVector2D& SocketSize, double Diameter);

// Сигнальная лампа: хромированный ободок и гранёная линза. Возвращает линзу: её цвет — то, что лампа показывает.
// Lift — на сколько сантиметров выше подложки она стоит (лампы расхода — на держателе колбы).
UProceduralMeshComponent* AddLamp(AActor* Owner, USceneComponent* Parent, const FVector2D& Center, double Radius, double Lift = 0);

// Тумблер: накладка с двумя винтами, гайка со втулкой и рычажок на шарнире; с bGuard — защитная скоба по бокам рычажка.
// Шарнир поворачивается вокруг оси Y панели: SetToggleAngle. Кончик рычажка цветной: его цвет — доступность.
struct FToggle
{
	USceneComponent* Hinge = nullptr;
	UProceduralMeshComponent* Tip = nullptr;
};
FToggle AddToggle(AActor* Owner, USceneComponent* Parent, const FVector2D& Center, const FVector2D& PlateSize, bool bGuard);

// Наклон рычажка в градусах: плюс — кончик вверх по панели (к X).
void SetToggleAngle(const FToggle& Toggle, double Degrees);

// Латунная рамка с винтами по краям вокруг полоски шкалы (заряд, путь, подъём, шум). Inner — окно рамки.
void AddBarFrame(AActor* Owner, USceneComponent* Parent, const FVector2D& Center, const FVector2D& Inner);
