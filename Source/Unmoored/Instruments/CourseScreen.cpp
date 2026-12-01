#include "Instruments/CourseScreen.h"

#include "Bridge/BridgeShapes.h"
#include "Bridge/PanelText.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Data/GameData.h"
#include "Engine/World.h"
#include "Instruments/InstrumentParts.h"
#include "Misc/App.h"
#include "Ship/ShipState.h"
#include "UI/Painter.h"
#include "Watch/WatchDirector.h"
#include "Widgets/SLeafWidget.h"

namespace
{
	// Подложка PadCourseScreen (центр 25, 0; 48 × 56 см). Экран — во всю подложку, в чернёной рамке с винтами;
	// стекло на миллиметры ниже рамки: ничего не выпирает.
	const FVector2D ScreenCenter(25, 0);
	const FVector2D ScreenSize(44, 52);  // X — высота, Y — ширина, см
	const double FrameWidth = 1.8;
	const double FrameHeight = 0.35;
	const double PadTop = 0.5;
	const double GlassZ = 0.6;
	const double PixelsPerCm = 24;       // столько точек текстуры на сантиметр: экран — 1248 x 1056
	const float RedrawSeconds = 1.f / 30;
	const int32 TextStencil = 1;         // трафарет надписей: постобработка PSX здесь не укрупняет кадр
	const float CourseShimmerPhase = 3.3f;  // экран дышит яркостью не в такт экранам «Эфира» (UPanelText::Shimmer)

	// Экран — картушка с гравированной морской карты (голос «Лоция»: роза ветров, курсивные цифры), но светится она
	// тем же люминофором, что остальные трубки. Чем ярче — тем важнее. Все размеры — точки текстуры экрана.
	const FLinearColor Tube(0.0021f, 0.0080f, 0.0052f);
	const FLinearColor Faint(0.0137f, 0.1022f, 0.0409f);
	const FLinearColor Rose(0.0252f, 0.1946f, 0.0742f);
	const FLinearColor Dim(0.0452f, 0.3231f, 0.1221f);
	const FLinearColor Sweep(0.0612f, 0.4508f, 0.1845f);

	// Картушка: середина и радиусы.
	const FVector2f RoseCenter(486.f, 528.f);
	const float OuterRing = 400.f;
	const float InnerRing = 368.f;
	const float NumberRing = 318.f;
	const float NumberFont = 50.f;
	const int32 TickStepDegrees = 5;
	const int32 NumberStepDegrees = 30;
	const float SignalRing = 384.f;    // кружок пеленга сигнала — между кольцами
	const float TargetTip = 410.f;     // треугольник выбранного курса — за наружным кольцом
	const float TargetBase = 448.f;
	const float TargetHalf = 19.f;

	// Колонка отсчётов справа.
	const float ColumnLeft = 924.f;
	const float ColumnWidth = 296.f;
	const float ColumnTop = 150.f;
	const float LabelFont = 38.f;
	const float HeadFont = 124.f;      // курс судна — крупным курсивом
	const float RowFont = 40.f;
	const float RowHeight = 60.f;
	const float LostFont = 36.f;

	// Живость: луч развёртки обходит круг, нос на ходу доворачивает к курсу, в тумане рыскает.
	const float SweepSeconds = 7.f;
	const float TurnDegreesPerSecond = 9.f;
	const float DriftPerMultiplier = 2.5f; // градусы рыскания на единицу дрейфа сигналов в тумане (UShipState::GetDriftMultiplier)
	const float BlinkSeconds = 0.6f;
	const float TakenSeconds = 1.2f;   // курс принят: столько расходится круг от его метки
	const int32 FogSpeckles = 90;

	FString Degrees(float Bearing)
	{
		return FString::Printf(TEXT("%03d°"), FMath::RoundToInt32(FRotator::ClampAxis(Bearing)) % 360);
	}
}

// Что показывает экран: прибор считает это каждый кадр, виджет только рисует.
struct FScopeMark
{
	float Bearing = 0;
	bool bSignal = false;  // пеленг сигнала (кружок и пунктир); иначе курс из утреннего объявления (треугольник)
	bool bChosen = false;
};

// Ручка курса: где она относительно курсов вахты.
enum class EDialOn : uint8
{
	Nothing,  // ни на чьём курсе
	Point,    // на курсе точки, его можно принять
	Taken,    // на принятом курсе
	Locked,   // на курсе точки, но сейчас его не выбрать (канат за бортом, судно уже там)
};

struct FScopeView
{
	float Heading = 0;
	float Dial = 0;        // куда смотрит ручка курса
	EDialOn DialOn = EDialOn::Nothing;
	float TakenShare = 0;  // курс только что принят: от 1 до 0 расходится круг от его метки
	float Sweep = 0;
	float Drift = 0;       // градусы рыскания в тумане; 0 — тумана нет
	float Path = 0;        // пройденная доля пути
	bool bLost = false;    // туман сбил курс
	bool bBlink = false;
	TArray<FScopeMark> Marks;
	FString HeadingLabel;
	FString OnPointLabel;
	FString TakenLabel;
	FString SignalLabel;
	FString DriftLabel;
	FString PathLabel;
	FString LostLabel;
};

class SCourseScope : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SCourseScope) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs) {}
	void SetView(FScopeView&& InView) { View = MoveTemp(InView); }

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(ScreenSize.Y, ScreenSize.X) * PixelsPerCm; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
	{
		const FVector2f Size = Geometry.GetLocalSize();
		const FPainter Back{ Out, Geometry, Layer };
		const FPainter Ink{ Out, Geometry, Layer + 1 };
		const FPainter Over{ Out, Geometry, Layer + 2 };
		Back.Box(FVector2f::ZeroVector, Size, Tube);

		// Точка картушки: север вверху, градусы по часовой стрелке.
		const auto At = [](float Bearing, float Distance)
		{
			const float Radians = FMath::DegreesToRadians(Bearing);
			return RoseCenter + Distance * FVector2f(FMath::Sin(Radians), -FMath::Cos(Radians));
		};
		// Точка, заданная вдоль направления Bearing (Along) и поперёк него вправо (Across).
		const auto Turned = [&At](float Bearing, float Along, float Across)
		{
			return At(Bearing, Along) + (At(Bearing + 90, Across) - RoseCenter);
		};
		const auto Circle = [&](const FPainter& Painter, const FVector2f& Center, float Radius, const FLinearColor& Color, float Thickness)
		{
			TArray<FVector2f> Points;
			for (int32 Angle = 0; Angle <= 360; Angle += 5)
			{
				const float Radians = FMath::DegreesToRadians(float(Angle));
				Points.Add(Center + Radius * FVector2f(FMath::Sin(Radians), -FMath::Cos(Radians)));
			}
			Painter.Line(Points, Color, Thickness);
		};

		// Сетка и роза ветров: у каждого луча одна половина залита, как на гравюре.
		Circle(Ink, RoseCenter, 125, Faint, 3);
		Circle(Ink, RoseCenter, 250, Faint, 3);
		Ink.Line({ At(270, InnerRing), At(90, InnerRing) }, Faint, 3);
		Ink.Line({ At(0, InnerRing), At(180, InnerRing) }, Faint, 3);
		for (int32 Ray = 0; Ray < 8; ++Ray)
		{
			const float Bearing = Ray * 45.f;
			const float Length = Ray % 2 ? 62.f : 118.f;
			const float Half = Ray % 2 ? 12.f : 17.f;
			Ink.Fill({ At(Bearing, Length), Turned(Bearing, Half, -Half), RoseCenter }, Faint);
			Ink.Line({ At(Bearing, Length), Turned(Bearing, Half, -Half), RoseCenter, Turned(Bearing, Half, Half), At(Bearing, Length), RoseCenter }, Rose, 3);
		}

		// Кольца, деления и градусы через тридцать — курсивом.
		Circle(Ink, RoseCenter, OuterRing, Phosphor::Green, 4);
		Circle(Ink, RoseCenter, InnerRing, Phosphor::Green, 4);
		for (int32 Angle = 0; Angle < 360; Angle += TickStepDegrees)
		{
			const float Length = Angle % NumberStepDegrees == 0 ? 32.f : (Angle % 10 == 0 ? 20.f : 11.f);
			Ink.Line({ At(Angle, OuterRing), At(Angle, OuterRing - Length) }, Phosphor::Green, 4);
			if (Angle % NumberStepDegrees == 0)
			{
				const FString Number = FString::FromInt(Angle);
				const FVector2f Middle = At(Angle, NumberRing);
				Ink.Text(Number, Middle - FVector2f(MeasureText(Number, EFont::Scale, NumberFont) / 2, 0.406f * NumberFont), EFont::Scale, NumberFont, Phosphor::Green);
			}
		}

		// Луч развёртки с двумя затухающими следами.
		for (int32 Trail = 2; Trail >= 0; --Trail)
		{
			const float Shares[] = { 1.f, 0.45f, 0.2f };
			Ink.Line({ RoseCenter, At(View.Sweep - Trail * 3, InnerRing) }, Sweep * FLinearColor(1, 1, 1, Shares[Trail]), 3);
		}

		// Туман: рябь по экрану.
		if (View.Drift > 0)
		{
			for (int32 Index = 0; Index < FogSpeckles; ++Index)
			{
				Ink.Box(At(FMath::FRandRange(0.f, 360.f), InnerRing * FMath::Sqrt(FMath::FRand())), FVector2f(6, 6), Dim * FMath::FRandRange(0.4f, 1.f));
			}
		}

		// Курсы вахты. Пеленг сигнала — пунктир от середины и кружок между кольцами (в тумане дрожит); курс из утреннего
		// объявления — треугольник за кольцом. Принятый курс — зелёный: залитый треугольник и риска внутрь кольца.
		const auto TriangleAt = [&](float Bearing)
		{
			return TArray<FVector2f>{ At(Bearing, TargetTip), Turned(Bearing, TargetBase, -TargetHalf), Turned(Bearing, TargetBase, TargetHalf), At(Bearing, TargetTip) };
		};
		for (const FScopeMark& Mark : View.Marks)
		{
			const float Wobble = Mark.bSignal ? View.Drift * 0.5f * FMath::FRandRange(-1.f, 1.f) : 0.f;
			const float Bearing = Mark.Bearing + Wobble;
			if (Mark.bSignal)
			{
				for (float Along = 30; Along < InnerRing; Along += 20)
				{
					Ink.Line({ At(Bearing, Along), At(Bearing, FMath::Min(Along + 4, InnerRing)) }, Dim, 5);
				}
				Circle(Ink, At(Bearing, SignalRing), 9, Dim, 5);
			}
			const TArray<FVector2f> Triangle = TriangleAt(Bearing);
			if (Mark.bChosen)
			{
				Over.Fill({ Triangle[0], Triangle[1], Triangle[2] }, Phosphor::Green);
				Over.Line(Triangle, Phosphor::Green, 5);
				Over.Line({ At(Bearing, InnerRing), At(Bearing, 296) }, Phosphor::Green, 5);
				if (View.TakenShare > 0)
				{
					Circle(Over, At(Bearing, SignalRing), FMath::Lerp(90.f, 12.f, View.TakenShare), Phosphor::Green * FLinearColor(1, 1, 1, View.TakenShare), 5);
				}
			}
			else if (!Mark.bSignal)
			{
				Ink.Line(Triangle, Dim, 5);
			}
		}

		// Ручка курса: янтарный треугольник за кольцом и риска внутрь — идут вместе с ручкой. Села на курс точки —
		// треугольник залит: можно принять. На принятом курсе её закрывает зелёный треугольник.
		if (View.DialOn != EDialOn::Taken)
		{
			const TArray<FVector2f> Bug = TriangleAt(View.Dial);
			if (View.DialOn == EDialOn::Point)
			{
				Over.Fill({ Bug[0], Bug[1], Bug[2] }, Phosphor::Amber);
			}
			Over.Line(Bug, Phosphor::Amber, 5);
			Over.Line({ At(View.Dial, OuterRing), At(View.Dial, 296) }, Phosphor::Amber, 3);
		}

		// Нос судна: стрелка из середины картушки.
		const float Heading = View.Heading;
		Over.Line({ At(Heading + 180, 52), At(Heading, 350) }, Phosphor::Green, 7);
		Over.Line({ Turned(Heading, 314, -17), At(Heading, 354), Turned(Heading, 314, 17) }, Phosphor::Green, 7);
		Over.Arc(RoseCenter, 0, 9, 0, 360, Tube);
		Circle(Over, RoseCenter, 9, Phosphor::Green, 7);

		// Колонка отсчётов: курс ручки крупно — он идёт вместе с ней (янтарный, пока не принят; принят — зелёный; туман
		// сбил курс — красный), под ним — можно ли его принять, пеленг сигнала, в тумане — снос, путь с полоской.
		// Куда смотрит нос, показывает стрелка картушки.
		const FLinearColor HeadColor = View.bLost ? Phosphor::Red : (View.DialOn == EDialOn::Taken ? Phosphor::Green : Phosphor::Amber);
		const float Right = ColumnLeft + ColumnWidth;
		float Y = ColumnTop;
		Ink.Text(View.HeadingLabel, FVector2f(ColumnLeft, Y + 1.2f), EFont::MonoMedium, LabelFont, Dim);
		Y += 48 + 2;
		Ink.Text(Degrees(View.Dial), FVector2f(ColumnLeft - 4, Y - 3), EFont::Scale, HeadFont, HeadColor);
		Y += 118 + 8;
		const auto Value = [&](const FString& Text, const FLinearColor& Color)
		{
			Ink.Text(Text, FVector2f(Right - MeasureText(Text, EFont::MonoMedium, RowFont), Y + 6), EFont::MonoMedium, RowFont, Color);
		};
		const auto Rule = [&]()
		{
			Ink.Box(FVector2f(ColumnLeft, Y + 16), FVector2f(ColumnWidth, 2), Faint);
			Y += 34;
		};

		if (View.DialOn == EDialOn::Point && View.bBlink)
		{
			Value(View.OnPointLabel, Phosphor::Amber);
		}
		else if (View.DialOn == EDialOn::Taken)
		{
			Value(View.TakenLabel, Phosphor::Green);
		}
		Y += RowHeight;
		Rule();

		const FScopeMark* Signal = View.Marks.FindByPredicate([](const FScopeMark& Mark) { return Mark.bSignal; });
		Ink.Text(View.SignalLabel, FVector2f(ColumnLeft, Y + 6), EFont::MonoMedium, RowFont, Dim);
		Value(Signal ? Degrees(Signal->Bearing) : FString(TEXT("—")), Phosphor::Green);
		Y += RowHeight;
		if (View.Drift > 0)
		{
			Ink.Text(View.DriftLabel, FVector2f(ColumnLeft, Y + 6), EFont::MonoMedium, RowFont, Phosphor::Red);
			Value(FString::Printf(TEXT("±%d°"), FMath::RoundToInt32(View.Drift)), Phosphor::Red);
		}
		Y += RowHeight;
		Rule();

		Ink.Text(View.PathLabel, FVector2f(ColumnLeft, Y + 6), EFont::MonoMedium, RowFont, Dim);
		Value(FString::Printf(TEXT("%d%%"), FMath::FloorToInt32(View.Path * 100)), Phosphor::Green);
		Y += RowHeight + 10;
		Ink.Frame(FVector2f(ColumnLeft, Y), FVector2f(ColumnWidth, 14), 2, Dim);
		Ink.Box(FVector2f(ColumnLeft + 2, Y + 2), FVector2f((ColumnWidth - 4) * View.Path, 10), Phosphor::Green);
		Y += 14 + 44;

		// Туман сбил курс: красная плашка мигает.
		if (View.bLost && View.bBlink)
		{
			Ink.Box(FVector2f(ColumnLeft, Y), FVector2f(ColumnWidth, 64), Phosphor::Red);
			const float Width = MeasureText(View.LostLabel, EFont::MonoBold, LostFont);
			Over.Text(View.LostLabel, FVector2f(ColumnLeft + (ColumnWidth - Width) / 2, Y + 10.4f), EFont::MonoBold, LostFont, Phosphor::Ink);
		}

		PaintTubeGlass(FPainter{ Out, Geometry, Layer + 3 }, Size);
		return Layer + 3;
	}

private:
	FScopeView View;
};

ACourseScreen::ACourseScreen()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ACourseScreen::BeginPlay()
{
	Super::BeginPlay();
	Ship = GetWorld()->GetSubsystem<UShipState>();
	Director = GetWorld()->GetSubsystem<UWatchDirector>();

	// Рамка из чернёной стали с латунными винтами по углам и серединам сторон.
	AddPart(this, RootComponent, FVector(ScreenCenter, PadTop), PartShapes::Frame(ScreenSize, FrameWidth, FrameHeight), Finishes::Black);
	FPartMesh Screws;
	const FVector2D Half = ScreenSize / 2 + FVector2D(FrameWidth / 2);
	for (const FVector2D Corner : { FVector2D(1, 1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(-1, -1), FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1) })
	{
		Screws.Add(PartShapes::Disc(0.4, 0.12, 0.06, 0.08, 16), FTransform(FVector(Corner * Half, FrameHeight)));
	}
	AddPartMesh(this, RootComponent, FVector(ScreenCenter, PadTop), Screws, Finishes::Brass);

	// Стекло экрана — виджет, как надпись (UPanelText): смотрит вдоль своей оси X — к игроку, верх — вверх по панели.
	Scope = SNew(SCourseScope);
	Screen = NewObject<UWidgetComponent>(this);
	Screen->SetupAttachment(RootComponent);
	Screen->SetRelativeLocationAndRotation(FVector(ScreenCenter, GlassZ), FRotationMatrix::MakeFromXZ(FVector::UpVector, FVector::ForwardVector).Rotator());
	Screen->SetRelativeScale3D(FVector(1.0 / PixelsPerCm));
	Screen->SetDrawSize(FVector2D(ScreenSize.Y, ScreenSize.X) * PixelsPerCm);
	Screen->SetBlendMode(EWidgetBlendMode::Opaque);
	Screen->SetCastShadow(false);
	Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Screen->SetRedrawTime(RedrawSeconds);
	Screen->SetSlateWidget(Scope);
	Screen->RegisterComponent();

	// Карточка трафарета под экраном: на кадре её нет, по ней PSX оставляет экран чётким.
	if (UStaticMeshComponent* Card = AddBasicShape(this, RootComponent, NAME_None, TEXT("Cube"), FVector(ScreenCenter, GlassZ), FVector(ScreenSize, 0.1), FLinearColor::Black))
	{
		Card->SetRenderInMainPass(false);
		Card->SetRenderInDepthPass(false);
		Card->SetRenderCustomDepth(true);
		Card->SetCustomDepthStencilValue(TextStencil);
		Card->SetCastShadow(false);
		Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void ACourseScreen::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Screen)
	{
		UPanelText::Shimmer(Screen, CourseShimmerPhase);  // люминофор дышит яркостью, как экраны «Эфира»
	}

	const FLabelData& Labels = GetLabels();
	FScopeView View;
	View.HeadingLabel = Labels.Heading;
	View.OnPointLabel = Labels.CourseOnPoint;
	View.TakenLabel = Labels.CourseTaken;
	View.SignalLabel = Labels.CourseSignal;
	View.DriftLabel = Labels.Drift;
	View.PathLabel = Labels.Path;
	View.LostLabel = Labels.CourseLost;
	View.Path = FMath::Clamp(Director->GetPathShare(), 0.f, 1.f);

	// Метки: курсы вахты, которые известны (объявлены утром или взят пеленг сигнала). Других пеленгов нет: пеленг есть
	// только у сигнала, который ведёт к своей точке (задача 28).
	for (int32 Index = 0; const FRouteData* Route = Director->GetCourseRoute(Index); ++Index)
	{
		if (!Director->KnowsCourse(*Route))
		{
			continue;
		}
		FScopeMark Mark;
		Mark.Bearing = Director->GetCourseBearing(*Route);
		Mark.bSignal = !Route->SignalId.IsEmpty();
		Mark.bChosen = Ship->GetCourse() == Route->Id;
		View.Marks.Add(Mark);
	}

	// Ручка курса и что под ней. Курс только что принят — от его метки расходится круг (по настоящему времени).
	View.Dial = Director->GetDialBearing();
	const FRouteData* DialRoute = Director->GetDialRoute();
	View.DialOn = !DialRoute ? EDialOn::Nothing
		: (Ship->GetCourse() == DialRoute->Id ? EDialOn::Taken : (Director->CanAcceptCourse() ? EDialOn::Point : EDialOn::Locked));
	if (Ship->GetCourse() != TakenCourse)
	{
		TakenCourse = Ship->GetCourse();
		TakenLeft = TakenCourse.IsEmpty() ? 0.f : TakenSeconds;
	}
	TakenLeft = FMath::Max(TakenLeft - FApp::GetDeltaTime(), 0.f);
	View.TakenShare = TakenLeft / TakenSeconds;

	// Нос на ходу доворачивает к выбранному курсу — по времени игры, как идёт само судно.
	const FRouteData* Chosen = nullptr;
	for (int32 Index = 0; const FRouteData* Route = Director->GetCourseRoute(Index); ++Index)
	{
		Chosen = Ship->GetCourse() == Route->Id ? Route : Chosen;
	}
	if (Chosen && Director->IsMoving())
	{
		const float Turn = FMath::FindDeltaAngleDegrees(Heading, float(Director->GetCourseBearing(*Chosen)));
		Heading = float(FRotator::ClampAxis(Heading + FMath::Clamp(Turn, -TurnDegreesPerSecond * DeltaSeconds, TurnDegreesPerSecond * DeltaSeconds)));
	}

	// Туман: нос рыскает двумя некратными колебаниями, размах — от дрейфа сигналов.
	const double Now = GetWorld()->GetRealTimeSeconds();
	View.Drift = Ship->IsFog() ? DriftPerMultiplier * Ship->GetDriftMultiplier() : 0.f;
	View.Heading = Heading + View.Drift * float(0.6 * FMath::Sin(Now * 0.7) + 0.4 * FMath::Sin(Now * 1.9));
	View.Sweep = float(FMath::Fmod(Now, double(SweepSeconds)) / SweepSeconds * 360);
	View.bLost = Director->IsCourseLost();
	View.bBlink = FMath::Fmod(Now, 2. * BlinkSeconds) < BlinkSeconds;
	Scope->SetView(MoveTemp(View));
}
