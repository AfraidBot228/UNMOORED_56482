#include "Bridge/Desk.h"

#include "Bridge/BridgeShapes.h"
#include "Data/GameData.h"
#include "Engine/CollisionProfile.h"
#include "Algo/Reverse.h"
#include "Instruments/InstrumentParts.h"
#include "ProceduralMeshComponent.h"

// Столы опущены на 16 см (25.11.2026): из середины рубки над ними видны окна. Приборы стоят на панели и опустились с ней.
const FVector DeskPanelEdge(75.5, 0, 75.3);
const float DeskPanelTilt = 36.f;
const double DeskPanelLength = 50;
const double DeskFrontX = 78;
const double DeskWellDepth = 10;

namespace
{
	// Профиль стола сбоку (X — от игрока к стене, Z — вверх), контуры обходят деталь против часовой стрелки.
	// Наклонная поверхность — на толщину рабочей панели ниже её лица: панель лежит на ней накладкой.
	const double PanelPlateCm = 1;
	const double BackX = 128;            // задняя стенка
	const double PedestalTopZ = 70;      // докуда тумба, выше — наклонный блок
	const double PlinthX = 84;           // цоколь утоплен под тумбу
	const double PlinthZ = 8;
	const double CheekCm = 2.5;          // толщина боковины
	const double SlopeOverrun = 3;       // наклонная поверхность заходит под верхнюю кромку на столько

	// Кромки — скруглённые бруски вдоль стола: середина, половины размеров, радиус скругления.
	struct FRoundBar
	{
		FVector2D Center;
		FVector2D Half;
		double Radius;
	};
	const FRoundBar Lip{ FVector2D(74.0, 71.6), FVector2D(2.6, 3.4), 1.8 };     // у игрока, под нижним краем панели
	const FRoundBar Ledge{ FVector2D(68.5, 72.4), FVector2D(8.5, 2.2), 1.5 };   // деревянная столешница «Эфира»
	const FRoundBar TopCap{ FVector2D(120.2, 105.0), FVector2D(3.2, 1.6), 1.4 }; // вдоль верхнего края
	const int32 RoundSteps = 4;

	// Место щитка под столешницей (шкаф щитка ставит ABridgeRoom): по бокам от него швы тумбы.
	const double HatchHalfWidth = 22;
	const double HatchSeamGap = 3;
	const double SeamZ = 66;              // горизонтальный шов под кромкой

	// Ниша под шкаф щитка (34 × 50 см, середина — на высоте 38, ABridgeRoom): в этом месте тумба пустая на глубину шкафа,
	// иначе нутро шкафа и детали починки (Instruments/RepairPanel) оказались бы внутри тела стола. Стол опущен на 16 см,
	// а шкаф — только на 8: ниже он лёг бы на цоколь.
	const double RecessHalfWidth = 16.5;
	const double RecessLowZ = 12;
	const double RecessHighZ = 64;
	const double RecessDepth = 13;

	// Крепёж: винты по краям рабочей панели, болты на боковинах.
	const double ScrewRadius = 0.6;
	const double ScrewStepCm = 40;
	const double ScrewInset = 1.6;
	const FVector2D CheekBolts[] = { FVector2D(86, 16), FVector2D(86, 56), FVector2D(121, 96) };
	const double BoltRadius = 1.0;

	// Жёлто-чёрная разметка на кромке «Находок»: полосы под 45°.
	const double StripeStep = 8;
	const double StripeWidth = 4;
	const FVector2D StripeZ(70.2, 73.0);

	const FLinearColor TrimBrass(0.16f, 0.11f, 0.04f);    // кромки без скана в surfaces.json — старая тёмная латунь («Курс»)
	const FLinearColor Plinth(0.015f, 0.015f, 0.015f);
	const FLinearColor Seam(0.008f, 0.008f, 0.008f);
	const FLinearColor HazardYellow(0.62f, 0.45f, 0.04f);  // ярче 0,7 краска засветилась бы (M_Shape)
	const FLinearColor HazardBlack(0.012f, 0.012f, 0.012f);

	// Плоский контур, протянутый по оси W от From до To. U, V — оси плоскости контура. Грани плоские.
	// Возвращает углы призмы — из них же выпуклая коллизия.
	TArray<FVector> AddPrism(FPartMesh& Mesh, TArray<FVector2D> Outline, const FVector& U, const FVector& V, const FVector& W, double From, double To)
	{
		// Обход против часовой стрелки: тогда наружу — справа от хода.
		double Area = 0;
		for (int32 Index = 0; Index < Outline.Num(); ++Index)
		{
			Area += FVector2D::CrossProduct(Outline[Index], Outline[(Index + 1) % Outline.Num()]);
		}
		if (Area < 0)
		{
			Algo::Reverse(Outline);
		}
		const auto Point = [&](const FVector2D& P, double T) { return U * P.X + V * P.Y + W * T; };
		const auto Push = [&Mesh](const TArray<FVector>& Corners, const FVector& Normal)
		{
			const int32 First = Mesh.Vertices.Num();
			for (const FVector& Corner : Corners)
			{
				Mesh.Vertices.Add(Corner);
				Mesh.Normals.Add(Normal);
			}
			for (int32 Index = 1; Index + 1 < Corners.Num(); ++Index)
			{
				// Треугольник лицевой, если со стороны нормали вершины идут по часовой стрелке (как в FPartMesh).
				const FVector Cross = FVector::CrossProduct(Corners[Index] - Corners[0], Corners[Index + 1] - Corners[0]);
				const bool bFlip = FVector::DotProduct(Cross, Normal) > 0;
				Mesh.Triangles.Append({ First, First + (bFlip ? Index + 1 : Index), First + (bFlip ? Index : Index + 1) });
			}
		};

		TArray<FVector> Near;
		TArray<FVector> Far;
		for (int32 Index = 0; Index < Outline.Num(); ++Index)
		{
			const FVector2D& A = Outline[Index];
			const FVector2D& B = Outline[(Index + 1) % Outline.Num()];
			const FVector2D Out = FVector2D(B.Y - A.Y, A.X - B.X).GetSafeNormal();
			Push({ Point(A, From), Point(B, From), Point(B, To), Point(A, To) }, U * Out.X + V * Out.Y);
			Near.Add(Point(A, From));
			Far.Add(Point(A, To));
		}
		Push(Near, -W);
		Push(Far, W);
		Near.Append(Far);
		return Near;
	}

	TArray<FVector2D> RoundRect(const FRoundBar& Bar)
	{
		TArray<FVector2D> Outline;
		const FVector2D Corners[4] = { FVector2D(1, -1), FVector2D(1, 1), FVector2D(-1, 1), FVector2D(-1, -1) };
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			const FVector2D Middle = Bar.Center + (Bar.Half - FVector2D(Bar.Radius)) * Corners[Corner];
			const double Start = -HALF_PI + HALF_PI * Corner;
			for (int32 Step = 0; Step <= RoundSteps; ++Step)
			{
				const double Angle = Start + HALF_PI * Step / RoundSteps;
				Outline.Add(Middle + Bar.Radius * FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)));
			}
		}
		return Outline;
	}

	// Деталь стола: сетка с материалом M_Shape цвета Color; есть строка Part в surfaces.json — скан поверх.
	// Hulls — выпуклые части для коллизии; без них щелчок и камера проходят сквозь деталь.
	UProceduralMeshComponent* AddDeskPart(AActor* Owner, USceneComponent* Parent, const FPartMesh& Mesh, const FString& Part,
		const FLinearColor& Color, float Roughness, const FSurfaceList& Surfaces, const TArray<TArray<FVector>>& Hulls = {})
	{
		UProceduralMeshComponent* Component = AddPartMesh(Owner, Parent, FVector::ZeroVector, Mesh, FFinish{ Color, Roughness });
		Component->SetCastShadow(true);
		ApplySurface(Component, *Part, Surfaces);
		if (Hulls.Num() > 0)
		{
			Component->bUseComplexAsSimpleCollision = false;
			for (const TArray<FVector>& Hull : Hulls)
			{
				Component->AddCollisionConvexMesh(Hull);
			}
			Component->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			Component->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		}
		return Component;
	}
}

void AddDesk(AActor* Owner, USceneComponent* StationRoot, USceneComponent* PanelRoot, const FDeskStyle& Style, const FSurfaceList& Surfaces)
{
	const FString Name = Style.Name;
	const FVector2D Shift(Style.ShiftX, 0);
	const auto Shifted = [&Shift](TArray<FVector2D> Outline) { for (FVector2D& Point : Outline) { Point += Shift; } return Outline; };
	const FVector AlongX = FVector::ForwardVector;
	const FVector Up = FVector::UpVector;
	const FVector AlongY = FVector::RightVector;
	const double BodyFrom = Style.FromY + (Style.bFromCheek ? CheekCm : 0);
	const double BodyTo = Style.ToY - (Style.bToCheek ? CheekCm : 0);

	// Наклонная поверхность под панелью: нижний край панели, опущенный на толщину накладки.
	const FVector2D Along(FMath::Cos(FMath::DegreesToRadians(DeskPanelTilt)), FMath::Sin(FMath::DegreesToRadians(DeskPanelTilt)));
	const FVector2D Normal(-Along.Y, Along.X);
	const FVector2D SlopeLow = FVector2D(DeskPanelEdge.X, DeskPanelEdge.Z) - Normal * PanelPlateCm;
	const FVector2D SlopeHigh = SlopeLow + Along * (DeskPanelLength + SlopeOverrun);

	// Тело: тумба и наклонный блок над ней. Ловит щелчок и держит камеру.
	FPartMesh Body;
	TArray<TArray<FVector>> Hulls;
	// Тумба — вокруг ниши щитка: слева и справа от неё во всю высоту, под ней и над ней, за ней — от задней стенки ниши.
	const TArray<FVector2D> Pedestal = Shifted({ { DeskFrontX, PlinthZ }, { BackX, PlinthZ }, { BackX, PedestalTopZ }, { DeskFrontX, PedestalTopZ } });
	const double RecessFrom = Style.HatchY - RecessHalfWidth;
	const double RecessTo = Style.HatchY + RecessHalfWidth;
	Hulls.Add(AddPrism(Body, Pedestal, AlongX, Up, AlongY, BodyFrom, RecessFrom));
	Hulls.Add(AddPrism(Body, Pedestal, AlongX, Up, AlongY, RecessTo, BodyTo));
	Hulls.Add(AddPrism(Body, Shifted({ { DeskFrontX, PlinthZ }, { BackX, PlinthZ }, { BackX, RecessLowZ }, { DeskFrontX, RecessLowZ } }), AlongX, Up, AlongY, RecessFrom, RecessTo));
	Hulls.Add(AddPrism(Body, Shifted({ { DeskFrontX, RecessHighZ }, { BackX, RecessHighZ }, { BackX, PedestalTopZ }, { DeskFrontX, PedestalTopZ } }), AlongX, Up, AlongY, RecessFrom, RecessTo));
	Hulls.Add(AddPrism(Body, Shifted({ { DeskFrontX + RecessDepth, RecessLowZ }, { BackX, RecessLowZ }, { BackX, RecessHighZ }, { DeskFrontX + RecessDepth, RecessHighZ } }), AlongX, Up, AlongY, RecessFrom, RecessTo));
	// Под вырезом панели (Style.Well) наклонный блок опущен на глубину выреза — по всей длине панели, так он остаётся
	// выпуклым: над опущенной частью вне выреза лежит панель, и пустоты под ней не видно.
	const TArray<FVector2D> Slope = Shifted({ { SlopeLow.X, PedestalTopZ }, { BackX, PedestalTopZ }, { BackX, SlopeHigh.Y }, SlopeHigh, SlopeLow });
	if (Style.Well.bIsValid)
	{
		const FVector2D LowHigh = SlopeHigh - Normal * DeskWellDepth;
		const FVector2D LowLow = SlopeLow - Normal * DeskWellDepth;
		const double PedestalX = LowLow.X + (PedestalTopZ - LowLow.Y) / Along.Y * Along.X;  // где опущенный склон встречает тумбу
		Hulls.Add(AddPrism(Body, Slope, AlongX, Up, AlongY, BodyFrom, Style.PanelY + Style.Well.Min.Y));
		Hulls.Add(AddPrism(Body, Shifted({ { PedestalX, PedestalTopZ }, { BackX, PedestalTopZ }, { BackX, LowHigh.Y }, LowHigh }), AlongX, Up, AlongY, Style.PanelY + Style.Well.Min.Y, Style.PanelY + Style.Well.Max.Y));
		Hulls.Add(AddPrism(Body, Slope, AlongX, Up, AlongY, Style.PanelY + Style.Well.Max.Y, BodyTo));
	}
	else
	{
		Hulls.Add(AddPrism(Body, Slope, AlongX, Up, AlongY, BodyFrom, BodyTo));
	}
	// Боковины по контуру стола, чуть шире его: от пола до верхней кромки.
	const TArray<FVector2D> Cheek = Shifted({ { DeskFrontX - 1, 0 }, { BackX + 1, 0 }, { BackX + 1, TopCap.Center.Y + TopCap.Half.Y + 0.6 },
		{ TopCap.Center.X - TopCap.Half.X, TopCap.Center.Y + TopCap.Half.Y + 0.6 }, { Lip.Center.X - Lip.Half.X - 0.4, Lip.Center.Y + Lip.Half.Y + 0.5 } });
	if (Style.bFromCheek)
	{
		Hulls.Add(AddPrism(Body, Cheek, AlongX, Up, AlongY, Style.FromY, BodyFrom));
	}
	if (Style.bToCheek)
	{
		Hulls.Add(AddPrism(Body, Cheek, AlongX, Up, AlongY, BodyTo, Style.ToY));
	}
	AddDeskPart(Owner, StationRoot, Body, Name, Style.Enamel, 0.6f, Surfaces, Hulls);

	// Цоколь утоплен и тёмный: тумба будто стоит над полом.
	FPartMesh Base;
	AddPrism(Base, Shifted({ { PlinthX, 0 }, { BackX, 0 }, { BackX, PlinthZ }, { PlinthX, PlinthZ } }), AlongX, Up, AlongY, BodyFrom, BodyTo);
	AddDeskPart(Owner, StationRoot, Base, Name + TEXT("Plinth"), Plinth, 0.8f, Surfaces);

	// Кромки: у игрока (у «Эфира» — широкая деревянная столешница) и вдоль верхнего края.
	FPartMesh Trim;
	AddPrism(Trim, Shifted(RoundRect(Style.Trim == EDeskTrim::Ledge ? Ledge : Lip)), AlongX, Up, AlongY, Style.FromY, Style.ToY);
	AddPrism(Trim, Shifted(RoundRect(TopCap)), AlongX, Up, AlongY, Style.FromY, Style.ToY);
	AddDeskPart(Owner, StationRoot, Trim, Name + TEXT("Trim"), TrimBrass, 0.4f, Surfaces);

	// Швы тумбы: под кромкой и по бокам щитка.
	FPartMesh Seams;
	const double FrontX = DeskFrontX + Style.ShiftX - 0.1;
	AddPrism(Seams, { { FrontX, SeamZ - 0.2 }, { FrontX + 0.2, SeamZ - 0.2 }, { FrontX + 0.2, SeamZ + 0.2 }, { FrontX, SeamZ + 0.2 } }, AlongX, Up, AlongY, BodyFrom, BodyTo);
	for (const double Side : { -1.0, 1.0 })
	{
		const double SeamY = Style.HatchY + Side * (HatchHalfWidth + HatchSeamGap);
		AddPrism(Seams, { { FrontX, PlinthZ + 2 }, { FrontX + 0.2, PlinthZ + 2 }, { FrontX + 0.2, SeamZ }, { FrontX, SeamZ } }, AlongX, Up, AlongY, SeamY - 0.2, SeamY + 0.2);
	}
	AddDeskPart(Owner, StationRoot, Seams, Name + TEXT("Seam"), Seam, 0.9f, Surfaces);

	// Жёлто-чёрная разметка по кромке у игрока: жёлтая лента и чёрные косые полосы поверх неё.
	if (Style.Trim == EDeskTrim::Hazard)
	{
		const double FaceX = Lip.Center.X - Lip.Half.X + Style.ShiftX;
		FPartMesh Yellow;
		AddPrism(Yellow, { { Style.FromY, StripeZ.X }, { Style.ToY, StripeZ.X }, { Style.ToY, StripeZ.Y }, { Style.FromY, StripeZ.Y } }, AlongY, Up, AlongX, FaceX - 0.15, FaceX);
		AddDeskPart(Owner, StationRoot, Yellow, Name + TEXT("Hazard"), HazardYellow, 0.6f, Surfaces);
		FPartMesh Black;
		const double Slant = StripeZ.Y - StripeZ.X;
		for (double Y = Style.FromY; Y + StripeWidth + Slant <= Style.ToY; Y += StripeStep)
		{
			AddPrism(Black, { { Y, StripeZ.X }, { Y + StripeWidth, StripeZ.X }, { Y + StripeWidth + Slant, StripeZ.Y }, { Y + Slant, StripeZ.Y } }, AlongY, Up, AlongX, FaceX - 0.25, FaceX - 0.1);
		}
		AddDeskPart(Owner, StationRoot, Black, Name + TEXT("Stripes"), HazardBlack, 0.6f, Surfaces);
	}

	// Болты на наружных сторонах боковин.
	FPartMesh Bolts;
	for (int32 End = 0; End < 2; ++End)
	{
		if (!(End == 0 ? Style.bFromCheek : Style.bToCheek))
		{
			continue;
		}
		const double Y = End == 0 ? Style.FromY : Style.ToY;
		const FRotator Out(0, 0, End == 0 ? 90 : -90);  // ось болта — наружу от боковины
		for (const FVector2D& Bolt : CheekBolts)
		{
			Bolts.Add(PartShapes::Disc(BoltRadius, 0.5, 0.2, 0, 6), FTransform(Out, FVector(Bolt.X + Style.ShiftX, Y, Bolt.Y)));
		}
	}
	if (Bolts.Vertices.Num() > 0)
	{
		AddPartMesh(Owner, StationRoot, FVector::ZeroVector, Bolts, Finishes::Chrome);
	}

	// Рабочая панель — накладка со скруглёнными углами на наклонной поверхности, по краям винты. С вырезом — четыре
	// листа вокруг него: по бокам во всю высоту, между ними снизу и сверху; швы между листами видны, как на настоящем пульте.
	const double PanelWidth = Style.PanelTo - Style.PanelFrom;
	FPartMesh Plate;
	const auto AddSheet = [&Plate](double FromX, double ToX, double FromY, double ToY, double Corner)
	{
		Plate.Add(PartShapes::Plate(FVector2D(ToX - FromX, ToY - FromY), PanelPlateCm, Corner, FMath::Min(Corner, 0.4)),
			FTransform(FVector((FromX + ToX) / 2, (FromY + ToY) / 2, -PanelPlateCm)));
	};
	if (Style.Well.bIsValid)
	{
		const FBox2D& Well = Style.Well;
		AddSheet(0, DeskPanelLength, Style.PanelFrom, Well.Min.Y, 1.2);
		AddSheet(0, DeskPanelLength, Well.Max.Y, Style.PanelTo, 1.2);
		AddSheet(0, Well.Min.X, Well.Min.Y, Well.Max.Y, 0.2);
		AddSheet(Well.Max.X, DeskPanelLength, Well.Min.Y, Well.Max.Y, 0.2);
	}
	else
	{
		AddSheet(0, DeskPanelLength, Style.PanelFrom, Style.PanelTo, 1.2);
	}
	AddDeskPart(Owner, PanelRoot, Plate, Name + TEXT("Panel"), Style.Enamel * 0.8f, 0.6f, Surfaces);
	FPartMesh Screws;
	const int32 Gaps = FMath::Max(1, FMath::RoundToInt32((PanelWidth - 2 * ScrewInset) / ScrewStepCm));
	for (int32 Index = 0; Index <= Gaps; ++Index)
	{
		const double Y = Style.PanelFrom + ScrewInset + (PanelWidth - 2 * ScrewInset) * Index / Gaps;
		for (const double X : { ScrewInset, DeskPanelLength - ScrewInset })
		{
			Screws.Add(PartShapes::Disc(ScrewRadius, 0.25, 0.1, 0.1, 16), FTransform(FVector(X, Y, 0)));
		}
	}
	AddPartMesh(Owner, PanelRoot, FVector::ZeroVector, Screws, Finishes::Chrome);
}
