#include "Bridge/PanelText.h"

#include "Bridge/Ambient.h"
#include "Bridge/BridgeShapes.h"
#include "Components/StaticMeshComponent.h"
#include "Cutscene/CutsceneSystem.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Instruments/InstrumentParts.h"
#include "Misc/App.h"
#include "ProceduralMeshComponent.h"
#include "UI/Painter.h"
#include "Unmoored.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	// Чёткость надписи: столько точек текстуры приходится на сантиметр панели.
	const double TextPixelsPerCm = 24.0;

	// Число в трафарете под надписью: по нему постобработка PSX узнаёт надпись и не укрупняет её
	// (то же число — TEXT_STENCIL в Tools/import_psx_shader.py).
	const int32 TextStencil = 1;

	// Пластинка: высота и поле по бокам (см), шрифт гравировки, его кегль в точках текстуры и разрядка в тысячных кегля.
	struct FPlateLook
	{
		double Height;
		double Margin;
		EFont Font;
		float FontPixels;
		int32 Tracking;
	};
	const FPlateLook Plates[] =
	{
		{ 2.2, 0.6, EFont::SerifBold, 36.f, 80 },   // EPlate::Regular
		{ 1.8, 0.45, EFont::SerifBold, 30.f, 60 },  // EPlate::Small
		{ 1.6, 0.3, EFont::SerifBold, 26.f, 40 },   // EPlate::Tiny
		{ 5.4, 1.4, EFont::Title, 62.f, 160 },      // EPlate::Title
	};
	const double PlateThickness = 0.12;  // у шильдика поста — TitleThickness
	const double TitleThickness = 0.3;
	const double PlateCorner = 0.16;
	const double PlateChamfer = 0.05;
	const double TextLift = 0.03;        // гравировка — чуть выше металла, чтобы не мерцала с ним
	const double CrispMargin = 0.4;      // PSX не укрупняет пластинку вместе с её краями: трафарет шире неё на столько

	// Латунь пластинки: темнее и гуще латуни рамок (Finishes::Brass) — под лампой кабины та выцветает в кремовый.
	const FFinish PlateBrass{ FLinearColor(0.21f, 0.125f, 0.03f), 0.38f };
	// Шильдик поста стоит на кромке стола лицом к лампе кабины и под ней выгорает добела: его латунь вдвое темнее и матовее.
	const FFinish TitleBrass{ FLinearColor(0.10f, 0.058f, 0.014f), 0.6f };

	// Штрих гравировки утолщён обводкой того же цвета: на кадре буква — около семи точек в высоту.
	const int32 EngraveOutline = 1;

	// Ночью гравировка светится: в буквах светящаяся краска, как на старых судовых приборах. Цвет свечения —
	// PlateGlowColor в look.json; загорается она посреди сумерек, гаснет посреди рассвета, за GlowSeconds настоящего времени.
	const float GlowSeconds = 2.f;

	// Врезанная линия шильдика: в RuleInset от края, чернёная.
	const double RuleInset = 0.4;
	const double RuleWidth = 0.12;
	const double RuleHeight = 0.05;

	// Гравировка с чернением; под буквой — светлая кромка, как у выбитого в металле.
	const FLinearColor EngraveEdge(1.f, 0.81f, 0.40f, 0.28f);
	const FVector2D EngraveEdgeOffset(0, 1.5);

	// Разрядка в точках текстуры: Slate добавляет её после каждой буквы, в том числе после последней.
	float GetTrackingPixels(const FPlateLook& Look)
	{
		return Look.FontPixels * Look.Tracking / 1000.f;
	}

	double GetThickness(EPlate Kind)
	{
		return Kind == EPlate::Title ? TitleThickness : PlateThickness;
	}
}

UPanelText* UPanelText::Add(AActor* Owner, USceneComponent* Parent, const FVector& Center, const FVector2D& Size,
	const FSlateFontInfo& Font, const FLinearColor& Color, ETextPlace Place)
{
	const bool bCenter = Place == ETextPlace::Center;
	const TSharedRef<STextBlock> TextBlock = SNew(STextBlock)
		.Font(Font)
		.ColorAndOpacity(Color)
		.Justification(bCenter ? ETextJustify::Center : ETextJustify::Left)
		.AutoWrapText(true);
	const TSharedRef<SWidget> Face = SNew(SBox)
		.VAlign(bCenter ? VAlign_Center : VAlign_Top)
		[
			TextBlock
		];
	UPanelText* Label = AddWidget(Owner, Parent, Center, Size, Face, FRotator::ZeroRotator, TextPixelsPerCm);
	Label->TextBlock = TextBlock;
	return Label;
}

UPanelText* UPanelText::AddPlate(AActor* Owner, USceneComponent* Parent, const FVector& Center, EPlate Kind, double RoomCm)
{
	const FPlateLook& Look = Plates[int32(Kind)];
	const TSharedRef<STextBlock> TextBlock = SNew(STextBlock)
		.Font(GetOutlinedFont(Look.Font, Look.FontPixels, Look.Tracking, EngraveOutline, Chart::Engrave))
		.ColorAndOpacity(Chart::Engrave)
		.ShadowOffset(EngraveEdgeOffset)
		.ShadowColorAndOpacity(EngraveEdge)
		.Justification(ETextJustify::Center);
	// Слева — поле в разрядку: она стоит и после последней буквы, без поля текст съехал бы от середины влево.
	const TSharedRef<SWidget> Face = SNew(SBox)
		.VAlign(VAlign_Center)
		.Padding(FMargin(GetTrackingPixels(Look), 0, 0, 0))
		[
			TextBlock
		];
	// Размер текстуры и пластинки станет известен с текстом (FitPlate); до тех пор надпись пустая.
	const FVector Top = Center + FVector(0, 0, GetThickness(Kind) + TextLift);
	UPanelText* Label = AddWidget(Owner, Parent, Top, FVector2D(Look.Height, Look.Height), Face, FRotator::ZeroRotator, TextPixelsPerCm);
	Label->TextBlock = TextBlock;
	Label->bPlate = true;
	Label->Kind = Kind;
	Label->PlateCenter = Center;
	Label->RoomCm = RoomCm;
	return Label;
}

UPanelText* UPanelText::AddWidget(AActor* Owner, USceneComponent* Parent, const FVector& Center, const FVector2D& Size,
	TSharedRef<SWidget> Widget, const FRotator& Rotation, double PixelsPerCm)
{
	UPanelText* Label = NewObject<UPanelText>(Owner);
	Label->SetupAttachment(Parent);

	// Виджет смотрит вдоль своей оси X, верх текста — его ось Z.
	// На панели текст смотрит на игрока (Z панели), верх текста — вверх по панели (X панели).
	const FQuat Turn = Rotation.Quaternion();
	Label->SetRelativeLocationAndRotation(Center, Turn * FRotationMatrix::MakeFromXZ(FVector::UpVector, FVector::ForwardVector).ToQuat());
	Label->SetRelativeScale3D(FVector(1.0 / PixelsPerCm));
	Label->SetDrawSize(FVector2D(Size.Y, Size.X) * PixelsPerCm);
	Label->SetBlendMode(EWidgetBlendMode::Transparent);
	Label->SetCastShadow(false);

	// Надпись не перехватывает клики, предназначенные приборам, и перерисовывается только при смене текста.
	Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Label->SetManuallyRedraw(true);
	Label->SetSlateWidget(Widget);
	Label->RegisterComponent();

	// Карточка под надписью: на кадре её нет, она только пишет в трафарет место надписи.
	// Сама надпись прозрачная (виджет), а прозрачное в трафарет не пишется.
	if (UStaticMeshComponent* Card = AddBasicShape(Owner, Parent, NAME_None, TEXT("Cube"), Center, FVector(Size.X, Size.Y, 0.1), FLinearColor::Black))
	{
		Card->SetRelativeRotation(Turn);
		Card->SetRenderInMainPass(false);
		Card->SetRenderInDepthPass(false);  // иначе карточка закрыла бы прозрачную надпись своей глубиной
		Card->SetRenderCustomDepth(true);
		Card->SetCustomDepthStencilValue(TextStencil);
		Card->SetCastShadow(false);
		Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Label->StencilCard = Card;
	}
	return Label;
}

void UPanelText::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const UWorld* World = GetWorld();
	const UGameData* Data = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UGameData>() : nullptr;
	const UCutsceneSystem* Cutscene = World ? World->GetSubsystem<UCutsceneSystem>() : nullptr;
	if (!Data || !Data->IsLoaded() || !Cutscene)
	{
		return;
	}
	if (bScreen)
	{
		Shimmer(this, ShimmerPhase);
	}
	if (!bPlate)
	{
		return;
	}
	// Днём буквы чернёные со светлой кромкой, ночью — светятся, а кромка гаснет. Латунь при этом не меняется:
	// её освещает сцена. Надпись — текстура, поэтому она перерисовывается только пока свечение меняется.
	Glow = FMath::FInterpConstantTo(Glow, Cutscene->GetDaylight() < 0.5f && !bKeepDark ? 1.f : 0.f, float(FApp::GetDeltaTime()), 1.f / GlowSeconds);
	if (Glow != ShownGlow)
	{
		ShownGlow = Glow;
		const FLinearColor& Paint = Data->GetLook().PlateGlowColor;
		TextBlock->SetColorAndOpacity(Chart::Engrave + (Paint - Chart::Engrave) * Glow);
		TextBlock->SetShadowColorAndOpacity(FLinearColor(EngraveEdge.R, EngraveEdge.G, EngraveEdge.B, EngraveEdge.A * (1 - Glow)));
		RequestRedraw();
	}
}

void UPanelText::ShimmerAsScreen()
{
	bScreen = true;
	ShimmerPhase = FMath::FRandRange(0.f, 10.f);
}

void UPanelText::Shimmer(UWidgetComponent* Screen, float Phase)
{
	// Тинт виджета — параметр его материала: текстура экрана при этом не перерисовывается.
	const UWorld* World = Screen->GetWorld();
	const FLookData& Look = World->GetGameInstance()->GetSubsystem<UGameData>()->GetLook();
	const float Depth = FMath::Lerp(Look.ScreenShimmerNight, Look.ScreenShimmerDay, World->GetSubsystem<UCutsceneSystem>()->GetDaylight());
	const float Share = ScreenShimmer(World->GetTimeSeconds() + Phase, Depth);
	Screen->SetTintColorAndOpacity(FLinearColor(Share, Share, Share, 1));
}

void UPanelText::SetText(const FString& Text)
{
	if (bPlate)
	{
		FitPlate(Text);
	}
	TextBlock->SetText(FText::FromString(Text));
	RequestRedraw();
}

double UPanelText::GetPlateWidth(EPlate Kind, const FString& Text)
{
	const FPlateLook& Look = Plates[int32(Kind)];
	return MeasureText(Text, Look.Font, Look.FontPixels, Look.Tracking) / TextPixelsPerCm + 2 * Look.Margin;
}

void UPanelText::FitPlate(const FString& Text)
{
	// Текст пластинки меняется редко (подпись клавиши, имя детали), поэтому пластинка просто строится заново.
	for (UProceduralMeshComponent* Old : { PlatePart.Get(), RulePart.Get() })
	{
		if (Old)
		{
			Old->DestroyComponent();
		}
	}
	PlatePart = nullptr;
	RulePart = nullptr;
	if (Text.IsEmpty())
	{
		return;
	}

	const FPlateLook& Look = Plates[int32(Kind)];
	const FVector2D Size(Look.Height, GetPlateWidth(Kind, Text));
	const double Thickness = GetThickness(Kind);
	PlatePart = AddPart(GetOwner(), GetAttachParent(), PlateCenter, PartShapes::Plate(Size, Thickness, PlateCorner, PlateChamfer), Kind == EPlate::Title ? TitleBrass : PlateBrass);
	if (Kind == EPlate::Title)
	{
		const FVector2D Inner = Size - FVector2D(2 * (RuleInset + RuleWidth));
		RulePart = AddPart(GetOwner(), GetAttachParent(), PlateCenter + FVector(0, 0, Thickness - 0.01), PartShapes::Frame(Inner, RuleWidth, RuleHeight), Finishes::Black);
	}
	SetDrawSize(FVector2D(Size.Y, Size.X) * TextPixelsPerCm);
	if (StencilCard)
	{
		PlaceBasicShape(StencilCard, PlateCenter + FVector(0, 0, Thickness + TextLift), FVector(Size.X + 2 * CrispMargin, Size.Y + 2 * CrispMargin, 0.1));
	}
	if (RoomCm > 0 && Size.Y > RoomCm)
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Plate \"%s\" is %.1f cm wide, its room is %.1f cm"), *Text, Size.Y, RoomCm);
	}
	SetShown(bShown);
}

void UPanelText::SetShown(bool bNewShown)
{
	bShown = bNewShown;
	SetVisibility(bShown);
	for (UProceduralMeshComponent* Part : { PlatePart.Get(), RulePart.Get() })
	{
		if (Part)
		{
			Part->SetVisibility(bShown);
		}
	}
}
