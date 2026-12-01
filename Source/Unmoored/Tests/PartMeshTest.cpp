#include "Instruments/InstrumentParts.h"
#include "Instruments/RepairPanel.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// Детали из кода (FPartMesh) замкнуты и смотрят наружу (задача 36): у вещи в руках и у деталей судна в главном меню
// видно и дно, а материал односторонний — без дна деталь со спины прозрачна. Проверка без мира: у замкнутой
// поверхности векторы площадей граней в сумме — ноль (недостающее дно дало бы вектор его площади), а объём,
// посчитанный по граням, — объём детали со знаком «грани наружу» (лицевая — по часовой стрелке со стороны нормали).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPartMeshTest, "Unmoored.Look.Closed", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

namespace
{
	// Сумма векторов площадей граней и объём под ними (знак — как у лицевой стороны движка).
	void Measure(const FPartMesh& Mesh, FVector& Flux, double& Volume)
	{
		Flux = FVector::ZeroVector;
		Volume = 0;
		for (int32 Index = 0; Index + 2 < Mesh.Triangles.Num(); Index += 3)
		{
			const FVector& A = Mesh.Vertices[Mesh.Triangles[Index]];
			const FVector& B = Mesh.Vertices[Mesh.Triangles[Index + 1]];
			const FVector& C = Mesh.Vertices[Mesh.Triangles[Index + 2]];
			// Лицевая грань: со стороны нормали вершины по часовой стрелке, векторное произведение — внутрь детали.
			const FVector Inward = FVector::CrossProduct(B - A, C - A) / 2;
			Flux -= Inward;
			Volume -= FVector::DotProduct(A, FVector::CrossProduct(B, C)) / 6;
		}
	}
}

bool FPartMeshTest::RunTest(const FString& Parameters)
{
	struct FCase
	{
		const TCHAR* Name;
		FPartShape Shape;
		double Volume;  // объём детали примерно, см³
	};
	FPartShape Can;
	Can.Sides = 28;
	Can.Profile = { { 3.6, 0 }, { 3.7, 0.4 }, { 3.5, 1.0 }, { 2.2, 3.6 }, { 1.1, 5.2 }, { 0.9, 5.8 }, { 0.32, 6.2 }, { 0.25, 12.5 }, { 0.12, 13 }, { 0, 13 } };
	FPartShape Torus;
	Torus.Sides = 20;
	for (int32 Step = 0; Step <= 10; ++Step)
	{
		const double Angle = -HALF_PI + TWO_PI * Step / 10;
		Torus.Profile.Add({ 20 + 5 * FMath::Cos(Angle), 5 * FMath::Sin(Angle) });
	}
	const FCase Cases[] = {
		{ TEXT("disc"), PartShapes::Disc(2, 1, 0, 0, 64), PI * 4 },
		{ TEXT("faceted disc"), PartShapes::Disc(1, 1, 0.1, 0, 6), 1.5 * FMath::Sqrt(3.0) },
		{ TEXT("ring"), PartShapes::Ring(1, 2, 1, 0), PI * 3 },
		{ TEXT("plate"), PartShapes::Plate(FVector2D(9, 14), 6, 0.6, 0.3), 9 * 14 * 6 },
		{ TEXT("sheet"), PartShapes::Plate(FVector2D(3.8, 11.4), 0.03, 0, 0), 3.8 * 11.4 * 0.03 },
		{ TEXT("frame"), PartShapes::Frame(FVector2D(10, 4), 1, 2), (12 * 6 - 10 * 4) * 2 },
		{ TEXT("ball"), PartShapes::Ball(1), 4.0 / 3 * PI },
		{ TEXT("oilcan"), Can, 0 },
		{ TEXT("tyre"), Torus, 2 * PI * PI * 20 * 25 },
	};
	for (const FCase& Case : Cases)
	{
		FPartMesh Mesh;
		Mesh.Add(Case.Shape, FTransform(FRotator(30, 40, 50), FVector(7, -3, 2)));
		FVector Flux;
		double Volume = 0;
		Measure(Mesh, Flux, Volume);
		TestTrue(FString::Printf(TEXT("A %s is closed: no face is missing"), Case.Name), Flux.Size() < 1e-3 * FMath::Max(1.0, FMath::Abs(Volume)));
		TestTrue(FString::Printf(TEXT("A %s faces outward"), Case.Name), Volume > 0);
		if (Case.Volume > 0)
		{
			TestTrue(FString::Printf(TEXT("A %s has its own volume (%.2f, about %.2f)"), Case.Name, Volume, Case.Volume), FMath::Abs(Volume - Case.Volume) < 0.15 * Case.Volume);
		}
	}
	return true;
}

// Предохранитель щитка (задача 44): не однотонный брусок, а патрон — фарфор, два латунных колпачка по концам шире фарфора,
// маркировка спереди; у сгоревшего свои детали — копоть посередине и порванная вставка: концы торчат наружу, между ними
// разрыв. Все предохранители щитков — в гнезде, сгоревший, запасной в зажиме, заменённый — ARepairFuse из этих сеток.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFuseLookTest, "Unmoored.Look.Fuse", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FFuseLookTest::RunTest(const FString& Parameters)
{
	const double Length = 6;
	const double Middle = Length / 2;
	const FFuseMeshes Fuse = MakeFuseMeshes(Length);
	const TPair<const TCHAR*, const FPartMesh*> Parts[] = {
		{ TEXT("porcelain"), &Fuse.Body }, { TEXT("caps"), &Fuse.Caps }, { TEXT("marking"), &Fuse.Print }, { TEXT("soot"), &Fuse.Soot }, { TEXT("element"), &Fuse.Element } };
	for (const TPair<const TCHAR*, const FPartMesh*>& Part : Parts)
	{
		FVector Flux;
		double Volume = 0;
		Measure(*Part.Value, Flux, Volume);
		TestTrue(FString::Printf(TEXT("The fuse has its %s, closed and facing outward"), Part.Key), Part.Value->Vertices.Num() > 0 && Volume > 0 && Flux.Size() < 1e-3 * FMath::Max(1.0, Volume));
	}
	const auto Radius = [](const FVector& Point) { return FVector2D(Point.X, Point.Y).Size(); };

	double BodyRadius = 0;
	double BodyLow = Length;
	double BodyHigh = 0;
	for (const FVector& Point : Fuse.Body.Vertices)
	{
		BodyRadius = FMath::Max(BodyRadius, Radius(Point));
		BodyLow = FMath::Min(BodyLow, Point.Z);
		BodyHigh = FMath::Max(BodyHigh, Point.Z);
	}
	double CapRadius = 0;
	bool bCapLow = false;
	bool bCapHigh = false;
	bool bCapMiddle = false;
	for (const FVector& Point : Fuse.Caps.Vertices)
	{
		CapRadius = FMath::Max(CapRadius, Radius(Point));
		bCapLow |= Point.Z < 0.05;
		bCapHigh |= Point.Z > Length - 0.05;
		bCapMiddle |= Point.Z > 1.1 && Point.Z < Length - 1.1;
	}
	TestTrue(TEXT("Two metal caps close both ends, none in the middle"), bCapLow && bCapHigh && !bCapMiddle);
	TestTrue(FString::Printf(TEXT("The caps (%.2f cm) stand proud of the porcelain (%.2f cm)"), CapRadius, BodyRadius), CapRadius > BodyRadius + 0.1);
	TestTrue(TEXT("The porcelain runs from cap to cap"), BodyLow < 1.0 && BodyHigh > Length - 1.0);
	TestTrue(TEXT("The marking is printed on the face toward the player"), Fuse.Print.Vertices.ContainsByPredicate([&](const FVector& Point) { return Point.X < -BodyRadius && FMath::Abs(Point.Z - Middle) < 1.5; }));

	TestTrue(TEXT("The soot lies around the middle, off the caps"), !Fuse.Soot.Vertices.ContainsByPredicate([&](const FVector& Point) { return FMath::Abs(Point.Z - Middle) > 0.2 * Length; }));
	const bool bBelow = Fuse.Element.Vertices.ContainsByPredicate([&](const FVector& Point) { return Point.Z < Middle; });
	const bool bAbove = Fuse.Element.Vertices.ContainsByPredicate([&](const FVector& Point) { return Point.Z > Middle; });
	const bool bJoined = Fuse.Element.Vertices.ContainsByPredicate([&](const FVector& Point) { return FMath::Abs(Point.Z - Middle) < 0.04; });
	TestTrue(TEXT("The blown element is torn: its ends on both sides, a gap between them"), bBelow && bAbove && !bJoined);
	TestTrue(TEXT("The torn ends stick out of the burn"), Fuse.Element.Vertices.ContainsByPredicate([&](const FVector& Point) { return Radius(Point) > BodyRadius + 0.15; }));
	return true;
}

#endif
