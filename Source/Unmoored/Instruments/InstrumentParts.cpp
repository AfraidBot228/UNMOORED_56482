#include "Instruments/InstrumentParts.h"

#include "Bridge/BridgeShapes.h"
#include "Components/StaticMeshComponent.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace Finishes
{
	const FFinish Bakelite{ FLinearColor(0.024f, 0.016f, 0.011f), 0.25f };
	const FFinish Brass{ FLinearColor(0.36f, 0.25f, 0.085f), 0.3f };
	const FFinish Chrome{ FLinearColor(0.30f, 0.30f, 0.29f), 0.2f };
	const FFinish Paint{ FLinearColor(0.035f, 0.042f, 0.040f), 0.55f };
	const FFinish Black{ FLinearColor(0.008f, 0.008f, 0.008f), 0.7f };
	const FFinish Ivory{ FLinearColor(0.60f, 0.52f, 0.36f), 0.4f };
}

namespace
{
	const int32 CornerSteps = 4;     // отрезков на скругление одного угла накладки
	const int32 FlatSidesUpTo = 12;  // круглая деталь с таким числом граней или меньше — гранёная: у грани одна нормаль

	// Свой материал фигур (его создаёт Tools/create_materials.py); не нашёлся — материал фигур движка, лампы не светятся.
	const TCHAR* ShapeMaterialPath = TEXT("/Game/Surfaces/M_Shape.M_Shape");
	const TCHAR* EngineShapeMaterialPath = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");

	const double PadTop = 0.5;  // верх подложек Pad*: на нём стоят детали

	// Кнопка. Прежние детали: гнездо высотой 0,6 см с серединой на 0,8 и цилиндр кнопки высотой 1,2 с серединой на 1,6.
	const double SocketZ = 0.8;
	const double SocketHeight = 0.6;
	const double HitZ = 1.6;
	const double HitHeight = 1.2;
	const double FlangeHeight = 0.35;  // накладка под ободком
	const double BezelHeight = 0.7;
	const double CapBottom = 1.0;      // колпачок — от дна ободка до верха прежнего цилиндра
	const double CapTop = 2.2;
	const double CapDome = 0.12;       // верх колпачка чуть выпуклый
	const double ButtonTravel = 0.4;   // на столько колпачок уходит в ободок при нажатии

	// Тумблер: накладка, гайка и втулка, рычажок. Шарнир — на верху втулки.
	const double TogglePlateHeight = 0.3;
	const double NutRadius = 1.0;
	const double NutHeight = 0.45;
	const double BushingRadius = 0.6;
	const double BushingHeight = 0.6;
	const double BatLength = 2.4;
	const double TipRadius = 0.55;
	const FVector GuardSize(3.4, 0.35, 2.6);  // боковины скобы: вдоль хода рычажка, толщина, высота
	const double GuardY = 1.45;               // середина боковины от оси рычажка

	const double BarFrameWidth = 0.55;
	const double BarFrameHeight = 0.55;


	// Точка контура в плане: у круглой детали — на окружности радиуса Offset, у прямоугольной — на скруглённом
	// прямоугольнике вокруг сердцевины (радиус угла — Offset). Outward — направление наружу в этой точке.
	FVector2D LoopPoint(const FPartShape& Shape, double Offset, int32 Index, FVector2D& Outward)
	{
		if (Shape.Core.IsZero())
		{
			const double Angle = TWO_PI * Index / Shape.Sides;
			Outward = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle));
			return Outward * Offset;
		}
		// Углы против часовой стрелки от правого верхнего; знаки углов по X и Y.
		static const FVector2D CornerSigns[4] = { { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } };
		const int32 Corner = Index / (CornerSteps + 1);
		const double Angle = HALF_PI * (Corner + double(Index % (CornerSteps + 1)) / CornerSteps);
		Outward = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle));
		return CornerSigns[Corner] * Shape.Core + Outward * Offset;
	}

	int32 LoopCount(const FPartShape& Shape)
	{
		return Shape.Core.IsZero() ? Shape.Sides : 4 * (CornerSteps + 1);
	}
}

FPartShape PartShapes::Disc(double Radius, double Height, double Chamfer, double Dome, int32 Sides)
{
	FPartShape Shape;
	Shape.Sides = Sides;
	Shape.Profile = { { 0, 0 }, { Radius, 0 }, { Radius, Height - Chamfer }, { Radius - Chamfer, Height } };
	if (Dome > 0)
	{
		Shape.Profile.Add({ (Radius - Chamfer) * 0.55, Height + Dome * 0.75 });
	}
	Shape.Profile.Add({ 0, Height + Dome });
	return Shape;
}

FPartShape PartShapes::Ring(double Inner, double Outer, double Height, double Chamfer)
{
	FPartShape Shape;
	Shape.Profile = { { Outer, 0 }, { Outer, Height - Chamfer }, { Outer - Chamfer, Height }, { Inner + 0.08, Height }, { Inner, Height - 0.08 }, { Inner, 0 } };
	return Shape;
}

FPartShape PartShapes::Plate(const FVector2D& Size, double Height, double Corner, double Chamfer)
{
	FPartShape Shape;
	Shape.Core = Size / 2 - FVector2D(Corner);
	Shape.Profile = { { Corner, 0 }, { Corner, Height - Chamfer }, { Corner - Chamfer, Height }, { 0, Height } };
	return Shape;
}

FPartShape PartShapes::Frame(const FVector2D& Inner, double Width, double Height)
{
	FPartShape Shape;
	Shape.Core = Inner / 2;
	const double Chamfer = FMath::Min(0.2, Width / 3);
	Shape.Profile = { { Width, 0 }, { Width, Height - Chamfer }, { Width - Chamfer, Height }, { Chamfer, Height }, { 0, Height - Chamfer }, { 0, 0 } };
	return Shape;
}

FPartShape PartShapes::Ball(double Radius)
{
	const int32 Steps = 8;
	FPartShape Shape;
	Shape.Sides = 20;
	for (int32 Step = 0; Step <= Steps; ++Step)
	{
		const double Angle = PI * Step / Steps;
		Shape.Profile.Add({ Radius * FMath::Sin(Angle), Radius * (1 - FMath::Cos(Angle)) });
	}
	return Shape;
}

void FPartMesh::Add(const FPartShape& Shape, const FTransform& Where)
{
	const int32 Count = LoopCount(Shape);
	const bool bRound = Shape.Core.IsZero();
	const bool bFaceted = bRound && Shape.Sides <= FlatSidesUpTo;
	const auto Place = [&Where](const FVector2D& Point, double Height) { return Where.TransformPosition(FVector(Point, Height)); };
	const auto Turn = [&Where](const FVector& Normal) { return Where.TransformVectorNoScale(Normal.GetSafeNormal()); };

	// Поверхность, которую заметает отрезок контура от From до To, обходя ось детали.
	const auto Sweep = [&](const FPartPoint& From, const FPartPoint& To)
	{
		// Нормаль отрезка в плоскости «отступ — высота»: контур обходит деталь так, что наружу — справа от хода.
		const FVector2D Out = FVector2D(To.Height - From.Height, From.Offset - To.Offset).GetSafeNormal();
		const bool bKnurl = From.bKnurl && bRound && Shape.KnurlDepth > 0;

		for (int32 Index = 0; Index < Count; ++Index)
		{
			const int32 Next = (Index + 1) % Count;
			if (bKnurl)
			{
				// Рифление: грань — ребро из двух плоскостей, к краям грани контур утоплен на глубину рифления.
				const double Angles[3] = { TWO_PI * Index / Count, TWO_PI * (Index + 0.5) / Count, TWO_PI * (Index + 1) / Count };
				const double Depths[3] = { Shape.KnurlDepth, 0, Shape.KnurlDepth };
				for (int32 Half = 0; Half < 2; ++Half)
				{
					FVector Corners[4];
					for (int32 Edge = 0; Edge < 2; ++Edge)
					{
						const double Angle = Angles[Half + Edge];
						const FVector2D Direction(FMath::Cos(Angle), FMath::Sin(Angle));
						Corners[Edge] = FVector(Direction * (From.Offset - Depths[Half + Edge]), From.Height);
						Corners[3 - Edge] = FVector(Direction * (To.Offset - Depths[Half + Edge]), To.Height);
					}
					FVector Normal = FVector::CrossProduct(Corners[1] - Corners[0], Corners[3] - Corners[0]).GetSafeNormal();
					const FVector Middle(FMath::Cos(Angles[1]), FMath::Sin(Angles[1]), 0);
					Normal *= FVector::DotProduct(Normal, Middle) < 0 ? -1 : 1;
					const FVector N = Turn(Normal);
					AddQuad({ Where.TransformPosition(Corners[0]), Where.TransformPosition(Corners[1]), Where.TransformPosition(Corners[2]), Where.TransformPosition(Corners[3]) }, { N, N, N, N });
				}
				continue;
			}

			FVector2D Out0;
			FVector2D Out1;
			const FVector2D Bottom0 = LoopPoint(Shape, From.Offset, Index, Out0);
			const FVector2D Bottom1 = LoopPoint(Shape, From.Offset, Next, Out1);
			const FVector2D Top0 = LoopPoint(Shape, To.Offset, Index, Out0);
			const FVector2D Top1 = LoopPoint(Shape, To.Offset, Next, Out1);
			if (bFaceted)
			{
				Out0 = Out1 = (Out0 + Out1).GetSafeNormal();
			}
			const FVector N0 = Turn(FVector(Out0 * Out.X, Out.Y));
			const FVector N1 = Turn(FVector(Out1 * Out.X, Out.Y));
			AddQuad({ Place(Bottom0, From.Height), Place(Bottom1, From.Height), Place(Top1, To.Height), Place(Top0, To.Height) }, { N0, N1, N1, N0 });
		}
	};

	// Крышка сердцевины прямоугольной детали на высоте Height, лицом по Facing.
	const auto Lid = [&](double Height, const FVector& Facing)
	{
		const FVector Normal = Turn(Facing);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FVector2D Outward;
			const FVector A = Place(FVector2D::ZeroVector, Height);
			const FVector B = Place(LoopPoint(Shape, 0, Index, Outward), Height);
			const FVector C = Place(LoopPoint(Shape, 0, (Index + 1) % Count, Outward), Height);
			const int32 First = Vertices.Num();
			Vertices.Append({ A, B, C });
			Normals.Append({ Normal, Normal, Normal });
			AddTriangle(First, First + 1, First + 2);
		}
	};

	for (int32 Segment = 0; Segment + 1 < Shape.Profile.Num(); ++Segment)
	{
		Sweep(Shape.Profile[Segment], Shape.Profile[Segment + 1]);
	}

	// Плоский верх прямоугольной детали доходит до сердцевины: её закрывает крышка.
	const int32 Last = Shape.Profile.Num() - 1;
	const FPartPoint Start{ Shape.Profile[0].Offset, Shape.Profile[0].Height };
	const FPartPoint End{ Shape.Profile[Last].Offset, Shape.Profile[Last].Height };
	const bool bTopLid = !bRound && Last > 0 && End.Offset == 0 && Shape.Profile[Last - 1].Height == End.Height;
	if (bTopLid)
	{
		Lid(End.Height, FVector::UpVector);
	}

	// Дно. На пульте его не видно, но вещь в руках вертят, а детали судна в главном меню видны и снизу; материал
	// односторонний, и без дна деталь сзади прозрачна (задача 36). Сплошная деталь (контур дошёл до оси или до крышки)
	// закрыта от оси до начала контура; кольцо и рамка — от конца контура к его началу.
	if (bRound ? End.Offset == 0 : bTopLid)
	{
		if (Start.Offset > 0)
		{
			Sweep({ 0, Start.Height }, Start);
		}
		if (!bRound)
		{
			Lid(Start.Height, FVector::DownVector);
		}
	}
	else if (Last > 0 && !FVector2D(End.Offset - Start.Offset, End.Height - Start.Height).IsNearlyZero(KINDA_SMALL_NUMBER))
	{
		Sweep(End, Start);
	}
}

void FPartMesh::AddQuad(const FVector (&Corners)[4], const FVector (&CornerNormals)[4])
{
	const int32 First = Vertices.Num();
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Vertices.Add(Corners[Index]);
		Normals.Add(CornerNormals[Index]);
	}
	AddTriangle(First, First + 1, First + 2);
	AddTriangle(First, First + 2, First + 3);
}

// Треугольник лицевой, если со стороны нормали его вершины идут по часовой стрелке (оси движка левые), — как у рам окон.
void FPartMesh::AddTriangle(int32 A, int32 B, int32 C)
{
	const FVector Cross = FVector::CrossProduct(Vertices[B] - Vertices[A], Vertices[C] - Vertices[A]);
	const bool bFlip = FVector::DotProduct(Cross, Normals[A] + Normals[B] + Normals[C]) > 0;
	Triangles.Append({ A, bFlip ? C : B, bFlip ? B : C });
}

UProceduralMeshComponent* AddPartMesh(AActor* Owner, USceneComponent* Parent, const FVector& Location, const FPartMesh& Mesh, const FFinish& Finish)
{
	UProceduralMeshComponent* Part = NewObject<UProceduralMeshComponent>(Owner);
	Part->SetupAttachment(Parent);
	Part->SetRelativeLocation(Location);
	// Приборы мелкие: тени от них не видно, а считать её пришлось бы каждый кадр. Щелчок ловят невидимые фигуры.
	Part->SetCastShadow(false);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->RegisterComponent();
	Part->CreateMeshSection(0, Mesh.Vertices, Mesh.Triangles, Mesh.Normals, {}, {}, {}, false);

	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, ShapeMaterialPath);
	if (!Material)
	{
		Material = LoadObject<UMaterialInterface>(nullptr, EngineShapeMaterialPath);
	}
	if (Material)
	{
		UMaterialInstanceDynamic* Paint = Part->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Material);
		Paint->SetScalarParameterValue(TEXT("Glow"), Owner->GetGameInstance()->GetSubsystem<UGameData>()->GetLook().IndicatorGlow);
		Paint->SetScalarParameterValue(TEXT("Roughness"), Finish.Roughness);
		SetBasicShapeColor(Part, Finish.Color);
	}
	return Part;
}

UProceduralMeshComponent* AddPart(AActor* Owner, USceneComponent* Parent, const FVector& Location, const FPartShape& Shape, const FFinish& Finish)
{
	FPartMesh Mesh;
	Mesh.Add(Shape);
	return AddPartMesh(Owner, Parent, Location, Mesh, Finish);
}

UStaticMeshComponent* AddHitBox(AActor* Owner, USceneComponent* Parent, const TCHAR* Shape, const FVector& Center, const FVector& Size)
{
	UStaticMeshComponent* Hit = AddBasicShape(Owner, Parent, NAME_None, Shape, Center, Size, FLinearColor::Black);
	if (Hit)
	{
		Hit->SetVisibility(false);
		Hit->SetCastShadow(false);
	}
	return Hit;
}

void AttachToPress(USceneComponent* Part, UStaticMeshComponent* PressPart)
{
	Part->AttachToComponent(PressPart, FAttachmentTransformRules::KeepWorldTransform);
	Part->SetUsingAbsoluteScale(true);
	Part->SetRelativeScale3D(FVector::OneVector);
}

FPushButton AddPushButton(AActor* Owner, USceneComponent* Parent, const FVector2D& Center, const FVector2D& SocketSize, double Diameter)
{
	FPushButton Button;
	AddHitBox(Owner, Parent, TEXT("Cube"), FVector(Center, SocketZ), FVector(SocketSize, SocketHeight));
	Button.Hit = AddHitBox(Owner, Parent, TEXT("Cylinder"), FVector(Center, HitZ), FVector(Diameter, Diameter, HitHeight));

	// Накладка, на ней хромированный ободок; ободок не шире накладки.
	const double Radius = Diameter / 2;
	const double Outer = FMath::Min(Radius + 0.35 + 0.12 * Radius, FMath::Min(SocketSize.X, SocketSize.Y) / 2 - 0.1);
	AddPart(Owner, Parent, FVector(Center, PadTop), PartShapes::Plate(SocketSize, FlangeHeight, 0.6, 0.15), Finishes::Paint);
	AddPart(Owner, Parent, FVector(Center, PadTop + FlangeHeight), PartShapes::Ring(Radius + 0.1, Outer, BezelHeight, 0.25), Finishes::Chrome);

	// Колпачок висит на невидимом цилиндре (AttachToPress): его начало выше середины цилиндра на два хода кнопки.
	const double Origin = HitZ + 2 * ButtonTravel;
	FPartMesh Cap;
	Cap.Add(PartShapes::Disc(Radius, CapTop - CapBottom, 0.3, CapDome), FTransform(FVector(0, 0, CapBottom - Origin)));
	Button.Cap = AddPartMesh(Owner, Parent, FVector(Center, Origin), Cap, Finishes::Paint);
	if (Button.Hit)
	{
		AttachToPress(Button.Cap, Button.Hit);
	}
	return Button;
}

UProceduralMeshComponent* AddLamp(AActor* Owner, USceneComponent* Parent, const FVector2D& Center, double Radius, double Lift)
{
	AddPart(Owner, Parent, FVector(Center, PadTop + Lift), PartShapes::Ring(Radius * 0.8, Radius * 1.15, 0.75, 0.2), Finishes::Chrome);
	// Линза гранёная и чуть выпуклая: грани по-разному ловят свет ламп кабины.
	return AddPart(Owner, Parent, FVector(Center, PadTop + Lift + 0.1), PartShapes::Disc(Radius * 0.8, 0.95, 0.3, 0.25, 12), Finishes::Black);
}

FToggle AddToggle(AActor* Owner, USceneComponent* Parent, const FVector2D& Center, const FVector2D& PlateSize, bool bGuard)
{
	// Накладка с винтами сверху и снизу.
	AddPart(Owner, Parent, FVector(Center, PadTop), PartShapes::Plate(PlateSize, TogglePlateHeight, 0.7, 0.15), Finishes::Paint);
	FPartMesh Metal;
	for (const double Side : { -1.0, 1.0 })
	{
		Metal.Add(PartShapes::Disc(0.42, 0.18, 0.1, 0.12, 16), FTransform(FVector(Side * (PlateSize.X / 2 - 0.85), 0, TogglePlateHeight)));
	}
	// Шестигранная гайка и резьбовая втулка, из которой выходит рычажок.
	Metal.Add(PartShapes::Disc(NutRadius, NutHeight, 0.12, 0, 6), FTransform(FVector(0, 0, TogglePlateHeight)));
	Metal.Add(PartShapes::Disc(BushingRadius, BushingHeight, 0.1, 0, 20), FTransform(FVector(0, 0, TogglePlateHeight + NutHeight)));
	if (bGuard)
	{
		// Защитная скоба: две боковины вдоль хода рычажка, рычажок между ними.
		for (const double Side : { -1.0, 1.0 })
		{
			Metal.Add(PartShapes::Plate(FVector2D(GuardSize.X, GuardSize.Y), GuardSize.Z, 0.17, 0.12), FTransform(FVector(0, Side * GuardY, TogglePlateHeight)));
		}
	}
	AddPartMesh(Owner, Parent, FVector(Center, PadTop), Metal, Finishes::Chrome);

	FToggle Toggle;
	Toggle.Hinge = NewObject<USceneComponent>(Owner);
	Toggle.Hinge->SetupAttachment(Parent);
	Toggle.Hinge->SetRelativeLocation(FVector(Center, PadTop + TogglePlateHeight + NutHeight + BushingHeight));
	Toggle.Hinge->RegisterComponent();

	// Рычажок — конус от шарнира, на конце цветной шарик.
	FPartShape Bat;
	Bat.Sides = 16;
	Bat.Profile = { { 0.34, -0.3 }, { 0.2, BatLength }, { 0, BatLength } };
	AddPart(Owner, Toggle.Hinge, FVector::ZeroVector, Bat, Finishes::Chrome);
	Toggle.Tip = AddPart(Owner, Toggle.Hinge, FVector(0, 0, BatLength - TipRadius), PartShapes::Ball(TipRadius), Finishes::Paint);
	return Toggle;
}

void SetToggleAngle(const FToggle& Toggle, double Degrees)
{
	// Положительный тангаж поворачивает ось Z к минус X, поэтому знак обратный.
	Toggle.Hinge->SetRelativeRotation(FRotator(-Degrees, 0, 0));
}

void AddBarFrame(AActor* Owner, USceneComponent* Parent, const FVector2D& Center, const FVector2D& Inner)
{
	AddPart(Owner, Parent, FVector(Center, PadTop), PartShapes::Frame(Inner, BarFrameWidth, BarFrameHeight), Finishes::Brass);
}
