#pragma once

#include "CoreMinimal.h"

class UPrimitiveComponent;
class UStaticMeshComponent;
struct FSurfaceList;

// Рубка и приборы собираются из базовых фигур движка (/Engine/BasicShapes/): Cube, Cylinder, Sphere.

// Добавляет актору фигуру заданного размера и цвета. Центр и размер — в сантиметрах относительно Parent.
// Возвращает nullptr и пишет ошибку в лог, если фигура или её материал не найдены.
UStaticMeshComponent* AddBasicShape(AActor* Owner, USceneComponent* Parent, FName Name, const TCHAR* Shape,
	const FVector& Center, const FVector& Size, const FLinearColor& Color);

// Передвигает фигуру и меняет её размер: так растут полоски заряда и расшифровки.
void PlaceBasicShape(UStaticMeshComponent* Shape, const FVector& Center, const FVector& Size);

// Перекрашивает фигуру, созданную AddBasicShape, или деталь прибора (Instruments/InstrumentParts).
void SetBasicShapeColor(UPrimitiveComponent* Shape, const FLinearColor& Color);

// Накладывает на деталь (слот материала 0) набор карт, если деталь названа в surfaces.json (материал M_Surface).
// Не нашлась карта цвета или материал — деталь остаётся какой была, а в логе появляется предупреждение.
void ApplySurface(UPrimitiveComponent* Shape, const TCHAR* PartName, const FSurfaceList& Table);
