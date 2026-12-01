#include "Instruments/InventoryBox.h"

#include "Bridge/ApproachSpot.h"
#include "Bridge/BridgePawn.h"
#include "Bridge/BridgeShapes.h"
#include "Bridge/PanelText.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Cutscene/CutsceneSystem.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Instruments/InstrumentParts.h"
#include "Components/PointLightComponent.h"
#include "Instruments/InventoryItems.h"
#include "Misc/App.h"
#include "ProceduralMeshComponent.h"
#include "Ship/ShipState.h"
#include "Unmoored.h"
#include "Upgrades/UpgradeSystem.h"

namespace
{
	// Рычаг — на подложке PadLever (25, -58), 46 × 16 см: кулиса вдоль панели, рычаг ходит вверх и вниз по ней.
	const FVector2D LeverAt(22, -58);
	const FVector2D QuadrantSize(26, 8);
	const double HubZ = 2.6;                 // ось ступицы над панелью
	const double ArmLength = 11;
	const double GripLength = 6;
	const double LeverTiltDegrees = 30;      // вверх — ящик открыт, вниз — закрыт
	const float LeverSwingSpeed = 9;
	const float ItemTipShare = 0.05f;        // подпись вещи видна, пока курсор ближе этой доли высоты кадра к её середине
	const FVector LabelCenter(5, -58, 0.5);  // латунная пластинка под кулисой: сверху её закрывает шкала шума на колбе
	const double LabelRoomCm = 14;

	// Ящик — на подложке PadBox (25, 0), 46 × 92 см. Ноль ящика — середина верха его стенок. Закрытый ящик утоплен в стол,
	// над подложкой видна только створка. Выезжает вдоль Z панели на RiseCm, створка на петлях у дальней кромки
	// откидывается к стене: за вертикаль, чтобы не падала обратно.
	const FVector2D BoxCenter(25, 0);
	const FVector BoxSize(44, 90, 10);       // по X, по Y и глубина
	const double WallCm = 1;
	const double ClosedZ = 0.1;              // верх стенок закрытого ящика: створка лежит на нём, чуть выше подложки
	const double RiseCm = 15;
	const double LidCm = 1.2;
	const double LidOpenDegrees = -130;
	const float RiseSeconds = 1.1f;          // тяжёлый ящик трогается и встаёт плавно
	const float LidSeconds = 0.8f;
	const double LidOvershoot = 1.6;         // створка распахивается с размаху и чуть отыгрывает назад
	const double RailRadius = 0.7;

	// Ячейки: два ряда по пять, вещи — по порядку находок в watches.json, ближний ряд первым.
	const int32 Rows = 2;
	const int32 Columns = 5;
	const double DividerCm = 0.8;
	const double DividerHeightCm = 4;       // низкие перегородки: из центра кабины видно и дальний ряд
	const double RailWidthCm = 3.2;
	const double CellLampRadius = 0.7;

	const FFinish Olive{ FLinearColor(0.085f, 0.095f, 0.045f), 0.5f };   // эмаль стола «Инвентарь»
	const FFinish Wood{ FLinearColor(0.20f, 0.11f, 0.05f), 0.45f };
	const FFinish Cloth{ FLinearColor(0.025f, 0.065f, 0.035f), 0.95f };  // зелёное сукно
	const FLinearColor LampInstalled(0.10f, 0.95f, 0.20f);
	const FLinearColor LampFound(0.95f, 0.60f, 0.10f);
	const FLinearColor LampEmpty(0.03f, 0.02f, 0.02f);

	// Подход к открытому ящику: глаз над серединой дна на столько от неё (оси панели) — сверху видны оба ряда.
	const FVector BoxEye(-8, 0, 50);

	// Вещь у глаз: на столько своих радиусов от камеры, но не ближе HoldMinCm, и чуть левее оси взгляда (доля расстояния) —
	// справа от неё подпись. Подносится и кладётся за HoldSeconds настоящего времени; мышью за ширину кадра поворачивается
	// на TurnDegrees.
	const double HoldRadii = 2.7;
	const double HoldMinCm = 15;
	const double HoldLeftShare = 0.25;
	const float HoldSeconds = 0.45f;
	const double TurnDegrees = 360;

	// Деталь, унесённая от ящика, — в руке внизу слева в кадре: место в осях камеры, в долях того же расстояния
	// (вперёд, вправо, вверх; при обзоре 90° — пятая часть ширины кадра слева и три четверти высоты сверху).
	const FVector CarryPlace(2.4, -1.3, -0.75);

	// Деталь входит в гнездо за PlugSeconds настоящего времени: первую долю хода (PlugMoveShare) идёт из руки к точке
	// в PlugFrontCm перед устьем, уменьшаясь до радиуса PlugFitCm, потом входит в устье на PlugDepthCm, поворачиваясь
	// на PlugTwistDegrees вокруг его оси, и растворяется — масштаб к нулю.
	const float PlugSeconds = 1.5f;
	const double PlugMoveShare = 0.55;
	const double PlugFrontCm = 9;
	const double PlugFitCm = 3.2;
	const double PlugDepthCm = 4;
	const double PlugTwistDegrees = 120;

	// Свет вещи в руках. У глаз вещь оказывается у самой подсветки панели (она в 45 см над столом) и выгорала бы в белое
	// горячим пятном, поэтому в руках вещь — в канале освещения 2, как стёкла окон: её освещают ровная часть лампы кабины
	// и свой мягкий свет «из-за плеча» цвета лампы. Он стоит на постоянном расстоянии от вещи (HandOffset — в осях
	// камеры: к глазам, левее, выше), поэтому, пока вещь несут, она не светлеет и не темнеет.
	const float HandCandelas = 1.3f;
	const FVector HandOffset(-45, -15, 20);
	const float HandRadiusCm = 90.f;

	void LightItem(USceneComponent* Item, bool bHeld)
	{
		TArray<USceneComponent*> Parts;
		Item->GetChildrenComponents(true, Parts);
		for (USceneComponent* Part : Parts)
		{
			if (UPrimitiveComponent* Mesh = Cast<UPrimitiveComponent>(Part))
			{
				Mesh->SetLightingChannels(!bHeld, false, bHeld);
			}
		}
	}

	// Створка с размаху: проходит дальше и возвращается (кривая «с отдачей»).
	double EaseOutBack(double T)
	{
		const double Back = LidOvershoot;
		return 1 + (Back + 1) * FMath::Pow(T - 1, 3) + Back * FMath::Pow(T - 1, 2);
	}
}

AInventoryBox::AInventoryBox()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AInventoryBox::BeginPlay()
{
	Super::BeginPlay();
	Ship = GetWorld()->GetSubsystem<UShipState>();

	// Рычаг: подпись, кулиса с прорезью, ступица, хромированная штанга, бакелитовая рукоять.
	AddPlate(LabelCenter, EPlate::Regular, LabelRoomCm)->SetText(GetLabels().Box);
	AddPart(this, RootComponent, FVector(LeverAt, 0.5), PartShapes::Plate(QuadrantSize, 0.4, 0.8, 0.15), Finishes::Paint);
	FPartMesh Brass;
	Brass.Add(PartShapes::Plate(QuadrantSize - FVector2D(1.6, 1.6), 0.25, 0.5, 0.08), FTransform(FVector(0, 0, 0.4)));
	for (const double Side : { -1.0, 1.0 })
	{
		Brass.Add(PartShapes::Disc(0.4, 0.15, 0.08, 0.1, 16), FTransform(FVector(Side * (QuadrantSize.X / 2 - 1.6), 0, 0.65)));
	}
	const double HubLength = 3.6;
	Brass.Add(PartShapes::Disc(1.1, HubLength, 0.2), FTransform(FRotator(0, 0, 90), FVector(0, -HubLength / 2, HubZ - 0.5)));
	AddPartMesh(this, RootComponent, FVector(LeverAt, 0.5), Brass, Finishes::Brass);
	AddPart(this, RootComponent, FVector(LeverAt, 1.15), PartShapes::Plate(FVector2D(QuadrantSize.X - 4, 1.1), 0.05, 0.5, 0.02), Finishes::Black);

	LeverPivot = NewObject<USceneComponent>(this);
	LeverPivot->SetupAttachment(RootComponent);
	LeverPivot->SetRelativeLocation(FVector(LeverAt, HubZ));
	LeverPivot->RegisterComponent();
	FPartShape Arm;
	Arm.Sides = 16;
	Arm.Profile = { { 0.5, 0 }, { 0.4, ArmLength }, { 0, ArmLength } };
	AddPart(this, LeverPivot, FVector::ZeroVector, Arm, Finishes::Chrome);
	FPartShape Grip;
	Grip.Sides = 20;
	Grip.Profile = { { 0.4, 0 }, { 0.85, 0.15 }, { 1.15, GripLength * 0.7 }, { 1.05, GripLength }, { 0, GripLength } };
	AddPart(this, LeverPivot, FVector(0, 0, ArmLength - 0.2), Grip, Finishes::Bakelite);
	Handle = AddHitBox(this, LeverPivot, TEXT("Cube"), FVector(0, 0, ArmLength / 2 + 2), FVector(4, 4, ArmLength + 4));
	PressPart = Handle;

	// Ящик: оливковые стенки, деревянная кромка, сукно на дне, деревянные перегородки. Снизу — направляющие.
	Lift = NewObject<USceneComponent>(this);
	Lift->SetupAttachment(RootComponent);
	Lift->SetRelativeLocation(FVector(BoxCenter, ClosedZ));
	Lift->RegisterComponent();
	// Всё, что внутри ящика и под ним, — на своём узле: в столе его не видно, и закрытый ящик его не рисует.
	Contents = NewObject<USceneComponent>(this);
	Contents->SetupAttachment(Lift);
	Contents->RegisterComponent();
	const FVector2D Half(BoxSize.X / 2, BoxSize.Y / 2);
	FPartMesh Shell;
	for (const double Side : { -1.0, 1.0 })
	{
		Shell.Add(PartShapes::Plate(FVector2D(WallCm, BoxSize.Y), BoxSize.Z, 0.3, 0.1), FTransform(FVector(Side * (Half.X - WallCm / 2), 0, -BoxSize.Z)));
		Shell.Add(PartShapes::Plate(FVector2D(BoxSize.X - 2 * WallCm, WallCm), BoxSize.Z, 0.3, 0.1), FTransform(FVector(0, Side * (Half.Y - WallCm / 2), -BoxSize.Z)));
	}
	UProceduralMeshComponent* Walls = AddPartMesh(this, Contents, FVector::ZeroVector, Shell, Olive);
	UProceduralMeshComponent* Rim = AddPart(this, Contents, FVector(0, 0, -0.4), PartShapes::Frame(FVector2D(BoxSize) - FVector2D(2 * WallCm), WallCm, 0.4), Wood);
	const double Floor = -BoxSize.Z + WallCm;

	// Подход к открытому ящику: невидимая коробка на месте ящика ловит щелчок, под курсором обводятся стенки и кромка;
	// камера встаёт над серединой дна выехавшего ящика.
	BoxHit = AddHitBox(this, Lift, TEXT("Cube"), FVector(0, 0, -BoxSize.Z / 2), BoxSize);
	Spot = UApproachSpot::Add(this, RootComponent, FVector(BoxCenter, ClosedZ + RiseCm + Floor), FRotator::ZeroRotator, BoxEye);
	Spot->Parts = { BoxHit.Get(), Walls, Rim };
	HandLight = NewObject<UPointLightComponent>(this);
	HandLight->SetupAttachment(RootComponent);
	HandLight->SetMobility(EComponentMobility::Movable);
	HandLight->IntensityUnits = ELightUnits::Candelas;
	HandLight->Intensity = HandCandelas;
	HandLight->AttenuationRadius = HandRadiusCm;
	HandLight->SetCastShadows(false);
	HandLight->LightingChannels.bChannel0 = false;
	HandLight->LightingChannels.bChannel2 = true;
	HandLight->SetLightColor(GetGameInstance()->GetSubsystem<UGameData>()->GetLook().LampColor);
	HandLight->SetVisibility(false);
	HandLight->RegisterComponent();
	AddPart(this, Contents, FVector(0, 0, Floor - 0.5), PartShapes::Plate(FVector2D(BoxSize) - FVector2D(2 * WallCm), 0.5, 0.2, 0.1), Cloth);
	FPartMesh Rails;
	for (const double SideX : { -1.0, 1.0 })
	{
		for (const double SideY : { -1.0, 1.0 })
		{
			Rails.Add(PartShapes::Disc(RailRadius, RiseCm + 1, 0.1, 0, 12), FTransform(FVector(SideX * (Half.X - 3), SideY * (Half.Y - 3), -BoxSize.Z - RiseCm - 1)));
		}
	}
	AddPartMesh(this, Contents, FVector::ZeroVector, Rails, Finishes::Chrome);

	// Перегородки: одна вдоль ящика между рядами, четыре поперёк.
	const FVector2D Inner = FVector2D(BoxSize) - FVector2D(2 * WallCm);
	const FVector2D Cell(Inner.X / Rows, Inner.Y / Columns);

	FPartMesh Dividers;
	Dividers.Add(PartShapes::Plate(FVector2D(DividerCm, Inner.Y), DividerHeightCm, 0.2, 0.1), FTransform(FVector(0, 0, Floor)));
	for (int32 Column = 1; Column < Columns; ++Column)
	{
		Dividers.Add(PartShapes::Plate(FVector2D(Inner.X, DividerCm), DividerHeightCm, 0.2, 0.1), FTransform(FVector(0, -Inner.Y / 2 + Column * Cell.Y, Floor)));
	}
	// Поверх перегородки между рядами — деревянная планка с лампами деталей.
	Dividers.Add(PartShapes::Plate(FVector2D(RailWidthCm, Inner.Y), 0.6, 0.3, 0.1), FTransform(FVector(0, 0, Floor + DividerHeightCm)));
	AddPartMesh(this, Contents, FVector::ZeroVector, Dividers, Wood);

	// Вещи — по порядку находок в watches.json. Лампа детали — на планке у её ячейки.
	USceneComponent* Rail = NewObject<USceneComponent>(this);
	Rail->SetupAttachment(Contents);
	Rail->SetRelativeLocation(FVector(0, 0, Floor + DividerHeightCm + 0.1));
	Rail->RegisterComponent();
	for (const FWatchData& Watch : GetGameInstance()->GetSubsystem<UGameData>()->GetWatches())
	{
		for (const FRouteData& Route : Watch.Routes)
		{
			if (Route.FindText.IsEmpty())
			{
				continue;
			}
			const int32 Index = Cells.Num();
			const FString Key = Route.FindId.IsEmpty() ? Route.Id : Route.FindId;
			const FVector2D At(-Inner.X / 2 + (Index / Columns + 0.5) * Cell.X, -Inner.Y / 2 + (Index % Columns + 0.5) * Cell.Y);
			USceneComponent* Item = NewObject<USceneComponent>(this);
			Item->SetupAttachment(Contents);
			Item->SetRelativeLocation(FVector(At, Floor));
			Item->RegisterComponent();
			if (Index >= Rows * Columns || !AddInventoryItem(this, Item, Key))
			{
				UE_LOG(LogUnmoored, Warning, TEXT("Inventory item %s skipped: no cell or no model for it"), *Key);
				continue;
			}
			FCell& Added = Cells.AddDefaulted_GetRef();
			Added.Text = Route.FindText;
			Added.FindId = Route.FindId;
			Added.Id = Key;
			Added.Item = Item;
			Added.Rest = Item->GetRelativeTransform();
			Added.Lamp = Route.FindId.IsEmpty() ? nullptr : AddLamp(this, Rail, FVector2D(FMath::Sign(At.X) * RailWidthCm / 4, At.Y - Cell.Y / 2 + 2), CellLampRadius);
		}
	}

	// Створка: оливковая снаружи, сукно изнутри, латунная ручка у ближней кромки и петли у дальней.
	LidHinge = NewObject<USceneComponent>(this);
	LidHinge->SetupAttachment(Lift);
	LidHinge->SetRelativeLocation(FVector(Half.X, 0, 0));
	LidHinge->RegisterComponent();
	AddPart(this, LidHinge, FVector(-Half.X, 0, 0), PartShapes::Plate(FVector2D(BoxSize), LidCm, 0.8, 0.3), Olive);
	// Сукно — под створкой, лицом в ящик: накладка перевёрнута, её фаска смотрит внутрь.
	FPartMesh Lining;
	Lining.Add(PartShapes::Plate(FVector2D(BoxSize) - FVector2D(4), 0.3, 0.5, 0.1), FTransform(FRotator(0, 0, 180)));
	AddPartMesh(this, LidHinge, FVector(-Half.X, 0, 0), Lining, Cloth);
	FPartMesh Fittings;
	Fittings.Add(PartShapes::Plate(FVector2D(1.2, 10), 0.8, 0.4, 0.2), FTransform(FVector(-BoxSize.X + 2.5, 0, LidCm)));
	for (const double Y : { -Half.Y + 12, Half.Y - 12 })
	{
		Fittings.Add(PartShapes::Disc(0.6, 8, 0.15), FTransform(FRotator(0, 0, 90), FVector(0, Y - 4, LidCm / 2)));
	}
	AddPartMesh(this, LidHinge, FVector::ZeroVector, Fittings, Finishes::Brass);
}

void AInventoryBox::Pressed()
{
	if (GetPressable() == EPressable::Press)
	{
		bOpen = !bOpen;
	}
}

bool AInventoryBox::GetTip(const APlayerController& Player, const FVector2D& Cursor, FTip& Tip) const
{
	const int32 Item = IsInspecting() ? INDEX_NONE : FindItem(Player, Cursor);
	if (Item == INDEX_NONE || Cells[Item].FindId.IsEmpty() || !FillPartTip(Cells[Item].FindId, Tip))
	{
		return false;
	}
	Tip.bElectronic = Cells[Item].FindId == FindIds::Battery;  // батарея — электрика, остальное — вещи
	return true;
}

FBoxSphereBounds AInventoryBox::GetItemBounds(const FCell& Cell) const
{
	TArray<USceneComponent*> Parts;
	Cell.Item->GetChildrenComponents(true, Parts);
	FBox Box(ForceInit);
	for (const USceneComponent* Part : Parts)
	{
		if (const UPrimitiveComponent* Mesh = Cast<UPrimitiveComponent>(Part))
		{
			Box += Mesh->Bounds.GetBox();
		}
	}
	return Box.IsValid ? FBoxSphereBounds(Box) : FBoxSphereBounds(Cell.Item->GetComponentLocation(), FVector::ZeroVector, 0);
}

bool AInventoryBox::GetItemOnScreen(const APlayerController& Player, const FCell& Cell, FVector2D& Middle, double& Radius) const
{
	// Радиус на кадре — сфера очертаний вещи, отложенная от середины вбок от взгляда.
	const FBoxSphereBounds Bounds = GetItemBounds(Cell);
	const FVector Side = Player.PlayerCameraManager ? Player.PlayerCameraManager->GetCameraRotation().Quaternion().GetRightVector() : FVector::RightVector;
	FVector2D Edge;
	if (!Player.ProjectWorldLocationToScreen(Bounds.Origin, Middle) || !Player.ProjectWorldLocationToScreen(Bounds.Origin + Side * Bounds.SphereRadius, Edge))
	{
		return false;
	}
	Radius = FVector2D::Distance(Middle, Edge);
	return true;
}

int32 AInventoryBox::FindItem(const APlayerController& Player, const FVector2D& Cursor) const
{
	// Вещи щелчков не ловят: курсор сравнивается с тем, где вещь видна на кадре. Издалека вещь мелкая — ловится
	// в ItemTipShare высоты кадра от её середины. Из нескольких — та, к середине которой курсор ближе.
	int32 Width = 0;
	int32 Height = 0;
	Player.GetViewportSize(Width, Height);
	int32 Best = INDEX_NONE;
	double BestShare = 1;
	for (int32 Index = 0; bContentsShown && Index < Cells.Num(); ++Index)
	{
		FVector2D Middle;
		double Radius = 0;
		if (Index != Held && Cells[Index].Item->GetVisibleFlag() && GetItemOnScreen(Player, Cells[Index], Middle, Radius))
		{
			const double Share = FVector2D::Distance(Middle, Cursor) / FMath::Max(Radius, double(Height * ItemTipShare));
			if (Share < BestShare)
			{
				Best = Index;
				BestShare = Share;
			}
		}
	}
	return Best;
}

int32 AInventoryBox::FindItem(const FString& Id) const
{
	return Cells.IndexOfByPredicate([&Id](const FCell& Cell) { return Cell.Id == Id; });
}

bool AInventoryBox::IsOverHeld(const APlayerController& Player, const FVector2D& Cursor) const
{
	FVector2D Middle;
	double Radius = 0;
	return IsInspecting() && GetItemOnScreen(Player, Cells[Held], Middle, Radius) && FVector2D::Distance(Middle, Cursor) < Radius;
}

void AInventoryBox::Inspect(int32 Item)
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const ABridgePawn* View = Player ? Cast<ABridgePawn>(Player->GetPawn()) : nullptr;
	const UCameraComponent* Eyes = View ? View->FindComponentByClass<UCameraComponent>() : nullptr;
	if (!Eyes || !Cells.IsValidIndex(Item) || !Cells[Item].Item->GetVisibleFlag() || bPlugging)
	{
		return;
	}
	if (Held != INDEX_NONE)
	{
		Cells[Held].Item->SetRelativeTransform(Cells[Held].Rest);  // прежняя вещь ещё возвращалась — сразу на место
		LightItem(Cells[Held].Item, false);
	}
	ShowItemHighlight(INDEX_NONE);
	LightItem(Cells[Item].Item, true);
	HandLight->SetVisibility(true);
	// Вещь поднимается так, как лежала перед глазами, и вертится вокруг своей середины.
	const FBoxSphereBounds Bounds = GetItemBounds(Cells[Item]);
	Held = Item;
	bHolding = true;
	HoldShare = 0;
	HeldTurn = FQuat::Identity;
	HeldFacing = Eyes->GetComponentQuat().Inverse() * Cells[Item].Item->GetComponentQuat();
	HeldCenter = Cells[Item].Item->GetComponentTransform().InverseTransformPosition(Bounds.Origin);
	HeldRadius = Bounds.SphereRadius;
}

void AInventoryBox::Turn(const FVector2D& Delta)
{
	// Мышь вправо — ближняя к глазам сторона вещи уходит вправо, вниз — вниз.
	if (IsInspecting())
	{
		HeldTurn = FRotator(Delta.Y * TurnDegrees, -Delta.X * TurnDegrees, 0).Quaternion() * HeldTurn;
	}
}

void AInventoryBox::ShowItemHighlight(int32 Item)
{
	// Детали вещи пишут в трафарет то же число, что и обведённая кнопка (EHighlight::Press).
	if (Item == Highlighted)
	{
		return;
	}
	for (const int32 Index : { Highlighted, Item })
	{
		if (!Cells.IsValidIndex(Index))
		{
			continue;
		}
		TArray<USceneComponent*> Parts;
		Cells[Index].Item->GetChildrenComponents(true, Parts);
		for (USceneComponent* Part : Parts)
		{
			if (UPrimitiveComponent* Mesh = Cast<UPrimitiveComponent>(Part))
			{
				Mesh->SetRenderCustomDepth(Index == Item);
				Mesh->SetCustomDepthStencilValue(Index == Item ? int32(EHighlight::Press) : 0);
			}
		}
	}
	Highlighted = Item;
}

bool AInventoryBox::GetHeldTip(FTip& Tip) const
{
	if (!IsInspecting() || HoldShare < 1)
	{
		return false;  // подпись появляется, когда вещь уже у глаз
	}
	const FCell& Cell = Cells[Held];
	const FItemData* Item = GetGameInstance()->GetSubsystem<UGameData>()->GetItems().FindByPredicate([&Cell](const FItemData& Other) { return Other.Id == Cell.Id; });
	if (!Item)
	{
		return false;
	}
	Tip = FTip();
	Tip.Title = Item->Name;
	Tip.Text = Item->Text;
	Tip.bElectronic = Cell.FindId == FindIds::Battery;
	if (!Cell.FindId.IsEmpty())
	{
		Tip.bInstalled = Ship->IsInstalled(Cell.FindId);
		Tip.State = Tip.bInstalled ? GetLabels().TipInstalled : GetLabels().TipFound;
	}
	return true;
}

bool AInventoryBox::IsCameraHere() const
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const ABridgePawn* View = Player ? Cast<ABridgePawn>(Player->GetPawn()) : nullptr;
	return View && View->GetApproach() == Spot;
}

bool AInventoryBox::IsWaiting(const FCell& Cell) const
{
	return !Cell.FindId.IsEmpty() && Ship->HasFind(Cell.FindId) && !Ship->IsInstalled(Cell.FindId);
}

bool AInventoryBox::IsInBox(const FCell& Cell) const
{
	const bool bFound = Ship->GetFinds().ContainsByPredicate([&Cell](const FFind& Find) { return Find.Text == Cell.Text; });
	return bFound && (Cell.FindId.IsEmpty() || !Ship->IsInstalled(Cell.FindId));
}

bool AInventoryBox::IsHoldingPart() const
{
	return IsHeld() && IsWaiting(Cells[Held]);
}

void AInventoryBox::Plug(const FVector& Mouth, const FVector& Inward)
{
	if (!IsCarrying() || !IsWaiting(Cells[Held]))
	{
		return;
	}
	const USceneComponent* Item = Cells[Held].Item;
	PlugFrom = Item->GetComponentTransform().TransformPosition(HeldCenter);
	PlugTurn = Item->GetComponentQuat();
	PlugScale = Item->GetComponentScale().X;
	PlugMouth = Mouth;
	PlugInward = Inward.GetSafeNormal();
	PlugShare = 0;
	bPlugging = true;
}

void AInventoryBox::DropItem()
{
	FCell& Cell = Cells[Held];
	Cell.Item->SetRelativeTransform(Cell.Rest);
	LightItem(Cell.Item, false);
	HandLight->SetVisibility(false);
	Held = INDEX_NONE;
	bHolding = false;
	bPlugging = false;
	PlugShare = 0;
	CarryShare = 0;
}

void AInventoryBox::PlugItem(float Delta)
{
	// Из руки — к точке перед устьем, уменьшаясь до него; потом в устье по его оси, поворачиваясь, — и растворяется.
	FCell& Cell = Cells[Held];
	const float Before = PlugShare;
	PlugShare = FMath::FInterpConstantTo(PlugShare, 1.f, Delta, 1.f / PlugSeconds);
	if (Before < PlugMoveShare && PlugShare >= PlugMoveShare)
	{
		++PlugCount;  // села в устье: глухой щелчок
	}
	if (PlugShare >= 1)
	{
		GetWorld()->GetSubsystem<UUpgradeSystem>()->Install(Cell.FindId);  // в ящике её больше нет: Tick прячет ячейку
		DropItem();
		++PlugsDone;
		return;
	}
	const double Move = FMath::SmoothStep(0.0, 1.0, FMath::Min(PlugShare / PlugMoveShare, 1.0));
	const double Sink = FMath::SmoothStep(0.0, 1.0, FMath::Max((PlugShare - PlugMoveShare) / (1 - PlugMoveShare), 0.0));
	const FVector Center = FMath::Lerp(FMath::Lerp(PlugFrom, PlugMouth - PlugInward * PlugFrontCm, Move), PlugMouth + PlugInward * PlugDepthCm, Sink);
	const double Fit = HeldRadius > PlugFitCm ? PlugFitCm / HeldRadius : 1.0;
	const double Scale = PlugScale * FMath::Lerp(1.0, Fit, Move) * FMath::Max(1 - Sink, 0.02);
	const FQuat Rotation = FQuat(PlugInward, FMath::DegreesToRadians(PlugTwistDegrees) * Sink) * PlugTurn;
	Cell.Item->SetWorldScale3D(FVector(Scale));
	Cell.Item->SetWorldLocationAndRotation(Center - Rotation.RotateVector(HeldCenter * Scale), Rotation);
	HandLight->SetWorldLocation(Center - PlugInward * HandOffset.Size());  // свет «из-за плеча» — со стороны глаз
}

void AInventoryBox::HoldItem(float Delta)
{
	// Вещь в руках идёт от ячейки к глазам (и обратно) по плавной кривой: середина — по прямой, поворот — по дуге.
	// Камера ушла от ящика — вещь сама ложится на место, а деталь, которая ждёт установки, остаётся в руке, пока её
	// не вставят в гнездо или не вернут к ящику. Сцена между вахтами или закрытый ящик — и она на место.
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const ABridgePawn* View = Player ? Cast<ABridgePawn>(Player->GetPawn()) : nullptr;
	const UCameraComponent* Eyes = View ? View->FindComponentByClass<UCameraComponent>() : nullptr;
	FCell& Cell = Cells[Held];
	const bool bHere = Eyes && View->GetApproach() == Spot;
	if (!Eyes || (!bHere && !IsWaiting(Cell)) || !bOpen || GetWorld()->GetSubsystem<UCutsceneSystem>()->IsBlocking())
	{
		bHolding = false;
	}
	HoldShare = FMath::FInterpConstantTo(HoldShare, bHolding ? 1.f : 0.f, Delta, 1.f / HoldSeconds);
	if (bHolding)
	{
		CarryShare = FMath::FInterpConstantTo(CarryShare, bHere ? 0.f : 1.f, Delta, 1.f / HoldSeconds);
	}
	if (HoldShare <= 0 || !Eyes)
	{
		DropItem();
		return;
	}
	const FTransform Rest = Cell.Rest * Contents->GetComponentTransform();
	const FTransform Eye = Eyes->GetComponentTransform();
	const double Distance = FMath::Max(HoldMinCm, HeldRadius * HoldRadii);
	const FVector AtEyes(Distance, -HoldLeftShare * Distance, 0);
	const FVector Near = Eye.TransformPositionNoScale(FMath::Lerp(AtEyes, CarryPlace * Distance, FMath::SmoothStep(0.0, 1.0, double(CarryShare))));
	const double Ease = FMath::SmoothStep(0.0, 1.0, double(HoldShare));
	const FQuat Rotation = FQuat::Slerp(Rest.GetRotation(), Eye.GetRotation() * HeldTurn * HeldFacing, Ease);
	const FVector Center = FMath::Lerp(Rest.TransformPosition(HeldCenter), Near, Ease);
	Cell.Item->SetWorldLocationAndRotation(Center - Rotation.RotateVector(HeldCenter * Cell.Item->GetComponentScale()), Rotation);
	HandLight->SetWorldLocation(Center + Eye.GetRotation().RotateVector(HandOffset));
}

EPressable AInventoryBox::GetPressable() const
{
	return (Motion == 0 || Motion == 2) ? EPressable::Press : EPressable::Locked;  // пока ящик едет, рычаг не отвечает
}

void AInventoryBox::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Движение — по настоящему времени, как у всех деталей. Открывается: ящик выезжает, потом створка;
	// закрывается: створка падает, разгоняясь, потом ящик уходит в стол.
	const float Delta = float(FApp::GetDeltaTime());
	const bool bRising = bOpen ? Motion < 1 : Motion <= 1;
	Motion = FMath::FInterpConstantTo(Motion, bOpen ? 2.f : 0.f, Delta, 1.f / (bRising ? RiseSeconds : LidSeconds));
	const double Rise = FMath::SmoothStep(0.0, 1.0, double(FMath::Clamp(Motion, 0.f, 1.f)));
	const double Lid = FMath::Clamp(Motion - 1.0, 0.0, 1.0);
	Lift->SetRelativeLocation(FVector(BoxCenter, ClosedZ + RiseCm * Rise));
	LidHinge->SetRelativeRotation(FRotator(LidOpenDegrees * (bOpen ? EaseOutBack(Lid) : Lid * Lid), 0, 0));

	LeverAngle = FMath::FInterpTo(LeverAngle, bOpen ? LeverTiltDegrees : -LeverTiltDegrees, Delta, LeverSwingSpeed);
	LeverPivot->SetRelativeRotation(FRotator(-LeverAngle, 0, 0));

	// Коробка подхода ловит щелчок, только пока ящик открыт и камера не у него: у ящика щелчки достаются вещам.
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const ABridgePawn* View = Player ? Cast<ABridgePawn>(Player->GetPawn()) : nullptr;
	BoxHit->SetCollisionEnabled(Motion == 2 && !(View && View->GetApproach() == Spot) ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	// Вещь в руках пропала из находок (проваленную вахту откатили) — руки пусты.
	if (Held != INDEX_NONE && !bPlugging && !IsInBox(Cells[Held]))
	{
		DropItem();
	}
	if (bPlugging)
	{
		PlugItem(Delta);
	}
	else if (Held != INDEX_NONE)
	{
		HoldItem(Delta);
	}

	// Вещи — только поднятые, детали — пока не ушли в гнездо; лампа детали — установлена ли она. Ящик в столе —
	// ничего из него не рисуем.
	if ((Motion > 0) != bContentsShown)
	{
		bContentsShown = Motion > 0;
		Contents->SetVisibility(bContentsShown, true);
	}
	if (!bContentsShown)
	{
		return;
	}
	for (const FCell& Cell : Cells)
	{
		const bool bShown = IsInBox(Cell);
		// Видимость с детьми помечает все детали для перерисовки, даже если она не изменилась: только по перемене.
		if (Cell.Item->GetVisibleFlag() != bShown)
		{
			Cell.Item->SetVisibility(bShown, true);
		}
		if (Cell.Lamp)
		{
			SetBasicShapeColor(Cell.Lamp, Ship->IsInstalled(Cell.FindId) ? LampInstalled : bShown ? LampFound : LampEmpty);
		}
	}
}
