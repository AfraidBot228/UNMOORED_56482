#include "Bridge/MonsterBody.h"

#include "Animation/AnimationPoseData.h"
#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"
#include "Bridge/BridgeShapes.h"
#include "Bridge/ShipHull.h"
#include "Components/StaticMeshComponent.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TwoBoneIK.h"
#include "Unmoored.h"

namespace
{
	// Модель Whisper и её анимации: кладёт в проект Tools/import_whisper.py. Атаку, удар и смерть не берём (12+).
	const TCHAR* MeshPath = TEXT("/Game/Whisper/Base_Mesh/SK_Whisper.SK_Whisper");
	// Кожа — экземпляр M_Monster с картами автора, глаза — M_MonsterEye с фото глаза: оба кладёт Tools/import_skins.py.
	const TCHAR* MaterialPath = TEXT("/Game/Whisper/MI_Whisper_Body.MI_Whisper_Body");
	const TCHAR* EyeMaterialPath = TEXT("/Game/Surfaces/M_MonsterEye.M_MonsterEye");
	const TCHAR* IdlePaths[] = {
		TEXT("/Game/Whisper/Animations/Anim_Whisper_Idle1.Anim_Whisper_Idle1"),
		TEXT("/Game/Whisper/Animations/Anim_Whisper_Idle2.Anim_Whisper_Idle2"),
		TEXT("/Game/Whisper/Animations/Anim_Whisper_Idle3.Anim_Whisper_Idle3"),
		TEXT("/Game/Whisper/Animations/Anim_Whisper_Idle4.Anim_Whisper_Idle4"),
	};
	const TCHAR* WalkPath = TEXT("/Game/Whisper/Animations/Anim_Whisper_Walk1.Anim_Whisper_Walk1");
	const TCHAR* WalkBackPath = TEXT("/Game/Whisper/Animations/Anim_Whisper_Walk_Back.Anim_Whisper_Walk_Back");

	// Вид: кожа автора (BodyColor — оттенок карты цвета, BodyRoughness — множитель карты шероховатости). Насколько она
	// темнее карты, решает MonsterSkinBrightness в look.json: множитель цвета, а с ним и своего свечения кожи.
	// Ночью за окном его не освещает ничто, поэтому кожа слабо светится сама (BodyAmbient): без этого он остался бы
	// чёрным силуэтом. Холодный ободок по контуру отделяет его от тёмной воды и тёмной стены кабины.
	const FLinearColor BodyColor(1.f, 1.f, 1.f);
	const float BodyRoughness = 1.f;
	const float BodySpecular = 0.3f;
	const float BodyAmbient = 2.4f;
	const FLinearColor RimColor(0.02f, 0.028f, 0.04f);
	// Тень (фигура shade… в сценах): то же тело без кожи и глаз, почти чёрное, как существо, — силуэт без подробностей.
	// Сама не светится, ободок едва заметен: её видно только против светлого неба или воды.
	const FLinearColor ShadeColor(0.003f, 0.003f, 0.004f);
	const float ShadeRoughness = 0.85f;
	const float ShadeSpecular = 0.08f;
	const FLinearColor ShadeRim(0.01f, 0.014f, 0.02f);

	// Глаза — маленькие, в глубине глазниц: на месте глазных яблок самой модели (диски 1,2 см с серединой в 3,56; 11,19;
	// 181,64) и на полсантиметра впереди них, чтобы стенки глазницы не резали карточку. Середина карточки — в осях
	// модели (вбок от середины лица, вперёд, вверх; сантиметры); сторона карточки (сам глаз занимает 0,8 её ширины);
	// разворот наружу — как у глазного яблока модели.
	// Трафарет — то же число, что EYE_STENCIL в Tools/import_skins.py: постобработка PSX и «страх» глаза пропускают.
	const FVector EyePlace(3.64f, 11.72f, 181.53f);
	const float EyeCardCm = 2.f;
	const float EyeYawDegrees = 8.f;
	const float EyeGlow = 5.f;
	const int32 EyeStencil = 5;

	// Модель смотрит вдоль своей оси Y, фигура — вдоль X (на игрока); фигура стоит на высоте 40 см, ступни модели — на 40 см ниже.
	const float MeshYaw = -90.f;
	const FVector MeshOffset(0, 0, -40);
	const float MeshScale = 1.f;  // модель 195 см: выше игрока, голова в кадре у поста; потолок кабины — 220 см

	// Кости, которые двигает код поверх анимации: наклон делится между позвонками, поворот головы — между шеей и головой.
	const FName SpineBones[] = { TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03") };
	const FName NeckBone = TEXT("neck_01");
	const FName HeadBone = TEXT("head");
	const float NeckShare = 0.4f;  // остальное — голова
	const FName RootBone = TEXT("root");

	// Шаг: полный с этой скорости фигуры. Темп шага — скорость узла, делённая на скорость самой анимации шага: так ступни
	// не скользят по палубе. Анимация Walk1 шагает на месте: ступня за опорную половину цикла проходит назад 76 см,
	// цикл — 1,37 с, то есть тело шло бы 112 см/с (посчитано по костям ступни 25.11.2026).
	const float WalkFullSpeed = 22.f;      // см/с
	const float WalkSpeed = 112.f;         // см/с
	const float StepRateMin = 0.3f;
	const float StepRateMax = 1.6f;
	const float BackwardAngle = 120.f;     // движение дальше этого угла от направления тела — шаг назад, лицом к игроку
	const float BackwardMaxSeconds = 1.6f; // дольше назад не пятится: разворачивается и идёт
	const float TurnDegreesPerSecond = 75.f;
	const float TurnAroundDegreesPerSecond = 170.f;  // разворот, когда идти надо в другую сторону
	const float BlendPerSecond = 2.f;      // доли шага и покоя меняются за полсекунды — без рывков
	const float SpeedSmoothing = 4.f;

	// Руки на опоре (IK двух костей): плечо, предплечье, кисть. Локоть уходит вниз, назад и в сторону от тела.
	const FName ArmBones[2][3] = {
		{ TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l") },
		{ TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r") },
	};
	const FVector ElbowPole(40, -25, -35);  // в осях модели (она смотрит вдоль Y): в сторону (знак — по плечу), назад, вниз
	// Фальшборт: ладони на планшире на столько в стороны от точки напротив узла; плечи — на столько выше ступней;
	// рука дотягивается на столько. Хват — пока узел в полосе у фальшборта: от GripInside над палубой до GripOutside за бортом.
	const float HandSpreadCm = 24.f;
	const float PalmAboveRailCm = 7.f;     // планширь 4 см и толщина ладони
	const float ShoulderAboveFeetCm = 148.f;
	const float NodeAboveFeetCm = 40.f;    // узел фигуры выше ступней (MeshOffset)
	const float ArmReachCm = 62.f;
	const float GripInside = 32.f;
	const float GripOutside = 60.f;
	const float GripPerSecond = 3.f;       // ладони ложатся и отпускают за треть секунды
	// Согнулся: перелезая через фальшборт (плечи выше планширя) и поднимаясь снизу — из воды, из лужи в кабине.
	const float HunchDegrees = 48.f;
	const float RiseHunchDepthCm = 140.f;  // ступни ниже палубы на столько — согнут полностью
	const float HunchPerSecond = 1.5f;
	// В кабине потолок низкий (220 см): он сутулится, нависая над столом поста, и, слушая, смотрит на игрока сверху вниз.
	// Голова поднимается против наклона спины на HeadKeepShare: согнувшись, он смотрит вперёд, а не в пол.
	const float CabinStoopDegrees = 22.f;
	const float HeadPitchDegrees = 12.f;
	const float HeadKeepShare = 0.7f;
	const float TouchPerSecond = 1.5f;

	// Голова: ищет звук по сторонам, при внимании поворачивается к игроку. Обычно медленно — он слеп и вслушивается;
	// время от времени — рывком, и замирает, склонив голову набок. Рывок короткий и на месте: тело не бросается вперёд.
	const float SearchDegrees = 40.f;
	const float HeadDegreesPerSecond = 35.f;
	const float SnapDegreesPerSecond = 340.f;
	const float HeadLimitDegrees = 75.f;
	const float MoveSecondsMin = 1.8f;      // между движениями головы
	const float MoveSecondsMax = 4.5f;
	const float SnapChance = 0.4f;          // доля движений-рывков
	const float ListenSecondsMin = 1.f;     // сколько замирает после движения
	const float ListenSecondsMax = 2.6f;
	const float ListenRollDegrees = 14.f;   // голова склонена набок, пока прислушивается
	const float RollDegreesPerSecond = 40.f;
	const float ListenIdleShare = 0.3f;     // замер: поза покоя почти останавливается
	const float StartleJump = 0.12f;        // Attention вырос за кадр больше этого — внезапный шум, голова рывком к игроку
	const float WeightDegrees = 4.f;        // перенос веса: верх тела клонится вбок на столько
	const float WeightSeconds = 6.5f;       // с ноги на ногу и обратно
	const float TwitchDegrees = 9.f;        // плечи вздрагивают на рывке
	const float TwitchSeconds = 0.35f;
	const float LeanDegrees = 26.f;        // наклон при полном Lean, по всей спине
	const float LeanPerSecond = 0.35f;

	// Толпа: у каждой фигуры своя поза покоя, фаза и темп.
	const float VariantRateSpread = 0.15f;

	// Поворот кости вокруг оси в осях модели: родитель уже повёрнут, поэтому ось переводится в оси кости.
	void TurnBone(FCompactPose& Pose, const FCompactPoseBoneIndex& Bone, const FQuat& Turn)
	{
		FQuat ParentRotation = FQuat::Identity;
		for (FCompactPoseBoneIndex Parent = Pose.GetParentBoneIndex(Bone); Parent.IsValid(); Parent = Pose.GetParentBoneIndex(Parent))
		{
			ParentRotation = Pose[Parent].GetRotation() * ParentRotation;
		}
		Pose[Bone].SetRotation((ParentRotation.Inverse() * Turn * ParentRotation * Pose[Bone].GetRotation()).GetNormalized());
	}

	FCompactPoseBoneIndex FindBone(const FCompactPose& Pose, const FName& Name)
	{
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		const int32 Index = Bones.GetPoseBoneIndexForBoneName(Name);
		return Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
	}

	float Wrap(float Time, const UAnimSequence* Sequence)
	{
		const float Length = Sequence ? Sequence->GetPlayLength() : 0.f;
		return Length > 0 ? FMath::Fmod(Time, Length) : 0.f;
	}

	// Смешивание идёт в потоке анимации движка: сюда копируется поза из игрового потока перед каждым обновлением.
	struct FMonsterAnimProxy : public FAnimInstanceProxy
	{
		explicit FMonsterAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

		virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override
		{
			FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
			const UMonsterAnim* Owner = CastChecked<UMonsterAnim>(InAnimInstance);
			Idle = Owner->Idle;
			Walk = Owner->Walk;
			WalkBack = Owner->WalkBack;
			Pose = Owner->Pose;
		}

		virtual void Update(float DeltaSeconds) override
		{
			if (!bStarted)
			{
				IdleTime = Pose.Phase * (Idle ? Idle->GetPlayLength() : 0.f);
				StepShare = Pose.Phase;
				bStarted = true;
			}
			IdleTime = Wrap(IdleTime + DeltaSeconds * Pose.IdleRate, Idle);
			// Шаг вперёд и шаг назад идут в одной фазе: переход между ними не сбивает ноги.
			const float StepLength = Walk ? Walk->GetPlayLength() : 0.f;
			StepShare = StepLength > 0 ? FMath::Frac(StepShare + DeltaSeconds * Pose.StepRate / StepLength) : 0.f;
		}

		virtual bool Evaluate(FPoseContext& Output) override
		{
			if (!Idle || !Walk || !WalkBack)
			{
				Output.ResetToRefPose();
				return true;
			}
			FAnimationPoseData Result(Output);
			Idle->GetAnimationPose(Result, FAnimExtractContext(double(IdleTime), false, {}, true));
			const float Still = FMath::Max(1.f - Pose.Forward - Pose.Backward, 0.f);
			AddStep(Output, Walk, Pose.Forward, Still);
			AddStep(Output, WalkBack, Pose.Backward, Still + Pose.Forward);

			FCompactPose& Bones = Output.Pose;
			// Ходьба на месте: фигуру переставляет код, корень модели остаётся в начале координат.
			const FCompactPoseBoneIndex Root = FindBone(Bones, RootBone);
			if (Root.IsValid())
			{
				Bones[Root].SetTranslation(Bones.GetRefPose(Root).GetTranslation());
			}
			// Наклон вперёд — вокруг оси, перпендикулярной взгляду модели (она смотрит вдоль Y); вбок — вокруг самого взгляда;
			// поворот головы и вздрагивание плеч — вокруг вертикали. Наклоны делятся между позвонками поровну.
			const float PerSpine = 1.f / UE_ARRAY_COUNT(SpineBones);
			const FQuat LeanTurn = FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Pose.SideLean * PerSpine))
				* FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-Pose.Lean * PerSpine));
			for (const FName& Name : SpineBones)
			{
				const FCompactPoseBoneIndex Spine = FindBone(Bones, Name);
				if (Spine.IsValid())
				{
					TurnBone(Bones, Spine, Name == SpineBones[UE_ARRAY_COUNT(SpineBones) - 1]
						? FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Pose.Twist)) * LeanTurn : LeanTurn);
				}
			}
			const FCompactPoseBoneIndex Neck = FindBone(Bones, NeckBone);
			const FCompactPoseBoneIndex Head = FindBone(Bones, HeadBone);
			if (Neck.IsValid())
			{
				TurnBone(Bones, Neck, FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Pose.HeadYaw * NeckShare)));
			}
			if (Head.IsValid())
			{
				// Голова держится ровнее спины (перенос веса её почти не клонит), склоняется набок, когда он прислушивается,
				// и опускается, когда смотрит на игрока сверху.
				TurnBone(Bones, Head, FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Pose.HeadRoll - Pose.SideLean * 0.7f))
					* FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Pose.HeadYaw * (1 - NeckShare)))
					* FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-Pose.HeadPitch)));
			}
			Reach(Bones);
			return true;
		}

		// Ладони на опоре: две кости руки поворачиваются так, чтобы кисть легла на точку; кисть идёт за предплечьем.
		void Reach(FCompactPose& Bones) const
		{
			if (Pose.Hands[0].Weight < 0.001f && Pose.Hands[1].Weight < 0.001f)
			{
				return;
			}
			FCSPose<FCompactPose> Space;
			Space.InitPose(Bones);
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const FMonsterHand& Hand = Pose.Hands[Side];
				const FCompactPoseBoneIndex Upper = FindBone(Bones, ArmBones[Side][0]);
				const FCompactPoseBoneIndex Lower = FindBone(Bones, ArmBones[Side][1]);
				const FCompactPoseBoneIndex End = FindBone(Bones, ArmBones[Side][2]);
				if (Hand.Weight < 0.001f || !Upper.IsValid() || !Lower.IsValid() || !End.IsValid())
				{
					continue;
				}
				const FTransform UpperFrom = Space.GetComponentSpaceTransform(Upper);
				const FTransform LowerFrom = Space.GetComponentSpaceTransform(Lower);
				const FTransform EndFrom = Space.GetComponentSpaceTransform(End);
				const FVector Shoulder = UpperFrom.GetLocation();
				const FVector Pole = LowerFrom.GetLocation() + FVector(FMath::Sign(Shoulder.X) * ElbowPole.X, ElbowPole.Y, ElbowPole.Z);
				FVector Elbow;
				FVector Wrist;
				AnimationCore::SolveTwoBoneIK(Shoulder, LowerFrom.GetLocation(), EndFrom.GetLocation(), Pole, Hand.Target, Elbow, Wrist, false, 1.0, 1.0);
				const FQuat UpperTurn = FQuat::FindBetweenNormals((LowerFrom.GetLocation() - Shoulder).GetSafeNormal(), (Elbow - Shoulder).GetSafeNormal());
				const FQuat LowerTurn = FQuat::FindBetweenNormals((EndFrom.GetLocation() - LowerFrom.GetLocation()).GetSafeNormal(), (Wrist - Elbow).GetSafeNormal());
				const auto Blend = [&Hand](const FTransform& From, const FTransform& To)
				{
					FTransform Result;
					Result.Blend(From, To, Hand.Weight);
					return Result;
				};
				const FBoneTransform Set[] = {
					FBoneTransform(Upper, Blend(UpperFrom, FTransform(UpperTurn * UpperFrom.GetRotation(), Shoulder))),
					FBoneTransform(Lower, Blend(LowerFrom, FTransform(LowerTurn * LowerFrom.GetRotation(), Elbow))),
					FBoneTransform(End, Blend(EndFrom, FTransform(LowerTurn * EndFrom.GetRotation(), Wrist))),
				};
				Space.SafeSetCSBoneTransforms(Set);
			}
			FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Space), Bones);
		}

		// Подмешать шаг с долей Share к тому, что уже в Output (его доля — Before).
		void AddStep(FPoseContext& Output, const UAnimSequence* Step, float Share, float Before) const
		{
			if (Share < 0.001f)
			{
				return;
			}
			FPoseContext Stepping(Output);
			FAnimationPoseData StepData(Stepping);
			Step->GetAnimationPose(StepData, FAnimExtractContext(double(StepShare * Step->GetPlayLength()), false, {}, true));
			FAnimationPoseData Result(Output);
			FAnimationRuntime::BlendTwoPosesTogetherInPlace(Result, StepData, Before / (Before + Share));
		}

		const UAnimSequence* Idle = nullptr;
		const UAnimSequence* Walk = nullptr;
		const UAnimSequence* WalkBack = nullptr;
		FMonsterPose Pose;
		bool bStarted = false;
		float IdleTime = 0;
		float StepShare = 0;
	};
}

FAnimInstanceProxy* UMonsterAnim::CreateAnimInstanceProxy()
{
	return new FMonsterAnimProxy(this);
}

void UMonsterAnim::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete InProxy;
}

UMonsterBody::UMonsterBody()
{
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;  // спрятанное тело не считается
}

bool UMonsterBody::Setup(int32 Variant, bool bShade)
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, MeshPath);
	UAnimSequence* Idle = LoadObject<UAnimSequence>(nullptr, IdlePaths[Variant % UE_ARRAY_COUNT(IdlePaths)]);
	UAnimSequence* Walk = LoadObject<UAnimSequence>(nullptr, WalkPath);
	UAnimSequence* WalkBack = LoadObject<UAnimSequence>(nullptr, WalkBackPath);
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, MaterialPath);
	if (!Mesh || !Idle || !Walk || !WalkBack || !Base)
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Monster model %s not found: the figure stays a stub"), MeshPath);
		return false;
	}
	SetSkeletalMeshAsset(Mesh);
	Material = UMaterialInstanceDynamic::Create(Base, this);
	const float Skin = GetOwner()->GetGameInstance()->GetSubsystem<UGameData>()->GetLook().MonsterSkinBrightness;
	Material->SetVectorParameterValue(TEXT("Color"), bShade ? ShadeColor : BodyColor * Skin);
	Material->SetScalarParameterValue(TEXT("Roughness"), bShade ? ShadeRoughness : BodyRoughness);
	Material->SetScalarParameterValue(TEXT("Specular"), bShade ? ShadeSpecular : BodySpecular);
	Material->SetVectorParameterValue(TEXT("Rim"), bShade ? ShadeRim : RimColor);
	FullAmbient = bShade ? 0.f : BodyAmbient;
	Material->SetScalarParameterValue(TEXT("Ambient"), FullAmbient);
	Material->SetScalarParameterValue(TEXT("Maps"), bShade ? 0.f : 1.f);  // без карт M_Monster однотонный (Tools/import_skins.py)
	SetMaterial(0, Material);
	// Канал освещения 2, как у стёкол окон: его освещает только лампа кабины. Свет у окна (ASeaView) стоит в полуметре
	// от его головы и на светлой коже выжигал бы её в белое.
	SetLightingChannels(false, false, true);

	// Глаза — фото человеческого глаза на двух карточках, прикреплённых к кости головы. Карточка смотрит вперёд
	// (модель — вдоль своей оси Y) и чуть наружу. Второй глаз зеркален (масштаб по X со знаком минус): уголок глаза — к носу.
	// Карточки отмечены в трафарете: материалы постобработки там отдают кадр как есть (маска глаз, Tools/import_skins.py).
	// У тени глаз нет.
	if (UMaterialInterface* EyeBase = bShade ? nullptr : LoadObject<UMaterialInterface>(nullptr, EyeMaterialPath))
	{
		EyeMaterial = UMaterialInstanceDynamic::Create(EyeBase, this);
		EyeMaterial->SetScalarParameterValue(TEXT("Glow"), EyeGlow);
		const FReferenceSkeleton& Skeleton = Mesh->GetRefSkeleton();
		const FTransform Head = FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, Skeleton.FindBoneIndex(HeadBone));
		const float Yaw = FMath::DegreesToRadians(EyeYawDegrees);
		for (const float Side : { -1.f, 1.f })
		{
			UStaticMeshComponent* Eye = AddBasicShape(GetOwner(), this, *(GetName() + (Side < 0 ? TEXT("EyeRight") : TEXT("EyeLeft"))),
				TEXT("Plane"), FVector::ZeroVector, FVector(EyeCardCm), FLinearColor::Black);
			if (!Eye)
			{
				continue;
			}
			const FVector Normal(Side * FMath::Sin(Yaw), FMath::Cos(Yaw), 0);
			const FTransform InModel(FRotationMatrix::MakeFromZX(Normal, FVector(Normal.Y, -Normal.X, 0)).ToQuat(),
				FVector(Side * EyePlace.X, EyePlace.Y, EyePlace.Z), FVector(-Side * EyeCardCm, EyeCardCm, 100) / 100);
			Eye->AttachToComponent(this, FAttachmentTransformRules::KeepRelativeTransform, HeadBone);
			Eye->SetRelativeTransform(InModel.GetRelativeTransform(Head));
			Eye->SetMaterial(0, EyeMaterial);
			Eye->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Eye->SetCastShadow(false);
			Eye->SetRenderCustomDepth(true);
			Eye->SetCustomDepthStencilValue(EyeStencil);
		}
	}
	else if (!bShade)
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Monster eyes skipped: material %s was not found"), EyeMaterialPath);
	}
	SetRelativeLocationAndRotation(MeshOffset, FRotator(0, MeshYaw, 0));
	SetRelativeScale3D(FVector(MeshScale));

	// С какой стороны модели левое плечо: какую ладонь класть на какую точку.
	const FReferenceSkeleton& Bones = Mesh->GetRefSkeleton();
	const int32 LeftArm = Bones.FindBoneIndex(ArmBones[0][0]);
	LeftSide = LeftArm == INDEX_NONE ? 1.f : FMath::Sign(float(FAnimationRuntime::GetComponentSpaceTransformRefPose(Bones, LeftArm).GetLocation().X));
	SetAnimInstanceClass(UMonsterAnim::StaticClass());
	Anim = Cast<UMonsterAnim>(GetAnimInstance());
	if (Anim)
	{
		Anim->Idle = Idle;
		Anim->Walk = Walk;
		Anim->WalkBack = WalkBack;
		// Золотое сечение разносит фазы соседних номеров: фигуры толпы не шевелятся в такт.
		Anim->Pose.Phase = FMath::Frac(Variant * 0.618f);
		Anim->Pose.IdleRate = 1 + VariantRateSpread * (FMath::Frac(Variant * 0.37f) * 2 - 1);
		IdleRate = Anim->Pose.IdleRate;
	}
	Random.Initialize(7919 * Variant + 13);  // у каждого в толпе свои движения, но от запуска к запуску те же
	SwayTime = Variant * 2.3f;
	return Anim != nullptr;
}

void UMonsterBody::Follow(float DeltaSeconds, float Attention, float InLean, float Fade)
{
	if (!Anim || DeltaSeconds <= 0)
	{
		return;
	}
	const USceneComponent* Figure = GetAttachParent();
	const FVector Place = Figure->GetComponentLocation();
	if (!bTracking)
	{
		// Показан впервые или после того, как прятался: стоит лицом к игроку, без шага.
		bTracking = true;
		LastPlace = Place;
		Speed = Facing = Forward = Backward = HeadYaw = Lean = HeadAim = HeadRoll = RollTarget = Twitch = ListenLeft = Hunch = Grip = BackwardSeconds = 0;
		HeadSpeed = HeadDegreesPerSecond;
		NextMoveIn = Random.FRandRange(0.5f, MoveSecondsMin);
		LastAttention = Attention;
	}

	// Куда и как быстро фигуру переставили — по земле; подъём из воды и из-под пола — не шаг.
	FVector Moved = Place - LastPlace;
	Moved.Z = 0;
	LastPlace = Place;
	Speed = FMath::FInterpTo(Speed, Moved.Size() / DeltaSeconds, DeltaSeconds, SpeedSmoothing);
	const float Walking = FMath::Clamp(Speed / WalkFullSpeed, 0.f, 1.f);

	// Направление движения в осях фигуры: ноль — к игроку. Короткий отход от игрока — шагом назад, лицом к нему;
	// дольше BackwardMaxSeconds — разворачивается и идёт. Доли шага вперёд и назад — по тому, куда тело движется
	// относительно себя: при развороте ноги переходят с шага назад на шаг вперёд, а не скользят.
	const FVector Local = Figure->GetComponentTransform().InverseTransformVectorNoScale(Moved);
	const float MoveYaw = FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X));
	const bool bMoving = Walking > 0.05f;
	const bool bAway = bMoving && FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, MoveYaw)) > BackwardAngle;
	BackwardSeconds = bAway ? BackwardSeconds + DeltaSeconds : 0.f;
	const bool bBackward = bAway && BackwardSeconds < BackwardMaxSeconds;
	const float TargetFacing = bMoving ? (bBackward ? Facing : MoveYaw) : StandYaw;
	const float ToTurn = FMath::FindDeltaAngleDegrees(Facing, TargetFacing);
	const float TurnRate = FMath::Abs(ToTurn) > 90.f ? TurnAroundDegreesPerSecond : TurnDegreesPerSecond;
	Facing = FRotator::NormalizeAxis(Facing + FMath::Clamp(ToTurn, -TurnRate * DeltaSeconds, TurnRate * DeltaSeconds));
	const float Along = FMath::Cos(FMath::DegreesToRadians(FMath::FindDeltaAngleDegrees(Facing, MoveYaw)));
	Forward = FMath::FInterpConstantTo(Forward, Walking * FMath::Max(Along, 0.f), DeltaSeconds, BlendPerSecond);
	Backward = FMath::FInterpConstantTo(Backward, Walking * FMath::Max(-Along, 0.f), DeltaSeconds, BlendPerSecond);

	// Голова: ищет по сторонам, а с вниманием поворачивается к игроку (он в направлении ноль, тело — в Facing).
	// Стоя, он то медленно поворачивает голову, то дёргает ею и замирает, прислушиваясь; на ходу смотрит вперёд.
	const float Still = FMath::Max(1 - Forward - Backward, 0.f);
	Attention = FMath::Clamp(Attention, 0.f, 1.f);
	ListenLeft = FMath::Max(ListenLeft - DeltaSeconds, 0.f);
	NextMoveIn -= DeltaSeconds * Still;
	if (Attention - LastAttention > StartleJump)
	{
		// Внезапный шум: голова рывком к игроку, плечи вздрагивают, он замирает.
		HeadSpeed = SnapDegreesPerSecond;
		Twitch = 1;
		TwitchSign = Random.FRand() < 0.5f ? -1.f : 1.f;
		ListenLeft = ListenSecondsMax;
		RollTarget = ListenRollDegrees * Random.FRandRange(-0.5f, 0.5f);
		NextMoveIn = ListenLeft + MoveSecondsMin;
	}
	else if (NextMoveIn <= 0)
	{
		const bool bSnap = Random.FRand() < SnapChance;
		HeadAim = Random.FRandRange(-SearchDegrees, SearchDegrees);
		HeadSpeed = bSnap ? SnapDegreesPerSecond : HeadDegreesPerSecond;
		Twitch = bSnap ? 1.f : Twitch;
		TwitchSign = HeadAim < HeadYaw ? -1.f : 1.f;
		ListenLeft = Random.FRandRange(ListenSecondsMin, ListenSecondsMax);
		RollTarget = (HeadAim < 0 ? -1.f : 1.f) * ListenRollDegrees * Random.FRandRange(0.5f, 1.f);
		NextMoveIn = ListenLeft + Random.FRandRange(MoveSecondsMin, MoveSecondsMax);
	}
	LastAttention = Attention;
	const float ToPlayer = FMath::Clamp(FMath::FindDeltaAngleDegrees(Facing, LookYaw), -HeadLimitDegrees, HeadLimitDegrees);
	const float HeadTarget = FMath::Lerp(HeadAim, ToPlayer, Attention) * Still;
	HeadYaw = FMath::FInterpConstantTo(HeadYaw, HeadTarget, DeltaSeconds, HeadSpeed);
	HeadSpeed = FMath::IsNearlyEqual(HeadYaw, HeadTarget, 1.f) ? HeadDegreesPerSecond : HeadSpeed;  // рывок кончился — снова медленно
	const bool bListening = ListenLeft > 0 && Still > 0.5f;
	HeadRoll = FMath::FInterpConstantTo(HeadRoll, bListening ? RollTarget : 0.f, DeltaSeconds, RollDegreesPerSecond);
	Twitch = FMath::Max(Twitch - DeltaSeconds / TwitchSeconds, 0.f);
	Lean = FMath::FInterpConstantTo(Lean, FMath::Clamp(InLean, 0.f, 1.f), DeltaSeconds, LeanPerSecond);
	// Перенос веса с ноги на ногу; замерев, он почти не шевелится.
	SwayTime += DeltaSeconds * (bListening ? ListenIdleShare : 1.f);

	// Опора — по плану судна (Bridge/ShipHull). У фальшборта (висит на борту или переступает через него) ладони ложатся
	// на планширь, а когда плечи выше планширя — корпус наклоняется над ним. Ступни ниже палубы — поднимается из воды
	// или из лужи согнувшись. В кабине — сутулится под низким потолком.
	const float Feet = Place.Z - NodeAboveFeetCm;
	const bool bCabin = ShipHull::Find(Place) == ShipHull::EArea::Cabin;
	float HunchTarget = FMath::SmoothStep(0.f, RiseHunchDepthCm, ShipHull::DeckZ - Feet);
	float GripTarget = 0;
	FVector Rail;
	FVector Outward;
	if (!bCabin && ShipHull::NearestRail(Place, Rail, Outward))
	{
		const float Side = FVector::DotProduct(FVector(Place.X - Rail.X, Place.Y - Rail.Y, 0.f), Outward);  // плюс — за бортом
		const float Shoulders = Feet + ShoulderAboveFeetCm;
		const float Band = FMath::SmoothStep(-GripInside, -GripInside + 12.f, Side) * (1.f - FMath::SmoothStep(GripOutside, GripOutside + 15.f, Side));
		const float Reach = (1.f - FMath::SmoothStep(ArmReachCm - 12.f, ArmReachCm + 8.f, float(Rail.Z) - Shoulders))
			* (1.f - FMath::SmoothStep(50.f, 70.f, Shoulders - float(Rail.Z)));
		GripTarget = Band * Reach;
		if (GripTarget > 0)
		{
			RailPoint = Rail;  // отпуская планширь, ладони остаются там, где лежали
			RailOutward = Outward;
		}
		HunchTarget = FMath::Max(HunchTarget, GripTarget * FMath::SmoothStep(float(Rail.Z) - 30.f, float(Rail.Z) + 15.f, Shoulders));
	}
	Grip = FMath::FInterpConstantTo(Grip, GripTarget, DeltaSeconds, GripPerSecond);
	Hunch = FMath::FInterpConstantTo(Hunch, HunchTarget, DeltaSeconds, HunchPerSecond);

	SetRelativeRotation(FRotator(0, MeshYaw + Facing, 0));
	FMonsterPose& Pose = Anim->Pose;
	Pose.Forward = Forward;
	Pose.Backward = Backward;
	Pose.StepRate = FMath::Clamp(Speed / WalkSpeed, StepRateMin, StepRateMax);
	Pose.HeadYaw = HeadYaw;
	Pose.HeadRoll = HeadRoll;
	Pose.Lean = Lean * LeanDegrees + Hunch * HunchDegrees + (bCabin ? CabinStoopDegrees : 0.f);
	Pose.HeadPitch = Attention * HeadPitchDegrees * Still - Pose.Lean * HeadKeepShare;

	// Ладони: на планширь по обе стороны от точки напротив узла (левая — та, что с левой стороны модели);
	// правая — на стекло, если фигура этого просит (Touch).
	const FTransform& Mesh = GetComponentTransform();
	FVector Points[2] = { FVector::ZeroVector, FVector::ZeroVector };
	if (Grip > 0)
	{
		const FVector Across(-RailOutward.Y, RailOutward.X, 0.f);
		const FVector A = Mesh.InverseTransformPosition(RailPoint + Across * HandSpreadCm + FVector(0, 0, PalmAboveRailCm));
		const FVector B = Mesh.InverseTransformPosition(RailPoint - Across * HandSpreadCm + FVector(0, 0, PalmAboveRailCm));
		const bool bALeft = A.X * LeftSide > B.X * LeftSide;
		Points[0] = bALeft ? A : B;
		Points[1] = bALeft ? B : A;
	}
	Pose.Hands[0] = { Points[0], Grip };
	Pose.Hands[1] = TouchWeight > Grip ? FMonsterHand{ Mesh.InverseTransformPosition(TouchPoint), TouchWeight } : FMonsterHand{ Points[1], Grip };
	TouchWeight = 0;  // фигура просит ладонь на стекле каждый кадр
	Pose.SideLean = WeightDegrees * Still * FMath::Sin(2.f * PI * SwayTime / WeightSeconds);
	Pose.Twist = TwitchSign * TwitchDegrees * 4.f * Twitch * (1.f - Twitch);  // от нуля к полному и обратно за TwitchSeconds
	Pose.IdleRate = IdleRate * (bListening ? ListenIdleShare : 1.f);

	if (Fade != LastFade)
	{
		LastFade = Fade;
		Material->SetScalarParameterValue(TEXT("Fade"), Fade);
		if (EyeMaterial)
		{
			EyeMaterial->SetScalarParameterValue(TEXT("Fade"), Fade);
		}
	}
}

void UMonsterBody::Anchor()
{
	LastPlace = GetAttachParent()->GetComponentLocation();
}

void UMonsterBody::SetAim(float InStandYaw, float InLookYaw)
{
	StandYaw = InStandYaw;
	LookYaw = InLookYaw;
}

void UMonsterBody::Touch(const FVector& Point, float Weight)
{
	TouchPoint = Point;
	TouchWeight = FMath::Clamp(Weight, 0.f, 1.f);
}

void UMonsterBody::SetGlow(float Share)
{
	if (Material && Share != Glow)
	{
		Glow = Share;
		Material->SetScalarParameterValue(TEXT("Ambient"), FullAmbient * Share);
	}
}
