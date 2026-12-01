#include "Instruments/TaskMonitor.h"

#include "Bridge/ApproachSpot.h"
#include "Bridge/BridgeShapes.h"
#include "Bridge/PanelText.h"
#include "Bridge/PhaseLight.h"
#include "Components/StaticMeshComponent.h"
#include "Cutscene/CutsceneSystem.h"
#include "Data/GameData.h"
#include "Engine/World.h"
#include "Game/UnmooredPlayerController.h"
#include "Instruments/InstrumentParts.h"
#include "Instruments/RadioScreens.h"
#include "Misc/App.h"
#include "Monster/MonsterSystem.h"
#include "Power/PowerSystem.h"
#include "ProceduralMeshComponent.h"
#include "Radio/RadioSystem.h"
#include "Ship/ShipState.h"
#include "UI/Painter.h"
#include "UI/WatchSummary.h"
#include "Watch/WatchDirector.h"
#include "Widgets/SLeafWidget.h"

namespace
{
	// Терминал на подложке PadTaskMonitor, повёрнут к игроку (AddScreenFace). Ноль модели — середина нижней кромки
	// переда; стекло экрана — на 9 единиц глубже. Экран — слева от середины корпуса, справа место клавиши.
	const TCHAR* TerminalPath = TEXT("/Game/Fab/NoMoreFeelings_Vintage_Terminal/TaskTerminal.TaskTerminal");
	const double TerminalScale = 0.19;                     // корпус — 277 единиц в ширину, на столе 53 см
	const FVector TerminalFoot(3, 51, 0.5);
	const FVector ScreenInModel(-34.8, -8.8, 123);         // X вправо, Y вперёд, Z вверх
	const FVector2D ScreenSizeInModel(102, 154);           // высота и ширина
	const FVector KeyInModel(95, 0, 100);                  // клавиша «Дальше» — на корпусе справа от экрана, перед корпуса вровень с рамкой
	const FVector KeyLabelShift(5.2, 0, 0);                // латунная пластинка над клавишей, см
	const double KeyLabelRoomCm = 12;                      // между экраном и краем корпуса; «ЧТО ДАЛЬШЕ» влезает только малой пластинкой

	// Подход камеры к экрану: глаз — в 45 см перед ним.
	const FVector EyeInFront(0, 0, 45);

	// Экран — голос «Люминофор» (UI/InterfaceStyle): зелёное на тёмном стекле, точечный шрифт меток и узкий моноширинный
	// текст. Все размеры ниже — точки текстуры экрана: их 24 на сантиметр, экран — 702 x 466.
	const double ScreenPixelsPerCm = 24;
	const FLinearColor ScreenBack(0.0021f, 0.0080f, 0.0052f);
	const FLinearColor HintGreen(0.1248f, 0.6584f, 0.2462f);
	const float SideGap = 22.f;
	const float HeadRuleY = 78.f;        // линия под шапкой
	const float RuleHeight = 3.f;
	const float TitleFont = 62.f;
	const float TimeFont = 78.f;
	const float WordFont = 52.f;         // вместо времени — слово («ИТОГ»): тёмным по светящейся плашке
	const float ExtraFont = 30.f;
	const float TagFont = 30.f;
	const float HintFont = 24.f;
	const float HintLine = 29.3f;
	const float TaskFont = 32.f;
	const float TaskBox = 17.f;
	const float TaskGap = 26.f;
	const float MessageFont = 26.f;
	const float MessageLine = 33.8f;
	const float HeadingFont = 34.f;      // короткая первая строка сообщения прописными — его заголовок
	const int32 HeadingMaxChars = 26;
	const float ResultFont = 38.f;
	const float ResultLine = 43.7f;
	const float RowFont = 30.f;
	const float RowLine = 34.5f;
	const float RowNameWidth = 166.f;
	const float SpendNameWidth = 122.f;
	const float SpendBarWidth = 64.f;
	const float SpendCellWidth = 242.f;
	const float NextFont = 40.f;
	const float BottomGap = 14.f;
	// У точечного шрифта строка выше прописной буквы: верх строки — на столько кеглей выше базовой линии,
	// а базовая линия строки высотой в кегль — на DotBase кеглей ниже её верха.
	const float DotAscent = 0.882f;
	const float DotBase = 0.8235f;

	const double CharsPerSecond = 45;  // сообщение печатается по буквам
	const double CursorBlinkSeconds = 0.5;
	const int32 SummaryChars = 100;    // итог проявляется по строкам за столько «букв» печати

	// Финал ночи: таймер до рассвета и подпись к нему — красным, мерцают провалами яркости, как лампа при монстре
	// (ElectricFlicker: не чаще провала за FlickerSlotSeconds из look.json — не больше трёх в секунду, без вспышек).
	const float TimerFlickerChance = 0.5f;
	const float TimerFlickerDepth = 0.6f;
	const float FinalLabelFont = 36.f;   // подпись таймера крупнее подписи погони: её читают издали
	const float TimerGlowPad = 22.f;     // красное зарево под цифрами таймера: на столько шире цифр и мягкий край такой же
	const float TimerGlowAlpha = 0.3f;

	const FLinearColor KeyIdle(0.12f, 0.09f, 0.03f);
	const FLinearColor KeyReady(0.95f, 0.60f, 0.10f);
	const float KeyPulseSeconds = 1.2f;

	FVector ModelPoint(const FVector& InModel)
	{
		return FVector(InModel.Z, InModel.X, InModel.Y) * TerminalScale;
	}

	AUnmooredPlayerController* GetPlayer(const UWorld* World)
	{
		return World->GetFirstPlayerController<AUnmooredPlayerController>();
	}
}

// Итог вахты, снятый в её конце: свет и после неё тратит заряд, и итог менялся бы на глазах.
struct FMonitorSummary
{
	FString Result;                       // чем кончилась вахта
	TArray<FMonitorTask> Quota;           // сколько сделано из нужного
	FString Finds;                        // что поднято
	TArray<TPair<FString, int32>> Spent;  // куда ушёл заряд
};

// Что показывает экран: прибор считает это каждый кадр, виджет только рисует.
struct FMonitorView
{
	FString Title;
	FString Time;                 // остаток времени или слово («ИТОГ»)
	FString Extra;                // в погоне — расстояние до кракена, в финале ночи — подпись таймера до рассвета
	bool bFinal = false;          // финал ночи: время и подпись — красные, мерцают
	float Glow = 1;               // яркость красного в финале: провалы мерцания
	EHintLevel Level = EHintLevel::None;
	FString HintKey;              // слово до двоеточия («ЗАМРИ»): оно становится меткой
	FString Hint;
	FString TasksName;
	TArray<FMonitorTask> Tasks;
	FString Message;
	int32 Typed = 0;              // сколько букв сообщения напечатано
	TSharedPtr<FMonitorSummary> Summary;
	float SummaryShare = 0;       // какая доля итога проявилась
	FString QuotaName;
	FString FindsName;
	FString SpentName;
	FString Next;                 // подпись метки «дальше»; пусто — итог не ждёт игрока
	bool bBlink = false;          // фаза мигания: каретка, метка тревоги, метка «дальше»

	// Всё, что видно на экране, одной строкой: экран перерисовывается, только когда она изменилась.
	FString GetKey() const
	{
		FString Key = FString::Printf(TEXT("%s|%s|%s|%d|%s|%s|%s|%d|%d|%s|%d|%d"), *Title, *Time, *Extra, int32(Level), *HintKey, *Hint,
			*Message, Typed, FMath::FloorToInt32(SummaryShare * 20), *Next, int32(bBlink), bFinal ? FMath::RoundToInt32(Glow * 10) : -1);
		for (const FMonitorTask& Task : Tasks)
		{
			Key += FString::Printf(TEXT("|%s %d/%d"), *Task.Name, Task.Done, Task.Needed);
		}
		return Key;
	}
};

class SMonitorPage : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SMonitorPage) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs) {}
	void SetView(FMonitorView&& InView) { View = MoveTemp(InView); }

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(ScreenSizeInModel.Y, ScreenSizeInModel.X) * TerminalScale * ScreenPixelsPerCm; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
	{
		const FVector2f Size = Geometry.GetLocalSize();
		const FPainter Back{ Out, Geometry, Layer };
		const FPainter Halo{ Out, Geometry, Layer + 1 };  // зарево под светящимся
		const FPainter Ink{ Out, Geometry, Layer + 2 };   // светящееся
		const FPainter Over{ Out, Geometry, Layer + 3 };  // тёмное поверх светящейся плашки
		const float Left = SideGap;
		const float Right = Size.X - SideGap;
		const float Width = Right - Left;
		Back.Box(FVector2f::ZeroVector, Size, ScreenBack);

		// Шапка: вахта слева, время справа — крупными цифрами с круглой точкой. В финале ночи время — таймер до рассвета:
		// он и подпись к нему красные, под цифрами мягкое красное зарево; всё мерцает.
		const FLinearColor Alarm(Phosphor::Red.R * View.Glow, Phosphor::Red.G * View.Glow, Phosphor::Red.B * View.Glow, Phosphor::Red.A);
		const float TitleBase = 64.3f;
		const float TitleWidth = Ink.Text(View.Title, FVector2f(Left, TitleBase - DotAscent * TitleFont), EFont::Dot, TitleFont, Phosphor::Green, 50);
		const float ExtraSize = View.bFinal ? FinalLabelFont : ExtraFont;
		Ink.Text(View.Extra, FVector2f(Left + TitleWidth + 20, TitleBase - DotAscent * ExtraSize), EFont::Dot, ExtraSize, View.bFinal ? Alarm : Phosphor::Amber, 60);
		const bool bWord = !View.Time.IsEmpty() && !View.Time.GetCharArray().ContainsByPredicate([](TCHAR Char) { return FChar::IsDigit(Char); });
		if (bWord)
		{
			const float WordWidth = MeasureText(View.Time, EFont::Dot, WordFont, 120);
			const FVector2f Corner(Right - WordWidth - 25, 14.4f);
			Ink.Box(Corner, FVector2f(WordWidth + 25, 53.6f), Phosphor::Green);
			Over.Text(View.Time, Corner + FVector2f(15, -1.2f), EFont::Dot, WordFont, Phosphor::Ink, 120);
		}
		else
		{
			const float TimeWidth = MeasureText(View.Time, EFont::DotRound, TimeFont, 30);
			if (View.bFinal)
			{
				Halo.Soft(FVector2f(Right - TimeWidth - TimerGlowPad, 0), FVector2f(TimeWidth + 2 * TimerGlowPad, HeadRuleY), TimerGlowPad,
					FLinearColor(Alarm.R, Alarm.G, Alarm.B, TimerGlowAlpha));
			}
			Ink.Text(View.Time, FVector2f(Right - TimeWidth, 66.f - DotAscent * TimeFont), EFont::DotRound, TimeFont, View.bFinal ? Alarm : Phosphor::Green, 30);
		}
		Ink.Box(FVector2f(Left, HeadRuleY), FVector2f(Width, RuleHeight), Phosphor::Dim);
		float Y = HeadRuleY + RuleHeight + 12;

		// Подсказка: метка важности и строка. Обычная — «>», беда — янтарная плашка, «замри» — красная, мигает.
		if (View.Level != EHintLevel::None)
		{
			const bool bInfo = View.Level == EHintLevel::Info;
			const FLinearColor Color = View.Level == EHintLevel::Danger ? Phosphor::Red : (bInfo ? HintGreen : Phosphor::Amber);
			const FString Key = !View.HintKey.IsEmpty() ? View.HintKey : FString(bInfo ? TEXT(">") : TEXT("!"));
			const float KeyWidth = MeasureText(Key, EFont::Dot, TagFont, 80);
			float TagWidth = KeyWidth;
			if (bInfo)
			{
				Ink.Text(Key, FVector2f(Left, Y - 0.8f), EFont::Dot, TagFont, Phosphor::Dim, 80);
			}
			else
			{
				TagWidth = KeyWidth + 18;
				const bool bLit = View.Level == EHintLevel::Warn || View.bBlink;
				if (bLit)
				{
					Ink.Box(FVector2f(Left, Y), FVector2f(TagWidth, 32), Color);
				}
				else
				{
					Ink.Frame(FVector2f(Left, Y), FVector2f(TagWidth, 32), 3, Color);
				}
				Over.Text(Key, FVector2f(Left + 10, Y - 0.8f), EFont::Dot, TagFont, bLit ? Phosphor::Ink : Color, 80);
			}
			const float TextX = Left + TagWidth + 12;
			const TArray<FString> Lines = WrapText(View.Hint, EFont::Mono, HintFont, Right - TextX);
			for (int32 Index = 0; Index < Lines.Num(); ++Index)
			{
				Ink.Text(Lines[Index], FVector2f(TextX, Y + 1.7f + Index * HintLine), EFont::Mono, HintFont, Color);
			}
			Y += FMath::Max(32.f, Lines.Num() * HintLine) + 10;
		}

		// Задачи вахты: квадратик-отметка, название и счёт; сделанное тускнеет.
		if (!View.Tasks.IsEmpty())
		{
			float X = Left + Ink.Text(View.TasksName, FVector2f(Left, Y + (DotBase - DotAscent) * TaskFont), EFont::Dot, TaskFont, Phosphor::Dim, 60) + TaskGap;
			for (const FMonitorTask& Task : View.Tasks)
			{
				const float ChipWidth = GetChipWidth(Task, TaskFont);
				if (X + ChipWidth > Right && X > Left)
				{
					X = Left;
					Y += TaskFont + 6;
				}
				PaintChip(Ink, Task, FVector2f(X, Y), TaskFont, Task.Done >= Task.Needed ? Phosphor::Dim : Phosphor::Green);
				X += ChipWidth + TaskGap;
			}
			Y += TaskFont + 10;
			Ink.Box(FVector2f(Left, Y), FVector2f(Width, RuleHeight), Phosphor::Dim);
			Y += RuleHeight + 12;
		}

		const float Bottom = Size.Y - BottomGap;
		if (View.Summary.IsValid())
		{
			PaintSummary(Ink, Y, Left, Right);
		}
		else
		{
			PaintMessage(Ink, Y, Left, Width, Bottom);
		}

		// Метка «дальше» в углу экрана: мигает, пока итог ждёт клавишу на корпусе.
		if (!View.Next.IsEmpty())
		{
			const FString Text = View.Next + TEXT(" >>");
			const float TextWidth = MeasureText(Text, EFont::Dot, NextFont, 120);
			const FVector2f Corner(Right - TextWidth - 24, Bottom - 46);
			if (View.bBlink)
			{
				Ink.Box(Corner, FVector2f(TextWidth + 24, 46), Phosphor::Amber);
			}
			else
			{
				Ink.Frame(Corner, FVector2f(TextWidth + 24, 46), 3, Phosphor::Amber);
			}
			Over.Text(Text, Corner + FVector2f(14, 0.8f), EFont::Dot, NextFont, View.bBlink ? Phosphor::Ink : Phosphor::Amber, 120);
		}

		// Поверх всего — строки развёртки и тень к краям стекла: экран — кинескоп, а не картинка.
		PaintTubeGlass(FPainter{ Out, Geometry, Layer + 4 }, Size);
		return Layer + 4;
	}

private:
	static float GetChipWidth(const FMonitorTask& Task, float Font)
	{
		const FString Count = FString::Printf(TEXT("%d/%d"), Task.Done, Task.Needed);
		return TaskBox + 9 + MeasureText(Task.Name, EFont::Dot, Font, 60) + 9 + MeasureText(Count, EFont::Dot, Font, 60);
	}

	// Задача одной строкой: квадратик (сделано — залит), название, счёт. Corner — левый верх строки высотой в кегль.
	static void PaintChip(const FPainter& Ink, const FMonitorTask& Task, const FVector2f& Corner, float Font, const FLinearColor& Color)
	{
		const FVector2f BoxCorner = Corner + FVector2f(0, DotBase * Font - TaskBox);
		if (Task.Done >= Task.Needed)
		{
			Ink.Box(BoxCorner, FVector2f(TaskBox), Color);
		}
		else
		{
			Ink.Frame(BoxCorner, FVector2f(TaskBox), 3, Color);
		}
		const FVector2f TextCorner = Corner + FVector2f(TaskBox + 9, (DotBase - DotAscent) * Font);
		const float NameWidth = Ink.Text(Task.Name, TextCorner, EFont::Dot, Font, Color, 60);
		Ink.Text(FString::Printf(TEXT("%d/%d"), Task.Done, Task.Needed), TextCorner + FVector2f(NameWidth + 9, 0), EFont::Dot, Font, Color, 60);
	}

	// Сообщение печатается по буквам, в месте печати — каретка. Короткая первая строка прописными («НАЧАЛО ВАХТЫ»,
	// «ПЕЛЕНГ 214°») — заголовок. Сообщение длиннее экрана показывает последние строки — как терминал, который
	// прокручивает текст вверх.
	void PaintMessage(const FPainter& Ink, float Y, float Left, float Width, float Bottom) const
	{
		FString Body = View.Message;
		int32 Typed = View.Typed;
		int32 Break = INDEX_NONE;
		if (Body.FindChar(TEXT('\n'), Break) && Break > 0 && Break <= HeadingMaxChars && Body.Left(Break) == Body.Left(Break).ToUpper())
		{
			const FString Heading = Body.Left(Break);
			Body = Body.Mid(Break + 1);
			Ink.Text(Heading.Left(Typed), FVector2f(Left, Y + (DotBase - DotAscent) * HeadingFont), EFont::Dot, HeadingFont, Phosphor::Green, 100);
			Typed = FMath::Max(Typed - Heading.Len() - 1, 0);
			Y += HeadingFont + 5;
		}
		const TArray<FString> Lines = WrapText(Body, EFont::Mono, MessageFont, Width);
		int32 Last = 0;  // строка, в которой сейчас печать
		while (Last + 1 < Lines.Num() && GetTypedInLine(Lines, Last + 1, Typed) > 0)
		{
			++Last;
		}
		const int32 Fits = FMath::Max(1, FMath::FloorToInt32((Bottom - Y) / MessageLine));
		const int32 First = FMath::Max(Last + 1 - Fits, 0);
		for (int32 Index = First; Index <= Last && Index < Lines.Num(); ++Index)
		{
			const FVector2f Corner(Left, Y + (Index - First) * MessageLine + 1.3f);
			const float Printed = Ink.Text(Lines[Index].Left(GetTypedInLine(Lines, Index, Typed)), Corner, EFont::Mono, MessageFont, Phosphor::Green);
			if (Index == Last && View.bBlink)
			{
				Ink.Box(Corner + FVector2f(Printed + 1, 3.6f), FVector2f(0.52f * MessageFont, 1.02f * MessageFont), Phosphor::Green);
			}
		}
	}

	// Итог вахты — таблицей: чем кончилась, что сделано, что поднято, куда ушёл заряд. Строки проявляются по очереди.
	void PaintSummary(const FPainter& Ink, float Y, float Left, float Right) const
	{
		const FMonitorSummary& Summary = *View.Summary;
		const float TextShift = (DotBase - DotAscent) * RowFont;
		// Чем кончилась вахта: строки провала длиннее экрана, поэтому переносятся по словам, а не обрезаются.
		const TArray<FString> ResultLines = WrapText(Summary.Result, EFont::Dot, ResultFont, Right - Left, 60);
		for (int32 Index = 0; Index < ResultLines.Num() && View.SummaryShare > 0.12f; ++Index)
		{
			Ink.Text(ResultLines[Index], FVector2f(Left, Y + Index * ResultLine + (DotBase - DotAscent) * ResultFont), EFont::Dot, ResultFont, Phosphor::Green, 60);
		}
		Y += ResultFont + 14 + FMath::Max(ResultLines.Num() - 1, 0) * ResultLine;
		const float BodyX = Left + RowNameWidth;
		const auto Row = [&](int32 Index, const FString& Name)
		{
			const bool bShown = View.SummaryShare > 0.3f + Index * 0.22f;
			if (bShown)
			{
				Ink.Text(Name, FVector2f(Left, Y + TextShift), EFont::Dot, RowFont, Phosphor::Dim, 50);
			}
			return bShown;
		};

		// Сделано: выполненное — зелёным, невыполненное — янтарным.
		float X = BodyX;
		const bool bQuota = Row(0, View.QuotaName);
		for (const FMonitorTask& Task : Summary.Quota)
		{
			const float ChipWidth = GetChipWidth(Task, RowFont);
			if (X + ChipWidth > Right && X > BodyX)
			{
				X = BodyX;
				Y += RowLine;
			}
			if (bQuota)
			{
				PaintChip(Ink, Task, FVector2f(X, Y), RowFont, Task.Done >= Task.Needed ? Phosphor::Green : Phosphor::Amber);
			}
			X += ChipWidth + 20;
		}
		Y += RowLine + 9;

		// Поднято.
		const bool bFinds = Row(1, View.FindsName);
		for (const FString& Line : WrapText(Summary.Finds, EFont::Dot, RowFont, Right - BodyX, 50))
		{
			if (bFinds)
			{
				Ink.Text(Line, FVector2f(BodyX, Y + TextShift), EFont::Dot, RowFont, Phosphor::Green, 50);
			}
			Y += RowLine;
		}
		Y += 9;

		// Заряд: название, полоска в долю от самого большого расхода, число.
		const bool bSpent = Row(2, View.SpentName);
		int32 Top = 1;
		for (const TPair<FString, int32>& Spend : Summary.Spent)
		{
			Top = FMath::Max(Top, Spend.Value);
		}
		X = BodyX;
		for (const TPair<FString, int32>& Spend : Summary.Spent)
		{
			if (X + SpendCellWidth - 20 > Right && X > BodyX)
			{
				X = BodyX;
				Y += RowLine;
			}
			if (bSpent)
			{
				Ink.Text(Spend.Key, FVector2f(X, Y + TextShift), EFont::Dot, RowFont, Phosphor::Green, 50);
				const float Bar = FMath::Max(3.f, SpendBarWidth * Spend.Value / Top);
				Ink.Box(FVector2f(X + SpendNameWidth + 8, Y + 9), FVector2f(Bar, 14), Phosphor::Green);
				Ink.Text(FString::FromInt(Spend.Value), FVector2f(X + SpendNameWidth + 16 + Bar, Y + TextShift), EFont::Dot, RowFont, Phosphor::Green, 50);
			}
			X += SpendCellWidth;
		}
	}

	FMonitorView View;
};

ATaskMonitor::ATaskMonitor()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ATaskMonitor::BeginPlay()
{
	Super::BeginPlay();
	Director = GetWorld()->GetSubsystem<UWatchDirector>();
	Radio = GetWorld()->GetSubsystem<URadioSystem>();
	Ship = GetWorld()->GetSubsystem<UShipState>();

	USceneComponent* Face = AddScreenFace(this, TerminalFoot);
	UStaticMeshComponent* Model = AddScreenModel(this, Face, TerminalPath, TerminalScale);

	// Экран рисует свой виджет (SMonitorPage) сверху вниз: вахта и время, подсказка, задачи, сообщение.
	Page = SNew(SMonitorPage);
	const FVector ScreenCenter = ModelPoint(ScreenInModel);
	const FVector2D ScreenSize = ScreenSizeInModel * TerminalScale;
	Screen = UPanelText::AddWidget(this, Face, ScreenCenter, ScreenSize, Page.ToSharedRef(), FRotator::ZeroRotator, ScreenPixelsPerCm);
	Screen->ShimmerAsScreen();

	// Щелчок по экрану подводит к нему камеру: невидимая пластина ловит щелчок, корпус обводится, как предмет подхода.
	UApproachSpot* Spot = UApproachSpot::Add(this, Face, ScreenCenter, FRotator::ZeroRotator, EyeInFront);
	Spot->bElectronic = true;
	Spot->Parts.Add(AddHitBox(this, Face, TEXT("Cube"), ScreenCenter, FVector(ScreenSize, 1)));
	if (Model)
	{
		Spot->Parts.Add(Model);
	}
}

void ATaskMonitor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FLabelData& Labels = GetLabels();

	// Итог снимается один раз, когда вахта кончилась: свет и после неё тратит заряд, и итог менялся бы на глазах.
	if (Director->GetPhase() != EWatchPhase::Summary || Director->GetEndReason() == EWatchEnd::None)
	{
		Summary.Reset();
	}
	else if (!Summary.IsValid())
	{
		Summary = MakeShared<FMonitorSummary>();
		Summary->Result = GetWatchEndText(*Ship, *Director, Labels);
		Summary->Quota = GetTasks();
		const TArray<FString> Lifted = Director->GetLiftedTexts();
		Summary->Finds = Lifted.IsEmpty() ? Labels.GotNothing : FString::Join(Lifted, TEXT(" · "));
		const TPair<const FString*, EConsumer> Spenders[] = { { &Labels.SwitchLight, EConsumer::Light }, { &Labels.SwitchRadio, EConsumer::Radio },
			{ &Labels.SwitchEngine, EConsumer::Engine }, { &Labels.SwitchWinch, EConsumer::Winch } };
		for (const TPair<const FString*, EConsumer>& Spender : Spenders)
		{
			Summary->Spent.Emplace(*Spender.Key, FMath::RoundToInt32(Ship->GetSpent(Spender.Value)));
		}
	}

	// Сообщение печатается по буквам. Заново — только когда оно правда сменилось: общее начало с напечатанным остаётся
	// на экране, допечатывается хвост; то, что уже было на экране целиком (у объявления убрали заголовок, подсказка
	// вернулась после сигнала), появляется сразу. Итог проявляется в том же темпе: его «сообщение» — строка-счётчик
	// длиной SummaryChars.
	if (Ship->GetWatchStarts() != TypedStarts)
	{
		TypedStarts = Ship->GetWatchStarts();
		Typed.Reset();
	}
	const FString Target = Summary.IsValid() ? FString::ChrN(SummaryChars, TEXT('.')) + Summary->Result : GetMessage();
	bool bNewMessage = false;
	if (Target != Printing)
	{
		const FString Shown = Printing.Left(FMath::FloorToInt32(PrintedChars));
		int32 Same = 0;
		while (Same < Shown.Len() && Same < Target.Len() && Shown[Same] == Target[Same])
		{
			++Same;
		}
		PrintedChars = (Typed.Contains(Target) || (!Target.IsEmpty() && Shown.Contains(Target, ESearchCase::CaseSensitive))) ? Target.Len() : Same;
		// Новое сообщение, а не допечатанный хвост и не вернувшееся прежнее: начинается иначе и будет печататься.
		bNewMessage = Same == 0 && PrintedChars < Target.Len();
		Printing = Target;
	}
	PrintedChars = FMath::Min(PrintedChars + CharsPerSecond * FApp::GetDeltaTime(), double(Target.Len()));
	if (PrintedChars >= Target.Len() && !Summary.IsValid())
	{
		Typed.Add(Target);
	}

	FMonitorView View;
	View.Title = Director->GetWatch().Title;
	View.Time = GetTime();
	if (Director->GetPhase() != EWatchPhase::Summary && Director->IsWhaleChase())
	{
		View.Extra = FString::Printf(TEXT("%s %d"), *Labels.WhaleGap, FMath::CeilToInt32(Director->GetWhaleGap()));
	}
	View.bFinal = Director->GetPhase() != EWatchPhase::Summary && Director->IsNightFinal();
	if (View.bFinal)
	{
		View.Extra = Labels.FinalTimer;
		View.Glow = ElectricFlicker(GetWorld()->GetRealTimeSeconds(), GetGameInstance()->GetSubsystem<UGameData>()->GetLook().FlickerSlotSeconds,
			TimerFlickerChance, TimerFlickerDepth);
	}
	View.Hint = GetHint(View.Level);
	// «ЗАМРИ: мышь не двигай…» — слово прописными до двоеточия становится меткой.
	int32 Colon = INDEX_NONE;
	if (View.Hint.FindChar(TEXT(':'), Colon) && Colon >= 3 && !View.Hint.Left(Colon).Contains(TEXT(" ")) && View.Hint.Left(Colon) == View.Hint.Left(Colon).ToUpper())
	{
		View.HintKey = View.Hint.Left(Colon);
		View.Hint = View.Hint.Mid(Colon + 1).TrimStart();
	}
	View.TasksName = Labels.MonitorTasks;
	if (Director->GetPhase() != EWatchPhase::Summary)
	{
		View.Tasks = GetTasks();
	}
	View.Summary = Summary;
	View.SummaryShare = Summary.IsValid() ? float(PrintedChars / Target.Len()) : 0.f;
	View.Message = Summary.IsValid() ? FString() : Target;
	View.Typed = FMath::FloorToInt32(PrintedChars);
	View.QuotaName = Labels.Quota;
	View.FindsName = Labels.GotFinds;
	View.SpentName = Labels.Spent;
	View.Next = IsSummaryWaiting() ? (Director->IsLastWatch() ? Labels.ToEnding : Labels.NextWatch) : FString();
	View.bBlink = FMath::Fmod(GetWorld()->GetRealTimeSeconds(), 2 * CursorBlinkSeconds) < CursorBlinkSeconds;

	// Новое на экране — звук у монитора (ACabinSound): новое сообщение, другая подсказка, задачи сдвинулись.
	// Время, расстояние до кракена и мигание курсора новым не считаются, погасшая подсказка и пустой список — тоже.
	const FString Hint = View.HintKey + TEXT("|") + View.Hint;
	FString Tasks;
	for (const FMonitorTask& Task : View.Tasks)
	{
		Tasks += FString::Printf(TEXT("|%s %d/%d"), *Task.Name, Task.Done, Task.Needed);
	}
	const bool bNewHint = !View.Hint.IsEmpty() && Hint != NewsHint;
	const bool bNewTasks = !Tasks.IsEmpty() && Tasks != NewsTasks;
	NewsCount += bNewMessage || bNewHint || bNewTasks ? 1 : 0;
	NewsHint = Hint;
	NewsTasks = Tasks;

	// Экран — текстура: перерисовывается, только когда на нём что-то изменилось.
	const FString Key = View.GetKey();
	if (Key != ShownKey)
	{
		ShownKey = Key;
		Page->SetView(MoveTemp(View));
		Screen->RequestRedraw();
	}
}

bool ATaskMonitor::IsSummaryWaiting() const
{
	const AUnmooredPlayerController* Player = GetPlayer(GetWorld());
	return Player && Player->IsSummaryWaiting();
}

FString ATaskMonitor::GetTime() const
{
	if (Director->GetPhase() == EWatchPhase::Summary)
	{
		return Director->GetEndReason() == EWatchEnd::None ? FString() : GetLabels().SummaryTitle;
	}
	// Вахта-учение без часов: на их месте слово; в финале ночи — таймер до рассвета. Секунды округляются вверх: 0:00 значит,
	// что время действительно вышло.
	if (!Director->IsTimed() && !Director->IsNightFinal())
	{
		return GetLabels().NoClock;
	}
	const int32 Seconds = FMath::CeilToInt32(Director->IsNightFinal() ? Director->GetFinalLeft() : Director->GetTimeLeft());
	return FString::Printf(TEXT("%d:%02d"), Seconds / 60, Seconds % 60);
}

FString ATaskMonitor::GetHint(EHintLevel& Level) const
{
	const FLabelData& Labels = GetLabels();
	Level = EHintLevel::Info;
	if (Director->GetPhase() == EWatchPhase::Summary)
	{
		Level = IsSummaryWaiting() ? EHintLevel::Info : EHintLevel::None;
		return IsSummaryWaiting() ? Labels.HintNext : FString();
	}

	// Подсказка — что сделать дальше. Важнее неё только беды: монстр рядом, отключённый щиток, потерянный в тумане курс.
	const UMonsterSystem* Monster = GetWorld()->GetSubsystem<UMonsterSystem>();
	const EMonsterState MonsterState = Monster->GetState();
	if (MonsterState == EMonsterState::Listen)
	{
		Level = EHintLevel::Danger;
		const EMonsterVisit Kind = Monster->GetVisitKind();
		return Kind == EMonsterVisit::Door ? Labels.HintMonsterDoor : (Kind == EMonsterVisit::Hand ? Labels.HintMonsterHand : Labels.HintMonsterListen);
	}
	Level = EHintLevel::Warn;
	if (MonsterState == EMonsterState::Approach)
	{
		return Labels.HintMonsterNear;
	}
	if (GetWorld()->GetSubsystem<UPowerSystem>()->IsBreakerTripped())
	{
		return Labels.HintBreaker;
	}
	if (Director->IsCourseLost())
	{
		return Labels.HintFog;
	}
	// Идёт обучение: вместо обычной подсказки — строка урока, та же, что над кадром («ЭФИР: включи приёмник…»).
	Level = EHintLevel::Info;
	if (const AUnmooredPlayerController* Player = GetPlayer(GetWorld()); Player && !Player->GetTutorText().IsEmpty())
	{
		return Player->GetTutorText();
	}
	switch (Director->GetNextStep())
	{
	case ENextStep::Signal:  return Labels.HintAir;
	case ENextStep::Course:  return Labels.HintCourse;
	case ENextStep::Ignition: return Labels.HintTransit;
	case ENextStep::Moving:  return Labels.HintMoving;
	case ENextStep::Lift:    return Labels.HintFind;
	case ENextStep::Lifting: return Labels.HintLift;
	case ENextStep::Grab:    return Labels.HintGrab;
	case ENextStep::Rest:    return Labels.HintRest;
	case ENextStep::Repair:  return Labels.HintRepair;
	case ENextStep::Dawn:    return Labels.HintDawn;
	case ENextStep::BreakFree: return Labels.HintGrip;
	default:
		Level = EHintLevel::None;
		return FString();
	}
}

TArray<FMonitorTask> ATaskMonitor::GetTasks() const
{
	// Задачи вахты (квота): действий, которых в квоте нет, в списке нет.
	const FLabelData& Labels = GetLabels();
	const FString* Names[TaskCount] = { &Labels.QuotaSignals, &Labels.QuotaCourses, &Labels.QuotaLifts, &Labels.QuotaRepairs };
	TArray<FMonitorTask> Tasks;
	for (int32 Task = 0; Task < TaskCount; ++Task)
	{
		const int32 Needed = Director->GetNeeded(ETask(Task));
		if (Needed > 0)
		{
			Tasks.Add({ *Names[Task], FMath::Min(Director->GetDone(ETask(Task)), Needed), Needed });
		}
	}
	return Tasks;
}

FString ATaskMonitor::GetMessage() const
{
	const FLabelData& Labels = GetLabels();

	// Событие внутри дня печатается само, поверх всего.
	const FString& SceneText = GetWorld()->GetSubsystem<UCutsceneSystem>()->GetTapeText();
	if (!SceneText.IsEmpty())
	{
		return SceneText;
	}

	// Вахта не идёт, а итога нет (открыто меню): экран пуст.
	if (Director->GetPhase() == EWatchPhase::Summary)
	{
		return FString();
	}

	// Начало вахты: объявление печатается вместе с побудкой.
	if (Director->GetPhase() == EWatchPhase::Wake)
	{
		return Labels.MonitorStart + TEXT("\n") + Director->GetWakeText();
	}

	// Идёт приём: пеленг (если сигнал ведёт к точке), потом текст.
	if (Radio->HasBearing())
	{
		return Radio->GetBearing() < 0 ? Radio->GetDecodedText()
			: FString::Printf(TEXT("%s %d°\n%s"), *Labels.Bearing, Radio->GetBearing(), *Radio->GetDecodedText());
	}

	// Ничего не принимается: принятые за вахту сигналы, а пока их нет — утреннее объявление.
	TArray<FString> Heard;
	for (const FReceivedMessage& Received : Ship->GetMessages())
	{
		if (!Received.Text.IsEmpty())
		{
			Heard.Add(Received.Bearing < 0 ? FString::Printf(TEXT("%s: %s"), *Labels.StatusReceived, *Received.Text)
				: FString::Printf(TEXT("%s %d°: %s"), *Labels.StatusReceived, Received.Bearing, *Received.Text));
		}
	}
	return Heard.IsEmpty() ? Director->GetWatch().WakeText : FString::Join(Heard, TEXT("\n"));
}

AMonitorButton::AMonitorButton()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AMonitorButton::BeginPlay()
{
	Super::BeginPlay();

	// Клавиша — на корпусе терминала, в тех же осях, что и его экран: корпус ставит ATaskMonitor, здесь — только клавиша.
	USceneComponent* Face = AddScreenFace(this, TerminalFoot);
	const FVector Key = ModelPoint(KeyInModel);
	const FPushButton Push = AddPushButton(this, Face, FVector2D(Key.X, Key.Y), FVector2D(6, 6), 4.5);
	PressPart = Push.Hit;
	Cap = Push.Cap;
	Label = UPanelText::AddPlate(this, Face, Key + KeyLabelShift, EPlate::Small, KeyLabelRoomCm);  // подпись клавиши, как у ручек
}

bool AMonitorButton::IsReady() const
{
	const AUnmooredPlayerController* Player = GetPlayer(GetWorld());
	return Player && Player->IsSummaryWaiting();
}

void AMonitorButton::Pressed()
{
	if (AUnmooredPlayerController* Player = GetPlayer(GetWorld()); Player && IsReady())
	{
		Player->ContinueWatch();
	}
}

EPressable AMonitorButton::GetPressable() const
{
	return IsReady() ? EPressable::Press : EPressable::Locked;
}

void AMonitorButton::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Пока итог ждёт игрока, клавиша мягко пульсирует янтарём; подпись — «дальше» или, после последней вахты, «что дальше».
	const UWatchDirector* Director = GetWorld()->GetSubsystem<UWatchDirector>();
	const FString Text = Director->IsLastWatch() ? GetLabels().ToEnding : GetLabels().NextWatch;
	if (Text != ShownLabel)
	{
		ShownLabel = Text;
		Label->SetText(Text);
	}
	const float Pulse = 0.75f + 0.25f * FMath::Cos(2.f * PI * float(GetWorld()->GetRealTimeSeconds()) / KeyPulseSeconds);
	SetBasicShapeColor(Cap, IsReady() ? KeyReady * Pulse : KeyIdle);
}
