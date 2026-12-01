#include "Instruments/InventoryItems.h"

#include "Data/GameData.h"
#include "Instruments/InstrumentParts.h"
#include "ProceduralMeshComponent.h"

namespace
{
	// Отделка вещей: ярче 0,7 цвет засветился бы (M_Shape), поэтому бумага и фарфор — приглушённые.
	const FFinish Felt{ FLinearColor(0.15f, 0.14f, 0.12f), 0.95f };
	const FFinish Twine{ FLinearColor(0.22f, 0.15f, 0.07f), 0.9f };
	const FFinish ToolboxPaint{ FLinearColor(0.20f, 0.045f, 0.03f), 0.5f };
	const FFinish Wool{ FLinearColor(0.26f, 0.06f, 0.04f), 0.95f };
	const FFinish WoolLight{ FLinearColor(0.45f, 0.38f, 0.28f), 0.95f };
	const FFinish Paper{ FLinearColor(0.52f, 0.47f, 0.37f), 0.85f };
	const FFinish PaperOld{ FLinearColor(0.42f, 0.36f, 0.26f), 0.85f };
	const FFinish Ink{ FLinearColor(0.16f, 0.14f, 0.12f), 0.8f };  // выцветшая печать чека
	const FFinish CoffeeStain{ FLinearColor(0.20f, 0.12f, 0.06f), 0.8f };
	const FFinish PhotoSky{ FLinearColor(0.36f, 0.31f, 0.22f), 0.6f };
	const FFinish PhotoSea{ FLinearColor(0.15f, 0.13f, 0.10f), 0.6f };
	const FFinish PhotoDark{ FLinearColor(0.05f, 0.045f, 0.035f), 0.6f };
	const FFinish LighthouseRed{ FLinearColor(0.40f, 0.05f, 0.04f), 0.5f };

	const FRotator AlongY(0, 0, 90);   // крен 90 кладёт ось Z детали вдоль плюс Y
	const FRotator AlongX(-90, 0, 0);  // тангаж -90 — вдоль плюс X

	// Деталь вещи. Rotation — поворот формы относительно ячейки.
	void Part(AActor* Owner, USceneComponent* Cell, const FPartShape& Shape, const FVector& At, const FFinish& Finish, const FRotator& Rotation = FRotator::ZeroRotator)
	{
		FPartMesh Mesh;
		Mesh.Add(Shape, FTransform(Rotation));
		AddPartMesh(Owner, Cell, At, Mesh, Finish);
	}

	// Войлок: свёрнутый в рулон кусок, перевязанный бечёвкой.
	void AddFelt(AActor* Owner, USceneComponent* Cell)
	{
		const double Length = 13;
		const double Radius = 2.8;
		Part(Owner, Cell, PartShapes::Disc(Radius, Length, 0.6), FVector(0, -Length / 2, Radius), Felt, AlongY);
		for (const double Y : { -3.5, 3.5 })
		{
			Part(Owner, Cell, PartShapes::Ring(Radius - 0.05, Radius + 0.18, 0.5, 0.1), FVector(0, Y - 0.25, Radius), Twine, AlongY);
		}
		// Край рулона — отогнутый язык войлока сверху.
		Part(Owner, Cell, PartShapes::Plate(FVector2D(3, Length - 0.6), 0.5, 0.4, 0.2), FVector(-2.6, 0, 0.1), Felt, FRotator(8, 0, 0));
	}

	// Ящик инструментов: крашеная жесть, крышка со швом, ручка и две защёлки.
	void AddToolkit(AActor* Owner, USceneComponent* Cell)
	{
		const FVector Size(9, 14, 6);
		Part(Owner, Cell, PartShapes::Plate(FVector2D(Size), Size.Z, 0.6, 0.3), FVector::ZeroVector, ToolboxPaint);
		Part(Owner, Cell, PartShapes::Plate(FVector2D(Size.X + 0.15, Size.Y + 0.15), 0.25, 0.65, 0.05), FVector(0, 0, Size.Z - 1.6), Finishes::Black);
		FPartMesh Metal;
		for (const double Y : { -4.5, 4.5 })
		{
			Metal.Add(PartShapes::Plate(FVector2D(0.5, 1.4), 1.0, 0.15, 0.05), FTransform(FVector(0, Y, Size.Z)));                       // стойки ручки
			Metal.Add(PartShapes::Plate(FVector2D(1.6, 0.8), 0.3, 0.1, 0.05), FTransform(FRotator(90, 0, 0), FVector(-Size.X / 2, Y, Size.Z - 2)));  // защёлки на переднем боку
		}
		Metal.Add(PartShapes::Disc(0.35, 10, 0.1, 0, 12), FTransform(AlongY, FVector(0, -5, Size.Z + 1.1)));                          // перекладина ручки
		AddPartMesh(Owner, Cell, FVector::ZeroVector, Metal, Finishes::Chrome);
	}

	// Маслёнка: широкое донце, конус корпуса, длинный тонкий носик и рычажок насоса.
	void AddOilcan(AActor* Owner, USceneComponent* Cell)
	{
		FPartShape Can;
		Can.Sides = 28;
		Can.Profile = { { 3.6, 0 }, { 3.7, 0.4 }, { 3.5, 1.0 }, { 2.2, 3.6 }, { 1.1, 5.2 }, { 0.9, 5.8 }, { 0.32, 6.2 }, { 0.25, 12.5 }, { 0.12, 13 }, { 0, 13 } };
		Part(Owner, Cell, Can, FVector::ZeroVector, Finishes::Brass);
		Part(Owner, Cell, PartShapes::Plate(FVector2D(0.6, 3.2), 0.4, 0.15, 0.05), FVector(0, 2.2, 4.6), Finishes::Chrome, FRotator(0, 0, -35));
	}

	// Карманные часы: латунный корпус, светлый циферблат, стрелки, заводная головка и ушко.
	void AddPocketWatch(AActor* Owner, USceneComponent* Cell)
	{
		const double Radius = 2.4;
		Part(Owner, Cell, PartShapes::Disc(Radius, 1.0, 0.25, 0.25, 40), FVector::ZeroVector, Finishes::Brass);
		Part(Owner, Cell, PartShapes::Disc(Radius - 0.35, 0.05, 0), FVector(0, 0, 1.2), Finishes::Ivory);
		Part(Owner, Cell, PartShapes::Plate(FVector2D(1.6, 0.14), 0.04, 0.05, 0), FVector(0.6, 0, 1.26), Finishes::Black, FRotator(0, 25, 0));
		Part(Owner, Cell, PartShapes::Plate(FVector2D(1.1, 0.16), 0.04, 0.05, 0), FVector(-0.3, 0.35, 1.3), Finishes::Black, FRotator(0, 110, 0));
		Part(Owner, Cell, PartShapes::Disc(0.35, 0.7, 0.1, 0, 12), FVector(Radius - 0.1, 0, 0.5), Finishes::Brass, AlongX);
		Part(Owner, Cell, PartShapes::Ring(0.5, 0.8, 0.25, 0.08), FVector(Radius + 1.3, 0, 0.35), Finishes::Brass);
	}

	// Запасная батарея: эбонитовый корпус, бумажная наклейка, две клеммы — красная и чёрная.
	void AddBattery(AActor* Owner, USceneComponent* Cell)
	{
		const FVector Size(8, 11, 6.5);
		Part(Owner, Cell, PartShapes::Plate(FVector2D(Size), Size.Z, 0.5, 0.25), FVector::ZeroVector, Finishes::Bakelite);
		Part(Owner, Cell, PartShapes::Plate(FVector2D(5, 8), 0.05, 0.3, 0), FVector(0, 0, Size.Z), PaperOld);
		Part(Owner, Cell, PartShapes::Disc(0.7, 1.1, 0.2, 0.1, 16), FVector(2, -4, Size.Z), LighthouseRed);
		Part(Owner, Cell, PartShapes::Disc(0.7, 1.1, 0.2, 0.1, 16), FVector(2, 4, Size.Z), Finishes::Black);
	}

	// Тёплый шарф: сложен вдвое, справа — мягкий сгиб, у левого конца — две светлые полосы и бахрома.
	void AddScarf(AActor* Owner, USceneComponent* Cell)
	{
		const double Layer = 0.7;
		FPartMesh Wool2;
		Wool2.Add(PartShapes::Plate(FVector2D(9, 13), Layer, 2.5, 0.35), FTransform(FVector(0, -0.5, 0)));
		Wool2.Add(PartShapes::Plate(FVector2D(8.6, 12.4), Layer, 2.5, 0.35), FTransform(FRotator(0, -3, 0), FVector(0.2, -0.8, Layer)));
		Wool2.Add(PartShapes::Disc(Layer, 8.8, 0.2, 0, 16), FTransform(AlongX, FVector(-4.4, 5.6, Layer)));  // сгиб
		AddPartMesh(Owner, Cell, FVector::ZeroVector, Wool2, Wool);
		FPartMesh Stripes;
		for (const double Y : { -5.2, -3.9 })
		{
			Stripes.Add(PartShapes::Plate(FVector2D(8.4, 0.5), 0.05, 0.1, 0), FTransform(FVector(0.2, Y, 2 * Layer)));
		}
		AddPartMesh(Owner, Cell, FVector::ZeroVector, Stripes, WoolLight);
		FPartMesh Fringe;
		for (int32 Thread = 0; Thread < 9; ++Thread)
		{
			Fringe.Add(PartShapes::Plate(FVector2D(0.3, 1.8), 0.2, 0.1, 0.05), FTransform(FRotator(0, (Thread % 3 - 1) * 8.0, 0), FVector(-3.8 + Thread * 0.95, -7.6, 0.05)));
		}
		AddPartMesh(Owner, Cell, FVector::ZeroVector, Fringe, Wool);
	}

	// Фото у моста: выцветший снимок с белым полем — небо, вода, арка моста и две фигуры. Лежит чуть наискось.
	void AddPhoto(AActor* Owner, USceneComponent* Cell)
	{
		USceneComponent* Photo = NewObject<USceneComponent>(Owner);
		Photo->SetupAttachment(Cell);
		Photo->SetRelativeRotation(FRotator(0, 8, 0));
		Photo->RegisterComponent();
		Part(Owner, Photo, PartShapes::Plate(FVector2D(9.5, 13), 0.12, 0.2, 0), FVector::ZeroVector, Paper);
		Part(Owner, Photo, PartShapes::Plate(FVector2D(3.8, 11.4), 0.03, 0, 0), FVector(1.9, 0, 0.12), PhotoSky);
		Part(Owner, Photo, PartShapes::Plate(FVector2D(3.6, 11.4), 0.03, 0, 0), FVector(-1.8, 0, 0.12), PhotoSea);
		FPartMesh Bridge;
		Bridge.Add(PartShapes::Plate(FVector2D(0.4, 11.4), 0.02, 0, 0), FTransform(FVector(1.3, 0, 0)));  // настил моста
		// Две арки под настилом: короткие отрезки по полуокружности, каждый повёрнут вдоль дуги.
		const double ArchRadius = 2.6;
		for (const double Middle : { -2.8, 2.8 })
		{
			for (int32 Step = 1; Step < 8; ++Step)
			{
				const double Angle = PI * Step / 8;
				const FVector At(1.3 - ArchRadius * FMath::Sin(Angle), Middle + ArchRadius * FMath::Cos(Angle), 0);
				const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(-FMath::Sin(Angle), -FMath::Cos(Angle)));
				Bridge.Add(PartShapes::Plate(FVector2D(1.1, 0.3), 0.02, 0, 0), FTransform(FRotator(0, Yaw, 0), At));
			}
		}
		for (const double Y : { -0.6, 0.4 })
		{
			Bridge.Add(PartShapes::Plate(FVector2D(1.3, 0.45), 0.03, 0.2, 0), FTransform(FVector(2.15, Y, 0)));  // две фигуры на мосту
		}
		AddPartMesh(Owner, Photo, FVector(0, 0, 0.15), Bridge, PhotoDark);
	}

	// Ключ от квартиры на кольце с брелоком-маяком. Кольцо продето в головку ключа, маяк висит на нём за ушко
	// на вершине колпака (задача 44: прежде маяк лежал в стороне от кольца).
	void AddKey(AActor* Owner, USceneComponent* Cell)
	{
		FPartMesh Key;
		Key.Add(PartShapes::Ring(0.55, 1.2, 0.3, 0.08), FTransform(FVector(0, 1.5, 0)));               // головка
		Key.Add(PartShapes::Plate(FVector2D(0.6, 5.2), 0.28, 0.1, 0.05), FTransform(FVector(0, -1.8, 0)));  // стержень
		for (const double Y : { -3.4, -4.4 })
		{
			Key.Add(PartShapes::Plate(FVector2D(1.1, 0.5), 0.28, 0.08, 0.04), FTransform(FVector(-0.6, Y, 0)));  // бородка
		}
		AddPartMesh(Owner, Cell, FVector(2, -1.5, 0), Key, Finishes::Brass);
		// Кольцо идёт через отверстие головки (её середина — (2, 0)): в толще головки оно скрыто, в отверстии видно.
		const double RingRadius = 1.25;
		Part(Owner, Cell, PartShapes::Ring(RingRadius - 0.1, RingRadius + 0.1, 0.18, 0.05), FVector(2, RingRadius, 0.06), Finishes::Chrome);
		// Ушко — малое кольцо стоймя: низом надето на дальний край кольца, в верх продета вершина колпака маяка.
		const FVector Eye(2, 2 * RingRadius, 0.475);
		Part(Owner, Cell, PartShapes::Ring(0.27, 0.38, 0.1, 0.02), Eye - FVector(0.05, 0, 0), Finishes::Chrome, AlongX);
		// Брелок-маяк: белая башня с красным поясом, фонарь и колпак; лежит на боку вершиной к ушку.
		FPartShape Tower;
		Tower.Sides = 20;
		Tower.Profile = { { 0.75, 0 }, { 0.5, 3.0 }, { 0.65, 3.1 }, { 0.65, 3.3 }, { 0.4, 3.3 }, { 0.4, 3.9 }, { 0.5, 3.9 }, { 0, 4.5 } };
		const FRotator TowardRing(0, 0, -90);  // крен -90 кладёт ось Z детали вдоль минус Y
		const double BaseY = Eye.Y + 0.24 + 4.5;
		Part(Owner, Cell, Tower, FVector(2, BaseY, 0.75), Finishes::Ivory, TowardRing);
		Part(Owner, Cell, PartShapes::Ring(0.6, 0.72, 0.8, 0.05), FVector(2, BaseY - 1.1, 0.75), LighthouseRed, TowardRing);
	}

	// Чек из кафе: узкая бумажная лента, строки печати, след от чашки.
	void AddReceipt(AActor* Owner, USceneComponent* Cell)
	{
		Part(Owner, Cell, PartShapes::Plate(FVector2D(13, 5), 0.06, 0.1, 0), FVector::ZeroVector, Paper, FRotator(0, -6, 0));
		FPartMesh Lines;
		double LineX = 5;
		for (const double Width : { 2.4, 3.6, 3.2, 1.8, 3.8, 2.6 })
		{
			Lines.Add(PartShapes::Plate(FVector2D(0.14, Width), 0.02, 0, 0), FTransform(FVector(LineX, -2 + Width / 2, 0)));
			LineX -= 1.4;
		}
		AddPartMesh(Owner, Cell, FVector(0, 0, 0.06), Lines, Ink);
		Part(Owner, Cell, PartShapes::Ring(1.6, 1.85, 0.02, 0), FVector(-3.5, 0.8, 0.07), CoffeeStain);
	}

	// Связка писем без марок: четыре конверта стопкой, крест-накрест бечёвка и узел.
	void AddLetters(AActor* Owner, USceneComponent* Cell)
	{
		const FVector2D Envelope(8, 12.5);
		for (int32 Letter = 0; Letter < 4; ++Letter)
		{
			Part(Owner, Cell, PartShapes::Plate(Envelope, 0.38, 0.2, 0.05), FVector(Letter % 2 * 0.3, (Letter % 3) * 0.25, Letter * 0.4), Letter % 2 ? Paper : PaperOld, FRotator(0, Letter * 2.5 - 3, 0));
		}
		const double Top = 4 * 0.4;
		Part(Owner, Cell, PartShapes::Plate(FVector2D(Envelope.X + 0.4, 0.35), 0.15, 0.1, 0), FVector(0, 0.5, Top), Twine);
		Part(Owner, Cell, PartShapes::Plate(FVector2D(0.35, Envelope.Y + 0.4), 0.15, 0.1, 0), FVector(0.3, 0, Top), Twine);
		Part(Owner, Cell, PartShapes::Ball(0.45), FVector(0.3, 0.5, Top), Twine);
	}
}

bool AddInventoryItem(AActor* Owner, USceneComponent* Cell, const FString& Key)
{
	const TPair<FString, void (*)(AActor*, USceneComponent*)> Items[] =
	{
		{ FindIds::Felt,        AddFelt },
		{ FindIds::Toolkit,     AddToolkit },
		{ FindIds::Oilcan,      AddOilcan },
		{ FindIds::PocketWatch, AddPocketWatch },
		{ FindIds::Battery,     AddBattery },
		{ FindIds::Scarf,       AddScarf },
		{ TEXT("photo"),        AddPhoto },    // вещи из прошлого — по Id точки в watches.json
		{ TEXT("key"),          AddKey },
		{ TEXT("cafe"),         AddReceipt },
		{ TEXT("letters"),      AddLetters },
	};
	for (const TPair<FString, void (*)(AActor*, USceneComponent*)>& Item : Items)
	{
		if (Item.Key == Key)
		{
			Item.Value(Owner, Cell);
			return true;
		}
	}
	return false;
}
