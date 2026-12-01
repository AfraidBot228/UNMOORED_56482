#include "Instruments/RadioScreens.h"

#include "Bridge/PanelText.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/StaticMeshComponent.h"
#include "Data/GameData.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Instruments/InstrumentParts.h"
#include "Misc/App.h"
#include "Radio/RadioSystem.h"
#include "Rendering/DrawElements.h"
#include "UI/Painter.h"
#include "Unmoored.h"
#include "Widgets/SLeafWidget.h"

namespace
{
	// Большой монитор повёрнут к глазам игрока: от плоскости панели на столько градусов к нему (глаз в 1,1 м, панель под 36°).
	const double FaceTiltDegrees = 34;

	// Модель в осях Face: перед модели (её Y) — к игроку (Z экрана), верх (её Z) — вверх по экрану (X), её X — вправо (Y).
	const FRotator ModelToFace = FMatrix(FVector(0, 1, 0), FVector(0, 0, 1), FVector(1, 0, 0), FVector::ZeroVector).Rotator();

	// Стекло экранов — в чернёной рамке с латунными винтами по углам (как у экрана курса); рамка на столько выше стекла.
	const double BezelWidth = 1.4;
	const double BezelHeight = 0.35;
	const double GlassDepth = 0.25;
	const double PadTop = 0.5;     // лицо подложки

	// Экраны ручек — над ними (подложка PadScreens): длина волны слева, амплитуда справа. Они повёрнуты к глазам, как
	// большой монитор (AddScreenFace): на наклонной панели экран слева от взгляда перекашивал бы волну. Окно над столом
	// они не закрывают — верх экрана ниже линии взгляда на подоконник. Корпус позади экрана уходит в стол.
	const FVector2D TuningFeet[RadioKnobCount] = { FVector2D(21, -42), FVector2D(21, 0) };  // середина нижней кромки, оси панели
	const FVector2D TuningSize(25, 38);        // высота и ширина стекла
	const double TuningPixelsPerCm = 24;      // экран — 912 x 600 точек
	const double HousingDepth = 10;           // корпус за экраном

	// Монитор приёма — плоский, заподлицо в панели между ручками внизу (подложка PadRadioRow): он мал и близко к середине,
	// перекоса не видно. Рисунок экрана — 516 x 418 точек (SProgressScreen).
	const FVector2D ProgressCenter(10.5, -21);
	const FVector2D ProgressSize(14.6, 18);    // высота и ширина стекла
	const FVector2D ProgressPixels(516, 418);

	// Волны на экранах ручек: координаты экрана от -1 до 1, Y вверх. Позади — бледная волна-цель, поверх — волна ручки.
	const int32 WavePoints = 120;
	const double WaveHeight = 0.5;              // высота волны-цели
	const double ClipLevel = 0.9;               // выше волна срезается краем экрана: перегруз
	const double MinCycles = 1.5;               // столько периодов на экране у длинной волны (ручка в конце шкалы)
	const double MaxCycles = 6;                 // и у короткой (в начале)
	const double StretchPerDivision = 0.05;     // длина волны не та на деление — волна ручки длиннее или короче в 2^(0,05·...) раза
	const double AmplitudeCycles = 2.5;         // на экране амплитуды период один: меняется только высота
	const double LevelPerDivision = 0.09;       // амплитуда не та на деление — волна выше или ниже в 2^(0,09·...) раза
	const double ScrollCyclesPerSecond = 0.25;  // обе волны медленно бегут вбок: экран живой
	const double NoiseLevel = 0.35;             // дрожь волны в шуме: чем хуже слышно, тем сильнее
	const double SteadyNoise = 0.012;           // волна, легшая на цель, чуть дышит
	const double FaintShare = 0.25;             // сигнала не слышно: волна ручки тонет в шуме на четверти высоты
	const double BrokenFlashSeconds = 0.8;
	const double RedrawSeconds = 1.0 / 30;      // экраны ручек — текстуры: волна бежит плавно и при 30 перерисовках в секунду
	const float NameFont = 52.f;                // чья ручка — в левом верхнем углу, точки экрана
	const float MatchFont = 64.f;               // «СОВПАДАЕТ» — в правом нижнем
	const double ShiftPulseSeconds = 0.8;       // сдвиг: «СДВИГ» и призрак новой цели мягко пульсируют, без вспышек
	const float ChevronWidth = 20.f;            // стрелки у «СДВИГ» — куда вести ручку, точки экрана
	const float ChevronGap = 12.f;
	const double DeadLevel = 0.3;               // эфир пуст: вместо волны — помехи до этой высоты
	const int32 DeadSpecks = 60;                // и «снег» по экрану
	const FVector2f SpeckSize(14.f, 6.f);       // мельче под PSX пропадает

	// Монитор приёма: точки его экрана.
	const int32 RingCells = 24;
	const FVector2f RingCenter(258.f, 150.f);
	const float RingRadius = 104.f;
	const float RingWidth = 28.f;
	const float NumberFont = 104.f;
	const float StatusTop = 288.f;
	const float StatusFont = 36.f;
	const float StatusLine = 37.4f;
	const float BearingFont = 40.f;
	const float PlateSide = 96.f;                // плашка «принято» — на столько от краёв экрана
	const float DotAscent = 0.882f;              // верх строки точечного шрифта над базовой линией, в кеглях
	const double ScanCellsPerSecond = 5;         // так бежит знакоместо поиска
	const FLinearColor TubeBack(0.0021f, 0.0080f, 0.0052f);
	const FLinearColor RingOff(0.0116f, 0.0685f, 0.0296f);

	const FLinearColor ScreenOff(0.004f, 0.005f, 0.005f);
	const FLinearColor Grid(0.03f, 0.10f, 0.06f);
	const FLinearColor TraceNear(0.25f, 0.80f, 0.35f);
	const FLinearColor TraceMatched(0.55f, 1.00f, 0.60f);
	const FLinearColor TraceBroken(1.00f, 0.45f, 0.15f);
	const FLinearColor TraceDead(0.10f, 0.32f, 0.15f);           // помехи пустого эфира — тусклее любой волны
	const FLinearColor TargetGlow(0.035f, 0.15f, 0.08f, 0.55f);  // бледная волна-цель: широкая и тусклая, позади

	FPaintGeometry Whole(const FGeometry& Geometry)
	{
		return Geometry.ToPaintGeometry();
	}

	// Чернёная рамка экрана с латунными винтами по углам (как у экрана курса). Center — середина стекла на лице, где
	// стоит рамка (оси Parent: X вверх, Y вправо, Z к игроку); стекло — чуть глубже верха рамки, его ставит прибор.
	void AddBezel(AActor* Owner, USceneComponent* Parent, const FVector& Center, const FVector2D& Size)
	{
		AddPart(Owner, Parent, Center, PartShapes::Frame(Size, BezelWidth, BezelHeight), Finishes::Black);
		FPartMesh Screws;
		const FVector2D Half = Size / 2 + FVector2D(BezelWidth / 2);
		for (const FVector2D Corner : { FVector2D(1, 1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(-1, -1) })
		{
			Screws.Add(PartShapes::Disc(0.35, 0.12, 0.06, 0.08, 16), FTransform(FVector(Corner * Half, BezelHeight)));
		}
		AddPartMesh(Owner, Parent, Center, Screws, Finishes::Brass);
	}
}

USceneComponent* AddScreenFace(AActor* Owner, const FVector& Foot)
{
	USceneComponent* Face = NewObject<USceneComponent>(Owner);
	Face->SetupAttachment(Owner->GetRootComponent());
	Face->SetRelativeLocationAndRotation(Foot, FRotator(FaceTiltDegrees, 0, 0));
	Face->RegisterComponent();
	return Face;
}

UStaticMeshComponent* AddScreenModel(AActor* Owner, USceneComponent* Face, const TCHAR* Path, double Scale)
{
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
	if (!Mesh)
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Prop %s skipped: the model was not found"), Path);
		return nullptr;
	}
	UStaticMeshComponent* Model = NewObject<UStaticMeshComponent>(Owner);
	Model->SetStaticMesh(Mesh);
	Model->SetupAttachment(Face);
	Model->SetRelativeRotation(ModelToFace);
	Model->SetRelativeScale3D(FVector(Scale));
	Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Model->SetCastShadow(false);
	Model->RegisterComponent();
	return Model;
}

// Экран ручки приёмника — голос «Люминофор»: сетка, бледная волна-цель, поверх неё волна ручки со свечением,
// в углах — чья это ручка и «СОВПАДАЕТ». Точки волн задаёт прибор.
class STuningScreen : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(STuningScreen) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&) {}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(TuningSize.Y, TuningSize.X) * TuningPixelsPerCm; }

	bool bOn = false;
	FString Name;               // чья ручка: «ВОЛНА» или «АМПЛИТУДА»
	FString Match;              // «СОВПАДАЕТ»: волна ручки легла на цель; пусто — нет
	TArray<FVector2D> Target;   // бледная волна-цель; пусто — цели не слышно
	float TargetShare = 1;      // насколько она видна
	TArray<FVector2D> Wave;     // волна ручки, X и Y от -1 до 1
	FLinearColor Color = TraceNear;
	TArray<FVector2D> Ghost;    // куда уйдёт волна-цель при сдвиге; пусто — сдвига нет
	FString Shift;              // «СДВИГ» со стрелками — куда вести ручку; пусто — сдвига нет
	bool bShiftRight = true;
	float ShiftGlow = 1;        // пульс надписи и призрака
	FString Dead;               // «ЭФИР ПУСТ»: в эфире нечего ловить — вместо волн помехи; пусто — эфир не пуст
	TArray<FVector2D> Snow;     // «снег» помех, X и Y от -1 до 1

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
	{
		const FVector2f Size = Geometry.GetLocalSize();
		const FPainter Ink{ Out, Geometry, Layer };
		Ink.Box(FVector2f::ZeroVector, Size, bOn ? TubeBack : ScreenOff);
		if (!bOn)
		{
			return Layer;
		}
		const auto ToScreen = [&Size](const TArray<FVector2D>& Wave)
		{
			TArray<FVector2f> Points;
			for (const FVector2D& Point : Wave)
			{
				Points.Add(FVector2f(Size.X * float(Point.X + 1) / 2, Size.Y * float(1 - Point.Y) / 2));
			}
			return Points;
		};

		// Сетка: десять делений по ширине, шесть по высоте; средняя линия ярче.
		const FPainter Lines = Ink.OnLayer(1);
		for (int32 Line = 1; Line < 10; ++Line)
		{
			Lines.Line({ FVector2f(Size.X * Line / 10, 0), FVector2f(Size.X * Line / 10, Size.Y) }, Grid, 1.f);
		}
		for (int32 Line = 1; Line < 6; ++Line)
		{
			Lines.Line({ FVector2f(0, Size.Y * Line / 6), FVector2f(Size.X, Size.Y * Line / 6) }, Line == 3 ? Grid * 2.f : Grid, 1.f);
		}

		// Волна-цель — широкая и бледная, позади; волна ручки — свечение люминофора и тонкая яркая линия поверх.
		// Перед сдвигом позади — ещё янтарный призрак: туда уйдёт цель.
		if (!Target.IsEmpty())
		{
			Ink.OnLayer(2).Line(ToScreen(Target), TargetGlow * FLinearColor(1, 1, 1, TargetShare), 7.f);
		}
		if (!Ghost.IsEmpty())
		{
			Ink.OnLayer(2).Line(ToScreen(Ghost), Phosphor::Amber * FLinearColor(1, 1, 1, 0.7f * ShiftGlow), 4.f);
		}
		// Пустой эфир: «снег» по всему экрану.
		for (const FVector2D& Speck : Snow)
		{
			Ink.OnLayer(2).Box(FVector2f(Size.X * float(Speck.X + 1) / 2, Size.Y * float(1 - Speck.Y) / 2), SpeckSize, TraceDead);
		}
		const TArray<FVector2f> Trace = ToScreen(Wave);
		Ink.OnLayer(3).Line(Trace, Color * FLinearColor(1, 1, 1, 0.25f), 8.f);
		Ink.OnLayer(4).Line(Trace, Color, 2.5f);

		const FPainter Label = Ink.OnLayer(5);
		Label.Text(Name, FVector2f(22, 12), EFont::Dot, NameFont, Phosphor::Dim, 80);
		const FString& Corner = Dead.IsEmpty() ? Match : Dead;
		if (!Corner.IsEmpty())
		{
			const float Width = MeasureText(Corner, EFont::Dot, MatchFont, 80);
			Label.Text(Corner, FVector2f(Size.X - 26 - Width, Size.Y - 18 - MatchFont), EFont::Dot, MatchFont, Dead.IsEmpty() ? Phosphor::Green : Phosphor::Dim, 80);
		}
		// «СДВИГ» в правом верхнем углу, стрелки — с той стороны, куда вести ручку.
		if (!Shift.IsEmpty())
		{
			const FLinearColor Glow = Phosphor::Amber * FLinearColor(1, 1, 1, ShiftGlow);
			const float Width = MeasureText(Shift, EFont::Dot, NameFont, 80);
			const float Arrows = 2 * ChevronWidth + ChevronGap;
			const float Right = Size.X - 26;
			const float TextX = bShiftRight ? Right - Arrows - ChevronGap - Width : Right - Width;
			const float ArrowX = bShiftRight ? Right - Arrows : TextX - ChevronGap - Arrows;
			const float Middle = 12 + NameFont * 0.5f;
			const float Half = NameFont * 0.3f;
			Label.Text(Shift, FVector2f(TextX, 12), EFont::Dot, NameFont, Glow, 80);
			for (int32 Chevron = 0; Chevron < 2; ++Chevron)
			{
				const float From = ArrowX + Chevron * (ChevronWidth + ChevronGap);
				const float Tip = bShiftRight ? From + ChevronWidth : From;
				const float Back = bShiftRight ? From : From + ChevronWidth;
				Label.Line({ FVector2f(Back, Middle - Half), FVector2f(Tip, Middle), FVector2f(Back, Middle + Half) }, Glow, 5.f);
			}
		}
		PaintTubeGlass(Ink.OnLayer(6), Size);
		return Layer + 6;
	}
};

// Каким цветом монитор приёма пишет строку состояния.
enum class EProgressTone : uint8
{
	Dim,    // эфир пуст
	Green,  // идёт приём
	Amber,  // требует внимания: сигнал рядом
	Red,    // беда: нет заряда, срыв
	Plate,  // принято: тёмным по светящейся плашке
};

// Экран монитора приёма — голос «Люминофор»: круг из 24 знакомест заполняется по мере расшифровки, в нём проценты,
// под ним строка состояния и пеленг. Пока приёмник ищет сигнал, по кругу бежит одно тусклое знакоместо.
// Размеры — точки экрана (516 x 418).
class SProgressScreen : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SProgressScreen) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&) {}
	virtual FVector2D ComputeDesiredSize(float) const override { return ProgressPixels; }

	bool bOn = false;
	int32 Lit = 0;               // сколько знакомест круга горит
	int32 Scan = INDEX_NONE;     // бегущее знакоместо поиска; INDEX_NONE — не ищет
	int32 Percent = 0;
	bool bIdle = false;          // сигнала нет: вместо процентов — прочерк
	FString Status;
	FString Bearing;             // «ПЕЛЕНГ 214°»; пусто — пеленга нет
	EProgressTone Tone = EProgressTone::Dim;

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
	{
		const FVector2f Size = Geometry.GetLocalSize();
		const FSlateRoundedBoxBrush Back(FLinearColor::White, Size.Y * 0.08f);
		FSlateDrawElement::MakeBox(Out, Layer, Whole(Geometry), &Back, ESlateDrawEffect::None, bOn ? TubeBack : ScreenOff);
		if (!bOn)
		{
			return Layer;
		}
		const FPainter Ink{ Out, Geometry, Layer + 1 };
		const FPainter Over{ Out, Geometry, Layer + 2 };
		const float Middle = Size.X / 2;

		// Круг: знакоместо — дуга в 11 градусов, между соседними — просвет.
		for (int32 Cell = 0; Cell < RingCells; ++Cell)
		{
			const float From = Cell * 360.f / RingCells;
			Ink.Arc(RingCenter, RingRadius - RingWidth / 2, RingRadius + RingWidth / 2, From + 2, From + 13,
				Cell < Lit ? Phosphor::Green : (Cell == Scan ? Phosphor::Dim : RingOff));
		}

		// Проценты в круге: крупные цифры с круглой точкой, знак процента вдвое мельче.
		const float NumberBase = 183.2f;
		if (bIdle && Lit == 0)
		{
			const float Width = MeasureText(TEXT("--"), EFont::DotRound, NumberFont);
			Ink.Text(TEXT("--"), FVector2f(Middle - Width / 2, NumberBase - DotAscent * NumberFont), EFont::DotRound, NumberFont, Phosphor::Dim);
		}
		else
		{
			const FString Number = FString::FromInt(Percent);
			const float NumberWidth = MeasureText(Number, EFont::DotRound, NumberFont);
			const float SignWidth = MeasureText(TEXT("%"), EFont::DotRound, NumberFont / 2);
			const float X = Middle - (NumberWidth + 4 + SignWidth) / 2;
			Ink.Text(Number, FVector2f(X, NumberBase - DotAscent * NumberFont), EFont::DotRound, NumberFont, Phosphor::Green);
			Ink.Text(TEXT("%"), FVector2f(X + NumberWidth + 4, NumberBase - DotAscent * NumberFont / 2), EFont::DotRound, NumberFont / 2, Phosphor::Green);
		}

		// Строка состояния: длинная рвётся после тире. «Принято» — тёмным по светящейся плашке.
		TArray<FString> Lines;
		Status.Replace(TEXT(" — "), TEXT(" —\n")).ParseIntoArray(Lines, TEXT("\n"));
		const FLinearColor Tones[] = { Phosphor::Dim, Phosphor::Green, Phosphor::Amber, Phosphor::Red, Phosphor::Ink };
		float Y = StatusTop;
		if (Tone == EProgressTone::Plate)
		{
			Ink.Box(FVector2f(PlateSide, Y), FVector2f(Size.X - 2 * PlateSide, StatusLine * Lines.Num() + 8), Phosphor::Green);
			Y += 5;
		}
		for (const FString& Line : Lines)
		{
			const float Width = MeasureText(Line, EFont::Dot, StatusFont, 80);
			Over.Text(Line, FVector2f(Middle - Width / 2, Y - 1.4f), EFont::Dot, StatusFont, Tones[int32(Tone)], 80);
			Y += StatusLine;
		}
		if (!Bearing.IsEmpty())
		{
			const float Width = MeasureText(Bearing, EFont::Dot, BearingFont, 80);
			Ink.Text(Bearing, FVector2f(Middle - Width / 2, Y + (Tone == EProgressTone::Plate ? 7.f : 1.7f)), EFont::Dot, BearingFont, Phosphor::Amber, 80);
		}
		PaintTubeGlass(FPainter{ Out, Geometry, Layer + 3 }, Size);
		return Layer + 3;
	}
};

ATuningScreen::ATuningScreen()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ATuningScreen::BeginPlay()
{
	Super::BeginPlay();
	Radio = GetWorld()->GetSubsystem<URadioSystem>();

	USceneComponent* Face = AddScreenFace(this, FVector(TuningFeet[int32(Knob)], PadTop));
	const FVector Center(BezelWidth + TuningSize.X / 2, 0, 0);
	AddPart(this, Face, FVector(Center.X, 0, -HousingDepth), PartShapes::Plate(TuningSize + FVector2D(2 * BezelWidth), HousingDepth, 1.2, 0.4), Finishes::Black);
	AddBezel(this, Face, Center, TuningSize);
	Trace = SNew(STuningScreen);
	Trace->Name = Knob == ERadioKnob::Wave ? GetLabels().RadioWave : GetLabels().RadioAmplitude;
	Screen = UPanelText::AddWidget(this, Face, Center + FVector(0, 0, BezelHeight - GlassDepth), TuningSize, Trace.ToSharedRef(), FRotator::ZeroRotator, TuningPixelsPerCm);
	Screen->ShimmerAsScreen();
	Radio->OnReceptionBroken.AddWeakLambda(this, [this]() { BrokenAt = Time; });
}

void ATuningScreen::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Экран живёт по настоящему времени, как все детали: ускорение времени для кадров его не дёргает.
	const double Delta = FApp::GetDeltaTime();
	Time += Delta;
	Phase += ScrollCyclesPerSecond * Delta;
	const bool bOn = Radio->GetStatus() != ERadioStatus::NoPower;
	if (!bOn)
	{
		if (Trace->bOn)
		{
			Trace->bOn = false;
			Screen->RequestRedraw();
		}
		return;
	}
	if (Time - DrawnAt < RedrawSeconds)
	{
		return;
	}
	DrawnAt = Time;
	Trace->bOn = true;
	Trace->Target.Reset();
	Trace->Wave.Reset();
	Trace->Ghost.Reset();
	Trace->Shift.Reset();
	Trace->Snow.Reset();
	Trace->Dead.Reset();

	// В эфире этой вахты ловить больше нечего (нужное принято, других сигналов нет): на обоих экранах помехи, без цели.
	if (Radio->IsAirEmpty())
	{
		for (int32 Index = 0; Index < WavePoints; ++Index)
		{
			Trace->Wave.Add(FVector2D(-1 + 2.0 * Index / (WavePoints - 1), FMath::FRandRange(-DeadLevel, DeadLevel)));
		}
		for (int32 Index = 0; Index < DeadSpecks; ++Index)
		{
			Trace->Snow.Add(FVector2D(FMath::FRandRange(-1.0, 1.0), FMath::FRandRange(-1.0, 1.0)));
		}
		Trace->Dead = GetLabels().RadioDead;
		Trace->Match.Reset();
		Trace->Color = TraceDead;
		Screen->RequestRedraw();
		return;
	}

	// Длина волны: цель видна, пока сигнал слышно, и тем ярче, чем он ближе; волна ручки длиннее или короче её.
	// Не слышно — волна ручки (её длина — по положению на шкале) тонет в шуме. Амплитуда: цель — у сигнала, который ловят (у каждого своя), видна всегда,
	// волна ручки выше или ниже неё. Ручка на цели — волна ложится на цель ровно.
	const FBalanceData& Balance = GetBalance();
	const bool bWave = Knob == ERadioKnob::Wave;
	const bool bMatched = Radio->IsKnobOnSignal(Knob);
	const double Offset = bMatched ? 0.0 : Radio->GetSignalOffset(Knob);
	const double Clarity = bWave ? Radio->GetClarity() : 1.0;
	const auto CyclesAt = [&Balance](double Position) { return FMath::Lerp(MaxCycles, MinCycles, (Position - Balance.ScaleMin) / (Balance.ScaleMax - Balance.ScaleMin)); };
	double TargetCycles = AmplitudeCycles;
	double Cycles = AmplitudeCycles;
	double Height = WaveHeight;
	if (bWave)
	{
		TargetCycles = CyclesAt(Radio->GetTarget(ERadioKnob::Wave));
		Cycles = Clarity > 0 ? TargetCycles * FMath::Pow(2.0, -Offset * StretchPerDivision) : CyclesAt(Radio->GetKnobPosition(ERadioKnob::Wave));
		Height *= FMath::Max(Clarity, FaintShare);
	}
	else
	{
		Height *= FMath::Pow(2.0, Offset * LevelPerDivision);
	}
	const double Noise = bMatched ? SteadyNoise : NoiseLevel * (1 - Clarity) + 0.03;

	// Сдвиг цели длины волны: заранее виден янтарный призрак — туда она уйдёт, — и «СДВИГ» со стрелками, куда вести ручку.
	const double ShiftLeft = bWave ? Radio->GetShiftLeft() : 0.0;
	const double GhostCycles = CyclesAt(Radio->GetTarget(ERadioKnob::Wave) + ShiftLeft);
	if (ShiftLeft != 0)
	{
		Trace->Shift = GetLabels().RadioShift;
		Trace->bShiftRight = ShiftLeft > 0;
		Trace->ShiftGlow = float(0.7 + 0.3 * FMath::Cos(2 * PI * Time / ShiftPulseSeconds));
	}

	// Волны совпадают посередине экрана и расходятся к краям: так видно, на сколько волна ручки длиннее или короче.
	for (int32 Index = 0; Index < WavePoints; ++Index)
	{
		const double X = -1 + 2.0 * Index / (WavePoints - 1);
		Trace->Target.Add(FVector2D(X, WaveHeight * FMath::Sin(2 * PI * (X / 2 * TargetCycles - Phase))));
		const double Y = Height * FMath::Sin(2 * PI * (X / 2 * Cycles - Phase)) + FMath::FRandRange(-Noise, Noise);
		Trace->Wave.Add(FVector2D(X, FMath::Clamp(Y, -ClipLevel, ClipLevel)));
		if (ShiftLeft != 0)
		{
			Trace->Ghost.Add(FVector2D(X, WaveHeight * FMath::Sin(2 * PI * (X / 2 * GhostCycles - Phase))));
		}
	}
	if (bWave && Clarity <= 0)
	{
		Trace->Target.Reset();
	}
	Trace->TargetShare = float(Clarity);
	Trace->Match = bMatched ? GetLabels().RadioMatch : FString();
	Trace->Color = Time - BrokenAt < BrokenFlashSeconds ? TraceBroken : (bMatched ? TraceMatched : TraceNear);
	Screen->RequestRedraw();
}

AProgressMonitor::AProgressMonitor()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AProgressMonitor::BeginPlay()
{
	Super::BeginPlay();
	Radio = GetWorld()->GetSubsystem<URadioSystem>();

	AddBezel(this, RootComponent, FVector(ProgressCenter, PadTop), ProgressSize);
	Pie = SNew(SProgressScreen);
	Screen = UPanelText::AddWidget(this, RootComponent, FVector(ProgressCenter, PadTop + BezelHeight - GlassDepth), ProgressSize, Pie.ToSharedRef(),
		FRotator::ZeroRotator, ProgressPixels.X / ProgressSize.Y);
	Screen->ShimmerAsScreen();
	Radio->OnReceptionBroken.AddWeakLambda(this, [this]() { BrokenAt = GetWorld()->GetRealTimeSeconds(); });
}

void AProgressMonitor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Перерисовка только когда что-то изменилось: экран — текстура, её незачем рисовать каждый кадр.
	const double Now = GetWorld()->GetRealTimeSeconds();
	const ERadioStatus State = Radio->GetStatus();
	const bool bBroken = Now - BrokenAt < BrokenFlashSeconds * 2;
	const bool bOn = State != ERadioStatus::NoPower;
	const bool bIdle = State == ERadioStatus::Noise || State == ERadioStatus::Near;
	const FLabelData& Labels = GetLabels();
	const FString Status = bBroken ? Labels.StatusBroken : GetStatusLine();
	const FString Bearing = Radio->GetBearing() >= 0 && !bIdle && !bBroken ? FString::Printf(TEXT("%s %03d°"), *Labels.Bearing, Radio->GetBearing()) : FString();
	const int32 Lit = FMath::RoundToInt32(Radio->GetProgress() * RingCells);
	const int32 Scan = bIdle ? FMath::FloorToInt32(Now * ScanCellsPerSecond) % RingCells : INDEX_NONE;
	const int32 Percent = FMath::FloorToInt32(Radio->GetProgress() * 100);
	if (bOn == Pie->bOn && Lit == Pie->Lit && Scan == Pie->Scan && Percent == Pie->Percent && Status == Pie->Status && Bearing == Pie->Bearing)
	{
		return;
	}
	Pie->bOn = bOn;
	Pie->Lit = Lit;
	Pie->Scan = Scan;
	Pie->Percent = Percent;
	Pie->bIdle = bIdle;
	Pie->Status = Status;
	Pie->Bearing = Bearing;
	Pie->Tone = GetTone(State, bBroken);
	Screen->RequestRedraw();
}

EProgressTone AProgressMonitor::GetTone(ERadioStatus State, bool bBroken)
{
	if (bBroken)
	{
		return EProgressTone::Red;
	}
	switch (State)
	{
	case ERadioStatus::Decoding:      return EProgressTone::Green;
	case ERadioStatus::Received:      return EProgressTone::Plate;
	case ERadioStatus::NoCharge:      return EProgressTone::Red;
	case ERadioStatus::Near:          return EProgressTone::Amber;
	default:                          return EProgressTone::Dim;
	}
}

FString AProgressMonitor::GetStatusLine() const
{
	const FLabelData& Labels = GetLabels();
	switch (Radio->GetStatus())
	{
	case ERadioStatus::Near:          return Labels.StatusNear;
	case ERadioStatus::Decoding:      return Labels.StatusDecoding;
	case ERadioStatus::NoCharge:      return Labels.StatusNoCharge;
	case ERadioStatus::Received:      return Labels.StatusReceived;
	default:                          return Labels.StatusNoise;
	}
}
