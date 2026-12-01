#include "Bridge/Stage.h"

#include "Bridge/BridgeShapes.h"
#include "Bridge/CrawlerBody.h"
#include "Bridge/KrakenParts.h"
#include "Bridge/MonsterBody.h"
#include "Bridge/Ocean.h"
#include "Bridge/ShipHull.h"
#include "Bridge/StageParticles.h"
#include "Bridge/StageProps.h"
#include "Components/StaticMeshComponent.h"
#include "Cutscene/CutsceneSystem.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Watch/WatchDirector.h"

namespace
{
	const FLinearColor Dark(0.015f, 0.015f, 0.02f);  // почти чёрный: силуэт, свет кабины не делает его светлым
	const FLinearColor Print(0.03f, 0.03f, 0.035f);

	// Монстр сцены: сколько секунд голова ищет звук, прежде чем повернуться к игроку, и насколько он тогда наклоняется.
	const float SceneSearchSeconds = 2.5f;
	const float SceneLean = 0.35f;
	// Фигура ближе этого к игроку — в кабине, её освещает только лампа кабины: погасла лампа — кожа светится едва-едва.
	const float CabinHalfCm = 200.f;
	const float DarkCabinGlow = 0.2f;
	// Высота узла фигуры в сцене: ниже HiddenHeight она растворилась, выше StandHeight видна вся. Растворяется она, только
	// когда и макушка ушла под воду (вода — на 150 см ниже пола, макушка — на 155 см выше узла) или под пол: прячут её вода
	// и пол, а растворение только убирает то, что осталось под ними. По грудь в воде (узел −215) она видна целиком.
	const float HiddenHeight = -310.f;
	const float StandHeight = -280.f;
	// Кракен и щупальце проявляются из воды так же, только они больше: ниже KrakenHidden их нет, выше KrakenShown видны целиком.
	const float KrakenHidden = -900.f;
	const float KrakenShown = -350.f;
	// Рука существа поднимается вместе с фигурой arm и тянется к игроку вместе с фигурой reach: высота фигуры от ArmDown до ArmUp.
	const float ArmDown = 40.f;
	const float ArmUp = 110.f;
	// Щупальце в сцене длиннее человека в несколько раз; огромная ладонь — от запястья до кончиков пальцев.
	const float TentacleLengthCm = 600.f;
	// Щупальце сцены стоит почти отвесно над водой (TentacleHoldCurl), конец загнут крюком (TentacleHoldHook); волна по нему
	// бежит медленно и слабо (TentacleHoldRate, TentacleHoldCalm). Живым его делает и покачивание фигуры. Человека в нём нет
	// (задача 33: так решил пользователь — анимация не удалась).
	const float TentacleHoldPhase = 0.5f;
	const float TentacleHoldRate = 0.5f;
	const float TentacleHoldCurl = 20.f;
	const float TentacleHoldHook = 110.f;
	const float TentacleHoldCalm = 0.6f;
	const float HandLengthCm = 700.f;
	// Отпечаток ладони на стекле — та же модель ладони в настоящий размер, сплющенная к стеклу. Он проступает и бледнеет:
	// Value шага у него — не размер, а насколько он проступил (0 — нет, 1 — весь), и меняется от прежнего за шаг.
	const float PrintLengthCm = 19.f;
	const float PrintFlat = 0.12f;
	// Ладонь и щупальце из воды не застывают: медленно покачиваются, будто держатся на волне.
	const float HandSwayDegrees = 5.f;
	const float HandSwaySeconds = 5.5f;
	// Существо сначала водит головой, потом смотрит на игрока.
	const float CreatureLookAfterSeconds = 1.5f;
	// Подсказка выбора в финале: тело существа обведено пульсом подсказки (трафарет 4, как у прибора подсказки).
	const int32 GuideStencil = 4;
	// Лужа монстра в кабине — как ночью (AMonsterFigure): натекает за PuddleGrowSeconds, сохнет за PuddleDrySeconds;
	// стоит, пока он ближе PuddleKeepCm к месту, где поднялся.
	const float PuddleCm = 120.f;
	const float PuddleZ = 0.4f;
	const FLinearColor PuddleColor(0.004f, 0.006f, 0.007f);
	const float PuddleRoughness = 0.05f;
	const float PuddleGrowSeconds = 0.8f;
	const float PuddleDrySeconds = 2.5f;
	const float PuddleKeepCm = 35.f;
	const float StandingNode = 40.f;  // узел стоящей фигуры: на столько выше ступней (UMonsterBody)
	// Существо рассыпается: пепел — с кромки распада, гуще посередине (AshRate); дальше AshNearCm хлопья крупнее и размашистее,
	// иначе вдали их не разглядеть.
	const float AshRate = 1.6f;
	const float AshNearCm = 600.f;

	// Ось X фигуры смотрит на игрока, Z — вверх; ноль высоты — пол кабины или уровень, от которого фигура поднимается.
	void AddHumanoid(AActor* Owner, USceneComponent* Figure, const FString& Name)
	{
		AddBasicShape(Owner, Figure, *(Name + TEXT("Body")), TEXT("Cylinder"), FVector(0, 0, -100), FVector(40, 40, 400), Dark);
		AddBasicShape(Owner, Figure, *(Name + TEXT("Shoulders")), TEXT("Cube"), FVector(0, 0, 105), FVector(26, 70, 22), Dark);
		AddBasicShape(Owner, Figure, *(Name + TEXT("Head")), TEXT("Sphere"), FVector(0, 0, 131), FVector(30, 30, 34), Dark);
	}

	// Тело-модель у фигуры: создаётся, ставится на фигуру и настраивается; не нашлась модель — nullptr.
	template <typename TBody, typename... TArgs>
	TBody* AddBody(AActor* Owner, USceneComponent* Figure, const FString& Name, TArgs... Args)
	{
		TBody* Body = NewObject<TBody>(Owner, *(Name + TEXT("Body")));
		Body->SetupAttachment(Figure);
		Body->RegisterComponent();
		if (Body->Setup(Args...))
		{
			return Body;
		}
		Body->DestroyComponent();
		return nullptr;
	}

	// Из чего собрана фигура — по началу имени в cutscenes.json. Монстр, толпа, кракен, щупальце, существо и человек —
	// модели: их тело возвращается. Остальное — базовые фигуры.
	USceneComponent* Build(AActor* Owner, USceneComponent* Figure, const FString& Name)
	{
		if (Name.StartsWith(TEXT("monster")) || Name.StartsWith(TEXT("crowd")) || Name.StartsWith(TEXT("shade")))
		{
			// Номер в имени (crowd3) — своя поза покоя и фаза у каждого в толпе. Тень (shade) — тот же монстр почти чёрным
			// силуэтом, без кожи и глаз.
			int32 Variant = 0;
			for (const TCHAR Letter : Name)
			{
				Variant = FChar::IsDigit(Letter) ? Variant * 10 + (Letter - TEXT('0')) : Variant;
			}
			UMonsterBody* Body = NewObject<UMonsterBody>(Owner, *(Name + TEXT("Body")));
			Body->SetupAttachment(Figure);
			Body->RegisterComponent();
			if (Body->Setup(Variant, Name.StartsWith(TEXT("shade"))))
			{
				return Body;
			}
			Body->DestroyComponent();
			AddHumanoid(Owner, Figure, Name);
		}
		else if (Name.StartsWith(TEXT("blackhole")))
		{
			// Чёрная дыра: круг, в котором нет ни отражения, ни света, — тонкий шар, повёрнутый плоскостью к игроку.
			AddBasicShape(Owner, Figure, *(Name + TEXT("Disk")), TEXT("Sphere"), FVector(0, 0, 0), FVector(4, 600, 600), FLinearColor::Black);
		}
		else if (Name.StartsWith(TEXT("reach")))
		{
			// Рука существа, протянутая к игроку: у модели существа её тянет поза (AStage::Tick), фигура пустая.
			// Без модели — брусок; фигура поднимается от ArmDown до ArmUp, поэтому брусок ниже на столько же.
			if (!UCreatureBody::HasModel())
			{
				AddBasicShape(Owner, Figure, *(Name + TEXT("Arm")), TEXT("Cube"), FVector(38, 0, 105 - (ArmUp - ArmDown)), FVector(76, 10, 10), Dark);
			}
		}
		else if (Name.StartsWith(TEXT("handprint")))
		{
			// Отпечаток ладони на стекле: модель ладони, прижатая к стеклу снаружи; нет модели — ладонь и четыре пальца.
			if (UStaticMeshComponent* PrintModel = AddKrakenHand(Owner, Figure, *(Name + TEXT("Model")), PrintLengthCm))
			{
				PrintModel->SetRelativeScale3D(PrintModel->GetRelativeScale3D() * FVector(PrintFlat, 1, 1));  // ладонь — поперёк оси X модели
				return PrintModel;
			}
			AddBasicShape(Owner, Figure, *(Name + TEXT("Palm")), TEXT("Cube"), FVector(0, 0, 0), FVector(0.6, 9, 10), Print);
			for (int32 Finger = 0; Finger < 4; ++Finger)
			{
				AddBasicShape(Owner, Figure, *(Name + FString::Printf(TEXT("Finger%d"), Finger)), TEXT("Cube"), FVector(0, -3.6 + 2.4 * Finger, 9), FVector(0.6, 1.8, 7), Print);
			}
		}
		else if (Name.StartsWith(TEXT("hand")))
		{
			// Огромная рука из воды: модель ладони, нет модели — ладонь, четыре пальца и большой палец.
			if (AddKrakenHand(Owner, Figure, *(Name + TEXT("Model")), HandLengthCm))
			{
				return nullptr;
			}
			AddBasicShape(Owner, Figure, *(Name + TEXT("Palm")), TEXT("Cube"), FVector(0, 0, 0), FVector(40, 160, 200), Dark);
			for (int32 Finger = 0; Finger < 4; ++Finger)
			{
				AddBasicShape(Owner, Figure, *(Name + FString::Printf(TEXT("Finger%d"), Finger)), TEXT("Cylinder"), FVector(0, -60 + 40 * Finger, 170), FVector(28, 28, 150), Dark);
			}
			AddBasicShape(Owner, Figure, *(Name + TEXT("Thumb")), TEXT("Cylinder"), FVector(0, -105, 40), FVector(28, 28, 110), Dark);
		}
		else if (Name.StartsWith(TEXT("kraken")))
		{
			// Кракен: модель, нет модели — тёмная туша.
			if (UKrakenBody* Kraken = AddBody<UKrakenBody>(Owner, Figure, Name))
			{
				return Kraken;
			}
			AddBasicShape(Owner, Figure, *(Name + TEXT("Stub")), TEXT("Sphere"), FVector(0, 0, 0), FVector(900, 320, 280), Dark);
		}
		else if (Name.StartsWith(TEXT("tentacle")))
		{
			// Щупальце из воды: модель, нет модели — тёмный столб.
			if (UTentacleBody* Tentacle = AddBody<UTentacleBody>(Owner, Figure, Name, TentacleHoldPhase, TentacleLengthCm, TentacleHoldRate))
			{
				return Tentacle;
			}
			AddBasicShape(Owner, Figure, *(Name + TEXT("Stub")), TEXT("Cylinder"), FVector(0, 0, TentacleLengthCm / 2), FVector(60, 60, TentacleLengthCm), Dark);
		}
		else if (Name.StartsWith(TEXT("buoy")) || Name.StartsWith(TEXT("lantern")) || Name.StartsWith(TEXT("trawler")) || Name.StartsWith(TEXT("searchlight"))
			|| Name.StartsWith(TEXT("streetlamp")) || Name.StartsWith(TEXT("debris")) || Name.StartsWith(TEXT("chair")))
		{
			// Вещи в море: буй, сигнальный огонь, судно-призрак, прожектор, фонарь с моста, обломки, стул.
			if (USeaProp* Prop = AddBody<USeaProp>(Owner, Figure, Name, Name))
			{
				return Prop;
			}
		}
		else if (Name.StartsWith(TEXT("arm")))
		{
			// Поднятая рука существа: у модели существа её поднимает поза (AStage::Tick), фигура пустая.
			if (!UCreatureBody::HasModel())
			{
				AddBasicShape(Owner, Figure, *(Name + TEXT("Arm")), TEXT("Cylinder"), FVector(0, 42, 70), FVector(11, 11, 95), Dark);
			}
		}
		else
		{
			// Существо и человек (man) — одна тёмная модель без глаз; нет модели — фигура в рост человека.
			const bool bCreature = Name.StartsWith(TEXT("creature"));
			if (UCreatureBody* Creature = AddBody<UCreatureBody>(Owner, Figure, Name, bCreature))
			{
				return Creature;
			}
			AddHumanoid(Owner, Figure, Name);
		}
		return nullptr;
	}
}

AStage::AStage()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Center"));
}

void AStage::BeginPlay()
{
	Super::BeginPlay();
	Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	Director = GetWorld()->GetSubsystem<UWatchDirector>();
	for (const FStageFigure& Each : Cutscene->GetFigures())
	{
		USceneComponent* Figure = NewObject<USceneComponent>(this, *(TEXT("Figure_") + Each.Name));
		Figure->SetupAttachment(RootComponent);
		Figure->RegisterComponent();
		Bodies.Add(Build(this, Figure, Each.Name));
		// Монстр и толпа финальной стадии — ползуны: своё тело на той же фигуре (номер в имени — свои шаги и повадки).
		UCrawlerBody* Final = nullptr;
		if (Bodies.Last() && Bodies.Last()->IsA<UMonsterBody>() && (Each.Name.StartsWith(TEXT("monster")) || Each.Name.StartsWith(TEXT("crowd"))))
		{
			Final = NewObject<UCrawlerBody>(this, *(Each.Name + TEXT("FinalBody")));
			Final->SetupAttachment(Figure);
			Final->RegisterComponent();
			if (!Final->Setup(Figures.Num()))
			{
				Final->DestroyComponent();
				Final = nullptr;
			}
		}
		FinalBodies.Add(Final);
		FinalShown.Add(false);
		Figure->SetVisibility(false, true);
		Figures.Add(Figure);
		ShownSeconds.Add(0);
		UStaticMeshComponent* Puddle = Bodies.Last() && Bodies.Last()->IsA<UMonsterBody>()
			? AddBasicShape(this, RootComponent, *(Each.Name + TEXT("Puddle")), TEXT("Cylinder"), FVector::ZeroVector, FVector(PuddleCm, PuddleCm, 0.4f), PuddleColor) : nullptr;
		if (Puddle)
		{
			Puddle->SetCastShadow(false);
			Puddle->SetVisibility(false);
			if (UMaterialInstanceDynamic* Paint = Cast<UMaterialInstanceDynamic>(Puddle->GetMaterial(0)))
			{
				Paint->SetScalarParameterValue(TEXT("Roughness"), PuddleRoughness);
			}
		}
		Puddles.Add(Puddle);
		PuddleShares.Add(0);
		PuddleCenters.Add(FVector::ZeroVector);
		const int32 Index = Figures.Num() - 1;
		CreatureIndex = Each.Name == TEXT("creature") ? Index : CreatureIndex;  // существо сцен; на палубе днём — своё (UCutsceneSystem)
		ArmIndex = Each.Name.StartsWith(TEXT("arm")) ? Index : ArmIndex;
		ReachIndex = Each.Name.StartsWith(TEXT("reach")) ? Index : ReachIndex;
	}
	Particles = NewObject<UStageParticles>(this, TEXT("Particles"));
	Particles->SetupAttachment(RootComponent);
	Particles->RegisterComponent();
	Particles->Setup();
	Ocean = Cast<AOcean>(UGameplayStatics::GetActorOfClass(this, AOcean::StaticClass()));  // режим игры создал море раньше
	SetActorEnableCollision(false);  // только для вида: спрятанные фигуры стоят в центре кабины и иначе ловили бы щелчки
}

void AStage::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const TArray<FStageFigure>& Shown = Cutscene->GetFigures();
	// Стадия — той ночи, в которой идёт сцена: сцены после дня (между вахтами) — уже ночь следующей вахты.
	const bool bFinal = Director && Director->IsMonsterFinal(Cutscene->IsBlocking() && Director->GetPhase() == EWatchPhase::Summary);
	for (int32 Index = 0; Index < Figures.Num() && Index < Shown.Num(); ++Index)
	{
		const FStageFigure& Each = Shown[Index];
		const bool bCrawler = bFinal && FinalBodies[Index];
		if (Figures[Index]->GetVisibleFlag() != Each.bVisible || (Each.bVisible && FinalShown[Index] != bCrawler))
		{
			Figures[Index]->SetVisibility(Each.bVisible, true);  // только по перемене: с детьми каждый кадр — дорого (CLAUDE.md)
			if (Each.bVisible && FinalBodies[Index])
			{
				// Видно одно тело из двух: ползун в финальной стадии, иначе монстр.
				(bCrawler ? Bodies[Index].Get() : static_cast<USceneComponent*>(FinalBodies[Index]))->SetVisibility(false, true);
			}
			FinalShown[Index] = bCrawler;
		}
		ShownSeconds[Index] = Each.bVisible ? ShownSeconds[Index] + DeltaSeconds : 0.f;
		if (Each.bVisible)
		{
			// Фигура стоит по направлению от игрока, смотрит на него и наклоняется назад на Pitch (вперёд — минус).
			// Ладонь и щупальце из воды ещё медленно покачиваются.
			FVector Place = FRotator(0, Each.Yaw, 0).Vector() * Each.Distance + FVector(0, 0, Each.Height);
			// За бортом в воде (не у фальшборта, где монстр держится за борт) существа поднимаются и опускаются с волной:
			// высота сцены — от среднего уровня воды. Монстр стоит в ней по грудь, существо — на ней, кракен, щупальце
			// и рука растут из неё. Вещи в море держатся на волне сами (USeaProp): у них ещё и крен.
			const bool bHand = Each.Name.StartsWith(TEXT("hand")) && !Each.Name.StartsWith(TEXT("handprint"));
			const bool bAfloat = Cast<UMonsterBody>(Bodies[Index]) || Each.Name.StartsWith(TEXT("creature")) || Each.Name.StartsWith(TEXT("kraken"))
				|| Each.Name.StartsWith(TEXT("tentacle")) || bHand;
			if (Ocean && bAfloat && ShipHull::Find(Place) == ShipHull::EArea::Water)
			{
				Place.Z += Ocean->GetWaterZ(Place) - ShipHull::WaterZ;
			}
			const float Sway = (bHand || Each.Name.StartsWith(TEXT("tentacle"))) ? HandSwayDegrees * FMath::Sin(2.f * PI * ShownSeconds[Index] / HandSwaySeconds) : 0.f;
			Figures[Index]->SetRelativeLocationAndRotation(Place, FRotator(Each.Pitch + Sway * 0.5f, Each.Yaw + 180, Sway));
			Figures[Index]->SetRelativeScale3D(FVector(Each.Name.StartsWith(TEXT("handprint")) ? 1.f : Each.Scale));
		}
		if (Puddles[Index])
		{
			// Лужа: он в кабине и ниже пола — натекает под ним (там и остаётся); стоит на её месте — держится; иначе сохнет.
			const FVector Place = FRotator(0, Each.Yaw, 0).Vector() * Each.Distance + FVector(0, 0, Each.Height);
			const bool bInCabin = Each.bVisible && ShipHull::Find(Place) == ShipHull::EArea::Cabin;
			const bool bBelow = bInCabin && Each.Height < StandingNode - 1.f;  // ступни ниже пола
			if (bBelow && (PuddleShares[Index] < 0.05f || FVector::Dist2D(Place, PuddleCenters[Index]) > PuddleKeepCm))
			{
				PuddleCenters[Index] = FVector(Place.X, Place.Y, 0);
			}
			const bool bKeep = bBelow || (bInCabin && FVector::Dist2D(Place, PuddleCenters[Index]) < PuddleKeepCm);
			PuddleShares[Index] = bKeep ? FMath::Min(PuddleShares[Index] + DeltaSeconds / PuddleGrowSeconds, 1.f)
				: FMath::Max(PuddleShares[Index] - DeltaSeconds / PuddleDrySeconds, 0.f);
			const float Pool = FMath::SmoothStep(0.f, 1.f, PuddleShares[Index]);
			if (Puddles[Index]->GetVisibleFlag() != (Pool > 0.01f))
			{
				Puddles[Index]->SetVisibility(Pool > 0.01f);
			}
			if (Pool > 0.01f)
			{
				PlaceBasicShape(Puddles[Index], PuddleCenters[Index] + FVector(0, 0, PuddleZ), FVector(PuddleCm * Pool, PuddleCm * Pool, 0.4f));
			}
		}
	}

	// Тела живут на своих местах.
	for (int32 Index = 0; Index < Figures.Num() && Index < Shown.Num(); ++Index)
	{
		const FStageFigure& Each = Shown[Index];
		if (UMonsterBody* Body = FinalShown[Index] ? FinalBodies[Index].Get() : Cast<UMonsterBody>(Bodies[Index]))
		{
			// Монстр сцены слушает: первые секунды голова ищет звук, потом поворачивается к игроку и он чуть наклоняется.
			// Из воды и из-под пола он проявляется, уходя вниз — растворяется.
			if (Each.bVisible)
			{
				// В кабине его освещает только лампа: погасла (шаг Lamp) — кожа почти не светится, видны силуэт и глаза.
				Body->SetGlow(Each.Distance < CabinHalfCm ? FMath::Lerp(DarkCabinGlow, 1.f, Cutscene->GetLampShare()) : 1.f);
				const float Attention = FMath::SmoothStep(SceneSearchSeconds, SceneSearchSeconds + 2.f, ShownSeconds[Index]);
				Body->Follow(DeltaSeconds, Attention, Attention * SceneLean, FMath::SmoothStep(HiddenHeight, StandHeight, Each.Height));
			}
			else
			{
				Body->Forget();
			}
		}
		else if (UKrakenBody* Kraken = Cast<UKrakenBody>(Bodies[Index]))
		{
			Kraken->SetFade(FMath::SmoothStep(KrakenHidden, KrakenShown, Each.Height));
		}
		else if (Each.Name.StartsWith(TEXT("handprint")) && Bodies[Index])
		{
			// Отпечаток проступает и бледнеет: Value шага у него — насколько он виден.
			if (UMaterialInstanceDynamic* Paint = Cast<UMaterialInstanceDynamic>(Cast<UStaticMeshComponent>(Bodies[Index])->GetMaterial(0)))
			{
				Paint->SetScalarParameterValue(TEXT("Fade"), Each.Scale);
			}
		}
		else if (UTentacleBody* Tentacle = Cast<UTentacleBody>(Bodies[Index]))
		{
			Tentacle->SetFade(FMath::SmoothStep(KrakenHidden, KrakenShown, Each.Height));
			Tentacle->Pose(TentacleHoldCurl, TentacleHoldHook, TentacleHoldCalm);
			Tentacle->Writhe(DeltaSeconds);
		}
		else if (UCreatureBody* Creature = Cast<UCreatureBody>(Bodies[Index]))
		{
			// Растворяется по тому, где тело на самом деле: существо качается на волне. Рассыпается — пепел с кромки распада.
			Creature->SetFade(FMath::SmoothStep(HiddenHeight, StandHeight, float(Figures[Index]->GetRelativeLocation().Z)));
			Creature->SetCrumble(Each.bVisible ? Each.Crumble : 0.f);
			if (Each.bVisible && Each.Crumble > 0 && Each.Crumble < 1)
			{
				const FVector Ash = GetActorTransform().InverseTransformPosition(Creature->GetAshPoint(Each.Crumble, AshRandom));
				Particles->Emit(TEXT("ash"), Ash, AshRate * FMath::Sin(PI * Each.Crumble), DeltaSeconds, FMath::Max(1.f, Each.Distance / AshNearCm));
			}
			if (Index == CreatureIndex)
			{
				// Руку существа двигают фигуры arm (поднимается) и reach (тянется к игроку).
				const bool bArm = Shown.IsValidIndex(ArmIndex) && Shown[ArmIndex].bVisible;
				const bool bReach = Shown.IsValidIndex(ReachIndex) && Shown[ReachIndex].bVisible;
				Creature->Pose(bArm ? FMath::SmoothStep(ArmDown, ArmUp, Shown[ArmIndex].Height) : 0.f,
					bReach ? FMath::SmoothStep(ArmDown, ArmUp, Shown[ReachIndex].Height) : 0.f);

				// Пока открыт выбор, существо обведено подсказкой: взять его за руку — одна из двух целей.
				const bool bGuide = Each.bVisible && Cutscene->IsChoiceOpen();
				if (bGuide != bGuideShown)
				{
					bGuideShown = bGuide;
					Creature->SetRenderCustomDepth(bGuide);
					Creature->SetCustomDepthStencilValue(bGuide ? GuideStencil : 0);
				}
			}
			if (Each.bVisible)
			{
				// Существо сцен сначала водит головой; на палубе днём оно стоит недолго и сразу смотрит на игрока.
				Creature->Live(DeltaSeconds, Index == CreatureIndex ? FMath::SmoothStep(CreatureLookAfterSeconds, CreatureLookAfterSeconds + 1.f, ShownSeconds[Index]) : 1.f);
			}
		}
	}

	// Частицы сцены: где и сколько — решает сцена, частицы сыплются отсюда.
	for (const FStageEmitter& Emitter : Cutscene->GetEmitters())
	{
		Particles->Emit(Emitter.Kind, FRotator(0, Emitter.Yaw, 0).Vector() * Emitter.Distance + FVector(0, 0, Emitter.Height), Emitter.Rate, DeltaSeconds);
	}
}
