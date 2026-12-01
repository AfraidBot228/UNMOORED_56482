#include "Instruments/HelmControls.h"

#include "Bridge/BridgeShapes.h"
#include "Bridge/PanelText.h"
#include "Components/StaticMeshComponent.h"
#include "Data/GameData.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Instruments/InstrumentParts.h"
#include "ProceduralMeshComponent.h"
#include "Ship/ShipState.h"
#include "UI/InterfaceStyle.h"
#include "Watch/WatchDirector.h"

namespace
{
	const FLinearColor Unavailable(0.08f, 0.06f, 0.05f);
	const FLinearColor Available(0.95f, 0.60f, 0.10f);
	const FLinearColor Active(0.10f, 0.90f, 0.20f);
	const FLinearColor BarBack(0.02f, 0.02f, 0.02f);
	const double PadTop = 0.5;

	// Показания (расстояние до кракена) меняются, поэтому они не выгравированы, а светятся:
	// точечный шрифт люминофора в тёмном окошке с латунной рамкой. Кегль — в точках текстуры (24 на сантиметр).
	const float ReadoutFontPixels = 50.f;
	const int32 ReadoutTracking = 60;

	// Подложка PadCourseDial на посту «Курс» (центр 34, 41; 28 × 20 см), справа от экрана: сверху пластинка «Курс»,
	// под ней ручка курса со шкалой, внизу кнопка «Принять» и её пластинка справа. Градусы видны на экране курса.
	const FVector DialCenter(35.5, 41, PadTop);
	const FVector DialLabelCenter(45, 41, PadTop);
	const double DialLabelRoomCm = 18;
	const FVector2D AcceptCenter(24.5, 35.5);
	const FVector AcceptLabelCenter(24.5, 45.6, PadTop);
	const double AcceptLabelRoomCm = 10;

	// Бакелитовая ручка курса: юбка с меткой, рифлёный хват, верх чуть выпуклый. Точки контура — радиус и высота, см.
	const TArray<FPartPoint> DialProfile = {
		{ 0, 0 }, { 5.2, 0 }, { 5.2, 0.45 }, { 4.85, 0.9 }, { 3.8, 0.9 },
		{ 3.7, 0.9, true }, { 3.4, 3.4 }, { 3.1, 3.8 }, { 2.3, 4.05 }, { 0, 4.15 } };
	const int32 DialSides = 36;     // рёбер рифления
	const double DialKnurlDepth = 0.2;
	const double DialTickInner = 5.6;  // деления шкалы через 30°, у сторон света — длиннее
	const double DialTickShort = 0.7;
	const double DialTickLong = 1.3;
	const double DialMinRadiusShare = 0.012;  // у самой оси (доля ширины кадра) угол курсора не считается

	// Подложка PadPath (центр 40, 66; 16 × 26 см), справа сверху: пластинка «Путь» и полоска пути, под ними в погоню — кракен.
	// Процент пути показывает экран курса: гравировка не меняется.
	const FVector PathLabelCenter(45.6, 66, PadTop);  // низ пластинки — над латунной рамкой полоски, не под ней
	const double PathLabelRoomCm = 24;
	const FVector2D WhaleLabelSize(3, 24);
	const double PathBarX = 41.9;
	const double PathBarLeftY = 56;
	const double PathBarLength = 20;
	const double PathBarWidth = 2.5;
	const FVector WhaleLabelCenter(38.2, 66, 0.6);
	const double WhaleBarX = 35;
	const double WhaleBarWidth = 2;
	const FLinearColor WhaleNear(0.95f, 0.15f, 0.05f);
	const float WhaleNearShare = 0.34f;  // ближе этой доли от начального расстояния полоска краснеет

	// Подложка PadRest на посту «Курс» (центр 10.5, 41; 17 × 20 см), под кнопками курса: пластинка и кнопка «Отбой».
	const FVector RestLabelCenter(16.3, 41, PadTop);
	const double RestLabelRoomCm = 18;
	const FVector RestButtonCenter(8, 41, 1.6);
}

ACourseDial::ACourseDial()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ACourseDial::BeginPlay()
{
	Super::BeginPlay();
	Director = GetWorld()->GetSubsystem<UWatchDirector>();

	AddPlate(DialLabelCenter, EPlate::Regular, DialLabelRoomCm)->SetText(GetLabels().CourseDial);
	Pivot = NewObject<USceneComponent>(this);
	Pivot->SetupAttachment(RootComponent);
	Pivot->SetRelativeLocation(DialCenter);
	Pivot->RegisterComponent();

	// Щелчок ловит невидимый цилиндр ручки — тянуть за неё.
	PressPart = AddHitBox(this, Pivot, TEXT("Cylinder"), FVector(0, 0, 2.1), FVector(10.8, 10.8, 4.2));
	FPartShape Shape;
	Shape.Profile = DialProfile;
	Shape.Sides = DialSides;
	Shape.KnurlDepth = DialKnurlDepth;
	AddPart(this, Pivot, FVector::ZeroVector, Shape, Finishes::Bakelite);

	// Метка: линия на юбке и линия на верху ручки — туда, куда ручка задаёт курс.
	FPartMesh Mark;
	Mark.Add(PartShapes::Plate(FVector2D(1.0, 0.3), 0.08, 0.1, 0.03), FTransform(FVector(4.3, 0, 0.9)));
	Mark.Add(PartShapes::Plate(FVector2D(1.5, 0.28), 0.1, 0.1, 0.03), FTransform(FVector(1.6, 0, 4.1)));
	AddPartMesh(this, Pivot, FVector::ZeroVector, Mark, Finishes::Ivory);

	// Шкала неподвижна: деления через 30°, у четырёх сторон света — длинные.
	FPartMesh Ticks;
	for (int32 Bearing = 0; Bearing < 360; Bearing += 30)
	{
		const double Length = Bearing % 90 == 0 ? DialTickLong : DialTickShort;
		const FRotator Turn(0, Bearing, 0);
		Ticks.Add(PartShapes::Plate(FVector2D(Length, 0.25), 0.1, 0.1, 0.03), FTransform(Turn, Turn.RotateVector(FVector(DialTickInner + Length / 2, 0, 0))));
	}
	AddPartMesh(this, RootComponent, DialCenter, Ticks, Finishes::Ivory);
}

void ACourseDial::Dragged(const FVector2D& Delta)
{
	// Курсор водит по кругу вокруг оси ручки на экране: на сколько градусов он обошёл её за кадр, столько и просит ручка.
	// По часовой на экране (ось Y экрана вниз) — плюс, курс растёт.
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	int32 Width = 0;
	int32 Height = 0;
	FVector2D Cursor;
	FVector2D Axis;
	if (!Player || !Player->GetMousePosition(Cursor.X, Cursor.Y) || !Player->ProjectWorldLocationToScreen(Pivot->GetComponentLocation(), Axis))
	{
		return;
	}
	Player->GetViewportSize(Width, Height);
	const FVector2D Now = Cursor - Axis;
	const FVector2D Before = Now - Delta * Width;
	const double MinRadius = DialMinRadiusShare * Width;
	if (Now.Size() < MinRadius || Before.Size() < MinRadius)
	{
		return;
	}
	Director->TurnCourseDial(FMath::RadiansToDegrees(FMath::Atan2(FVector2D::CrossProduct(Before, Now), FVector2D::DotProduct(Before, Now))));
}

void ACourseDial::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Pivot->SetRelativeRotation(FRotator(0, Director->GetDialBearing(), 0));  // по часовой для игрока — рыскание растёт
}

EPressable ACourseDial::GetPressable() const
{
	return Director->GetPhase() == EWatchPhase::Work ? EPressable::Drag : EPressable::Locked;
}

ACourseAccept::ACourseAccept()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ACourseAccept::BeginPlay()
{
	Super::BeginPlay();
	Ship = GetWorld()->GetSubsystem<UShipState>();
	Director = GetWorld()->GetSubsystem<UWatchDirector>();

	const FPushButton Push = AddPushButton(this, RootComponent, AcceptCenter, FVector2D(6, 6.5), 4.6);
	PressPart = Push.Hit;
	Button = Push.Cap;
	AddPlate(AcceptLabelCenter, EPlate::Small, AcceptLabelRoomCm)->SetText(GetLabels().CourseAccept);
}

void ACourseAccept::Pressed()
{
	Director->AcceptCourse();
}

void ACourseAccept::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FRouteData* Route = Director->GetDialRoute();
	const bool bChosen = Route && Ship->GetCourse() == Route->Id;
	SetBasicShapeColor(Button, bChosen ? Active : (Director->CanAcceptCourse() ? Available : Unavailable));
}

APathGauge::APathGauge()
{
	PrimaryActorTick.bCanEverTick = true;
}

void APathGauge::BeginPlay()
{
	Super::BeginPlay();
	Director = GetWorld()->GetSubsystem<UWatchDirector>();

	AddPlate(PathLabelCenter, EPlate::Regular, PathLabelRoomCm)->SetText(GetLabels().Path);
	AddShape(TEXT("Cube"), FVector(PathBarX, PathBarLeftY + PathBarLength / 2, 0.6), FVector(PathBarWidth + 1, PathBarLength + 1, 0.2), BarBack);
	AddBarFrame(this, RootComponent, FVector2D(PathBarX, PathBarLeftY + PathBarLength / 2), FVector2D(PathBarWidth + 1, PathBarLength + 1));
	PathBar = AddShape(TEXT("Cube"), FVector(PathBarX, PathBarLeftY, 0.8), FVector(PathBarWidth, PathBarLength, 0.2), Active);

	// Шкала кракена — на своём узле: его видимость прячет и показывает её целиком.
	WhaleRoot = NewObject<USceneComponent>(this);
	WhaleRoot->SetupAttachment(RootComponent);
	WhaleRoot->RegisterComponent();
	WhaleLabel = UPanelText::Add(this, WhaleRoot, WhaleLabelCenter, WhaleLabelSize, GetFont(EFont::Dot, ReadoutFontPixels, ReadoutTracking), Phosphor::Amber);
	AddShape(TEXT("Cube"), FVector(WhaleBarX, PathBarLeftY + PathBarLength / 2, 0.6), FVector(WhaleBarWidth + 1, PathBarLength + 1, 0.2), BarBack, WhaleRoot);
	AddBarFrame(this, WhaleRoot, FVector2D(WhaleBarX, PathBarLeftY + PathBarLength / 2), FVector2D(WhaleBarWidth + 1, PathBarLength + 1));
	WhaleBar = AddShape(TEXT("Cube"), FVector(WhaleBarX, PathBarLeftY, 0.8), FVector(WhaleBarWidth, PathBarLength, 0.2), Available, WhaleRoot);
	WhaleRoot->SetVisibility(false, true);
}

void APathGauge::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Полоска пути растёт слева направо; судно стоит — она янтарная.
	const double Share = FMath::Clamp(Director->GetPathShare(), 0.f, 1.f);
	PathBar->SetVisibility(Share > 0);
	PlaceBasicShape(PathBar, FVector(PathBarX, PathBarLeftY + PathBarLength * Share / 2, 0.8), FVector(PathBarWidth, PathBarLength * Share, 0.2));
	SetBasicShapeColor(PathBar, Director->IsMoving() ? Active : Available);

	// Кракен: полная шкала — он на начальном расстоянии или дальше, пустая — догнал.
	const bool bChase = Director->GetPhase() == EWatchPhase::Work && Director->IsWhaleChase();
	if (bChase != WhaleRoot->IsVisible())
	{
		WhaleRoot->SetVisibility(bChase, true);
	}
	if (!bChase)
	{
		return;
	}
	const float Start = Director->GetWatch().Whale.StartDistance;
	const double Gap = Start > 0 ? FMath::Clamp(Director->GetWhaleGap() / Start, 0.f, 1.f) : 0.;
	WhaleBar->SetVisibility(Gap > 0);
	PlaceBasicShape(WhaleBar, FVector(WhaleBarX, PathBarLeftY + PathBarLength * Gap / 2, 0.8), FVector(WhaleBarWidth, PathBarLength * Gap, 0.2));
	SetBasicShapeColor(WhaleBar, Gap < WhaleNearShare ? WhaleNear : Available);
	const int32 Shown = FMath::CeilToInt32(Director->GetWhaleGap());
	if (Shown != ShownGap)
	{
		ShownGap = Shown;
		WhaleLabel->SetText(FString::Printf(TEXT("%s %d"), *GetLabels().WhaleGap, Shown));
	}
}

ARestButton::ARestButton()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ARestButton::BeginPlay()
{
	Super::BeginPlay();
	Director = GetWorld()->GetSubsystem<UWatchDirector>();

	AddPlate(RestLabelCenter, EPlate::Regular, RestLabelRoomCm)->SetText(GetLabels().Rest);
	const FPushButton Push = AddPushButton(this, RootComponent, FVector2D(RestButtonCenter.X, RestButtonCenter.Y), FVector2D(9.5, 9.5), 7.5);
	PressPart = Push.Hit;
	Button = Push.Cap;
}

void ARestButton::Pressed()
{
	Director->Rest();
}

void ARestButton::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	SetBasicShapeColor(Button, Director->CanRest() ? Available : Unavailable);
}

EPressable ACourseAccept::GetPressable() const
{
	return Director->CanAcceptCourse() ? EPressable::Press : EPressable::Locked;
}

EPressable ARestButton::GetPressable() const
{
	return Director->CanRest() ? EPressable::Press : EPressable::Locked;
}
