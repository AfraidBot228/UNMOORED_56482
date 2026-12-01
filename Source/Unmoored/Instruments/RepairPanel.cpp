#include "Instruments/RepairPanel.h"

#include "Bridge/ApproachSpot.h"
#include "Bridge/BridgePawn.h"
#include "Bridge/BridgeRoom.h"
#include "Bridge/BridgeShapes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Instruments/InstrumentParts.h"
#include "Misc/App.h"
#include "ProceduralMeshComponent.h"

namespace
{
	// Оси щитка: X — вверх, Y — вправо, Z — к игроку, ноль — середина дверцы шкафа (34 × 50 см, её перёд — на Z = 4).
	// Внутри шкафа — монтажная плита; над ней — автоматы модели шкафа, на ней посередине колодка предохранителей и зажим
	// запасного, ниже жгут проводов и клеммник, внизу рубильник и лампа.
	const FVector DoorHitCenter(0, 0, 2);
	const FVector DoorHitSize(50, 34, 4);
	const float DoorSwingSpeed = 5;           // дверца открывается и закрывается почти целиком за полсекунды
	// Монтажная плита стоит почти у дверцы: нутро модели шкафа (автоматы, кабели, английские таблички) остаётся за ней.
	// Всё, что на плите, не выше Z = 4 — лицо закрытой дверцы.
	const double PlateZ = 0.8;
	const FVector2D PlateSize(46, 30);
	const FFinish PlateFinish{ FLinearColor(0.055f, 0.06f, 0.055f), 0.6f };

	// Лампа на дверце, справа сверху: мигает красным, пока прибор сломан. Лампа у рубильника: красная — сломан, зелёная — цел.
	const FVector DoorLampAt(21, 13, 4);
	const FVector PowerLampAt(-18, 10, PlateZ);
	const double LampRadius = 1.2;
	const float BlinkSeconds = 0.9f;
	const FLinearColor LampRed(0.95f, 0.08f, 0.05f);
	const FLinearColor LampGreen(0.10f, 0.95f, 0.20f);
	const FLinearColor LampDark(0.03f, 0.02f, 0.02f);

	// Искра: яркая вспышка, которая гаснет и сжимается. Свет — только цвет M_Shape, без источника света.
	const float SparkSeconds = 0.3f;
	const double SparkCm = 3.5;
	const FLinearColor SparkColor(1.0f, 0.85f, 0.45f);
	const float ReturnDelaySeconds = 0.9f;   // починил: камера возвращается, когда лампа уже зелёная

	// Предохранители: колодка посередине (выше неё — автоматы модели шкафа, их плита не закрывает), гнёзда слева направо,
	// справа от колодки — зажим с запасным. Патрон стоит вдоль X (MakeFuseMeshes).
	const double FuseX = 6;
	const double FuseY[URepairSystem::PartCount] = { -11, -5.5, 0 };
	const double SpareY = 10;
	const double FuseLength = 6;
	const double FuseZ = PlateZ + 1.4;        // ось патрона над плитой
	const double CapRadius = 0.87;            // латунный колпачок: его держат пружинные зажимы колодки
	const double TubeRadius = 0.72;           // фарфор уже колпачков: колпачки видны отдельными гильзами
	// Ярче 0,7 цвет M_Shape засветился бы: глазурь фарфора — приглушённая.
	const FFinish Porcelain{ FLinearColor(0.58f, 0.56f, 0.50f), 0.3f };
	const FFinish FusePrint{ FLinearColor(0.32f, 0.035f, 0.025f), 0.5f };
	const FFinish FuseSoot{ FLinearColor(0.012f, 0.011f, 0.01f), 0.95f };
	const FFinish FuseTin{ FLinearColor(0.42f, 0.41f, 0.38f), 0.3f };     // плавкая вставка — лужёная медь
	const FLinearColor SmokedPorcelain(0.30f, 0.27f, 0.23f);              // сгоревший: фарфор в дыму
	const FLinearColor TarnishedBrass(0.13f, 0.085f, 0.04f);              // и колпачки потемнели

	// Провода: из сальника слева, к клеммнику справа. Номер провода — его цвет; клеммы того же цвета стоят вперемешку.
	const double WireZ = PlateZ + 0.7;
	const int32 WireSegments = 8;
	const double WireCm = 0.7;
	const FLinearColor WireColors[URepairSystem::PartCount] = { FLinearColor(0.42f, 0.04f, 0.03f), FLinearColor(0.50f, 0.38f, 0.04f), FLinearColor(0.04f, 0.10f, 0.40f) };
	const double HarnessY = -14;
	const double WireStartX[URepairSystem::PartCount] = { -3, -5.5, -8 };
	const double TerminalY = 9;
	const double TerminalX[URepairSystem::PartCount] = { -6, -9.5, -2.5 };  // красная посередине, жёлтая ниже, синяя выше
	const FVector2D HangEnd(-13, -9);         // где висит конец оборванного провода
	const double WireSag = 2;                // провод провисает между концами
	const double SnapCm = 2.5;               // отпустил конец ближе — он у этой клеммы
	const FVector2D DragMin(-22, -15);       // конец тянется только внутри шкафа
	const FVector2D DragMax(22, 15);

	// Рубильник с боковой рукояткой: внизу посередине, между двумя щеками на оси — рычаг с красной рукоятью.
	// Опущен — рукоять наклонена вниз, поднят — вверх. Конец рукояти не выходит за закрытую дверцу.
	const FVector LeverAt(-18, 0, PlateZ);
	const double HubZ = 1.4;                 // ось над плитой
	const double ArmLength = 1.6;
	const double GripLength = 1.3;
	const double LeverTiltDegrees = 60;      // вверх — включён, вниз — выключен
	const FFinish RedGrip{ FLinearColor(0.32f, 0.03f, 0.02f), 0.35f };
	const float LeverSpeed = 10;              // ручка догоняет положение быстро, но не скачком
}

ARepairHatch::ARepairHatch()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ARepairHatch::BeginPlay()
{
	Super::BeginPlay();
	Repair = GetWorld()->GetSubsystem<URepairSystem>();
	Spot = Room->GetHatchSpot(Station);
	Door = Room->GetHatchDoor(Station);  // кабина создана раньше щитка, её BeginPlay уже прошёл

	// Щелчок по закрытой дверце подводит камеру (этот актор — в Actors точки подхода).
	DoorHit = AddHitBox(this, RootComponent, TEXT("Cube"), DoorHitCenter, DoorHitSize);

	// Монтажная плита внутри шкафа и лампа у рубильника.
	Inside = NewObject<USceneComponent>(this);
	Inside->SetupAttachment(RootComponent);
	Inside->SetRelativeLocation(FVector(0, 0, PlateZ));
	Inside->RegisterComponent();
	AddPart(this, Inside, FVector(0, 0, -0.6), PartShapes::Plate(PlateSize, 0.6, 1, 0.2), PlateFinish);
	PowerLamp = AddLamp(this, Inside, FVector2D(PowerLampAt), LampRadius);

	// Лампа на дверце поворачивается вместе с ней. Дверца сейчас закрыта: её место — в осях щитка.
	USceneComponent* OnDoor = NewObject<USceneComponent>(this);
	OnDoor->SetupAttachment(Door ? Door.Get() : RootComponent.Get());
	OnDoor->RegisterComponent();
	OnDoor->SetWorldLocationAndRotation(RootComponent->GetComponentTransform().TransformPosition(FVector(0, 0, DoorLampAt.Z)), RootComponent->GetComponentQuat());
	DoorLamp = AddLamp(this, OnDoor, FVector2D(DoorLampAt), LampRadius);

	SparkFlash = AddShape(TEXT("Sphere"), FVector::ZeroVector, FVector(SparkCm), SparkColor);
	SparkFlash->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SparkFlash->SetVisibility(false);
}

void ARepairHatch::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Движение и вспышки — по настоящему времени: ключ -Speed их не ускоряет, остановка времени для кадров не замораживает.
	const double Now = GetWorld()->GetRealTimeSeconds();
	const double Delta = FApp::GetDeltaTime();
	ABridgePawn* View = Cast<ABridgePawn>(GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr);
	const bool bNear = View && Spot && View->GetApproach() == Spot;

	// Камера у щитка — дверца открыта: щелчки проходят мимо коробки к деталям внутри.
	if (bNear)
	{
		Repair->OpenDoor(Consumer);
	}
	DoorHit->SetCollisionEnabled(bNear ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
	DoorAngle = FMath::FInterpTo(DoorAngle, bNear ? OpenDegrees : 0.0, Delta, DoorSwingSpeed);
	if (Door)
	{
		Door->SetRelativeRotation(FRotator(0, DoorAngle, 0));
	}
	const bool bInteriorSeen = DoorAngle > 0;
	if (bInteriorSeen != bInteriorShown)
	{
		bInteriorShown = bInteriorSeen;
		Inside->SetVisibility(bInteriorSeen, true);
		for (AActor* Part : Interior)
		{
			Part->SetActorHiddenInGame(!bInteriorSeen);
		}
	}

	// Лампы: на дверце мигает, пока прибор сломан; у рубильника — красная или зелёная.
	const ERepairStep Step = Repair->GetStep(Consumer);
	const bool bBroken = Step != ERepairStep::Fine;
	const bool bBlinkOn = FMath::Fmod(Now, BlinkSeconds) < BlinkSeconds / 2;
	SetBasicShapeColor(DoorLamp, bBroken && bBlinkOn ? LampRed : LampDark);
	SetBasicShapeColor(PowerLamp, bBroken ? LampRed : LampGreen);

	// Искра: ошибка — у неисправности, починка — у оси рубильника.
	if (Step != LastStep && (Step == ERepairStep::Locked || (Step == ERepairStep::Fine && LastStep == ERepairStep::Lever)))
	{
		SparkAt = Now;
		const bool bFuse = Repair->GetFault(Consumer) == ERepairFault::Fuse;
		SparkFlash->SetRelativeLocation(Step == ERepairStep::Fine ? LeverAt + FVector(0, 0, HubZ + 1)
			: bFuse ? FVector(FuseX, FuseY[1], FuseZ + 1) : FVector(TerminalX[0], TerminalY, WireZ + 1));
	}
	const float SparkShare = 1.f - float(Now - SparkAt) / SparkSeconds;
	SparkFlash->SetVisibility(SparkShare > 0);
	SparkFlash->SetRelativeScale3D(FVector(SparkCm * FMath::Max(SparkShare, 0.f) / 100));

	// Починил у щитка — камера возвращается сама, чуть погодя: видно, как лампа загорелась зелёным.
	if (Step == ERepairStep::Fine && LastStep == ERepairStep::Lever && bNear)
	{
		RepairedAt = Now;
	}
	if (RepairedAt >= 0 && Now - RepairedAt >= ReturnDelaySeconds)
	{
		RepairedAt = -1;
		if (bNear)
		{
			View->Return();
		}
	}
	LastStep = Step;
}

FFuseMeshes MakeFuseMeshes(double Length, const FTransform& Where)
{
	FFuseMeshes Fuse;
	const auto At = [&Where](const FRotator& Rotation, const FVector& Location) { return FTransform(Rotation, Location) * Where; };
	const FRotator Facing(90, 0, 0);  // тангаж 90 поворачивает верх плоской детали к лицу патрона (минус X), её X — вдоль оси
	const double Middle = Length / 2;

	// Колпачок: контактный пятак на торце, гильза с обжимной канавкой, завальцованный край на фарфоре. Второй — перевёрнут.
	FPartShape Cap;
	Cap.Sides = 24;
	Cap.Profile = { { 0.32, 0 }, { 0.32, 0.14 }, { 0.8, 0.14 }, { CapRadius, 0.22 }, { CapRadius, 0.5 }, { 0.82, 0.55 }, { CapRadius, 0.6 }, { CapRadius, 0.9 }, { 0.84, 1.0 }, { 0, 1.0 } };
	Fuse.Caps.Add(Cap, Where);
	Fuse.Caps.Add(Cap, At(FRotator(0, 0, 180), FVector(0, 0, Length)));

	FPartShape Tube;
	Tube.Sides = 24;
	Tube.Profile = { { TubeRadius - 0.04, 0.95 }, { TubeRadius, 1.2 }, { TubeRadius, Length - 1.2 }, { TubeRadius - 0.04, Length - 0.95 }, { 0, Length - 0.95 } };
	Fuse.Body.Add(Tube, Where);

	// Маркировка: поясок у нижнего колпачка и строка надписи вдоль патрона спереди — знаки разной длины, два слова.
	Fuse.Print.Add(PartShapes::Ring(0.62, TubeRadius + 0.015, 0.35, 0.02), At(FRotator::ZeroRotator, FVector(0, 0, 1.35)));
	double GlyphZ = 2.0;
	for (const double Glyph : { 0.3, 0.22, 0.0, 0.34, 0.3, 0.26, 0.0, 0.2 })
	{
		if (Glyph > 0)
		{
			Fuse.Print.Add(PartShapes::Plate(FVector2D(Glyph, 0.26), 0.03, 0.04, 0.01), At(Facing, FVector(-0.7, 0, GlyphZ + Glyph / 2)));
		}
		GlyphZ += FMath::Max(Glyph, 0.14) + 0.08;
	}

	// Сгоревший: пояс копоти посередине, от него рваные языки в стороны, спереди прогар.
	Fuse.Soot.Add(PartShapes::Ring(0.6, TubeRadius + 0.02, 1.1, 0.04), At(FRotator::ZeroRotator, FVector(0, 0, Middle - 0.55)));
	for (const FVector& Smear : { FVector(-20, 0.75, 0.5), FVector(25, -0.7, 0.45), FVector(70, 0.6, 0.4), FVector(-75, -0.55, 0.35), FVector(160, 0.65, 0.5) })
	{
		// Smear: угол вокруг оси от лица (градусы), сдвиг вдоль оси от середины, длина языка.
		const double Angle = FMath::DegreesToRadians(Smear.X);
		const FVector Out(-FMath::Cos(Angle), FMath::Sin(Angle), 0);
		const FRotator Flat = FRotationMatrix::MakeFromZX(Out, FVector::UpVector).Rotator();
		Fuse.Soot.Add(PartShapes::Plate(FVector2D(Smear.Z, 0.3), 0.02, 0.1, 0.005), At(Flat, Out * (TubeRadius - 0.005) + FVector(0, 0, Middle + Smear.Y)));
	}
	Fuse.Soot.Add(PartShapes::Disc(0.3, 0.05, 0.02, 0, 12), At(Facing, FVector(-TubeRadius + 0.01, 0, Middle)));

	// Концы порванной вставки торчат из прогара вверх и вниз, между ними — разрыв; на концах — капли металла.
	const FVector Stubs[2][2] = { { FVector(-0.55, 0.05, Middle - 0.1), FVector(-0.75, 0.15, -0.65) }, { FVector(-0.55, -0.05, Middle + 0.1), FVector(-0.7, -0.2, 0.68) } };
	for (const auto& Stub : Stubs)
	{
		const double StubCm = 0.7;
		const FVector Direction = Stub[1].GetSafeNormal();
		const FRotator Along = FRotationMatrix::MakeFromZ(Direction).Rotator();
		Fuse.Element.Add(PartShapes::Disc(0.06, StubCm, 0.01, 0, 6), At(Along, Stub[0]));
		Fuse.Element.Add(PartShapes::Ball(0.11), At(Along, Stub[0] + Direction * (StubCm - 0.08)));
	}
	return Fuse;
}

ARepairFuse::ARepairFuse()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ARepairFuse::BeginPlay()
{
	Super::BeginPlay();
	Repair = GetWorld()->GetSubsystem<URepairSystem>();
	const bool bSpare = Socket == SpareSocket;
	const double Y = bSpare ? SpareY : FuseY[Socket];

	// Гнездо: бакелитовая колодка (фарфор патрона на ней виден), на ней два пружинных зажима — перемычка и две лапки
	// по бокам колпачка — и винты клемм за ними; у запасного — стальная скоба на крашеной планке.
	FPartMesh Holder;
	Holder.Add(PartShapes::Plate(FVector2D(FuseLength + 2.4, 3.0), 0.5, 0.4, 0.15));
	AddPartMesh(this, RootComponent, FVector(FuseX, Y, PlateZ), Holder, bSpare ? Finishes::Paint : Finishes::Bakelite);
	FPartMesh Clips;
	for (const double Side : { -1.0, 1.0 })
	{
		const double ClipX = Side * (FuseLength / 2 - 0.5);
		Clips.Add(PartShapes::Plate(FVector2D(0.8, 2.3), 0.12, 0.1, 0.03), FTransform(FVector(ClipX, 0, 0.5)));
		for (const double Leaf : { -1.0, 1.0 })
		{
			Clips.Add(PartShapes::Plate(FVector2D(0.8, 0.18), 1.4, 0.06, 0.04), FTransform(FVector(ClipX, Leaf * (CapRadius + 0.09), 0.5)));
		}
		if (!bSpare)
		{
			Clips.Add(PartShapes::Disc(0.38, 0.22, 0.06, 0.05, 12), FTransform(FVector(Side * (FuseLength / 2 + 0.75), 0, 0.5)));
		}
	}
	AddPartMesh(this, RootComponent, FVector(FuseX, Y, PlateZ), Clips, bSpare ? Finishes::Chrome : Finishes::Brass);

	// Патрон: ось — вдоль X (тангаж -90 кладёт ось Z формы вдоль плюс X). Копоть и концы вставки — отдельно: их видно
	// только у сгоревшего.
	Cartridge = NewObject<USceneComponent>(this);
	Cartridge->SetupAttachment(RootComponent);
	Cartridge->SetRelativeLocation(FVector(FuseX - FuseLength / 2, Y, FuseZ));
	Cartridge->RegisterComponent();
	const FFuseMeshes Fuse = MakeFuseMeshes(FuseLength, FTransform(FRotator(-90, 0, 0)));
	Body = AddPartMesh(this, Cartridge, FVector::ZeroVector, Fuse.Body, Porcelain);
	Caps = AddPartMesh(this, Cartridge, FVector::ZeroVector, Fuse.Caps, Finishes::Brass);
	AddPartMesh(this, Cartridge, FVector::ZeroVector, Fuse.Print, FusePrint);
	Burn = NewObject<USceneComponent>(this);
	Burn->SetupAttachment(Cartridge);
	Burn->RegisterComponent();
	AddPartMesh(this, Burn, FVector::ZeroVector, Fuse.Soot, FuseSoot);
	AddPartMesh(this, Burn, FVector::ZeroVector, Fuse.Element, FuseTin);
	Burn->SetVisibility(false, true);

	// Коробка щелчка — не на патроне: Tick показывает патрон с детьми, и коробка, спрятанная AddHitBox, становилась видна
	// чёрным бруском на месте заменённого предохранителя (задача 44).
	Hit = AddHitBox(this, RootComponent, TEXT("Cube"), FVector(FuseX, Y, FuseZ), FVector(FuseLength + 1, 2.4, 2.4));
	PressPart = Hit;
}

void ARepairFuse::Pressed()
{
	if (Socket == SpareSocket)
	{
		Repair->InsertSpare(Consumer);
	}
	else
	{
		Repair->PullFuse(Consumer, Socket);
	}
}

EPressable ARepairFuse::GetPressable() const
{
	const ERepairStep Step = Repair->GetStep(Consumer);
	if (Step == ERepairStep::Fine)
	{
		return EPressable::No;
	}
	return Step == (Socket == SpareSocket ? ERepairStep::Spare : ERepairStep::Fuse) ? EPressable::Press : EPressable::Locked;
}

void ARepairFuse::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Что видно в гнезде: сгоревший — пока его не вынули, пусто — пока не вставлен запасной; после — новый, целый.
	// Запасной уходит из зажима в гнездо. При искре видно то, что было до неё.
	const ERepairStep Step = Repair->GetFixStep(Consumer);
	const bool bFuseFault = Step != ERepairStep::Fine && Repair->GetFault(Consumer) == ERepairFault::Fuse;
	const bool bBad = bFuseFault && Socket == Repair->GetBadPart(Consumer);
	bool bShown = Socket < Repair->GetPartCount(Consumer);
	if (Socket == SpareSocket)
	{
		bShown = !(bFuseFault && Step == ERepairStep::Lever);
	}
	else if (bBad && Step == ERepairStep::Spare)
	{
		bShown = false;
	}
	const bool bBlown = bBad && Step == ERepairStep::Fuse;
	if (Cartridge->GetVisibleFlag() != bShown)
	{
		Cartridge->SetVisibility(bShown, true);  // с детьми — только по перемене: иначе все детали перерисовываются каждый кадр
	}
	if (Burn->GetVisibleFlag() != (bShown && bBlown))
	{
		Burn->SetVisibility(bShown && bBlown, true);
	}
	Hit->SetCollisionEnabled(bShown ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	SetBasicShapeColor(Body, bBlown ? SmokedPorcelain : Porcelain.Color);
	SetBasicShapeColor(Caps, bBlown ? TarnishedBrass : Finishes::Brass.Color);
}

ARepairWire::ARepairWire()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ARepairWire::BeginPlay()
{
	Super::BeginPlay();
	Repair = GetWorld()->GetSubsystem<URepairSystem>();

	// Сальник жгута слева и клеммник справа: бакелитовая планка, на ней латунные винты в цветных кольцах.
	AddPart(this, RootComponent, FVector(WireStartX[1], HarnessY - 1, PlateZ), PartShapes::Plate(FVector2D(10, 3), 1.4, 0.6, 0.3), Finishes::Black);
	AddPart(this, RootComponent, FVector(TerminalX[0], TerminalY + 1, PlateZ), PartShapes::Plate(FVector2D(11, 4.5), 0.6, 0.5, 0.2), Finishes::Bakelite);
	for (int32 Wire = 0; Wire < URepairSystem::PartCount; ++Wire)
	{
		const FVector At(TerminalX[Wire], TerminalY + 1, PlateZ + 0.6);
		UProceduralMeshComponent* Collar = AddPart(this, RootComponent, At, PartShapes::Ring(0.6, 1.3, 0.35, 0.1), Finishes::Paint);
		SetBasicShapeColor(Collar, WireColors[Wire]);
		Terminals.Add(Collar);
		Terminals.Add(AddPart(this, RootComponent, At, PartShapes::Disc(0.6, 0.6, 0.15, 0.1, 6), Finishes::Brass));
	}

	// Провода — цепочки цилиндров, конец каждого — медный наконечник.
	for (int32 Wire = 0; Wire < URepairSystem::PartCount; ++Wire)
	{
		for (int32 Index = 0; Index < WireSegments; ++Index)
		{
			UStaticMeshComponent* Segment = AddShape(TEXT("Cylinder"), FVector::ZeroVector, FVector(WireCm), WireColors[Wire]);
			Segment->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Segments.Add(Segment);
		}
		UProceduralMeshComponent* Tip = AddPart(this, RootComponent, FVector::ZeroVector, PartShapes::Disc(0.45, 1.4, 0.2), Finishes::Brass);
		Tips.Add(Tip);
	}
	EndHit = AddHitBox(this, RootComponent, TEXT("Cube"), FVector(HangEnd, WireZ), FVector(3, 3, 3));
	LaidEnds.Init(FVector(BIG_NUMBER), URepairSystem::PartCount);
	PressPart = EndHit;
}

FVector ARepairWire::GetCursorPoint() const
{
	// Луч из-под курсора пересекает плоскость проводов; точка — в осях щитка, внутри шкафа.
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	FVector Origin, Direction;
	if (!Player || !Player->DeprojectMousePositionToWorld(Origin, Direction))
	{
		return DragEnd;
	}
	const FTransform& Axes = RootComponent->GetComponentTransform();
	const FPlane Plane(Axes.TransformPosition(FVector(0, 0, WireZ)), Axes.GetUnitAxis(EAxis::Z));
	const FVector Local = Axes.InverseTransformPosition(FMath::RayPlaneIntersection(Origin, Direction, Plane));
	return FVector(FMath::Clamp(Local.X, DragMin.X, DragMax.X), FMath::Clamp(Local.Y, DragMin.Y, DragMax.Y), WireZ);
}

void ARepairWire::Pressed()
{
	bDragging = Repair->GetStep(Consumer) == ERepairStep::Wire;
	DragEnd = GetCursorPoint();
}

void ARepairWire::Dragged(const FVector2D& Delta)
{
	if (bDragging)
	{
		DragEnd = GetCursorPoint();
	}
}

void ARepairWire::Released()
{
	if (!bDragging)
	{
		return;
	}
	bDragging = false;
	// Отпустил у клеммы — провод у ближайшей: своего цвета — встал, чужого — искра. Отпустил в стороне — конец падает обратно.
	int32 Nearest = INDEX_NONE;
	double NearestCm = SnapCm;
	for (int32 Terminal = 0; Terminal < Repair->GetPartCount(Consumer); ++Terminal)
	{
		const double Cm = FVector2D::Distance(FVector2D(DragEnd), FVector2D(TerminalX[Terminal], TerminalY));
		if (Cm <= NearestCm)
		{
			Nearest = Terminal;
			NearestCm = Cm;
		}
	}
	if (Nearest != INDEX_NONE)
	{
		Repair->ConnectWire(Consumer, Nearest);
	}
}

EPressable ARepairWire::GetPressable() const
{
	const ERepairStep Step = Repair->GetStep(Consumer);
	if (Step == ERepairStep::Fine)
	{
		return EPressable::No;
	}
	return Step == ERepairStep::Wire ? EPressable::Drag : EPressable::Locked;
}

void ARepairWire::Lay(int32 Wire, const FVector& End)
{
	// Провод — дуга от сальника до конца: середина провисает вниз, к X меньше.
	const FVector Start(WireStartX[Wire], HarnessY, WireZ);
	const FVector Middle = (Start + End) / 2 - FVector(WireSag + FVector::Dist(Start, End) * 0.12, 0, 0);
	FVector Last = Start;
	for (int32 Index = 1; Index <= WireSegments; ++Index)
	{
		const double T = double(Index) / WireSegments;
		const FVector Point = FMath::Lerp(FMath::Lerp(Start, Middle, T), FMath::Lerp(Middle, End, T), T);
		UStaticMeshComponent* Segment = Segments[Wire * WireSegments + Index - 1];
		const FVector Along = Point - Last;
		PlaceBasicShape(Segment, (Point + Last) / 2, FVector(WireCm, WireCm, Along.Size() + WireCm * 0.5));
		Segment->SetRelativeRotation(FRotationMatrix::MakeFromZ(Along).Rotator());
		if (Index == WireSegments)
		{
			Tips[Wire]->SetRelativeLocationAndRotation(Point, FRotationMatrix::MakeFromZ(Along).Rotator());
		}
		Last = Point;
	}
}

void ARepairWire::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Провода и клеммы, которых нет при ящике инструментов, спрятаны; оборванный провод висит или идёт за курсором.
	const int32 Count = Repair->GetPartCount(Consumer);
	const bool bTorn = Repair->GetFixStep(Consumer) == ERepairStep::Wire;
	const int32 Bad = Repair->GetBadPart(Consumer);
	if (!bTorn || Repair->GetStep(Consumer) != ERepairStep::Wire)
	{
		bDragging = false;
	}
	for (int32 Wire = 0; Wire < URepairSystem::PartCount; ++Wire)
	{
		const bool bShown = Wire < Count;
		for (int32 Index = 0; Index < WireSegments; ++Index)
		{
			Segments[Wire * WireSegments + Index]->SetVisibility(bShown);
		}
		Tips[Wire]->SetVisibility(bShown);
		Terminals[Wire * 2]->SetVisibility(bShown);
		Terminals[Wire * 2 + 1]->SetVisibility(bShown);
		const bool bLoose = bTorn && Wire == Bad;
		const FVector End = bLoose ? (bDragging ? DragEnd : FVector(HangEnd, WireZ)) : FVector(TerminalX[Wire], TerminalY, WireZ);
		if (bShown && End != LaidEnds[Wire])
		{
			Lay(Wire, End);
			LaidEnds[Wire] = End;
		}
	}
	EndHit->SetRelativeLocation(bDragging ? DragEnd : FVector(HangEnd, WireZ));
	EndHit->SetCollisionEnabled(bTorn ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

ARepairLever::ARepairLever()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ARepairLever::BeginPlay()
{
	Super::BeginPlay();
	Repair = GetWorld()->GetSubsystem<URepairSystem>();

	// Корпус: чёрная плита, на ней две хромированные щеки, поперёк — латунная ось.
	AddPart(this, RootComponent, LeverAt, PartShapes::Plate(FVector2D(12, 9), 0.5, 0.6, 0.25), Finishes::Black);
	FPartMesh Cheeks;
	for (const double Side : { -1.0, 1.0 })
	{
		Cheeks.Add(PartShapes::Plate(FVector2D(7, 0.6), 1.6, 0.3, 0.1), FTransform(FVector(0, Side * 1.5, 0.5)));
	}
	// Ось — цилиндр поперёк щёк: крен 90 кладёт ось Z детали вдоль плюс Y, поэтому начало сдвинуто влево.
	Cheeks.Add(PartShapes::Disc(0.45, 4.4, 0.15), FTransform(FRotator(0, 0, 90), FVector(0, -2.2, HubZ)));
	AddPartMesh(this, RootComponent, LeverAt, Cheeks, Finishes::Chrome);

	// Рычаг на оси (поворот вокруг Y): стальная штанга и красная рукоять к игроку.
	Pivot = NewObject<USceneComponent>(this);
	Pivot->SetupAttachment(RootComponent);
	Pivot->SetRelativeLocation(LeverAt + FVector(0, 0, HubZ));
	Pivot->RegisterComponent();
	FPartShape Arm;
	Arm.Sides = 16;
	Arm.Profile = { { 0.45, 0 }, { 0.38, ArmLength }, { 0, ArmLength } };
	AddPart(this, Pivot, FVector::ZeroVector, Arm, Finishes::Chrome);
	FPartShape Handle;
	Handle.Sides = 20;
	Handle.Profile = { { 0.5, 0 }, { 0.9, 0.2 }, { 1.05, GripLength * 0.7 }, { 0.95, GripLength }, { 0, GripLength } };
	AddPart(this, Pivot, FVector(0, 0, ArmLength - 0.2), Handle, RedGrip);
	Grip = AddHitBox(this, Pivot, TEXT("Cube"), FVector(0, 0, (ArmLength + GripLength) / 2), FVector(3, 3, ArmLength + GripLength + 1));
	PressPart = Grip;
	Angle = Repair->GetStep(Consumer) == ERepairStep::Fine ? LeverTiltDegrees : -LeverTiltDegrees;
}

void ARepairLever::Pressed()
{
	Repair->SetHolding(Consumer, true);
}

void ARepairLever::Released()
{
	Repair->SetHolding(Consumer, false);
}

EPressable ARepairLever::GetPressable() const
{
	const ERepairStep Step = Repair->GetStep(Consumer);
	if (Step == ERepairStep::Fine)
	{
		return EPressable::No;
	}
	return Step == ERepairStep::Lever ? EPressable::Press : EPressable::Locked;
}

void ARepairLever::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Цел — рукоять вверху; сломан — внизу и поднимается, пока её держат. Тангаж минус наклоняет её к X, вверх по щитку.
	const ERepairStep Step = Repair->GetStep(Consumer);
	const double Target = Step == ERepairStep::Fine ? LeverTiltDegrees : -LeverTiltDegrees + 2 * LeverTiltDegrees * Repair->GetLeverShare(Consumer);
	Angle = FMath::FInterpTo(Angle, Target, FApp::GetDeltaTime(), LeverSpeed);
	Pivot->SetRelativeRotation(FRotator(-Angle, 0, 0));
}
