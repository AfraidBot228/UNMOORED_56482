#include "Bridge/CrawlerBody.h"

#include "Animation/AnimInstanceProxy.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "Bridge/ShipHull.h"
#include "Camera/PlayerCameraManager.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TwoBoneIK.h"
#include "Unmoored.h"

namespace
{
	using namespace CrawlerGait;

	// Модель, скелет и кожу кладёт Tools/import_crawler.py.
	const TCHAR* MeshPath = TEXT("/Game/Crawler/SK_Crawler.SK_Crawler");
	const TCHAR* MaterialPath = TEXT("/Game/Crawler/MI_Crawler_Body.MI_Crawler_Body");

	const FName PelvisBone = TEXT("pelvis");
	const FName SpineBones[] = { TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03") };
	const FName NeckBone = TEXT("neck");
	const FName HeadBone = TEXT("head");
	const FName JawBone = TEXT("jaw");
	// Лапа: верхняя кость, нижняя, кисть или стопа и её средний палец (по нему видно, куда смотрит кисть и куда гнётся палец).
	struct FLimbBones
	{
		const TCHAR* Upper;
		const TCHAR* Lower;
		const TCHAR* End;
		const TCHAR* Digit;
		const TCHAR* DigitNext;
		const TCHAR* Shoulder;  // сторона: левое плечо или бедро — по нему видно, где у модели право
	};
	const FLimbBones LimbBones[LimbCount] = {
		{ TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("finger2_1_l"), TEXT("finger2_2_l"), TEXT("upperarm_l") },
		{ TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("finger2_1_r"), TEXT("finger2_2_r"), TEXT("upperarm_r") },
		{ TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("toe2_l"), TEXT("toe2_l"), TEXT("thigh_l") },
		{ TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("toe2_r"), TEXT("toe2_r"), TEXT("thigh_r") },
	};

	// Вид: кожа модели (оттенок карты — как у монстра, яркость — CrawlerSkinBrightness в look.json), своё слабое свечение
	// (ночью за окном его не освещает ничто), холодный ободок по контуру.
	const float SkinRoughness = 1.f;
	const float SkinSpecular = 0.25f;
	const float SkinAmbient = 3.4f;
	const FLinearColor RimColor(0.025f, 0.03f, 0.04f);

	// Узел фигуры — на 40 см выше ступней (как у монстра Whisper, Bridge/MonsterBody): под ним — земля.
	const float NodeAboveFeetCm = 40.f;
	// Две стойки. Идёт — на четырёх лапах, низко: таз так высоко, корпус наклонён вперёд на столько от покоя скелета
	// (в покое он привстал, как перед броском). Остановился — встаёт на дыбы: на задних лапах, корпус почти прямо,
	// передние — на опоре впереди (пол, пульт, фальшборт) или висят перед ним. Встаёт и опускается не быстрее RearPerSecond.
	const float CrawlHeightCm = 48.f;
	const float StandHeightCm = 86.f;
	const float CrawlPitchDegrees = 26.f;
	const float StandPitchDegrees = -18.f;
	const float RearPerSecond = 0.9f;
	const float WalkingSpeed = 25.f;        // см/с: быстрее — идёт на четырёх лапах
	// Голова у него впереди таза (в покое скелета — на 58 см): таз — позади узла фигуры, а голова там, где была бы голова
	// человекоподобного монстра (пути и сцены ставили её). Таз не ближе WallGapCm к стенам рубки и к фальшборту.
	const float HeadLeadCm = 58.f;
	const float WallGapCm = 35.f;
	const float BodyLengthCm = 80.f;        // от лап до лап: по разнице их высот корпус наклоняется (лезет через борт)
	const float ClimbPitchLimit = 60.f;
	// Где лапам стоять (от точки под тазом): руки — вперёд и в стороны на долю своей длины (на дыбах — ближе),
	// ноги — по бокам таза.
	const float HandForwardShare = 0.5f;
	const float HandStandShare = 0.36f;
	const float HandSideShare = 0.32f;
	const float FootForwardCm = -8.f;
	const float FootSideCm = 42.f;
	// Кисть и стопа на опоре: пальцы вперёд и вниз на столько градусов от земли, чуть наружу.
	const float HandPitchDegrees = 48.f;
	const float FootPitchDegrees = 62.f;
	const float PawOutwardDegrees = 18.f;
	const float PawLiftCm = 3.f;            // костяшки и подушечки — чуть над палубой
	const float ClawReachCm = 38.f;         // тянется к лицу — кончики когтей (пальцы и когти за костяшками) у точки, а не кисть
	// Локти — вверх, наружу и назад (паучьи), колени — вперёд и наружу.
	const FVector ElbowPole(-0.3f, 0.85f, 0.75f);   // вперёд, наружу, вверх — доли длины лапы
	const FVector KneePole(0.9f, 0.45f, 0.1f);
	// Поворачивается к ходу или к игроку не быстрее этого; ход — с этой скорости.
	const float TurnDegreesPerSecond = 120.f;
	const float TurnFromSpeed = 18.f;
	const float VelocitySmoothing = 8.f;
	// Лужа в полу кабины, из которой он вылезает: лапы цепляются за её край.
	const float HoleCm = 50.f;
	// Голова: тянется к игроку (доля поворота — от покоя до полного внимания), шея берёт долю поворота, предел — столько градусов.
	const float LookRestShare = 0.35f;
	const float NeckShare = 0.4f;
	const float LookLimitDegrees = 70.f;
	// Пасть: дышит и раскрывается на внимание; вздрогнул — раскрылась больше.
	const float JawOpenDegrees = 22.f;
	const float BreathSeconds = 3.4f;
	const float StartleJump = 0.12f;
	const float StartleSeconds = 0.6f;
	const float StartleDropCm = 9.f;
	// Голова склоняется набок и дёргается: то туда, то сюда, через случайное время.
	const float RollDegrees = 18.f;
	const float RollDegreesPerSecond = 120.f;
	const float RollGapMin = 0.8f;
	const float RollGapMax = 2.6f;
	// «Пропадают кадры»: весь застывает на HoldMin…HoldMax и рывком догоняет; не чаще, чем через HoldGapMin…HoldGapMax.
	const float HoldMin = 0.06f;
	const float HoldMax = 0.16f;
	const float HoldGapMin = 1.4f;
	const float HoldGapMax = 3.8f;
	const FCrawlerGaitSettings GaitSettings;

	FCompactPoseBoneIndex FindBone(const FCompactPose& Pose, const FName& Name)
	{
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		const int32 Index = Bones.GetPoseBoneIndexForBoneName(Name);
		return Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
	}

	// Поворот, который переводит пару «направление и нормаль» from в пару to (обе — в осях модели).
	FQuat Align(const FVector& FromDir, const FVector& FromNormal, const FVector& ToDir, const FVector& ToNormal)
	{
		const FQuat From = FRotationMatrix::MakeFromXZ(FromDir, FromNormal).ToQuat();
		const FQuat To = FRotationMatrix::MakeFromXZ(ToDir, ToNormal).ToQuat();
		return To * From.Inverse();
	}

	// Что анимации нужно знать о покое скелета (в осях модели): куда смотрят кисти и стопы и сколько до опоры от их начала.
	struct FCrawlerRest
	{
		FQuat EndRotation[LimbCount];
		FVector EndDir[LimbCount];
		FVector EndNormal[LimbCount];
		float EndLength[LimbCount] = {};
		FVector Right = FVector::YAxisVector;
		FVector Forward = FVector::XAxisVector;
		FVector Face = FVector::XAxisVector;  // куда смотрит лицо — в осях кости головы
		float PitchSign = 1;
		bool bValid = false;
	};

	struct FCrawlerAnimProxy : public FAnimInstanceProxy
	{
		explicit FCrawlerAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

		FCrawlerPose Pose;
		FCrawlerRest Rest;

		virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override
		{
			FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);
			Pose = CastChecked<UCrawlerAnim>(InAnimInstance)->Pose;
			if (!Rest.bValid)
			{
				Prepare();
			}
		}

		// Покой скелета — из позы привязки модели.
		void Prepare()
		{
			const USkeletalMesh* Mesh = GetSkelMeshComponent() ? GetSkelMeshComponent()->GetSkeletalMeshAsset() : nullptr;
			if (!Mesh)
			{
				return;
			}
			const FReferenceSkeleton& Bones = Mesh->GetRefSkeleton();
			const auto At = [&Bones](const TCHAR* Name)
			{
				const int32 Index = Bones.FindBoneIndex(Name);
				return Index == INDEX_NONE ? FTransform::Identity : FAnimationRuntime::GetComponentSpaceTransformRefPose(Bones, Index);
			};
			const FVector Pelvis = At(*PelvisBone.ToString()).GetLocation();
			const FVector Head = At(*HeadBone.ToString()).GetLocation();
			Rest.Forward = FVector(Head.X - Pelvis.X, Head.Y - Pelvis.Y, 0).GetSafeNormal();
			const FVector Left = At(LimbBones[LeftHand].Shoulder).GetLocation();
			const FVector RightShoulder = At(LimbBones[RightHand].Shoulder).GetLocation();
			FVector Right = RightShoulder - Left;
			Right = (Right - Rest.Forward * FVector::DotProduct(Right, Rest.Forward)).GetSafeNormal2D();
			Rest.Right = Right;
			Rest.Face = At(*HeadBone.ToString()).InverseTransformVectorNoScale(Rest.Forward);
			// Знак наклона: поворот на плюс вокруг правой оси должен опускать грудь вперёд.
			const FVector Chest = At(TEXT("spine_03")).GetLocation() - Pelvis;
			Rest.PitchSign = FQuat(Rest.Right, FMath::DegreesToRadians(10.f)).RotateVector(Chest).Z < Chest.Z ? 1.f : -1.f;
			for (int32 Limb = 0; Limb < LimbCount; ++Limb)
			{
				const FLimbBones& Names = LimbBones[Limb];
				const FTransform End = At(Names.End);
				const FVector Digit = At(Names.Digit).GetLocation();
				const FVector Next = At(Names.DigitNext).GetLocation();
				Rest.EndRotation[Limb] = End.GetRotation();
				Rest.EndDir[Limb] = (Digit - End.GetLocation()).GetSafeNormal();
				Rest.EndLength[Limb] = float(FVector::Dist(Digit, End.GetLocation()));
				// Куда гнётся палец — там ладонь; у стопы пальцы задраны вперёд, подошва — с другой стороны.
				const FVector Bend = (Next - Digit) - Rest.EndDir[Limb] * FVector::DotProduct(Next - Digit, Rest.EndDir[Limb]);
				const bool bHand = Limb < LeftFoot;
				FVector Normal = Bend.Size() > 0.3f ? Bend.GetSafeNormal() * (bHand ? 1.f : -1.f) : FVector(0, 0, -1);
				Normal = (Normal - Rest.EndDir[Limb] * FVector::DotProduct(Normal, Rest.EndDir[Limb])).GetSafeNormal();
				Rest.EndNormal[Limb] = Normal.IsNearlyZero() ? FVector::CrossProduct(Rest.EndDir[Limb], Rest.Right).GetSafeNormal() : Normal;
			}
			Rest.bValid = true;
		}

		virtual bool Evaluate(FPoseContext& Output) override
		{
			Output.ResetToRefPose();
			if (!Pose.bValid || !Rest.bValid)
			{
				return true;
			}
			FCompactPose& Bones = Output.Pose;
			FCSPose<FCompactPose> Space;
			Space.InitPose(Bones);
			const auto Set = [&Space](const FCompactPoseBoneIndex& Index, const FTransform& Transform)
			{
				TArray<FBoneTransform> One;
				One.Add(FBoneTransform(Index, Transform));
				Space.SafeSetCSBoneTransforms(One);
			};

			// Таз и корпус: наклон, крен, на дыбы — вокруг таза.
			const FCompactPoseBoneIndex Pelvis = FindBone(Bones, PelvisBone);
			if (Pelvis.IsValid())
			{
				FTransform T = Space.GetComponentSpaceTransform(Pelvis);
				T.SetRotation(Pose.Torso * T.GetRotation());
				T.SetTranslation(Pose.Pelvis);
				Set(Pelvis, T);
			}
			// Спина горбится: каждый позвонок вокруг себя.
			const FQuat Bend(Rest.Right, FMath::DegreesToRadians(Pose.Bend * Rest.PitchSign));
			for (const FName& Name : SpineBones)
			{
				const FCompactPoseBoneIndex Spine = FindBone(Bones, Name);
				if (Spine.IsValid())
				{
					FTransform T = Space.GetComponentSpaceTransform(Spine);
					T.SetRotation(Bend * T.GetRotation());
					Set(Spine, T);
				}
			}
			// Голова — к игроку: шея берёт долю, голова — остальное; поворот не больше предела; голова склоняется набок.
			const FCompactPoseBoneIndex Neck = FindBone(Bones, NeckBone);
			const FCompactPoseBoneIndex Head = FindBone(Bones, HeadBone);
			if (Neck.IsValid() && Head.IsValid())
			{
				for (const bool bNeck : { true, false })
				{
					const FCompactPoseBoneIndex Bone = bNeck ? Neck : Head;
					const FTransform HeadNow = Space.GetComponentSpaceTransform(Head);
					const FVector Face = HeadNow.TransformVectorNoScale(Rest.Face).GetSafeNormal();
					const FVector Want = (Pose.Look - HeadNow.GetLocation()).GetSafeNormal();
					FQuat Turn = FQuat::FindBetweenNormals(Face, Want);
					const float Angle = FMath::Min(Turn.GetAngle(), FMath::DegreesToRadians(LookLimitDegrees));
					Turn = FQuat(Turn.GetRotationAxis(), Angle * Pose.LookWeight * (bNeck ? NeckShare : 1.f));
					FTransform T = Space.GetComponentSpaceTransform(Bone);
					T.SetRotation(Turn * T.GetRotation());
					if (!bNeck)
					{
						T.SetRotation(FQuat(Face, FMath::DegreesToRadians(Pose.HeadRoll)) * T.GetRotation());
					}
					Set(Bone, T);
				}
			}
			const FCompactPoseBoneIndex Jaw = FindBone(Bones, JawBone);
			if (Jaw.IsValid())
			{
				FTransform T = Space.GetComponentSpaceTransform(Jaw);
				const FVector Side = Space.GetComponentSpaceTransform(Head.IsValid() ? Head : Jaw).TransformVectorNoScale(
					Space.GetComponentSpaceTransform(Head.IsValid() ? Head : Jaw).InverseTransformVectorNoScale(Rest.Right));
				T.SetRotation(FQuat(Side, FMath::DegreesToRadians(-Pose.Jaw * Rest.PitchSign)) * T.GetRotation());
				Set(Jaw, T);
			}

			// Лапы: кисть или стопа — на опоре, со своим наклоном к земле; локоть или колено — по IK двух костей.
			const FVector Up = Pose.Up;
			for (int32 Limb = 0; Limb < LimbCount; ++Limb)
			{
				const FLimbBones& Names = LimbBones[Limb];
				const FCompactPoseBoneIndex Upper = FindBone(Bones, Names.Upper);
				const FCompactPoseBoneIndex Lower = FindBone(Bones, Names.Lower);
				const FCompactPoseBoneIndex End = FindBone(Bones, Names.End);
				if (!Upper.IsValid() || !Lower.IsValid() || !End.IsValid())
				{
					continue;
				}
				const bool bHand = Limb < LeftFoot;
				const float Side = (Limb == LeftHand || Limb == LeftFoot) ? -1.f : 1.f;
				const FVector Out = Pose.Forward.RotateAngleAxis(Side * PawOutwardDegrees, Up);
				const float Pitch = FMath::DegreesToRadians(bHand ? HandPitchDegrees : FootPitchDegrees);
				FVector Dir = (Out * FMath::Cos(Pitch) - Up * FMath::Sin(Pitch)).GetSafeNormal();
				FVector Paw = Pose.Paws[Limb];
				FQuat EndRotation = Align(Rest.EndDir[Limb], Rest.EndNormal[Limb], Dir, -Up) * Rest.EndRotation[Limb];
				if (Limb == RightHand && Pose.Reach > 0.001f)
				{
					// Тянется к точке: кисть — к ней, пальцы — вперёд, к ней же.
					const FVector Shoulder = Space.GetComponentSpaceTransform(Upper).GetLocation();
					Paw = FMath::Lerp(Paw, Pose.ReachPoint, double(Pose.Reach));
					const FVector ToTarget = (Pose.ReachPoint - Shoulder).GetSafeNormal();
					Dir = FMath::Lerp(Dir, ToTarget, double(Pose.Reach)).GetSafeNormal();
					EndRotation = Align(Rest.EndDir[Limb], Rest.EndNormal[Limb], Dir, -Up) * Rest.EndRotation[Limb];
				}
				const FTransform UpperFrom = Space.GetComponentSpaceTransform(Upper);
				const FTransform LowerFrom = Space.GetComponentSpaceTransform(Lower);
				const FTransform EndFrom = Space.GetComponentSpaceTransform(End);
				const FVector Root = UpperFrom.GetLocation();
				const float Tip = (Limb == RightHand ? Pose.Reach * ClawReachCm : 0.f);
				const FVector Effector = Paw - Dir * (Rest.EndLength[Limb] + Tip);
				const FVector Bias = bHand ? ElbowPole : KneePole;
				const FVector Right = FVector::CrossProduct(Up, Pose.Forward).GetSafeNormal() * Side;
				const float Length = float(FVector::Dist(Root, LowerFrom.GetLocation()) + FVector::Dist(LowerFrom.GetLocation(), EndFrom.GetLocation()));
				const FVector Pole = Root + (Pose.Forward * Bias.X + Right * Bias.Y + Up * Bias.Z) * Length;
				FVector Joint;
				FVector Wrist;
				AnimationCore::SolveTwoBoneIK(Root, LowerFrom.GetLocation(), EndFrom.GetLocation(), Pole, Effector, Joint, Wrist, false, 1.0, 1.0);
				const FQuat UpperTurn = FQuat::FindBetweenNormals((LowerFrom.GetLocation() - Root).GetSafeNormal(), (Joint - Root).GetSafeNormal());
				const FQuat LowerTurn = FQuat::FindBetweenNormals((EndFrom.GetLocation() - LowerFrom.GetLocation()).GetSafeNormal(), (Wrist - Joint).GetSafeNormal());
				TArray<FBoneTransform> Chain;
				// Масштаб — костей (у модели он с корня скелета): иначе их вершины разлетаются.
				Chain.Add(FBoneTransform(Upper, FTransform(UpperTurn * UpperFrom.GetRotation(), Root, UpperFrom.GetScale3D())));
				Chain.Add(FBoneTransform(Lower, FTransform(LowerTurn * LowerFrom.GetRotation(), Joint, LowerFrom.GetScale3D())));
				Chain.Add(FBoneTransform(End, FTransform(EndRotation, Wrist, EndFrom.GetScale3D())));
				Space.SafeSetCSBoneTransforms(Chain);
			}
			FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Space), Bones);
			return true;
		}
	};
}

FAnimInstanceProxy* UCrawlerAnim::CreateAnimInstanceProxy()
{
	return new FCrawlerAnimProxy(this);
}

void UCrawlerAnim::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
	delete InProxy;
}

bool UCrawlerBody::Setup(int32 Variant, bool bShade)
{
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, MeshPath);
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, MaterialPath);
	if (!Mesh || !Base)
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Crawler model %s not found: the final stage stays Whisper"), MeshPath);
		return false;
	}
	SetSkeletalMeshAsset(Mesh);
	Skin = UMaterialInstanceDynamic::Create(Base, this);
	const float Brightness = GetOwner()->GetGameInstance()->GetSubsystem<UGameData>()->GetLook().CrawlerSkinBrightness;
	Skin->SetVectorParameterValue(TEXT("Color"), FLinearColor(Brightness, Brightness, Brightness));
	Skin->SetScalarParameterValue(TEXT("Roughness"), SkinRoughness);
	Skin->SetScalarParameterValue(TEXT("Specular"), SkinSpecular);
	Skin->SetVectorParameterValue(TEXT("Rim"), RimColor);
	FullGlow = SkinAmbient;
	Skin->SetScalarParameterValue(TEXT("Ambient"), FullGlow * Glow);
	Skin->SetScalarParameterValue(TEXT("Maps"), 1.f);
	SetMaterial(0, Skin);
	SetLightingChannels(false, false, true);  // как монстр: его освещает лампа кабины, а не свет у окна

	// Покой скелета: куда смотрит тело, где у него право, где земля, плечи и бёдра, длины лап.
	const FReferenceSkeleton& Skeleton = Mesh->GetRefSkeleton();
	const auto At = [&Skeleton](const TCHAR* Name)
	{
		const int32 Index = Skeleton.FindBoneIndex(Name);
		return Index == INDEX_NONE ? FVector::ZeroVector : FAnimationRuntime::GetComponentSpaceTransformRefPose(Skeleton, Index).GetLocation();
	};
	RestPelvis = At(*PelvisBone.ToString());
	const FVector Head = At(*HeadBone.ToString());
	RestForward = FVector(Head.X - RestPelvis.X, Head.Y - RestPelvis.Y, 0).GetSafeNormal();
	FVector Right = At(LimbBones[RightHand].Shoulder) - At(LimbBones[LeftHand].Shoulder);
	RestRight = (Right - RestForward * FVector::DotProduct(Right, RestForward)).GetSafeNormal2D();
	RestGround = TNumericLimits<float>::Max();
	for (int32 Limb = 0; Limb < LimbCount; ++Limb)
	{
		const FLimbBones& Names = LimbBones[Limb];
		RestRoots[Limb] = At(Names.Upper);
		Reach[Limb] = float(FVector::Dist(At(Names.Upper), At(Names.Lower)) + FVector::Dist(At(Names.Lower), At(Names.End)));
		RestGround = FMath::Min(RestGround, float(At(Names.Digit).Z));
	}
	// Модель смотрит вдоль RestForward, фигура — вдоль своей оси X (на игрока).
	MeshYaw = -FMath::RadiansToDegrees(FMath::Atan2(RestForward.Y, RestForward.X));
	UE_LOG(LogUnmoored, Verbose, TEXT("Crawler: forward %s right %s ground %.1f reach %.0f %.0f %.0f %.0f"), *RestForward.ToString(), *RestRight.ToString(),
		RestGround, Reach[0], Reach[1], Reach[2], Reach[3]);

	SetAnimInstanceClass(UCrawlerAnim::StaticClass());
	Crawl = Cast<UCrawlerAnim>(GetAnimInstance());
	Random.Initialize(4099 * Variant + 29);  // у каждого в толпе свои повадки, но от запуска к запуску те же
	RollBias = Random.FRandRange(-0.7f, 0.7f) * RollDegrees;
	PitchBias = Random.FRandRange(-6.f, 6.f);
	return Crawl != nullptr;
}

void UCrawlerBody::Follow(float DeltaSeconds, float Attention, float InLean, float Fade)
{
	if (!Crawl || DeltaSeconds <= 0)
	{
		return;
	}
	const USceneComponent* Figure = GetAttachParent();
	const FVector Place = Figure->GetComponentLocation();
	if (!bTracking)
	{
		// Показан впервые или после того, как прятался: стоит, лапы на опоре, без шагов.
		bTracking = true;
		LastPlace = Place;
		Velocity = FVector::ZeroVector;
		Facing = StandYaw;
		Rear = Startle = HeadRoll = RollTarget = Hold = 0;
		Gape = 0.3f;
		NextHoldIn = Random.FRandRange(HoldGapMin, HoldGapMax);
		NextRollIn = Random.FRandRange(RollGapMin, RollGapMax);
		LastAttention = Attention;
		Gait.Reset();
	}
	if (Fade != LastFade)
	{
		LastFade = Fade;
		Skin->SetScalarParameterValue(TEXT("Fade"), Fade);
	}

	// «Пропали кадры»: поза и место стоят, узел уходит дальше — потом тело догонит рывком.
	if (Hold > 0)
	{
		Hold -= DeltaSeconds;
		SetWorldLocationAndRotation(HeldPlace, HeldRotation);
		LastPlace = Place;
		TouchWeight = 0;
		return;
	}
	NextHoldIn -= DeltaSeconds;
	if (NextHoldIn <= 0)
	{
		Hold = Random.FRandRange(HoldMin, HoldMax);
		NextHoldIn = Hold + Random.FRandRange(HoldGapMin, HoldGapMax);
		HeldPlace = GetComponentLocation();
		HeldRotation = GetComponentRotation();
	}

	// Куда идёт: по земле; подъём из воды и из-под пола — не шаг.
	FVector Moved = Place - LastPlace;
	Moved.Z = 0;
	LastPlace = Place;
	Velocity = FMath::VInterpTo(Velocity, Moved / DeltaSeconds, DeltaSeconds, VelocitySmoothing);
	const float GroundSpeed = float(Velocity.Size2D());
	const FVector LocalMove = Figure->GetComponentTransform().InverseTransformVectorNoScale(Velocity);
	const float Target = GroundSpeed > TurnFromSpeed ? FMath::RadiansToDegrees(FMath::Atan2(LocalMove.Y, LocalMove.X)) : StandYaw;
	const float ToTurn = FMath::FindDeltaAngleDegrees(Facing, Target);
	Facing = FRotator::NormalizeAxis(Facing + FMath::Clamp(ToTurn, -TurnDegreesPerSecond * DeltaSeconds, TurnDegreesPerSecond * DeltaSeconds));
	SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator(0, MeshYaw + Facing, 0));

	// Внимание: встаёт на дыбы, голова к игроку, пасть шире; резко выросло — вздрогнул.
	Attention = FMath::Clamp(Attention, 0.f, 1.f);
	if (Attention - LastAttention > StartleJump)
	{
		Startle = 1;
		RollTarget = Random.FRandRange(-RollDegrees, RollDegrees);
	}
	LastAttention = Attention;
	Startle = FMath::Max(Startle - DeltaSeconds / StartleSeconds, 0.f);
	// Идёт — на четырёх лапах; встал — на дыбы, тем выше, чем внимательнее.
	const bool bWalking = GroundSpeed > WalkingSpeed;
	const float RearGoal = bWalking ? 0.1f * Attention : FMath::Clamp(0.75f + 0.25f * FMath::Max(Attention, InLean), 0.f, 1.f);
	Rear = FMath::FInterpConstantTo(Rear, RearGoal, DeltaSeconds, RearPerSecond);
	Breath += DeltaSeconds;
	const float Breathing = FMath::Sin(2.f * PI * Breath / BreathSeconds);
	Gape = FMath::FInterpTo(Gape, FMath::Clamp(0.25f + 0.5f * Attention + 0.4f * Startle + 0.12f * Breathing, 0.f, 1.f), DeltaSeconds, 4.f);
	NextRollIn -= DeltaSeconds;
	if (NextRollIn <= 0)
	{
		RollTarget = RollBias + Random.FRandRange(-0.6f, 0.6f) * RollDegrees;
		NextRollIn = Random.FRandRange(RollGapMin, RollGapMax);
	}
	HeadRoll = FMath::FInterpConstantTo(HeadRoll, RollTarget, DeltaSeconds, RollDegreesPerSecond);

	// Где лапам стоять: от точки на земле под узлом — руки вперёд и в стороны, ноги по бокам.
	const FTransform Mesh = GetComponentTransform();
	const FVector Ahead = Mesh.TransformVectorNoScale(RestForward).GetSafeNormal2D();
	const FVector Right = Mesh.TransformVectorNoScale(RestRight).GetSafeNormal2D();
	const FVector Up = FVector::UpVector;
	const FVector Node = Place - FVector(0, 0, NodeAboveFeetCm);
	// Таз позади узла (голова — над узлом), но не в стене рубки и не за фальшбортом: тогда ближе к узлу.
	FVector Ground = Node - Ahead * HeadLeadCm;
	const bool bInCabin = ShipHull::Find(Node) == ShipHull::EArea::Cabin;
	const bool bOnDeck = ShipHull::Find(Node) == ShipHull::EArea::Deck;
	const auto Fits = [bInCabin, bOnDeck](const FVector& Point)
	{
		const float Wall = ShipHull::CabinCm - WallGapCm;
		if (bInCabin)
		{
			return FMath::Abs(Point.X) < Wall && FMath::Abs(Point.Y) < Wall;
		}
		const bool bClearOfCabin = FMath::Abs(Point.X) > ShipHull::CabinCm + WallGapCm || FMath::Abs(Point.Y) > ShipHull::CabinCm + WallGapCm;
		return !bOnDeck || (ShipHull::Outside(Point) < -WallGapCm && bClearOfCabin);
	};
	for (int32 Step = 0; Step < 8 && !Fits(Ground); ++Step)
	{
		Ground = FMath::Lerp(Ground, Node, 0.35);
	}
	const FVector Pelvis = Ground + Up * (FMath::Lerp(CrawlHeightCm, StandHeightCm, Rear) - Startle * StartleDropCm + 1.5f * Breathing);
	FVector Ideal[LimbCount];
	FVector Roots[LimbCount];
	for (int32 Limb = 0; Limb < LimbCount; ++Limb)
	{
		const float Side = (Limb == LeftHand || Limb == LeftFoot) ? -1.f : 1.f;
		Ideal[Limb] = Limb < LeftFoot
			? Ground + Ahead * (Reach[Limb] * FMath::Lerp(HandForwardShare, HandStandShare, Rear)) + Right * Side * (Reach[Limb] * HandSideShare)
			: Ground + Ahead * FootForwardCm + Right * Side * FootSideCm;
		Roots[Limb] = Pelvis + Mesh.TransformVectorNoScale(RestRoots[Limb] - RestPelvis);  // плечо и бедро — от таза, как в покое
	}
	const bool bUnder = Node.Z < ShipHull::DeckZ - 10.f && bInCabin;
	Gait.Advance(DeltaSeconds, Ideal, Roots, Reach, Velocity, FVector(Ground.X, Ground.Y, Node.Z), bUnder ? HoleCm : 0.f, GaitSettings);

	// Корпус: наклонён вперёд, на дыбы — выпрямляется; руки выше ног (лезет через борт) — тоже; крен — по высоте лап.
	const auto Height = [this](int32 A, int32 B) { return 0.5f * float(Gait.GetPaw(A).Z + Gait.GetPaw(B).Z); };
	// Лезет через борт (узел за фальшбортом): руки выше ног — корпус круче.
	const bool bOutside = !bInCabin && !bOnDeck;
	const float Climb = bOutside ? FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(Height(LeftHand, RightHand) - Height(LeftFoot, RightFoot), BodyLengthCm)), 0.f, ClimbPitchLimit) : 0.f;
	const float Tilt = FMath::RadiansToDegrees(FMath::Atan2(Height(RightHand, RightFoot) - Height(LeftHand, LeftFoot), 2.f * FootSideCm)) * 0.5f;
	const float Pitch = FMath::Lerp(CrawlPitchDegrees, StandPitchDegrees, Rear) + PitchBias - Climb;
	FCrawlerPose& Pose = Crawl->Pose;
	Pose.bValid = true;
	Pose.Forward = RestForward;
	Pose.Up = FVector::UpVector;
	Pose.Pelvis = Mesh.InverseTransformPosition(Pelvis);
	Pose.Torso = FQuat(RestRight, FMath::DegreesToRadians(Pitch)) * FQuat(RestForward, FMath::DegreesToRadians(Tilt));
	Pose.Bend = 4.f + 6.f * Startle;
	for (int32 Limb = 0; Limb < LimbCount; ++Limb)
	{
		Pose.Paws[Limb] = Mesh.InverseTransformPosition(Gait.GetPaw(Limb) + Up * PawLiftCm);
	}
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const FVector Eye = Player && Player->PlayerCameraManager ? Player->PlayerCameraManager->GetCameraLocation() : Place + Ahead * 300.f;
	Pose.Look = Mesh.InverseTransformPosition(Eye);
	Pose.LookWeight = FMath::Lerp(LookRestShare, 1.f, Attention);
	Pose.HeadRoll = HeadRoll * (1 - 0.6f * Attention);
	Pose.Jaw = Gape * JawOpenDegrees;
	Pose.Reach = TouchWeight;
	Pose.ReachPoint = Mesh.InverseTransformPosition(TouchPoint);
	TouchWeight = 0;  // фигура просит руку к точке каждый кадр
}

void UCrawlerBody::Touch(const FVector& Point, float Weight)
{
	TouchPoint = Point;
	TouchWeight = FMath::Clamp(Weight, 0.f, 1.f);
}

void UCrawlerBody::Forget()
{
	bTracking = false;
}

void UCrawlerBody::Anchor()
{
	LastPlace = GetAttachParent()->GetComponentLocation();
	Gait.Reset();
}

void UCrawlerBody::SetAim(float InStandYaw, float InLookYaw)
{
	StandYaw = InStandYaw;
	LookYaw = InLookYaw;
}

void UCrawlerBody::SetGlow(float Share)
{
	if (Skin && Share != Glow)
	{
		Glow = Share;
		Skin->SetScalarParameterValue(TEXT("Ambient"), FullGlow * Share);
	}
}
