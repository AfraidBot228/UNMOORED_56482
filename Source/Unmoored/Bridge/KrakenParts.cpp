#include "Bridge/KrakenParts.h"

#include "Animation/AnimSequence.h"
#include "Bridge/BridgeShapes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Unmoored.h"

namespace
{
	// Модели кладёт в проект Tools/import_kraken.py, материалы — Tools/import_skins.py: M_Monster — тёмное тело без карт
	// (существо, ладонь), его экземпляры — кожа авторов. У кракена два слота: тело с раковиной и щупальца с клешнями.
	const TCHAR* DarkPaths[] = { TEXT("/Game/Surfaces/M_Monster.M_Monster") };
	const TCHAR* KrakenPaths[] = { TEXT("/Game/Kraken/MI_Kraken_Body.MI_Kraken_Body"), TEXT("/Game/Kraken/MI_Kraken_Limbs.MI_Kraken_Limbs") };
	const TCHAR* TentacleSkinPaths[] = { TEXT("/Game/Sketchfab/Tentacle/MI_Tentacle.MI_Tentacle") };
	const TCHAR* KrakenPath = TEXT("/Game/Kraken/Meshes/KRAKEN.KRAKEN");
	const TCHAR* KrakenIdlePath = TEXT("/Game/Kraken/Animations/KRAKEN_idle.KRAKEN_idle");
	const TCHAR* KrakenStrikePaths[] = {
		TEXT("/Game/Kraken/Animations/KRAKEN_smashAttack.KRAKEN_smashAttack"),
		TEXT("/Game/Kraken/Animations/KRAKEN_sweepAttack.KRAKEN_sweepAttack"),
	};
	const TCHAR* TentaclePath = TEXT("/Game/Sketchfab/Tentacle/Tentacles.Tentacles");
		const TCHAR* CreaturePath = TEXT("/Game/Creature/Drifter_PS11.Drifter_PS11");
	const TCHAR* HandPath = TEXT("/Game/Sketchfab/Hand/Hand.Hand");

	// Вид существа и ладони: почти чёрное тело и холодный ободок по контуру.
	const FLinearColor BodyColor(0.003f, 0.003f, 0.004f);
	const float BodyRoughness = 0.85f;
	const float BodySpecular = 0.08f;
	const FLinearColor RimColor(0.02f, 0.028f, 0.04f);
	// Вид кракена и щупалец: кожа авторов; цвет — оттенок карты: темнее и чуть зеленее — он из воды (карту щупальца
	// другого автора скрипт уже перекрасил под кракена). Ночью их не освещает ничто, поэтому кожа слабо светится
	// сама (Ambient), как у монстра. Шероховатость — множитель карты.
	const FLinearColor KrakenColor(0.6f, 0.72f, 0.7f);
	const float SkinRoughness = 1.f;
	const float SkinSpecular = 0.3f;
	const float KrakenAmbient = 1.f;
	const FLinearColor KrakenRim(0.03f, 0.045f, 0.05f);  // крупнее и дальше — ободок ярче, иначе в мгле не читается

	// Кракен: модель 15 м в ширину и 26 м в длину, смотрит вдоль своей оси Y; на виде — вдоль X фигуры.
	const float KrakenYaw = -90.f;
	const float KrakenScale = 0.55f;

	// Щупальце живёт волной по костям (UTentacleBody::Writhe): размах у конца, период, сдвиг фазы на кость; сбоку —
	// медленное покачивание.
	const float TentacleModelLength = 463.f;  // от основания до кончика в сантиметрах модели (по сетке: кости короче)
	const float TentacleBoundsPadCm = 60.f;  // границы — вокруг костей с запасом на толщину (см модели)
	const float TentacleWaveDegrees = 9.f;
	const float TentacleWaveSeconds = 3.2f;
	const float TentacleWaveStep = 0.9f;
	const float TentacleSwayDegrees = 4.f;
	const float TentacleSwaySeconds = 7.f;

	// Существо: модель 193 см, смотрит вдоль своей оси Y (вперёд), левая рука — в сторону +X; фигура смотрит вдоль X,
	// стоит на высоте 40 см, ступни модели — на 40 см ниже (как у монстра).
	const float CreatureYaw = -90.f;
	const FVector CreatureOffset(0, 0, -40);
	const FVector Forward(0, 1, 0);
	// Направления костей в позах (оси модели, X — в сторону руки): руки висят, поднятая рука, протянутая рука.
	const FVector Hang(0.14f, 0.1f, -1.f);
	const FVector RaiseUpper(0.35f, 0.4f, 1.f);
	const FVector RaiseLower(0.15f, 0.5f, 1.f);
	// Протянутая рука: к игроку, чуть вниз и внутрь, ладонью вниз — на высоте груди, через разбитое окно над столом,
	// пальцы чуть согнуты (каждая фаланга — на FingerCurlDegrees ниже предыдущей).
	const FVector ReachUpper(-0.05f, 1.f, -0.2f);
	const FVector ReachLower(-0.1f, 1.f, -0.08f);
	const FVector ReachHand(-0.05f, 1.f, -0.15f);
	const float FingerCurlDegrees = 14.f;
	const FName ReachFingers[] = { TEXT("index"), TEXT("middle") };
	const FVector Hunch(0, 0.28f, 1.f);   // спина ссутулена
	const FVector HeadDown(0, 0.5f, 1.f); // голова опущена: смотрит на игрока исподлобья
	// Смотрит вверх (SetLookUp): шея отклонена назад, и голова запрокинута ещё на столько градусов — лицо из-под капюшона.
	const FVector HeadBack(0, -0.45f, 1.f);
	const float LookUpDegrees = 22.f;
	// Человек висит без сил: спина согнута, голова упала на грудь, руки и ноги болтаются, колени чуть согнуты.
	const FVector LimpBack(0, 0.45f, 1.f);
	const FVector LimpHead(0, 0.75f, 0.65f);
	const FVector LimpArm(0.08f, 0.25f, -1.f);
	const FVector LimpThigh(0.04f, 0.2f, -1.f);
	const FVector LimpCalf(0.f, -0.25f, -1.f);
	const float DangleDegrees = 6.f;
	const float DangleSeconds = 2.7f;
	// Опрокинутое назад существо (фигура наклонена назад больше FallFrom градусов): руки тянутся вперёд, к игроку, — хватается
	// за воздух, голова к груди, одна нога поджата. Без размахивания: только поза.
	const float FallFrom = 8.f;
	const float FallFull = 35.f;
	const FVector FallUpper(0.25f, 1.f, -0.15f);
	const FVector FallLower(0.1f, 1.f, 0.1f);
	const FVector FallThigh(0.05f, 0.6f, -1.f);
	const FVector FallCalf(0.f, -0.1f, -1.f);
	const FVector FallHead(0, 0.85f, 0.6f);
	// Жизнь существа: дыхание плечами, перенос веса, голова то медленно, то рывком, потом замирает. Как у монстра,
	// рывок — только голова и плечи: к игроку оно не бросается.
	const float BreathSeconds = 3.8f;
	const float BreathDegrees = 2.5f;
	const float WeightSeconds = 7.f;
	const float WeightDegrees = 3.5f;
	const float CreatureSearchDegrees = 32.f;
	const float CreatureHeadDegreesPerSecond = 25.f;
	const float CreatureSnapDegreesPerSecond = 300.f;
	const float CreatureMoveSecondsMin = 2.f;
	const float CreatureMoveSecondsMax = 5.f;
	const float CreatureSnapChance = 0.35f;
	const float CreatureStartleJump = 0.12f;
	const float CreatureTwitchDegrees = 7.f;
	const float CreatureTwitchSeconds = 0.35f;
	// Кости, которые ставит поза (каждый кадр — от позы модели).
	const FName CreaturePoseBones[] = {
		TEXT("spine_03"), TEXT("neck_01"), TEXT("head"),
		TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"),
		TEXT("thigh_l"), TEXT("calf_l"), TEXT("thigh_r"), TEXT("calf_r"),
		TEXT("index_01_r"), TEXT("index_02_r"), TEXT("index_03_r"), TEXT("middle_01_r"), TEXT("middle_02_r"), TEXT("middle_03_r") };

	// Существо рассыпается (задача 33): маска M_Monster (Crumble) — кубики модели CrumbleVoxelCm пропадают сверху вниз
	// (от CrumbleTopCm над ступнями), с рваной кромкой: доля CrumbleRagged — шум, остальное — высота. Кубики крупные — под PSX.
	// Пепел сыплется с костей у кромки: кость не дальше AshBandCm от неё, вокруг кости — на AshSpreadCm.
	const float CrumbleTopCm = 195.f;
	const float CrumbleRagged = 0.6f;
	const float CrumbleVoxelCm = 7.f;
	const float AshBandCm = 30.f;
	const float AshSpreadCm = 9.f;
	const FName AshBones[] = {
		TEXT("head"), TEXT("neck_01"), TEXT("spine_03"), TEXT("spine_02"), TEXT("spine_01"), TEXT("pelvis"),
		TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"),
		TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r") };

	// Ладонь: длина модели от запястья до кончиков пальцев (её ось Y), ладонь — поперёк оси X.
	const float HandModelLength = 41.f;

	// Вид тела: чем его красить.
	struct FSkin
	{
		TConstArrayView<const TCHAR*> Paths;  // материал каждого слота сетки; слотов больше — последний повторяется
		FLinearColor Color;
		FLinearColor Rim;
		float Roughness;
		float Specular;
		float Ambient;
	};
	const FSkin DarkSkin{ DarkPaths, BodyColor, RimColor, BodyRoughness, BodySpecular, 0.f };
	const FSkin KrakenSkin{ KrakenPaths, KrakenColor, KrakenRim, SkinRoughness, SkinSpecular, KrakenAmbient };
	const FSkin TentacleSkin{ TentacleSkinPaths, KrakenColor, KrakenRim, SkinRoughness, SkinSpecular, KrakenAmbient };

	bool HasSkin(const FSkin& Skin)
	{
		for (const TCHAR* Path : Skin.Paths)
		{
			if (!LoadObject<UMaterialInterface>(nullptr, Path))
			{
				return false;
			}
		}
		return true;
	}

	// Красит сетку: в каждом слоте свой экземпляр материала. Их возвращает — им ставят Fade.
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Paint(UMeshComponent* Mesh, const FSkin& Skin)
	{
		TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;
		for (int32 Slot = 0; HasSkin(Skin) && Slot < FMath::Max(1, Mesh->GetNumMaterials()); ++Slot)
		{
			UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(
				LoadObject<UMaterialInterface>(nullptr, Skin.Paths[FMath::Min(Slot, Skin.Paths.Num() - 1)]), Mesh);
			Material->SetVectorParameterValue(TEXT("Color"), Skin.Color);
			Material->SetScalarParameterValue(TEXT("Roughness"), Skin.Roughness);
			Material->SetScalarParameterValue(TEXT("Specular"), Skin.Specular);
			Material->SetVectorParameterValue(TEXT("Rim"), Skin.Rim);
			Material->SetScalarParameterValue(TEXT("Ambient"), Skin.Ambient);
			Mesh->SetMaterial(Slot, Material);
			Materials.Add(Material);
		}
		return Materials;
	}

	void FadeAll(const TArray<TObjectPtr<UMaterialInstanceDynamic>>& Materials, float Fade)
	{
		for (UMaterialInstanceDynamic* Material : Materials)
		{
			Material->SetScalarParameterValue(TEXT("Fade"), Fade);
		}
	}

	void SetupFigureMesh(UPrimitiveComponent* Mesh)
	{
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);  // тень огромной фигуры от лампы кабины легла бы на приборы
	}
}

UKrakenBody::UKrakenBody()
{
	VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;  // спрятанное тело не считается
	PrimaryComponentTick.bCanEverTick = true;
}

bool UKrakenBody::Setup()
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, KrakenPath);
	Idle = LoadObject<UAnimSequence>(nullptr, KrakenIdlePath);
	for (const TCHAR* Path : KrakenStrikePaths)
	{
		if (UAnimSequence* Each = LoadObject<UAnimSequence>(nullptr, Path))
		{
			Strikes.Add(Each);
		}
	}
	if (!Mesh || !Idle || Strikes.Num() != UE_ARRAY_COUNT(KrakenStrikePaths) || !HasSkin(KrakenSkin))
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Kraken model %s not found: the figure stays a stub"), KrakenPath);
		return false;
	}
	SetSkeletalMeshAsset(Mesh);
	Materials = Paint(this, KrakenSkin);
	SetLightingChannels(false, false, true);  // как монстр: только лампа кабины, свет у окон кожу не выжигает
	SetupFigureMesh(this);
	SetRelativeRotation(FRotator(0, KrakenYaw, 0));
	SetRelativeScale3D(FVector(KrakenScale));
	PlayAnimation(Idle, true);
	return true;
}

void UKrakenBody::Strike()
{
	if (Strikes.IsEmpty())
	{
		return;
	}
	UAnimSequence* Each = Strikes[StrikeIndex++ % Strikes.Num()];
	PlayAnimation(Each, false);
	StrikeLeft = Each->GetPlayLength();
}

void UKrakenBody::SetFade(float Fade)
{
	FadeAll(Materials, Fade);
}

void UKrakenBody::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (StrikeLeft > 0)
	{
		StrikeLeft -= DeltaTime;
		if (StrikeLeft <= 0 && Idle)
		{
			PlayAnimation(Idle, true);  // удар кончился в той же позе покоя, с которой начался
		}
	}
}

UTentacleBody::UTentacleBody()
{
	// Позу ставит код: кости обновляются всегда, иначе щупальце, согнутое вне кадра, так и оставалось бы невидимым.
	VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
}

bool UTentacleBody::Setup(float InPhase, float LengthCm, float WritheRate)
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TentaclePath);
	if (!Mesh || !HasSkin(TentacleSkin))
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Tentacle model %s not found: the tentacle stays a stub"), TentaclePath);
		return false;
	}
	SetSkinnedAssetAndUpdate(Mesh);
	Materials = Paint(this, TentacleSkin);
	SetLightingChannels(false, false, true);  // как монстр: щупальце бьёт по стеклу в полуметре от света у окна
	SetupFigureMesh(this);
	Phase = InPhase;
	Rate = WritheRate;

	// Цепочка — самая длинная ветка скелета (вторая ветка модели — цель IK автора). Поза модели в осях модели.
	const FReferenceSkeleton& Skeleton = Mesh->GetRefSkeleton();
	TArray<FTransform> Pose;
	TArray<int32> Depth;
	int32 Tip = 0;
	for (int32 Bone = 0; Bone < Skeleton.GetNum(); ++Bone)
	{
		const int32 Parent = Skeleton.GetParentIndex(Bone);
		Pose.Add(Parent == INDEX_NONE ? Skeleton.GetRefBonePose()[Bone] : Skeleton.GetRefBonePose()[Bone] * Pose[Parent]);
		Depth.Add(Parent == INDEX_NONE ? 0 : Depth[Parent] + 1);
		Tip = Depth[Bone] > Depth[Tip] ? Bone : Tip;
	}
	TArray<int32> Bones;
	for (int32 Bone = Tip; Bone != INDEX_NONE && Skeleton.GetParentIndex(Bone) != INDEX_NONE; Bone = Skeleton.GetParentIndex(Bone))
	{
		Bones.Insert(Bone, 0);  // без корня модели: он только держит цепочку
	}
	if (Bones.Num() < 3)
	{
		return true;  // гнуть нечего: щупальце стоит в позе модели
	}
	RootPose = Pose[Bones[0]];
	FVector Along = FVector::ZeroVector;
	FVector Axis = FVector::ZeroVector;
	for (int32 Index = 0; Index < Bones.Num(); ++Index)
	{
		Chain.Add(Skeleton.GetBoneName(Bones[Index]));
		Offsets.Add(Skeleton.GetRefBonePose()[Bones[Index]].GetTranslation());
		if (Index > 0)
		{
			// Кость лежит вдоль своего смещения от родителя; ось изгиба — средняя ось изгиба позы модели.
			Along += Offsets.Last().GetSafeNormal();
			FVector RestAxis;
			float RestAngle = 0;
			Skeleton.GetRefBonePose()[Bones[Index]].GetRotation().ToAxisAndAngle(RestAxis, RestAngle);
			Axis += RestAxis * RestAngle;
		}
	}
	Along = Along.GetSafeNormal();
	Bend = (Axis - Along * FVector::DotProduct(Axis, Along)).GetSafeNormal();
	Side = FVector::CrossProduct(Along, Bend);

	// Модель — основанием в ноль узла: прямое щупальце вдоль +Z узла, изгиб — к +X.
	const FVector Up = RootPose.GetRotation().RotateVector(Along);
	const FVector Toward = RootPose.GetRotation().RotateVector(FVector::CrossProduct(Bend, Along));
	const FQuat Turn = FQuat(FMatrix(Toward, FVector::CrossProduct(Up, Toward), Up, FVector::ZeroVector)).Inverse();
	const float Scale = LengthCm / TentacleModelLength;
	SetRelativeLocationAndRotation(-Turn.RotateVector(RootPose.GetLocation() * Scale), Turn);
	SetRelativeScale3D(FVector(Scale));
	Writhe(0);
	return true;
}

void UTentacleBody::Writhe(float DeltaSeconds)
{
	// Изгиб — поровну по костям, крюк — на последних двух; волна бежит от основания к концу и к концу сильнее,
	// а сбоку его чуть покачивает другая, медленная. Кость за костью: у каждой — поворот от родителя.
	Time += DeltaSeconds * Rate;
	if (Chain.Num() < 3)
	{
		return;
	}
	const int32 Count = Chain.Num() - 1;
	FTransform Place = RootPose;
	SetBoneTransformByName(Chain[0], Place, EBoneSpaces::ComponentSpace);
	Joints.Reset();
	Joints.Add(Place.GetLocation());
	for (int32 Index = 1; Index < Chain.Num(); ++Index)
	{
		const float Along = float(Index) / Count;
		const float Wave = TentacleWaveDegrees * (1 - CalmShare) * Along * FMath::Sin(2.f * PI * (Time / TentacleWaveSeconds + Phase) - Index * TentacleWaveStep);
		const float Sway = TentacleSwayDegrees * (1 - CalmShare) * Along * FMath::Sin(2.f * PI * (Time / TentacleSwaySeconds + Phase * 1.7f));
		const float Hook = Index >= Count - 1 ? HookDegrees / 2 : 0.f;
		const FQuat Turn = FQuat(Bend, FMath::DegreesToRadians(CurlDegrees / Count + Hook + Wave)) * FQuat(Side, FMath::DegreesToRadians(Sway));
		Place = FTransform(Turn, Offsets[Index]) * Place;
		SetBoneTransformByName(Chain[Index], Place, EBoneSpaces::ComponentSpace);
		Joints.Add(Place.GetLocation());
	}
	UpdateBounds();
}

void UTentacleBody::SetFade(float Fade)
{
	FadeAll(Materials, Fade);
}

FBoxSphereBounds UTentacleBody::CalcBounds(const FTransform& LocalToWorld) const
{
	// Границы модели — по её позе; согнутое кодом щупальце выходило бы за них, и движок его не рисовал бы.
	return Joints.Num() < 2 ? Super::CalcBounds(LocalToWorld)
		: FBoxSphereBounds(FBox(Joints).ExpandBy(TentacleBoundsPadCm)).TransformBy(LocalToWorld);
}

FVector UTentacleBody::GetTipOffset(float Curl, float Hook, FVector* OutTangent) const
{
	// Те же кости, что гнёт Writhe, но без волны.
	if (Chain.Num() < 3)
	{
		return GetRelativeTransform().TransformPosition(FVector::ZeroVector);
	}
	const int32 Count = Chain.Num() - 1;
	FTransform Place = RootPose;
	FVector Before = Place.GetLocation();
	for (int32 Index = 1; Index < Chain.Num(); ++Index)
	{
		const float HookShare = Index >= Count - 1 ? Hook / 2 : 0.f;
		Before = Place.GetLocation();
		Place = FTransform(FQuat(Bend, FMath::DegreesToRadians(Curl / Count + HookShare)), Offsets[Index]) * Place;
	}
	const FTransform Relative = GetRelativeTransform();
	if (OutTangent)
	{
		*OutTangent = (Relative.TransformPosition(Place.GetLocation()) - Relative.TransformPosition(Before)).GetSafeNormal();
	}
	return Relative.TransformPosition(Place.GetLocation());
}

FVector UTentacleBody::GetTipLocation() const
{
	return Chain.IsEmpty() ? GetComponentLocation() : GetSocketLocation(Chain.Last());
}

UCreatureBody::UCreatureBody()
{
	VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
}

bool UCreatureBody::Setup(bool bCreature)
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, CreaturePath);
	if (!Mesh || !HasSkin(DarkSkin))
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Creature model %s not found: the figure stays a stub"), CreaturePath);
		return false;
	}
	SetSkinnedAssetAndUpdate(Mesh);
	Materials = Paint(this, DarkSkin);
	SetupFigureMesh(this);
	for (UMaterialInstanceDynamic* Material : Materials)
	{
		Material->SetScalarParameterValue(TEXT("CrumbleTop"), CrumbleTopCm);
		Material->SetScalarParameterValue(TEXT("CrumbleRagged"), CrumbleRagged);
		Material->SetScalarParameterValue(TEXT("CrumbleVoxel"), CrumbleVoxelCm);
	}
	SetCastShadow(true);  // в кабине существо стоит под лампой: без тени оно висело бы над полом
	SetLightingChannels(false, false, true);  // только лампа кабины: на рассвете и у палубного огня — тёмный силуэт
	SetRelativeLocationAndRotation(CreatureOffset, FRotator(0, CreatureYaw, 0));
	Random.Initialize(bCreature ? 31 : 37);
	bLimp = !bCreature;
	Live(0, 0);  // поза покоя: ссутуленная спина, опущенная голова, руки висят
	return true;
}

bool UCreatureBody::HasModel()
{
	return LoadObject<USkeletalMesh>(nullptr, CreaturePath) != nullptr;
}

void UCreatureBody::Aim(FName Bone, FName Child, const FVector& Direction)
{
	const FTransform Now = GetBoneTransformByName(Bone, EBoneSpaces::ComponentSpace);
	const FVector Along = (GetBoneLocationByName(Child, EBoneSpaces::ComponentSpace) - Now.GetLocation()).GetSafeNormal();
	const FQuat Turn = FQuat::FindBetweenNormals(Along, Direction.GetSafeNormal());
	SetBoneRotationByName(Bone, (Turn * Now.GetRotation()).Rotator(), EBoneSpaces::ComponentSpace);
}

void UCreatureBody::Live(float DeltaSeconds, float Attention)
{
	// Голова: стоит — медленно водит ею по сторонам; иногда рывок и замирает; внезапное внимание — рывком к игроку.
	Time += DeltaSeconds;
	NextMoveIn -= DeltaSeconds;
	Attention = FMath::Clamp(Attention, 0.f, 1.f);
	const bool bStartle = Attention - LastAttention > CreatureStartleJump;
	LastAttention = Attention;
	if (bStartle || NextMoveIn <= 0)
	{
		const bool bSnap = bStartle || Random.FRand() < CreatureSnapChance;
		HeadAim = bStartle ? 0.f : Random.FRandRange(-CreatureSearchDegrees, CreatureSearchDegrees);
		HeadSpeed = bSnap ? CreatureSnapDegreesPerSecond : CreatureHeadDegreesPerSecond;
		Twitch = bSnap ? 1.f : Twitch;
		NextMoveIn = Random.FRandRange(CreatureMoveSecondsMin, CreatureMoveSecondsMax);
	}
	const float HeadTarget = FMath::Lerp(HeadAim, 0.f, Attention);  // игрок — прямо перед фигурой
	HeadYaw = FMath::FInterpConstantTo(HeadYaw, HeadTarget, DeltaSeconds, FMath::Max(HeadSpeed, CreatureHeadDegreesPerSecond));
	HeadSpeed = FMath::IsNearlyEqual(HeadYaw, HeadTarget, 1.f) ? CreatureHeadDegreesPerSecond : HeadSpeed;
	Twitch = FMath::Max(Twitch - DeltaSeconds / CreatureTwitchSeconds, 0.f);

	// Позу каждый кадр ставим от позы модели: иначе повороты копились бы от кадра к кадру.
	for (const FName Bone : CreaturePoseBones)
	{
		ResetBoneTransformByName(Bone);
	}
	const auto Blend = [](const FVector& From, const FVector& To, float Share) { return FMath::Lerp(From.GetSafeNormal(), To.GetSafeNormal(), Share); };
	const FVector Mirror(-1, 1, 1);  // направления заданы для левой стороны; правая — зеркально

	if (bLimp)
	{
		// Человек висит без сил: руки болтаются не в такт, ноги чуть качаются.
		const float Dangle = FMath::DegreesToRadians(DangleDegrees) * FMath::Sin(2.f * PI * Time / DangleSeconds);
		const FQuat SwingLeft(FVector::XAxisVector, Dangle);
		const FQuat SwingRight(FVector::XAxisVector, -0.7f * Dangle);
		Aim(TEXT("spine_03"), TEXT("neck_01"), LimpBack);
		Aim(TEXT("neck_01"), TEXT("head"), LimpHead);
		Aim(TEXT("upperarm_l"), TEXT("lowerarm_l"), SwingLeft.RotateVector(LimpArm));
		Aim(TEXT("lowerarm_l"), TEXT("hand_l"), SwingLeft.RotateVector(LimpArm));
		Aim(TEXT("upperarm_r"), TEXT("lowerarm_r"), SwingRight.RotateVector(LimpArm * Mirror));
		Aim(TEXT("lowerarm_r"), TEXT("hand_r"), SwingRight.RotateVector(LimpArm * Mirror));
		Aim(TEXT("thigh_l"), TEXT("calf_l"), SwingRight.RotateVector(LimpThigh));
		Aim(TEXT("calf_l"), TEXT("foot_l"), SwingRight.RotateVector(LimpCalf));
		Aim(TEXT("thigh_r"), TEXT("calf_r"), SwingLeft.RotateVector(LimpThigh * Mirror));
		Aim(TEXT("calf_r"), TEXT("foot_r"), SwingLeft.RotateVector(LimpCalf * Mirror));
		return;
	}

	// Опрокинуто назад: фигуру наклонила сцена (наклон узла назад — его Pitch).
	const float Tilt = GetAttachParent() ? float(GetAttachParent()->GetRelativeRotation().Pitch) : 0.f;
	FallShare = FMath::SmoothStep(FallFrom, FallFull, Tilt);

	// Спина: ссутулена, плечи поднимаются на вдохе, верх тела клонится с ноги на ногу, на рывке плечи вздрагивают.
	const float Breath = BreathDegrees * FMath::Sin(2.f * PI * Time / BreathSeconds);
	const float Weight = WeightDegrees * FMath::Sin(2.f * PI * Time / WeightSeconds);
	const float Shrug = CreatureTwitchDegrees * 4.f * Twitch * (1.f - Twitch);
	const FQuat Back = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Shrug * (HeadAim < 0 ? -1.f : 1.f)))
		* FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Breath)) * FQuat(FVector::RightVector, FMath::DegreesToRadians(Weight));
	Aim(TEXT("spine_03"), TEXT("neck_01"), Back.RotateVector(Hunch));
	Aim(TEXT("neck_01"), TEXT("head"), Blend(Blend(HeadDown, HeadBack, LookUpShare), FallHead, FallShare));
	const FTransform Head = GetBoneTransformByName(TEXT("head"), EBoneSpaces::ComponentSpace);
	const FQuat HeadUp(FVector::XAxisVector, FMath::DegreesToRadians(LookUpDegrees * LookUpShare));
	SetBoneRotationByName(TEXT("head"), (FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(HeadYaw)) * HeadUp * Head.GetRotation()).Rotator(), EBoneSpaces::ComponentSpace);

	// Левая рука висит. Правая (на виде — слева от игрока) поднимается или тянется к игроку. Опрокинуто — обе вперёд.
	const FVector Left(Hang.X, Hang.Y, Hang.Z);
	const FVector Right(-Hang.X, Hang.Y, Hang.Z);
	const FVector RightUpper = Blend(Blend(Blend(Right, RaiseUpper * Mirror, RaiseShare), ReachUpper * Mirror, ReachShare), FallUpper * Mirror, FallShare);
	const FVector RightLower = Blend(Blend(Blend(Right, RaiseLower * Mirror, RaiseShare), ReachLower * Mirror, ReachShare), FallLower * Mirror, FallShare);
	Aim(TEXT("upperarm_l"), TEXT("lowerarm_l"), Blend(Left, FallUpper, FallShare));
	Aim(TEXT("lowerarm_l"), TEXT("hand_l"), Blend(Left, FallLower, FallShare));
	Aim(TEXT("upperarm_r"), TEXT("lowerarm_r"), RightUpper);
	Aim(TEXT("lowerarm_r"), TEXT("hand_r"), RightLower);
	if (ReachShare > 0)
	{
		// Протянутая кисть: ладонью вниз, пальцы чуть согнуты — возьми.
		const FVector Palm = Blend(RightLower, ReachHand * Mirror, ReachShare);
		Aim(TEXT("hand_r"), TEXT("middle_01_r"), Palm);
		for (const FName Finger : ReachFingers)
		{
			for (int32 Joint = 1; Joint <= 2; ++Joint)
			{
				const FQuat Curl(FVector::XAxisVector, -FMath::DegreesToRadians(FingerCurlDegrees * Joint * ReachShare));
				Aim(*FString::Printf(TEXT("%s_0%d_r"), *Finger.ToString(), Joint), *FString::Printf(TEXT("%s_0%d_r"), *Finger.ToString(), Joint + 1), Curl.RotateVector(Palm));
			}
		}
	}
	if (FallShare > 0)
	{
		// Опору теряет одна нога: колено подтянуто к груди.
		Aim(TEXT("thigh_l"), TEXT("calf_l"), Blend(FVector(0.05f, 0, -1), FallThigh, FallShare));
		Aim(TEXT("calf_l"), TEXT("foot_l"), Blend(FVector(0, 0, -1), FallCalf, FallShare));
	}
}

void UCreatureBody::SetFade(float Fade)
{
	FadeAll(Materials, Fade);
}

void UCreatureBody::SetCrumble(float Share)
{
	for (UMaterialInstanceDynamic* Material : Materials)
	{
		Material->SetScalarParameterValue(TEXT("Crumble"), Share);
	}
}

FVector UCreatureBody::GetAshPoint(float Share, FRandomStream& Dice)
{
	// Где кромка распада по высоте модели (без шума: у шума середина — половина), в позе модели — кости там же, в позе существа
	// они разошлись, но кусок пропадает тот же: по высоте в позе модели.
	const float Front = CrumbleTopCm * (1 - FMath::Clamp((Share - CrumbleRagged / 2) / (1 - CrumbleRagged), 0.f, 1.f));
	TArray<FName, TInlineAllocator<UE_ARRAY_COUNT(AshBones)>> Near;
	for (const FName Bone : AshBones)
	{
		const int32 Index = GetBoneIndex(Bone);
		if (Index != INDEX_NONE && FMath::Abs(GetRefPosePosition(Index).Z - Front) < AshBandCm)
		{
			Near.Add(Bone);
		}
	}
	const FName Bone = Near.IsEmpty() ? AshBones[Dice.RandHelper(UE_ARRAY_COUNT(AshBones))] : Near[Dice.RandHelper(Near.Num())];
	return GetBoneLocationByName(Bone, EBoneSpaces::WorldSpace) + Dice.VRand() * Dice.FRandRange(0.f, AshSpreadCm);
}

UStaticMeshComponent* AddKrakenHand(AActor* Owner, USceneComponent* Parent, FName Name, float SizeCm)
{
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, HandPath);
	if (!Mesh || !HasSkin(DarkSkin))
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Hand model %s not found: the hand stays a stub"), HandPath);
		return nullptr;
	}
	UStaticMeshComponent* Hand = NewObject<UStaticMeshComponent>(Owner, Name);
	Hand->SetupAttachment(Parent);
	Hand->RegisterComponent();
	Hand->SetStaticMesh(Mesh);
	Paint(Hand, DarkSkin);
	SetupFigureMesh(Hand);
	// Пальцы вверх (ось Y модели — по Z узла), середина модели — в ноль узла: у сетки из Blender сдвинутый центр.
	const float Scale = SizeCm / HandModelLength;
	const FRotator Upright(0, 0, 90);
	Hand->SetRelativeLocationAndRotation(-Upright.RotateVector(Mesh->GetBounds().Origin) * Scale, Upright);
	Hand->SetRelativeScale3D(FVector(Scale));
	return Hand;
}
