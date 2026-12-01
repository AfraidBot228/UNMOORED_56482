#include "Bridge/BridgeShapes.h"

#include "Components/StaticMeshComponent.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Unmoored.h"

namespace
{
	// Базовые фигуры движка имеют размер 100 см: масштаб детали = размер в сантиметрах / 100.
	const double BasicShapeSizeCm = 100.0;

	// Материал поверхностей с текстурой. Его создаёт скрипт Tools/create_materials.py.
	const TCHAR* SurfaceMaterialPath = TEXT("/Game/Surfaces/M_Surface.M_Surface");
}

UStaticMeshComponent* AddBasicShape(AActor* Owner, USceneComponent* Parent, FName Name, const TCHAR* Shape,
	const FVector& Center, const FVector& Size, const FLinearColor& Color)
{
	const FString MeshPath = FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Shape, Shape);
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *MeshPath);
	// Свой материал фигур: яркий цвет в нём светится сам — так горят лампы и шкалы. Его создаёт Tools/create_materials.py.
	// Не нашёлся — берётся материал фигур движка: всё на месте, только лампы не светятся.
	UMaterialInterface* BaseMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Surfaces/M_Shape.M_Shape"));
	if (!BaseMaterial)
	{
		BaseMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (!Mesh || !BaseMaterial)
	{
		UE_LOG(LogUnmoored, Error, TEXT("Part %s skipped: shape %s or the basic shape material was not found"), *Name.ToString(), *MeshPath);
		return nullptr;
	}

	UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(Owner, Name);
	Component->SetStaticMesh(Mesh);
	Component->SetupAttachment(Parent);
	PlaceBasicShape(Component, Center, Size);
	Component->RegisterComponent();

	// У фигур свой клетчатый материал; цвет даёт только параметр Color базового материала фигур.
	UMaterialInstanceDynamic* Paint = Component->CreateAndSetMaterialInstanceDynamicFromMaterial(0, BaseMaterial);
	Paint->SetScalarParameterValue(TEXT("Glow"), Owner->GetGameInstance()->GetSubsystem<UGameData>()->GetLook().IndicatorGlow);
	SetBasicShapeColor(Component, Color);
	return Component;
}

void PlaceBasicShape(UStaticMeshComponent* Shape, const FVector& Center, const FVector& Size)
{
	Shape->SetRelativeLocation(Center);
	Shape->SetRelativeScale3D(Size / BasicShapeSizeCm);
}

void SetBasicShapeColor(UPrimitiveComponent* Shape, const FLinearColor& Color)
{
	if (UMaterialInstanceDynamic* Paint = Shape ? Cast<UMaterialInstanceDynamic>(Shape->GetMaterial(0)) : nullptr)
	{
		Paint->SetVectorParameterValue(TEXT("Color"), Color);
	}
}

// Накладывает на деталь набор карт, если деталь названа в surfaces.json.
// Не нашлась карта цвета или материал — деталь остаётся однотонной, а в логе появляется предупреждение.
void ApplySurface(UPrimitiveComponent* Shape, const TCHAR* PartName, const FSurfaceList& Table)
{
	const FSurfaceData* Surface = Table.Surfaces.FindByPredicate([PartName](const FSurfaceData& Item) { return Item.Part == PartName; });
	if (!Shape || !Surface)
	{
		return;
	}

	// Набор есть всегда: это проверено при загрузке данных.
	const FSkinData* Skin = Table.Skins.FindByPredicate([Surface](const FSkinData& Item) { return Item.Id == Surface->Skin; });
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, SurfaceMaterialPath);
	UTexture* Color = LoadObject<UTexture>(nullptr, *Skin->BaseColor);
	if (!Material || !Color)
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Surface %s stays plain: material %s or texture %s was not found"), PartName, SurfaceMaterialPath, *Skin->BaseColor);
		return;
	}

	UMaterialInstanceDynamic* Paint = Shape->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Material);
	Paint->SetTextureParameterValue(TEXT("Texture"), Color);
	Paint->SetVectorParameterValue(TEXT("Tint"), Surface->Tint);
	Paint->SetScalarParameterValue(TEXT("TileCm"), Skin->TileCm);
	Paint->SetScalarParameterValue(TEXT("Aspect"), Color->GetSurfaceWidth() / Color->GetSurfaceHeight());
	Paint->SetScalarParameterValue(TEXT("Wet"), Skin->Wet);

	// Карты скана: нормали и маски. Не заданы или не нашлись — поверхность плоская и матовая, только с цветом.
	UTexture* Normal = Skin->Normal.IsEmpty() ? nullptr : LoadObject<UTexture>(nullptr, *Skin->Normal);
	UTexture* Masks = Skin->Masks.IsEmpty() ? nullptr : LoadObject<UTexture>(nullptr, *Skin->Masks);
	if (Normal && Masks)
	{
		Paint->SetTextureParameterValue(TEXT("Normal"), Normal);
		Paint->SetTextureParameterValue(TEXT("Masks"), Masks);
		Paint->SetScalarParameterValue(TEXT("Maps"), 1);
		Paint->SetScalarParameterValue(TEXT("Metal"), Skin->Metal);
	}
	else if (!Skin->Normal.IsEmpty() || !Skin->Masks.IsEmpty())
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Surface %s stays flat: normal %s or masks %s was not found"), PartName, *Skin->Normal, *Skin->Masks);
	}

	// Царапины поверх краски: одна картинка на все детали, у неё свой размер повтора.
	UTexture* Scratches = Surface->Scratches > 0 ? LoadObject<UTexture>(nullptr, *Table.ScratchMask) : nullptr;
	if (Scratches)
	{
		Paint->SetTextureParameterValue(TEXT("Scratches"), Scratches);
		Paint->SetScalarParameterValue(TEXT("ScratchScale"), Skin->TileCm / Table.ScratchTileCm);
		Paint->SetScalarParameterValue(TEXT("ScratchAmount"), Surface->Scratches);
	}
}
