#include "Menu/PauseDevice.h"

#include "Bridge/BridgePawn.h"
#include "Bridge/BridgeShapes.h"
#include "Bridge/PanelText.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Instruments/InstrumentParts.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Sound/CabinSound.h"
#include "UI/InterfaceStyle.h"
#include "UI/MenuPage.h"
#include "UI/Painter.h"
#include "UI/PixelCursor.h"
#include "Unmoored.h"
#include "Widgets/SLeafWidget.h"

namespace
{
	// Трафарет прибора: серость паузы (M_PauseGrey) оставляет его цветным. То же число — DEVICE_STENCIL
	// в Tools/create_materials.py (1 — надписи панелей, 2–4 — обводка приборов, 5 — глаза монстра).
	const int32 DeviceStencil = 6;

	// Корпус — в сантиметрах самого прибора: X — вверх, Y — вправо, Z — к игроку; ноль — середина лицевой стороны.
	const FVector2D BodySize(16.4, 29.6);
	const double BodyDepth = 4.2;
	const double BodyCorner = 1.6;
	const double BodyChamfer = 0.5;
	const FVector2D BumperSize(3.2, 3.2);     // резиновые углы: чуть выступают за корпус со всех сторон
	const FVector2D BumperAt(6.9, 13.5);
	const double BumperDepth = 4.9;
	const double BumperProud = 0.35;
	const FVector2D GripSize(8.2, 0.9);       // резиновые накладки по бокам, под пальцы
	const double GripAt = 14.75;

	// ЖК: стекло в чернёной рамке. Точки стекла — макет его страниц (LcdPixels).
	const FVector2D LcdCenter(0.3, 4.4);
	const FVector2D LcdSize(10.08, 14.4);     // высота и ширина стекла
	const FVector2f LcdPixels(600, 420);
	const double BezelWidth = 0.7;
	const double BezelHeight = 0.4;
	const double GlassZ = 0.06;

	// Кнопки — столбцом слева: резиновые колпачки в чёрных гнёздах, у каждой слева лампа (горит, пока курсор на кнопке).
	const int32 ButtonCount = 3;
	const EMenuItem ButtonItems[ButtonCount] = { EMenuItem::Resume, EMenuItem::Settings, EMenuItem::Leave };
	const double ButtonX[ButtonCount] = { 3.7, 0.2, -3.3 };
	const double ButtonY = -8.0;
	const FVector2D CapSize(2.9, 7.0);
	const double CapHeight = 0.6;
	const double CapTravel = 0.3;             // настолько колпачок уходит в гнездо
	const double CapReach = 0.15;             // курсор ловит кнопку чуть шире колпачка
	const double LampY = -12.35;
	const float CapTextPixels = 19.f;         // в точках надписи: 24 на сантиметр

	// Цвета колпачков, надписей и ламп, шрифт и скорости клавиш — общие с кнопками главного меню (RubberKey в UI/InterfaceStyle).
	const FFinish Rubber{ FLinearColor(0.022f, 0.024f, 0.023f), 0.92f };
	const FFinish CapRubber{ RubberKey::Cap, 0.85f };
	const FLinearColor PowerOff(0.010f, 0.020f, 0.008f);
	const FLinearColor PowerOn(0.42f, 0.95f, 0.30f);
	const FLinearColor GlassBed(0.012f, 0.016f, 0.010f);  // под стеклом — тёмная подложка

	// Краска корпуса — строка PauseDevice в surfaces.json; повтор скана — на корпусе он мельче, чем на стенах рубки.
	const TCHAR* DeviceMaterialPath = TEXT("/Game/Surfaces/M_Device.M_Device");
	const TCHAR* SurfaceName = TEXT("PauseDevice");
	const double PaintTileCm = 38.0;
	const FFinish PlainBody{ FLinearColor(0.085f, 0.095f, 0.10f), 0.5f };  // нет материала или скана — однотонный

	// Прибор перед камерой. Он уменьшен и стоит у самых глаз — ближе всего, что есть в кабине (камера не подходит
	// к стенам ближе 12 см), поэтому ни во что не упирается. Числа — для угла обзора 90°: при другом (сцена сузила
	// взгляд) прибор уменьшается вместе с кадром и выглядит так же.
	const float DeviceScale = 0.40f;
	const float RestForwardCm = 9.f;
	const float RestUpCm = -0.7f;
	const float RestTiltDegrees = 7.f;        // верх от игрока: на прибор смотрят чуть сверху
	const float RestLeanDegrees = -1.2f;      // держат не по линейке
	const float HiddenForwardCm = 8.2f;
	const float HiddenUpCm = -9.6f;           // под нижним краем кадра
	const float HiddenTiltDegrees = 42.f;
	const float HiddenLeanDegrees = 7.f;

	// Вес и инерция. Подъём — пружина с перелётом: прибор взлетает чуть выше места и оседает; наклон отстаёт.
	const float RiseOmega = 13.f;
	const float RiseDamping = 0.62f;
	const float TiltLagSeconds = 0.05f;
	const float LowerSeconds = 0.30f;
	const float LowerPower = 2.2f;            // опускается с разгоном, как рука с тяжёлой вещью
	// Руки чуть дрожат и дышат: медленный дрейф и мелкая дрожь (см и градусы у камеры).
	const float BreathCm = 0.035f;
	const float BreathSeconds = 4.2f;
	const float DriftCm = 0.03f;
	const float DriftHertz = 0.45f;
	const float TremorCm = 0.007f;
	const float TremorHertz = 6.5f;
	const float TremorDegrees = 0.22f;
	// Нажатая кнопка подаёт корпус назад и поворачивает его нажатым краем от игрока; за курсором он едва поворачивается.
	const float PushCm = 0.13f;
	const float PushTurnDegrees = 1.6f;
	const float PushInSpeed = 26.f;
	const float PushOutSpeed = 9.f;
	const float SwayDegrees = 1.3f;
	const float SwaySpeed = 4.f;
	// Настройки и вопрос о выходе читают ближе: прибор подносят к глазам — он крупнее на NearScale и сдвинут так, что
	// ЖК встаёт у середины кадра (см у камеры).
	const float NearScale = 0.36f;
	const float NearRightCm = -1.5f;
	const float NearUpCm = 0.25f;
	const float NearSpeed = 5.f;

	// ЖК включается: LcdBootAt после Esc начинает, LcdBootSeconds пытается (подсветка мерцает — ключи BootPower,
	// по стеклу мусор, потом строки самопроверки), включился — пошла серость.
	const float LcdBootAt = 0.16f;
	const float LcdBootSeconds = 0.7f;
	const float BootGarbageUntil = 0.5f;      // до этой доли включения на стекле мусор, потом строки самопроверки
	const int32 BootGarbageFrames = 5;        // столько раз мусор сменяется
	const float BootTickAt[] = { 0.02f, 0.5f };  // щелчки реле — на этих долях включения
	struct FPowerKey { float Share; float Power; };
	const FPowerKey BootPower[] = { { 0, 0 }, { 0.08f, 0.5f }, { 0.20f, 0.15f }, { 0.45f, 0.5f }, { 0.56f, 0.2f }, { 0.74f, 0.92f }, { 1, 1 } };
	const TCHAR* BootLines[] = { TEXT("YT-21   ROM 1.04"), TEXT("MEM ......... OK"), TEXT("BAT ......... OK"), TEXT("CLK ....... STOP") };

	// Серость расходится от ЖК и стягивается обратно; радиус — в высотах кадра (дальний угол кадра — около 1,2).
	const float GreySeconds = 1.0f;
	const float GreyRadius = 1.45f;
	const float GreyBackSeconds = 0.4f;
	const float GreyEase = 2.f;               // волна идёт быстро и замедляется к краям кадра

	// Свет прибора — только свой (канал освещения 1, как у воды: лампа кабины туда не светит). Под самой лампой кабины
	// прибор выгорал добела, а в тёмной кабине пропадал; со своим светом он одинаков всегда, и кнопки видны сразу.
	// Канделы малы: до корпуса сантиметры. Ровный холодный свет — сверху слева, зелёный — отсвет подсветки ЖК.
	// Яркость света, стекла ЖК и надписей кнопок идёт с поправкой на экспозицию кадра (ABridgePawn::GetExposureBias).
	const float FillCandelas = 0.030f;
	const FVector FillAt(10, -6, 24);         // цвет — RubberKey::Light: под ним же клавиши главного меню
	const float GlowCandelas = 0.004f;
	const FLinearColor GlowColor(0.55f, 0.95f, 0.35f);
	const FVector GlowAt(0.3, 4.4, 6);
	const float LightRadiusCm = 30.f;
	const float LcdTint = 0.55f;               // стекло ЖК — оливковое, а не салатовое

	// Страница «ПАУЗА» на стекле (точки стекла)
	const float HeadHeight = 44.f;
	const float HeadTextSize = 27.f;
	const float WatchTop = 92.f;
	const float WatchSize = 62.f;
	const float WatchRoom = 330.f;            // шире — название вахты мельче
	const float NoteTop = 176.f;
	const float NoteSize = 26.f;
	const FVector2f CoinCenter(462, 238);
	const float CoinCell = 6.f;               // точка монеты: каждая сторона — 31 на 31 точку (Content/Data/coin.txt)
	const float CoinTurnSeconds = 3.4f;
	const float CoinStepsPerSecond = 14.f;    // монета поворачивается рывками, как на медленном ЖК
	const float MarkLeft = 5.f;               // метки у левого края стекла — напротив кнопок корпуса

	FLinearColor Faded(const FLinearColor& Color, float Opacity)
	{
		return FLinearColor(Color.R, Color.G, Color.B, Color.A * Opacity);
	}

	float Spring(float Seconds)
	{
		const float Damped = RiseOmega * FMath::Sqrt(1 - RiseDamping * RiseDamping);
		return 1 - FMath::Exp(-RiseDamping * RiseOmega * Seconds) * (FMath::Cos(Damped * Seconds) + RiseDamping * RiseOmega / Damped * FMath::Sin(Damped * Seconds));
	}

	// Подсветка ЖК на доле включения Share: по ключам BootPower.
	float GetBootPower(float Share)
	{
		for (int32 Key = 1; Key < UE_ARRAY_COUNT(BootPower); ++Key)
		{
			if (Share <= BootPower[Key].Share)
			{
				const FPowerKey& From = BootPower[Key - 1];
				const FPowerKey& To = BootPower[Key];
				return FMath::Lerp(From.Power, To.Power, (Share - From.Share) / FMath::Max(To.Share - From.Share, 0.001f));
			}
		}
		return 1;
	}

	// Высота точки стекла напротив кнопки корпуса.
	float GetMarkY(int32 Button)
	{
		return float((LcdCenter.X + LcdSize.X / 2 - ButtonX[Button]) / LcdSize.X) * LcdPixels.Y;
	}
}

// Что рисует ЖК: заполняет прибор каждый кадр.
struct FLcdState
{
	float Power = 0;         // подсветка: 0 — стекло тёмное и пустое, 1 — светится
	float Boot = 0;          // доля включения: меньше 1 — мусор и строки самопроверки
	int32 Garbage = 0;       // какой мусор сейчас на стекле
	FMenuPage Page;          // страница меню
	FMenuLayout Layout;
	int32 Hover = INDEX_NONE;
	int32 Held = INDEX_NONE;
	FString Title;           // «ПАУЗА»
	FString Note;            // «время стоит»
	FString Watch;           // название вахты
	double Seconds = 0;      // сколько ЖК светится: по этому времени крутится монета
	int32 Marked = INDEX_NONE;  // кнопка корпуса под курсором: её метка у края стекла залита
	TArray<FString> Coin;    // картинка монеты: строки из «#» и «.»
};

// Стекло ЖК — голос «Люминофор», но не трубка, а жидкие кристаллы: тёмные точки по зелёному стеклу с подсветкой.
class SPauseLcd : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPauseLcd) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&) {}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(LcdPixels); }

	TSharedPtr<FLcdState> State;

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out,
		int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
	{
		const FVector2f Size = Geometry.GetLocalSize();
		const FPainter Brush{ Out, Geometry, Layer };
		if (!State.IsValid())
		{
			Brush.Box(FVector2f::ZeroVector, Size, Lcd::Dark);
			return Layer;
		}
		const FLcdState& Now = *State;
		// Подсветка: стекло светлеет от тёмного к зелёному, точки проступают вместе с ней.
		const FLinearColor GlassNow = FMath::Lerp(Lcd::Dark, Lcd::Glass, Now.Power);
		Brush.Box(FVector2f::ZeroVector, Size, GlassNow);
		if (Now.Power < 0.03f)
		{
			return Layer;
		}
		const FLinearColor Ink = FMath::Lerp(GlassNow, Lcd::Ink, FMath::Clamp(Now.Power * 1.3f, 0.f, 1.f));
		if (Now.Boot < 1)
		{
			PaintBoot(Brush.OnLayer(1), Now, Size, Ink);
		}
		else if (Now.Page.Screen == EMenuScreen::Settings || Now.Page.Screen == EMenuScreen::ConfirmLeave)
		{
			PaintMenuPage(Brush.OnLayer(1), Now.Page, Now.Layout, GetLcdSkin(), Now.Hover, Now.Held, 1);
		}
		else
		{
			PaintHome(Brush.OnLayer(1), Now, Size);
		}
		// Подсветка неровная: к краям стекло чуть темнее.
		const FPainter Shade = Brush.OnLayer(6);
		const FLinearColor Edge = Faded(Lcd::Ink, 0.16f * Now.Power);
		Shade.Fade(FVector2f::ZeroVector, FVector2f(Size.X, 46), Edge, Faded(Edge, 0), true);
		Shade.Fade(FVector2f(0, Size.Y - 46), FVector2f(Size.X, 46), Faded(Edge, 0), Edge, true);
		Shade.Fade(FVector2f::ZeroVector, FVector2f(60, Size.Y), Edge, Faded(Edge, 0), false);
		Shade.Fade(FVector2f(Size.X - 60, 0), FVector2f(60, Size.Y), Faded(Edge, 0), Edge, false);
		return Layer + 7;
	}

private:
	// Включение: сначала стекло не знает, что показывать, — полосы и бруски где попало; потом строки самопроверки.
	static void PaintBoot(const FPainter& Brush, const FLcdState& Now, const FVector2f& Size, const FLinearColor& Ink)
	{
		FRandomStream Random(Now.Garbage * 7919 + 13);
		const bool bLines = Now.Boot >= BootGarbageUntil;
		const int32 Bars = bLines ? 2 : 9;
		for (int32 Bar = 0; Bar < Bars; ++Bar)
		{
			const float Left = Random.FRandRange(0.f, Size.X * 0.7f);
			const float Top = Random.FRandRange(0.f, Size.Y - 30);
			const float Wide = FMath::Min(Random.FRandRange(50.f, Size.X), Size.X - Left);
			Brush.Box(FVector2f(Left, Top), FVector2f(Wide, Random.FRandRange(3.f, 24.f)), Faded(Ink, Random.FRandRange(0.25f, 0.9f)));
		}
		if (!bLines)
		{
			// Бруски знакомест: будто строки текста, сдвинутые и оборванные.
			for (int32 Block = 0; Block < 40; ++Block)
			{
				const FVector2f At(float(Random.RandRange(0, 27)) * 21 + 8, float(Random.RandRange(0, 11)) * 34 + 10);
				Brush.Box(At, FVector2f(15, Random.RandRange(0, 2) == 0 ? 6.f : 24.f), Faded(Ink, Random.FRandRange(0.4f, 1.f)));
			}
			return;
		}
		const int32 Shown = FMath::Clamp(int32((Now.Boot - BootGarbageUntil) / (1 - BootGarbageUntil) * (UE_ARRAY_COUNT(BootLines) + 1)), 0, int32(UE_ARRAY_COUNT(BootLines)));
		for (int32 Line = 0; Line < Shown; ++Line)
		{
			Brush.Text(BootLines[Line], FVector2f(26, 54 + Line * 40), EFont::Mono, 22, Ink);
		}
	}

	// Страница «ПАУЗА»: шапка, название вахты, «время стоит», монета с логотипом команды и метки напротив кнопок корпуса.
	static void PaintHome(const FPainter& Brush, const FLcdState& Now, const FVector2f& Size)
	{
		const FPainter Over = Brush.OnLayer(1);
		Brush.Box(FVector2f::ZeroVector, FVector2f(Size.X, HeadHeight), Lcd::Ink);
		Over.Text(Now.Title, FVector2f(26, GetTextTop(0, HeadHeight, EFont::MonoBold, HeadTextSize)), EFont::MonoBold, HeadTextSize, Lcd::Glass, 300);
		// Справа в шапке — заряд батареи брусками: полный, прибор надёжный.
		for (int32 Cell = 0; Cell < 4; ++Cell)
		{
			Over.Box(FVector2f(Size.X - 30 - Cell * 14, 14), FVector2f(10, HeadHeight - 28), Lcd::Glass);
		}

		// Название вахты: длинное — мельче, чтобы не упёрлось в монету.
		float WatchPixels = WatchSize;
		const float Wide = MeasureText(Now.Watch, EFont::DotRound, WatchSize, 60);
		if (Wide > WatchRoom)
		{
			WatchPixels = WatchSize * WatchRoom / Wide;
		}
		Brush.Text(Now.Watch, FVector2f(34, WatchTop + (WatchSize - WatchPixels) / 2), EFont::DotRound, WatchPixels, Lcd::Ink, 60);
		Brush.Text(Now.Note, FVector2f(36, NoteTop), EFont::MonoBold, NoteSize, Lcd::Ink);
		// Часы стоят: двоеточие не мигает.
		Brush.Text(TEXT("--:--"), FVector2f(36, NoteTop + 50), EFont::DotRound, 44, Lcd::Ink, 80);

		// Монета крутится рывками: её ширина — косинус угла; за ребром — оборотная сторона.
		if (Now.Coin.Num() > 0)
		{
			const float Angle = UE_TWO_PI * FMath::FloorToFloat(float(Now.Seconds) * CoinStepsPerSecond) / (CoinStepsPerSecond * CoinTurnSeconds);
			PaintCoin(Brush, Now.Coin, CoinCenter, FMath::Cos(Angle));
		}

		// Метки напротив кнопок корпуса: уголок, у кнопки под курсором — залитый брусок.
		for (int32 Button = 0; Button < ButtonCount; ++Button)
		{
			const float Y = GetMarkY(Button);
			if (Y < HeadHeight + 8)
			{
				continue;
			}
			if (Button == Now.Marked)
			{
				Brush.Box(FVector2f(MarkLeft, Y - 13), FVector2f(16, 26), Lcd::Ink);
			}
			else
			{
				Brush.Fill({ FVector2f(MarkLeft, Y), FVector2f(MarkLeft + 12, Y - 9), FVector2f(MarkLeft + 12, Y + 9) }, Faded(Lcd::Ink, 0.7f));
			}
		}
	}

	static void PaintCoin(const FPainter& Brush, const TArray<FString>& Coin, const FVector2f& Center, float Turn)
	{
		// В файле две стороны одна под другой, каждая — квадрат: лицо и оборот.
		const int32 Columns = Coin[0].Len();
		const int32 Rows = FMath::Min(Columns, Coin.Num());
		const int32 First = Turn < 0 && Coin.Num() >= 2 * Rows ? Rows : 0;
		// Ребром монета не исчезает: у неё есть толщина.
		const int32 Shown = FMath::Max(3, FMath::RoundToInt32(Columns * FMath::Abs(Turn)));
		const float Left = Center.X - Shown * CoinCell / 2;
		const float Top = Center.Y - Rows * CoinCell / 2;
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			const FString& Line = Coin[First + Row];
			int32 RunStart = INDEX_NONE;
			for (int32 Column = 0; Column <= Shown; ++Column)
			{
				bool bInk = false;
				if (Column < Shown && Line.Len() == Columns)
				{
					const int32 Source = FMath::Clamp(int32((Column + 0.5f) / Shown * Columns), 0, Columns - 1);
					// Ребро: узкая монета — сплошная в пределах своего круга.
					bInk = Shown <= 5 ? Line.Contains(TEXT("#")) : Line[Source] == TEXT('#');
				}
				if (bInk && RunStart == INDEX_NONE)
				{
					RunStart = Column;
				}
				else if (!bInk && RunStart != INDEX_NONE)
				{
					Brush.Box(FVector2f(Left + RunStart * CoinCell, Top + Row * CoinCell), FVector2f((Column - RunStart) * CoinCell, CoinCell), Lcd::Ink);
					RunStart = INDEX_NONE;
				}
			}
		}
	}
};

APauseDevice::APauseDevice()
{
	// Мир под паузой стоит, а прибор живёт.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	Body = CreateDefaultSubobject<USceneComponent>(TEXT("Body"));
	RootComponent = Body;
}

void APauseDevice::BeginPlay()
{
	Super::BeginPlay();
	// Прибор собирается заранее и прячется: движок готовит материалы новых деталей не сразу, и собранный посреди игры
	// он появился бы по частям.
	Build();
	Body->SetVisibility(false, true);
#if !UE_BUILD_SHIPPING
	// Ключи кадров проверки (Debug/DebugKeys.h): по шагам — как прибор появляется и как уходит.
	FParse::Value(FCommandLine::Get(), TEXT("PauseStop="), StopAt);
	FParse::Value(FCommandLine::Get(), TEXT("PauseClose="), CloseStopAt);
	ForcedHover = ReadMenuItemKey(TEXT("MenuHover="));
	ForcedHeld = ReadMenuItemKey(TEXT("MenuHeld="));
#endif
}

void APauseDevice::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Lcd.Reset();
	Screen.Reset();
	Super::EndPlay(EndPlayReason);
}

void APauseDevice::Setup(FMenuFlow* InFlow, const FOnDeviceCommand& InOnCommand, const FSimpleDelegate& InOnChanged, const FSimpleDelegate& InOnClosed)
{
	Flow = InFlow;
	OnCommand = InOnCommand;
	OnChanged = InOnChanged;
	OnClosed = InOnClosed;
}

void APauseDevice::Build()
{
	if (bBuilt)
	{
		return;
	}
	bBuilt = true;
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	const FMenuData& Texts = Data->GetMenu();
	View = Cast<ABridgePawn>(UGameplayStatics::GetActorOfClass(this, ABridgePawn::StaticClass()));
	Sound = Cast<ACabinSound>(UGameplayStatics::GetActorOfClass(this, ACabinSound::StaticClass()));

	// Корпус: плита со скруглёнными углами и фаской по лицевой кромке. Краска — скан по развёртке детали: картинка
	// ложится по двум осям, которые ближе к грани (как у M_Surface, но в осях самого прибора — он ходит и поворачивается).
	FPartMesh Shell;
	Shell.Add(PartShapes::Plate(BodySize, BodyDepth, BodyCorner, BodyChamfer), FTransform(FVector(0, 0, -BodyDepth)));
	TArray<FVector2D> Uvs;
	TArray<FProcMeshTangent> Tangents;
	for (int32 Index = 0; Index < Shell.Vertices.Num(); ++Index)
	{
		const FVector& At = Shell.Vertices[Index];
		const FVector Facing = Shell.Normals[Index].GetAbs();
		const bool bFace = Facing.Z >= Facing.X && Facing.Z >= Facing.Y;   // лицевая и задняя стороны
		const bool bSide = !bFace && Facing.Y >= Facing.X;                 // левый и правый борта
		Uvs.Add((bFace ? FVector2D(At.Y, -At.X) : (bSide ? FVector2D(At.X, -At.Z) : FVector2D(At.Y, -At.Z))) / PaintTileCm);
		Tangents.Add(FProcMeshTangent(bFace || !bSide ? FVector::YAxisVector : FVector::XAxisVector, false));
	}
	UProceduralMeshComponent* ShellPart = NewObject<UProceduralMeshComponent>(this);
	ShellPart->SetupAttachment(Body);
	ShellPart->SetCastShadow(false);
	ShellPart->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShellPart->RegisterComponent();
	ShellPart->CreateMeshSection(0, Shell.Vertices, Shell.Triangles, Shell.Normals, Uvs, {}, Tangents, false);
	const FSurfaceList& Table = Data->GetSurfaces();
	const FSurfaceData* Surface = Table.Surfaces.FindByPredicate([](const FSurfaceData& Each) { return Each.Part == SurfaceName; });
	const FSkinData* Skin = Surface ? Table.Skins.FindByPredicate([Surface](const FSkinData& Each) { return Each.Id == Surface->Skin; }) : nullptr;
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, DeviceMaterialPath);
	UTexture* Color = Skin ? LoadObject<UTexture>(nullptr, *Skin->BaseColor) : nullptr;
	UTexture* Normal = Skin && !Skin->Normal.IsEmpty() ? LoadObject<UTexture>(nullptr, *Skin->Normal) : nullptr;
	UTexture* Masks = Skin && !Skin->Masks.IsEmpty() ? LoadObject<UTexture>(nullptr, *Skin->Masks) : nullptr;
	if (Material && Color && Normal && Masks)
	{
		UMaterialInstanceDynamic* Paint = ShellPart->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Material);
		Paint->SetTextureParameterValue(TEXT("Texture"), Color);
		Paint->SetTextureParameterValue(TEXT("Normal"), Normal);
		Paint->SetTextureParameterValue(TEXT("Masks"), Masks);
		Paint->SetVectorParameterValue(TEXT("Tint"), Surface->Tint);
		if (UTexture* Scratches = Surface->Scratches > 0 ? LoadObject<UTexture>(nullptr, *Table.ScratchMask) : nullptr)
		{
			Paint->SetTextureParameterValue(TEXT("Scratches"), Scratches);
			Paint->SetScalarParameterValue(TEXT("ScratchAmount"), Surface->Scratches);
		}
	}
	else
	{
		// Нет материала, строки или скана — корпус однотонный, как детали приборов.
		UE_LOG(LogUnmoored, Warning, TEXT("Pause device stays plain: material %s or surface %s was not found"), DeviceMaterialPath, SurfaceName);
		if (UMaterialInterface* Plain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Surfaces/M_Shape.M_Shape")))
		{
			UMaterialInstanceDynamic* Paint = ShellPart->CreateAndSetMaterialInstanceDynamicFromMaterial(0, Plain);
			Paint->SetScalarParameterValue(TEXT("Roughness"), PlainBody.Roughness);
			SetBasicShapeColor(ShellPart, PlainBody.Color);
		}
	}

	// Резина: углы и накладки по бокам — одна сетка.
	FPartMesh RubberParts;
	for (const double SignX : { -1.0, 1.0 })
	{
		for (const double SignY : { -1.0, 1.0 })
		{
			RubberParts.Add(PartShapes::Plate(BumperSize, BumperDepth, 1.5, 0.6),
				FTransform(FVector(SignX * BumperAt.X, SignY * BumperAt.Y, BumperProud - BumperDepth)));
		}
	}
	for (const double SignY : { -1.0, 1.0 })
	{
		RubberParts.Add(PartShapes::Plate(GripSize, BodyDepth + 0.25, 0.4, 0.2), FTransform(FVector(0, SignY * GripAt, -BodyDepth - 0.1)));
	}
	// Короткая антенна над правым углом: по ней прибор узнаётся силуэтом.
	RubberParts.Add(PartShapes::Disc(0.55, 2.8, 0.2, 0.15, 16),
		FTransform(FRotationMatrix::MakeFromZX(FVector::XAxisVector, -FVector::ZAxisVector).ToQuat(), FVector(BodySize.X / 2 - 0.2, 8.0, -BodyDepth / 2)));
	AddPartMesh(this, Body, FVector::ZeroVector, RubberParts, Rubber);

	// Чернёное: рамка ЖК и подложка под стеклом, гнёзда кнопок, прорези динамика.
	FPartMesh BlackParts;
	BlackParts.Add(PartShapes::Frame(LcdSize + FVector2D(0.3, 0.3), BezelWidth, BezelHeight), FTransform(FVector(LcdCenter.X, LcdCenter.Y, 0)));
	for (int32 Button = 0; Button < ButtonCount; ++Button)
	{
		BlackParts.Add(PartShapes::Frame(CapSize + FVector2D(0.14, 0.14), 0.28, 0.18), FTransform(FVector(ButtonX[Button], ButtonY, 0)));
	}
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		BlackParts.Add(PartShapes::Plate(FVector2D(0.2, 3.2), 0.05, 0.1, 0.02), FTransform(FVector(7.55 - Slot * 0.4, -7.4, 0)));
	}
	AddPartMesh(this, Body, FVector::ZeroVector, BlackParts, Finishes::Black);
	if (UProceduralMeshComponent* Bed = AddPart(this, Body, FVector(LcdCenter.X, LcdCenter.Y, 0), PartShapes::Plate(LcdSize + FVector2D(0.3, 0.3), 0.03, 0.1, 0.01), Finishes::Black))
	{
		SetBasicShapeColor(Bed, GlassBed);
	}

	// Винты по лицевой стороне.
	FPartMesh Bolts;
	for (const FVector2D& At : { FVector2D(7.45, -2.6), FVector2D(7.45, 9.2), FVector2D(-7.45, -2.6), FVector2D(-7.45, 9.2) })
	{
		Bolts.Add(PartShapes::Disc(0.27, 0.14, 0.05, 0, 6), FTransform(FVector(At.X, At.Y, 0)));
	}
	AddPartMesh(this, Body, FVector::ZeroVector, Bolts, Finishes::Chrome);

	// Кнопки: колпачок с надписью и лампа слева от него.
	const FString Labels[ButtonCount] = { Texts.Resume, Texts.PauseSettings, Texts.PauseLeave };
	for (int32 Button = 0; Button < ButtonCount; ++Button)
	{
		UProceduralMeshComponent* Cap = AddPart(this, Body, FVector(ButtonX[Button], ButtonY, 0), PartShapes::Plate(CapSize, CapHeight, 0.55, 0.22), CapRubber);
		Caps.Add(Cap);
		UPanelText* Text = UPanelText::Add(this, Cap, FVector(0, 0, CapHeight + 0.02), FVector2D(CapSize.X - 0.9, CapSize.Y - 0.5),
			GetFont(RubberKey::Font, CapTextPixels, RubberKey::Tracking), RubberKey::Label);
		Text->SetText(Labels[Button]);
		CapTexts.Add(Text);
		Lamps.Add(AddPart(this, Body, FVector(ButtonX[Button], LampY, 0), PartShapes::Plate(FVector2D(1.2, 0.5), 0.16, 0.2, 0.06), Finishes::Black));
	}
	Sink.SetNumZeroed(ButtonCount);
	Lit.SetNumZeroed(ButtonCount);
	PowerLamp = AddLamp(this, Body, FVector2D(7.1, -10.2), 0.28);

	// Шильдик: имя команды выбито на латуни под стеклом.
	UPanelText* Plate = UPanelText::AddPlate(this, Body, FVector(-6.9, 3.4, 0), EPlate::Tiny, 10.0);
	Plate->SetText(Texts.Team);
	Plate->KeepDark();

	// ЖК.
	Screen = MakeShared<FLcdState>();
	Screen->Title = Texts.PauseTitle;
	Screen->Note = Texts.PauseNote;
	FFileHelper::LoadFileToStringArray(Screen->Coin, *(FPaths::ProjectContentDir() / TEXT("Data") / TEXT("coin.txt")));
	Screen->Coin.RemoveAll([](const FString& Line) { return Line.IsEmpty(); });
	Lcd = SNew(SPauseLcd);
	Lcd->State = Screen;
	Glass = UPanelText::AddWidget(this, Body, FVector(LcdCenter.X, LcdCenter.Y, GlassZ), LcdSize, Lcd.ToSharedRef(), FRotator::ZeroRotator,
		LcdPixels.X / LcdSize.Y);

	// Свет.
	const auto AddLight = [this](const FVector& At, const FLinearColor& Color)
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(this);
		Light->SetupAttachment(Body);
		Light->SetRelativeLocation(At);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(0);
		Light->SetLightColor(Color);
		Light->SetAttenuationRadius(LightRadiusCm);
		Light->SetCastShadows(false);
		Light->SetLightingChannels(false, true, false);
		Light->RegisterComponent();
		return Light;
	};
	Fill = AddLight(FillAt, RubberKey::Light);
	Glow = AddLight(GlowAt, GlowColor);

	// Детали прибора отмечены в трафарете (серость паузы их не трогает); надписи живут и под паузой.
	TInlineComponentArray<UPrimitiveComponent*> Parts(this);
	for (UPrimitiveComponent* Part : Parts)
	{
		if (UWidgetComponent* Text = Cast<UWidgetComponent>(Part))
		{
			Text->PrimaryComponentTick.bTickEvenWhenPaused = true;
			Text->SetTickWhenOffscreen(true);
		}
		else
		{
			Part->SetLightingChannels(false, true, false);
			if (!Part->bRenderCustomDepth)  // у карточек под надписями трафарет свой
			{
				Part->SetRenderCustomDepth(true);
				Part->SetCustomDepthStencilValue(DeviceStencil);
			}
		}
	}
}

void APauseDevice::Play(uint8 Which)
{
	if (Sound)
	{
		Sound->PlayUi(EUiSound(Which));
	}
}

void APauseDevice::Open(const FString& InWatchTitle, const FLinearColor& InVeil)
{
	if (!Flow || !bBuilt || State == EState::Open)
	{
		return;
	}
	State = EState::Open;
	OpenedAt = FPlatformTime::Seconds();
	bLowering = false;
	bLcdOn = false;
	BootTicks = 0;
	Veil = InVeil;
	WatchTitle = InWatchTitle;
	HoverButton = HeldButton = HoverRow = HeldRow = DraggedRow = INDEX_NONE;
	Push = PushSide = Near = 0;
	Sway = FVector2D::ZeroVector;
	Screen->Power = 0;
	Screen->Boot = 0;
	Screen->Watch = WatchTitle;
	Body->SetVisibility(true, true);
	SetActorTickEnabled(true);
	Place(0, 0);
	Play(uint8(EUiSound::DeviceUp));
	if (Sound)
	{
		Sound->SetPause(1, 0);  // мир замер: его звук глохнет сразу
	}
}

void APauseDevice::Close()
{
	if (State != EState::Open)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	State = EState::Closing;
	bLowering = false;
	ClosedAt = Now;
	UpAtClose = FMath::Min(Spring(float(Now - OpenedAt)), 1.f);
	GreyAtClose = bLcdOn ? GreyRadius * FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(float(Now - LcdOnAt) / GreySeconds, 0.f, 1.f), GreyEase) : 0.f;
	HoverButton = HeldButton = HoverRow = HeldRow = DraggedRow = INDEX_NONE;
	if (Screen->Power > 0.03f)
	{
		Play(uint8(EUiSound::LcdOff));
	}
	bLcdOn = false;
	Screen->Power = 0;  // ЖК гаснет сразу
	if (Sound)
	{
		Sound->SetPause(1, 0);
	}
}

void APauseDevice::Hide()
{
	if (State == EState::Hidden)
	{
		return;
	}
	State = EState::Hidden;
	Body->SetVisibility(false, true);
	SetActorTickEnabled(false);
	if (View)
	{
		View->ShowPause(0, FVector2D(0.5, 0.5), 0, 0, FLinearColor::Transparent, RestForwardCm);
	}
	if (Sound)
	{
		Sound->SetPause(0, 0);
	}
}

void APauseDevice::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (State == EState::Hidden || !Player || !Player->PlayerCameraManager || !Flow)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	const float Dt = FMath::Min(float(FApp::GetDeltaTime()), 0.1f);  // настоящее время: мир стоит
	// Кадры проверки: время появления (и ухода) прибора стоит на заданной секунде.
	if (StopAt >= 0 && State == EState::Open && Now - OpenedAt > StopAt)
	{
		if (CloseStopAt >= 0)
		{
			Close();
		}
		else
		{
			LcdOnAt += Now - OpenedAt - StopAt;
			OpenedAt = Now - StopAt;
		}
	}
	if (CloseStopAt >= 0 && State == EState::Closing && Now - ClosedAt > CloseStopAt)
	{
		ClosedAt = Now - CloseStopAt;
	}
	float Up = 1;
	float Grey = 0;
	if (State == EState::Open)
	{
		const float Seconds = float(Now - OpenedAt);
		Up = Spring(Seconds);
		ShowLcd(Seconds);
		Grey = bLcdOn ? GreyRadius * FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(float(Now - LcdOnAt) / GreySeconds, 0.f, 1.f), GreyEase) : 0.f;
		ReadMouse();
	}
	else
	{
		// Серость стягивается обратно в прибор, потом он опускается; мир оживает в конце.
		const float Seconds = float(Now - ClosedAt);
		const float BackSeconds = GreyBackSeconds * GreyAtClose / GreyRadius;
		Grey = BackSeconds > 0 ? GreyAtClose * (1 - FMath::InterpEaseIn(0.f, 1.f, FMath::Clamp(Seconds / BackSeconds, 0.f, 1.f), 2.f)) : 0.f;
		const float Lower = FMath::Clamp((Seconds - BackSeconds) / LowerSeconds, 0.f, 1.f);
		Up = UpAtClose * (1 - FMath::Pow(Lower, LowerPower));
		if (Lower > 0 && !bLowering)
		{
			bLowering = true;
			Play(uint8(EUiSound::DeviceDown));
			if (Sound)
			{
				Sound->SetPause(0, 0);  // звук мира возвращается, пока прибор опускается
			}
		}
		if (Lower >= 1)
		{
			Hide();
			Player->PlayerCameraManager->UpdateCamera(0);
			OnClosed.ExecuteIfBound();
			return;
		}
	}

	// Кнопки: колпачок под зажатой кнопкой мыши уходит в гнездо, лампа кнопки под курсором разгорается.
	for (int32 Button = 0; Button < ButtonCount; ++Button)
	{
		Sink[Button] = FMath::FInterpTo(Sink[Button], HeldButton == Button ? 1.f : 0.f, Dt, HeldButton == Button ? RubberKey::SinkInSpeed : RubberKey::SinkOutSpeed);
		Lit[Button] = FMath::FInterpTo(Lit[Button], HoverButton == Button ? 1.f : 0.f, Dt, RubberKey::LampSpeed);
		Caps[Button]->SetRelativeLocation(FVector(ButtonX[Button], ButtonY, -CapTravel * Sink[Button]));
		SetBasicShapeColor(Caps[Button], FMath::Lerp(RubberKey::Cap, RubberKey::CapLit, Lit[Button]));
		SetBasicShapeColor(Lamps[Button], FMath::Lerp(RubberKey::LampOff, RubberKey::LampOn, Lit[Button]));
	}
	SetBasicShapeColor(PowerLamp, FMath::Lerp(PowerOff, PowerOn, Screen->Power));
	// Свет, стекло и надписи — с поправкой на экспозицию кадра: днём и ночью прибор выглядит одинаково.
	// Поднесённый ближе прибор крупнее, и его лампы дальше от корпуса во столько же раз: свет сильнее в квадрат этого.
	const float Gain = View ? FMath::Pow(2.f, -View->GetExposureBias()) : 1.f;
	const float Reach = FMath::Square(1 + NearScale * FMath::SmoothStep(0.f, 1.f, Near));
	Fill->SetIntensity(FillCandelas * Gain * Reach);  // свой свет горит с первого кадра: кнопки видны, едва прибор показался
	Glow->SetIntensity(GlowCandelas * Gain * Reach * Screen->Power);
	Glass->SetTintColorAndOpacity(FLinearColor(LcdTint * Gain, LcdTint * Gain, LcdTint * Gain, 1.f));
	for (UPanelText* Text : CapTexts)
	{
		Text->SetTintColorAndOpacity(FLinearColor(Gain, Gain, Gain, 1.f));
	}
	if (Sound && State == EState::Open)
	{
		Sound->SetPause(1, Screen->Power);
	}

	const bool bRead = State == EState::Open && (Flow->Screen == EMenuScreen::Settings || Flow->Screen == EMenuScreen::ConfirmLeave);
	Near = FMath::FInterpTo(Near, bRead ? 1.f : 0.f, Dt, NearSpeed);
	if (State == EState::Open)
	{
		const float PushGoal = HeldButton != INDEX_NONE || HeldRow != INDEX_NONE ? 1.f : 0.f;
		Push = FMath::FInterpTo(Push, PushGoal, Dt, PushGoal > 0 ? PushInSpeed : PushOutSpeed);
		PushSide = HeldButton != INDEX_NONE ? -1.f : (HeldRow != INDEX_NONE ? 0.45f : PushSide);
	}
	Place(Up, Dt);

	// Серость мира, резкость и покой кадра — через пешку; камера под паузой сама не обновляется.
	if (View)
	{
		const FVector OnGlass = Body->GetComponentTransform().TransformPosition(FVector(LcdCenter.X, LcdCenter.Y, 0));
		const FVector Local = Player->PlayerCameraManager->GetCameraRotation().UnrotateVector(OnGlass - Player->PlayerCameraManager->GetCameraLocation());
		const float Half = FMath::Tan(FMath::DegreesToRadians(Player->PlayerCameraManager->GetFOVAngle() / 2));
		const FVector2D Center(0.5 + 0.5 * Local.Y / (Local.X * Half), 0.5 - 0.5 * Local.Z / (Local.X * Half * 9 / 16));
		View->ShowPause(Up, Center, Grey, 1, Veil, RestForwardCm);
		Player->PlayerCameraManager->UpdateCamera(0);
		// Под паузой движок не обновляет историю временного сглаживания: каждый кадр смешивался бы с кадром до паузы,
		// где прибора ещё нет, — буквы ЖК пропадали пятнами (там, где за стеклом было светлое). Кадр паузы — без истории.
		Player->PlayerCameraManager->SetGameCameraCutThisFrame();
	}
	Glass->RequestRedraw();
}

void APauseDevice::ShowLcd(float Seconds)
{
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	const float Share = FMath::Clamp((Seconds - LcdBootAt) / LcdBootSeconds, 0.f, 1.f);
	Screen->Boot = Share;
	Screen->Power = Seconds < LcdBootAt ? 0.f : GetBootPower(Share);
	Screen->Garbage = int32(Share * BootGarbageFrames);
	// Щелчки реле, пока он пытается включиться.
	while (BootTicks < UE_ARRAY_COUNT(BootTickAt) && Seconds >= LcdBootAt && Share >= BootTickAt[BootTicks])
	{
		++BootTicks;
		Play(uint8(EUiSound::LcdTick));
	}
	if (Share >= 1 && !bLcdOn)
	{
		// Включился: от него пошла серость.
		bLcdOn = true;
		LcdOnAt = FPlatformTime::Seconds();
		Play(uint8(EUiSound::LcdOn));
		Play(uint8(EUiSound::Wave));
	}
	Screen->Seconds = bLcdOn ? FPlatformTime::Seconds() - LcdOnAt : 0.0;

	// Страница автомата меню. Подтверждение стоит по середине стекла.
	Screen->Page = MakeMenuPage(*Flow, Data->GetMenu());
	Screen->Layout = LayOutMenuPage(Screen->Page, GetLcdSkin(), FVector2f::ZeroVector, LcdPixels.X);
	if (Screen->Page.Screen == EMenuScreen::ConfirmLeave)
	{
		Screen->Layout = LayOutMenuPage(Screen->Page, GetLcdSkin(), FVector2f(0, (LcdPixels.Y - Screen->Layout.Size.Y) / 2), LcdPixels.X);
	}
	Screen->Hover = HoverRow;
	Screen->Held = HeldRow;
	Screen->Marked = HoverButton;
}

bool APauseDevice::FindOnDevice(FVector2D& OutButtons, FVector2D& OutLcd) const
{
	// Луч курсора — в оси прибора; где он пересекает плоскость колпачков и плоскость стекла.
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	FVector Origin;
	FVector Direction;
	if (!Player || !Player->DeprojectMousePositionToWorld(Origin, Direction))
	{
		return false;
	}
	const FTransform& ToWorld = Body->GetComponentTransform();
	const FVector From = ToWorld.InverseTransformPosition(Origin);
	const FVector Along = ToWorld.InverseTransformVector(Direction);
	if (FMath::Abs(Along.Z) < UE_KINDA_SMALL_NUMBER)
	{
		return false;
	}
	const FVector OnCaps = From + Along * ((CapHeight - From.Z) / Along.Z);
	const FVector OnGlass = From + Along * ((GlassZ - From.Z) / Along.Z);
	OutButtons = FVector2D(OnCaps.X, OnCaps.Y);
	OutLcd = FVector2D(OnGlass.X, OnGlass.Y);
	return true;
}

void APauseDevice::ReadMouse()
{
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const int32 WasButton = HoverButton;
	const int32 WasRow = HoverRow;
	HoverButton = HoverRow = INDEX_NONE;
	bOverLcd = false;
	FVector2D OnCaps;
	FVector2D OnGlass;
	// Калибровка яркости открыта поверх всего: прибор под ней мышь не слушает.
	if (Flow->Screen != EMenuScreen::Calibrate && FindOnDevice(OnCaps, OnGlass))
	{
		for (int32 Button = 0; Button < ButtonCount; ++Button)
		{
			if (FMath::Abs(OnCaps.X - ButtonX[Button]) <= CapSize.X / 2 + CapReach && FMath::Abs(OnCaps.Y - ButtonY) <= CapSize.Y / 2 + CapReach)
			{
				HoverButton = Button;
			}
		}
		LcdPoint = FVector2f(float((OnGlass.Y - LcdCenter.Y) / LcdSize.Y + 0.5) * LcdPixels.X, float((LcdCenter.X - OnGlass.X) / LcdSize.X + 0.5) * LcdPixels.Y);
		bOverLcd = LcdPoint.X >= 0 && LcdPoint.Y >= 0 && LcdPoint.X <= LcdPixels.X && LcdPoint.Y <= LcdPixels.Y;
		const bool bRows = Screen->Page.Screen == EMenuScreen::Settings || Screen->Page.Screen == EMenuScreen::ConfirmLeave;
		if (bOverLcd && bLcdOn && bRows && HoverButton == INDEX_NONE)
		{
			const int32 Row = FindMenuRow(Screen->Layout, LcdPoint);
			HoverRow = Screen->Page.Rows.IsValidIndex(Row) ? Row : INDEX_NONE;
		}
	}
#if !UE_BUILD_SHIPPING
	// Кадры проверки: кнопка корпуса или строка стекла из ключа стоит под курсором (и зажата), куда бы ни ушла мышь.
	if (const EMenuItem Forced = ForcedHeld != EMenuItem::None ? ForcedHeld : ForcedHover; Forced != EMenuItem::None)
	{
		HoverButton = HoverRow = INDEX_NONE;
		for (int32 Button = 0; Button < ButtonCount; ++Button)
		{
			HoverButton = ButtonItems[Button] == Forced ? Button : HoverButton;
		}
		const bool bRows = bLcdOn && (Screen->Page.Screen == EMenuScreen::Settings || Screen->Page.Screen == EMenuScreen::ConfirmLeave);
		HoverRow = HoverButton == INDEX_NONE && bRows ? Screen->Page.Rows.IndexOfByPredicate([Forced](const FMenuRow& Row) { return Row.Item == Forced; }) : INDEX_NONE;
		if (ForcedHeld != EMenuItem::None)
		{
			HeldButton = HoverButton;
			HeldRow = HoverRow;
		}
	}
#endif
	// Ползунок идёт за курсором, пока кнопка мыши зажата, — и за краем его хода.
	if (DraggedRow != INDEX_NONE && Screen->Page.Rows.IsValidIndex(DraggedRow))
	{
		const float Share = GetTrackShare(Screen->Layout, DraggedRow, LcdPoint);
		Flow->Slide(Screen->Page.Rows[DraggedRow].Item, Share);
		const int32 Step = FMath::RoundToInt32(Share * 20);
		if (Step != SlideStep)
		{
			SlideStep = Step;
			Play(uint8(EUiSound::Slide));
		}
		Notify(EMenuCommand::None);
	}
	if ((HoverButton != INDEX_NONE && HoverButton != WasButton) || (HoverRow != INDEX_NONE && HoverRow != WasRow))
	{
		Play(uint8(EUiSound::Hover));
	}
	// Курсор — рука над тем, что нажимается.
	int32 Width = 0;
	int32 Height = 0;
	Player->GetViewportSize(Width, Height);
	if (Flow->Screen != EMenuScreen::Calibrate)
	{
		Player->CurrentMouseCursor = ShowPixelCursor(HoverButton != INDEX_NONE || HoverRow != INDEX_NONE ? ECursorKind::Hand : ECursorKind::Arrow, Height);
	}
	// За курсором прибор едва поворачивается.
	FVector2D Cursor;
	if (Width > 0 && Height > 0 && Player->GetMousePosition(Cursor.X, Cursor.Y))
	{
		const FVector2D Aim(FMath::Clamp(Cursor.X / Width * 2 - 1, -1.0, 1.0), FMath::Clamp(Cursor.Y / Height * 2 - 1, -1.0, 1.0));
		Sway = FMath::Vector2DInterpTo(Sway, Aim, float(FApp::GetDeltaTime()), SwaySpeed);
	}
}

void APauseDevice::MouseDown()
{
	if (State != EState::Open || !Flow || Flow->Screen == EMenuScreen::Calibrate)
	{
		return;
	}
	HeldButton = HoverButton;
	HeldRow = HoverButton == INDEX_NONE ? HoverRow : INDEX_NONE;
	if (HeldButton != INDEX_NONE)
	{
		Play(uint8(EUiSound::Press));
	}
	else if (HeldRow != INDEX_NONE && Screen->Page.Rows[HeldRow].Kind == EMenuRowKind::Slider)
	{
		DraggedRow = HeldRow;
		SlideStep = -1;
	}
}

void APauseDevice::MouseUp()
{
	const int32 WasButton = HeldButton;
	const int32 WasRow = HeldRow;
	const bool bDragged = DraggedRow != INDEX_NONE;
	HeldButton = HeldRow = DraggedRow = INDEX_NONE;
	if (State != EState::Open || !Flow)
	{
		return;
	}
	// Кнопка срабатывает, когда её отпустили над ней же.
	if (WasButton != INDEX_NONE && WasButton == HoverButton)
	{
		Press(WasButton);
	}
	else if (!bDragged && WasRow != INDEX_NONE && WasRow == HoverRow)
	{
		PressRow(WasRow);
	}
}

void APauseDevice::Press(int32 Button)
{
	Notify(Flow->PressDevice(ButtonItems[Button]));
}

void APauseDevice::PressRow(int32 Row)
{
	if (!Screen->Page.Rows.IsValidIndex(Row))
	{
		return;
	}
	const EMenuItem Item = Screen->Page.Rows[Row].Item;
	Play(uint8(Item == EMenuItem::No || Item == EMenuItem::Back ? EUiSound::Back : EUiSound::Press));
	Notify(Flow->Press(Item));
}

void APauseDevice::Notify(EMenuCommand Command)
{
	if (Flow->bSettingsChanged || Flow->bLanguageChanged || Flow->bTutorialChanged)
	{
		OnChanged.ExecuteIfBound();
	}
	if (Command == EMenuCommand::Resume)
	{
		Close();
	}
	else if (Command != EMenuCommand::None)
	{
		OnCommand.ExecuteIfBound(Command);
	}
}

void APauseDevice::Place(float Up, float DeltaSeconds)
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!Player || !Player->PlayerCameraManager)
	{
		return;
	}
	const APlayerCameraManager* Camera = Player->PlayerCameraManager;
	const FRotationMatrix Axes(Camera->GetCameraRotation());
	const FVector Forward = Axes.GetUnitAxis(EAxis::X);
	const FVector Right = Axes.GetUnitAxis(EAxis::Y);
	const FVector Above = Axes.GetUnitAxis(EAxis::Z);
	// При угле обзора 90° половина кадра на расстоянии d — тоже d; при другом — прибор и его сдвиги во столько же раз меньше.
	const float Frame = FMath::Tan(FMath::DegreesToRadians(Camera->GetFOVAngle() / 2));
	const float Time = float(FMath::Fmod(FPlatformTime::Seconds(), 1000.0));
	const float Shown = FMath::Clamp(Up, 0.f, 1.f);

	// Наклон отстаёт от подъёма: прибор сначала идёт вверх, потом доворачивается к глазам.
	const float Lagged = State == EState::Open ? FMath::Clamp(Spring(FMath::Max(float(FPlatformTime::Seconds() - OpenedAt) - TiltLagSeconds, 0.f)), 0.f, 1.1f) : Up;
	const float Pushed = Push;
	const float UpCm = FMath::Lerp(HiddenUpCm, RestUpCm, Up)
		+ Shown * (BreathCm * FMath::Sin(UE_TWO_PI * Time / BreathSeconds) + DriftCm * FMath::PerlinNoise1D(Time * DriftHertz) + TremorCm * FMath::PerlinNoise1D(Time * TremorHertz));
	const float Close = FMath::SmoothStep(0.f, 1.f, Near);
	const float RightCm = Shown * (NearRightCm * Close + DriftCm * FMath::PerlinNoise1D(Time * DriftHertz + 31.7f) + TremorCm * FMath::PerlinNoise1D(Time * TremorHertz + 12.3f));
	const float ForwardCm = FMath::Lerp(HiddenForwardCm, RestForwardCm, Shown) + PushCm * Pushed;
	const float Tilt = FMath::Lerp(HiddenTiltDegrees, RestTiltDegrees, Lagged) + Shown * (SwayDegrees * 0.6f * float(Sway.Y) + TremorDegrees * FMath::PerlinNoise1D(Time * TremorHertz * 0.7f + 5.1f));
	const float Turn = Shown * (SwayDegrees * float(Sway.X) + PushTurnDegrees * Pushed * PushSide + TremorDegrees * FMath::PerlinNoise1D(Time * TremorHertz * 0.6f + 77.f));
	const float Lean = FMath::Lerp(HiddenLeanDegrees, RestLeanDegrees, Lagged) + Shown * TremorDegrees * 0.5f * FMath::PerlinNoise1D(Time * DriftHertz * 2 + 9.4f);

	// Оси прибора в мире: X — вверх кадра, Y — вправо, Z — к игроку. Поверх — наклон (вокруг его Y), поворот (вокруг X)
	// и крен (вокруг Z).
	const FQuat Facing = FRotationMatrix::MakeFromXY(Above, Right).ToQuat();
	const FQuat Pose = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Turn)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(-Tilt))
		* FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Lean));
	const FVector At = Camera->GetCameraLocation() + Forward * ForwardCm + (Right * RightCm + Above * (UpCm + NearUpCm * Close * Shown)) * Frame;
	Body->SetWorldTransform(FTransform(Facing * Pose, At, FVector(DeviceScale * (1 + NearScale * Close) * Frame)));
}
