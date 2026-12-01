#include "Bridge/PortholeGlimpse.h"

#include "Bridge/ApproachSpot.h"
#include "Bridge/BridgePawn.h"
#include "Bridge/BridgeRoom.h"
#include "Bridge/BridgeShapes.h"
#include "Bridge/CrawlerBody.h"
#include "Bridge/MonsterBody.h"
#include "Components/StaticMeshComponent.h"
#include "Cutscene/CutsceneSystem.h"
#include "Data/GameData.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Monster/MonsterSystem.h"
#include "Ship/ShipState.h"
#include "Unmoored.h"
#include "Watch/WatchDirector.h"

namespace
{
	// Путь по корме за дверью (оси поста «Инвентарь»: X — к корме, Y — к левому борту; стена рубки — X = 200, кормовой
	// фальшборт — 880, ABridgeRoom и Bridge/ShipHull). Фигура выходит из-за угла рубки с правого борта, где её из иллюминатора
	// не видно, идёт к корме наискось через палубу, перешагивает кормовой фальшборт (руки на нём — UMonsterBody) и уходит
	// в воду. Её видно и от выключателя (иллюминатор смотрит на правую половину кормы), и у самого иллюминатора, и от двери.
	// Огонёк идёт тем же путём и гаснет в воде. Точки — узел фигуры (на 40 см выше ступней) и сколько секунд до неё идти.
	struct FWaypoint
	{
		FVector Place;
		float Seconds;
	};
	const FWaypoint Path[] = {
		{ FVector(185, -245, 40), 0.f },     // за углом рубки, на палубе у правого борта
		{ FVector(330, -230, 40), 1.6f },
		{ FVector(640, -40, 40), 3.6f },     // наискось через корму
		{ FVector(835, 60, 40), 2.4f },      // у кормового фальшборта
		{ FVector(905, 60, 40), 1.4f },      // перешагнул через него
		{ FVector(905, 60, -330), 0.9f },    // и в воду
	};
	const float WaterZ = -150.f;
	// Огонёк: фонарь в руке, которого не видно, — качается в такт шагам.
	const double LanternZ = 160;
	const double LanternCm = 7;
	const double LanternBobCm = 4;
	const float LanternStepsPerSecond = 1.6f;
	const FLinearColor LanternColor(1.0f, 0.62f, 0.25f);
	// Ползун (финальная стадия) посреди кормы замирает и смотрит на иллюминатор: у этой точки пути, столько секунд.
	const int32 StareAtWaypoint = 2;
	const float StareSeconds = 1.6f;
	const float StareYaw = 180.f;  // оси фигуры — оси поста: иллюминатор — назад, к рубке
}

APortholeGlimpse::APortholeGlimpse()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Aft"));
	Walker = CreateDefaultSubobject<USceneComponent>(TEXT("Walker"));
	Walker->SetupAttachment(RootComponent);
	Body = CreateDefaultSubobject<UMonsterBody>(TEXT("Body"));
	Body->SetupAttachment(Walker);
	FinalBody = CreateDefaultSubobject<UCrawlerBody>(TEXT("FinalBody"));
	FinalBody->SetupAttachment(Walker);
}

void APortholeGlimpse::BeginPlay()
{
	Super::BeginPlay();
	Body->Setup(1);  // модели нет — фигуры нет, остаётся огонёк
	Body->SetLightingChannels(false, false, true);  // как корма: свет неба над ней, фонарь над дверью и лампа кабины сквозь иллюминатор
	bFinalReady = FinalBody->Setup(1);
	Lantern = AddBasicShape(this, Walker, TEXT("Lantern"), TEXT("Sphere"), FVector(0, 0, LanternZ - Path[0].Place.Z), FVector(LanternCm), LanternColor);
	Lantern->SetCastShadow(false);
	Walker->SetVisibility(false, true);
	SetActorEnableCollision(false);
}

FVector APortholeGlimpse::GetWalkerLocation() const
{
	return Walker->GetComponentLocation();
}

void APortholeGlimpse::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UShipState* Ship = GetWorld()->GetSubsystem<UShipState>();
	const UWatchDirector* Director = GetWorld()->GetSubsystem<UWatchDirector>();

	// Начать: ночь идёт, монстра и сцены нет, дверь закрыта (открытая — задача 34: за ней никого), камера у двери, её
	// иллюминатора или выключателя, в этой вахте ещё не показано.
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const ABridgePawn* View = Player ? Cast<ABridgePawn>(Player->GetPawn()) : nullptr;
	const UApproachSpot* Spot = View ? View->GetApproach() : nullptr;
	const bool bAtDoor = Room && Spot && (Spot == Room->GetLightSwitchSpot() || Spot == Room->GetPortholeSpot() || Spot == Room->GetDoorSpot());
	const UCutsceneSystem* Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	const bool bQuiet = !GetWorld()->GetSubsystem<UMonsterSystem>()->IsPresent() && !Cutscene->IsPlaying() && !Cutscene->IsDoorAjar();
	if (Kind.IsEmpty() && bAtDoor && bQuiet && Director->IsNight() && Director->GetPhase() == EWatchPhase::Work
		&& PlayedWatch != Ship->GetWatchStarts() && !Director->GetWatch().Porthole.IsEmpty())
	{
		Kind = Director->GetWatch().Porthole;
		PlayedWatch = Ship->GetWatchStarts();
		StartedAt = GetWorld()->GetTimeSeconds();
		bFinal = bFinalReady && Director->IsMonsterFinal();
		Body->Forget();
		FinalBody->Forget();
		Body->SetVisibility(Kind == PortholeIds::Figure && !bFinal, true);
		FinalBody->SetVisibility(Kind == PortholeIds::Figure && bFinal, true);
		Lantern->SetVisibility(Kind == PortholeIds::Light);
#if !UE_BUILD_SHIPPING
		UE_LOG(LogUnmoored, Display, TEXT("Glimpse: %s"), *Kind);  // кадры проверки: что пошло мимо иллюминатора
#endif
	}
	if (Kind.IsEmpty())
	{
		return;
	}

	// Идёт по корме и уходит в воду. Время — игровое: остановка времени для кадров останавливает и её.
	float Left = float(GetWorld()->GetTimeSeconds() - StartedAt);
	float Total = 0;
	FVector Place = Path[UE_ARRAY_COUNT(Path) - 1].Place;
	float StareFrom = 0;
	for (int32 Index = 1; Index < UE_ARRAY_COUNT(Path); ++Index)
	{
		Total += Path[Index].Seconds;
		StareFrom += Index <= StareAtWaypoint ? Path[Index].Seconds : 0.f;
	}
	// Ползун у этой точки стоит и смотрит на иллюминатор, потом идёт дальше: путь тот же, время длиннее.
	const bool bStare = bFinal && Kind == PortholeIds::Figure && Left > StareFrom && Left < StareFrom + StareSeconds;
	if (bFinal && Kind == PortholeIds::Figure)
	{
		Total += StareSeconds;
		Left = Left > StareFrom ? FMath::Max(StareFrom, Left - StareSeconds) : Left;
	}
	for (int32 Index = 1; Index < UE_ARRAY_COUNT(Path); ++Index)
	{
		if (Left < Path[Index].Seconds)
		{
			// По палубе — ровным шагом (разгон и остановку сглаживает тело), через фальшборт — плавно, в воду — с ускорением.
			const float Along = Left / Path[Index].Seconds;
			const bool bLast = Index == UE_ARRAY_COUNT(Path) - 1;
			const float Alpha = bLast ? Along * Along : Index == UE_ARRAY_COUNT(Path) - 2 ? FMath::SmoothStep(0.f, 1.f, Along) : Along;
			Place = FMath::Lerp(Path[Index - 1].Place, Path[Index].Place, double(Alpha));
			break;
		}
		Left -= Path[Index].Seconds;
	}
	Share = FMath::Clamp(float(GetWorld()->GetTimeSeconds() - StartedAt) / Total, 0.f, 1.f);
	Walker->SetRelativeLocation(Place);  // оси фигуры — оси поста: «к игроку» для неё — к корме, туда она и смотрит, встав
	if (Kind == PortholeIds::Figure)
	{
		UMonsterBody* Active = bFinal ? static_cast<UMonsterBody*>(FinalBody) : Body.Get();
		Active->SetAim(bStare ? StareYaw : 0.f, bStare ? StareYaw : 0.f);
		Active->Follow(DeltaSeconds, bStare ? 1.f : 0.f, 0, 1);
	}
	else
	{
		// Фонарь в руке качается в такт шагам и гаснет, уйдя под воду.
		const double Bob = LanternBobCm * FMath::Abs(FMath::Sin(PI * LanternStepsPerSecond * Total * Share));
		Lantern->SetRelativeLocation(FVector(0, 0, LanternZ - Path[0].Place.Z - Bob));
		const float Lit = FMath::Clamp(float(Place.Z + LanternZ - Path[0].Place.Z - WaterZ) / 40.f, 0.f, 1.f);
		SetBasicShapeColor(Lantern, LanternColor * Lit);
	}
	if (Share >= 1)
	{
		Kind.Empty();
		Share = 0;
		Walker->SetVisibility(false, true);
		Body->Forget();
		FinalBody->Forget();
	}
}
