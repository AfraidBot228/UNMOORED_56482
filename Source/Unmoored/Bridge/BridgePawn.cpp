#include "Bridge/BridgePawn.h"

#include "Bridge/ApproachSpot.h"
#include "Bridge/MonsterFigure.h"
#include "Bridge/PhaseLight.h"
#include "Bridge/WhaleChase.h"
#include "Camera/CameraComponent.h"
#include "Cutscene/CutsceneSystem.h"
#include "Data/GameData.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/ProgressSave.h"
#include "Kismet/GameplayStatics.h"
#include "Menu/MenuVoyage.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Monster/MonsterSystem.h"
#include "Ship/ShipState.h"
#include "Sound/CabinSound.h"
#include "Unmoored.h"
#include "Watch/WatchDirector.h"

namespace
{
	// Кадр: панель поста занимает примерно нижние 40% экрана, окно над столом видно целиком, по краям видны соседние посты.
	// Размеры кабины в BridgeRoom.cpp подобраны под эти три числа; столы опущены (Bridge/Desk.cpp) — взгляд ниже.
	const float EyeHeightCm = 150.f;
	const float CameraPitchDegrees = -18.f;
	const float MinPitchDegrees = -35.f;  // ниже — уже пол у панели
	const float MaxPitchDegrees = 5.f;    // выше — уже потолок над окном
	const float HorizontalFovDegrees = 90.f;

	// Постобработка в стиле PSX — материал из набора с Fab (источник — в README.md), маску надписей в него добавляет
	// Tools/import_psx_shader.py. Экранные кнопки и окна рисуются после постобработки, она их не трогает.
	const TCHAR* PsxMaterialPath = TEXT("/Game/MR_PSX_Shader/Materials/Base/M_PSX_Shader.M_PSX_Shader");

	// Обводка приборов под курсором и подсказки — свой материал постобработки (Tools/create_materials.py).
	const TCHAR* HighlightMaterialPath = TEXT("/Game/Surfaces/M_Highlight.M_Highlight");

	// Материалы постобработки набора с Fab (кладёт Tools/import_scare.py): страх и нехватка воздуха в кадре.
	const TCHAR* FearMaterialPath = TEXT("/Game/PostProcess_FX/Hallucination/Material/M_PP_Hallucination.M_PP_Hallucination");
	const TCHAR* StifleMaterialPath = TEXT("/Game/PostProcess_FX/Distortion/Material/M_PP_Distortion.M_PP_Distortion");

	// Меню паузы: от прибора по замершему миру расходится серость (Tools/create_materials.py). Серый мир чуть
	// зеленоват, как стекло ЖК, и темнее цветного; на фронте волны — светлое кольцо; фронт чуть гуляет.
	const TCHAR* PauseMaterialPath = TEXT("/Game/Surfaces/M_PauseGrey.M_PauseGrey");
	const FLinearColor PauseTone(0.80f, 0.86f, 0.82f);
	const float PauseDim = 0.38f;
	const float PauseCrest = 0.22f;
	const float PauseEdge = 0.16f;
	const float PauseWobble = 1.3f;  // радиан в секунду

	// Задержал дыхание — камера замирает за доли секунды, выдохнул — дыхание возвращается так же плавно.
	const float BreathFadeSpeed = 3.f;

	// Монстр тянет руку к лицу: взгляд сам поворачивается к нему не быстрее HandTurnDegreesPerSecond и опускается
	// на HandPitchDegrees, пока игрок не повернул сам (FHandGaze); голова (UMonsterSystem::GetHead) смещает глаза, кадр догоняет её за доли секунды.
	const float HandTurnDegreesPerSecond = 70.f;
	const float HandPitchDegrees = -6.f;
	const float HeadFollowSpeed = 12.f;

	// Подход камеры к предмету и обратно — за столько настоящих секунд, с плавным началом и концом.
	// Путь проверяет шар заметно больше ближней плоскости камеры (4 см, NearClipPlane в DefaultEngine.ini): стол или стена
	// не войдут в кадр изнутри, а прибор паузы у самой камеры (в 9 см) ни во что не упрётся.
	const float ApproachSeconds = 0.7f;
	const float ApproachProbeCm = 12.f;

	// Мутный кадр сцены (Blur) — глубина резкости движка: резко только в BlurFocusCm от глаз, всё дальше расплывается.
	// Круг размытия обратно пропорционален диафрагме: доля 1 — диафрагма BlurFstop (круг почти предельный, 2,5 % ширины
	// кадра), доля 0,1 — вдесятеро меньше; ноль — глубина резкости выключена.
	const float BlurFocusCm = 15.f;
	const float BlurFstop = 1.f;

	// Главное меню: пока монстр близко и на борту (UMenuVoyage::GetDread), в кадре такая доля страха — зерно, расходятся цвета.
	const float MenuFear = 0.55f;
}

ABridgePawn::ABridgePawn()
{
	// Пешка стоит на полу в центре кабины, камера поднята на высоту глаз. Влево и вправо поворачивается пешка целиком,
	// вверх и вниз наклоняется камера.
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Feet"));
	PrimaryActorTick.bCanEverTick = true;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
	Camera->SetRelativeLocationAndRotation(FVector(0, 0, EyeHeightCm), FRotator(CameraPitchDegrees, 0, 0));
	Camera->SetFieldOfView(HorizontalFovDegrees);

	// Кадр всегда 16:9: на другом мониторе появятся чёрные поля, но панель не обрежется.
	Camera->SetAspectRatio(16.f / 9.f);
	Camera->SetConstraintAspectRatio(true);

	// Экспозиция задана вручную, чтобы автоэкспозиция не высветляла тёмную кабину.
	FPostProcessSettings& PostProcess = Camera->PostProcessSettings;
	PostProcess.bOverride_AutoExposureMethod = true;
	PostProcess.AutoExposureMethod = AEM_Manual;
	PostProcess.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	PostProcess.AutoExposureApplyPhysicalCameraExposure = false;
}

void ABridgePawn::BeginPlay()
{
	Super::BeginPlay();
	FaceStation(EStation::Radio);  // игра начинается у приёмника: побудка печатается на его ленте

	// Обработка кадра: числа подбираются по кадру, поэтому лежат в look.json. Экспозицию и цвет ведёт GradeFrame.
	const FLookData& Look = GetGameInstance()->GetSubsystem<UGameData>()->GetLook();
	FPostProcessSettings& PostProcess = Camera->PostProcessSettings;
	PostProcess.bOverride_VignetteIntensity = true;
	PostProcess.VignetteIntensity = Look.Vignette;
	PostProcess.bOverride_FilmGrainIntensity = true;
	PostProcess.FilmGrainIntensity = Look.Grain;
	PostProcess.bOverride_BloomIntensity = true;
	PostProcess.BloomIntensity = Look.Bloom;
	GradeFrame();

	// PSX: кадр собирается из крупных квадратов и теряет часть оттенков. Надписи на панелях остаются чёткими:
	// их отмечает трафарет (UPanelText). Выключатель и сила — в look.json.
	if (Look.Psx)
	{
		UMaterialInterface* Psx = LoadObject<UMaterialInterface>(nullptr, PsxMaterialPath);
		if (Psx)
		{
			UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(Psx, this);
			Paint->SetScalarParameterValue(TEXT("Pixelation%"), Look.PsxPixelation);
			Paint->SetScalarParameterValue(TEXT("Quantization"), Look.PsxColorLevels);
			PsxBlendable = PostProcess.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, Paint));
		}
		else
		{
			UE_LOG(LogUnmoored, Warning, TEXT("PSX look skipped: material %s was not found"), PsxMaterialPath);
		}
	}

	// Обводка: пока нечего обводить, вес прохода — ноль, и он не считается.
	if (UMaterialInterface* Highlight = LoadObject<UMaterialInterface>(nullptr, HighlightMaterialPath))
	{
		HighlightPaint = UMaterialInstanceDynamic::Create(Highlight, this);
		HighlightPaint->SetScalarParameterValue(TEXT("Width"), Look.HighlightWidth);
		HighlightPaint->SetScalarParameterValue(TEXT("Fill"), Look.HighlightFill);
		HighlightBlendable = PostProcess.WeightedBlendables.Array.Add(FWeightedBlendable(0.f, HighlightPaint));
	}
	else
	{
		UE_LOG(LogUnmoored, Warning, TEXT("Instrument highlight skipped: material %s was not found"), HighlightMaterialPath);
	}

	// Страх и нехватка воздуха: пока показывать нечего, вес прохода — ноль. Ноль в данных выключает проход совсем.
	const auto AddPass = [this, &PostProcess](const TCHAR* Path, int32& OutBlendable) -> UMaterialInstanceDynamic*
	{
		UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, Path);
		if (!Material)
		{
			UE_LOG(LogUnmoored, Warning, TEXT("Scare look skipped: material %s was not found"), Path);
			return nullptr;
		}
		UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(Material, this);
		OutBlendable = PostProcess.WeightedBlendables.Array.Add(FWeightedBlendable(0.f, Paint));
		return Paint;
	};
	FearPaint = Look.FearShift > 0 ? AddPass(FearMaterialPath, FearBlendable) : nullptr;
	StiflePaint = Look.BreathDistortion > 0 ? AddPass(StifleMaterialPath, StifleBlendable) : nullptr;
	PausePaint = AddPass(PauseMaterialPath, PauseBlendable);
	if (PausePaint)
	{
		PausePaint->SetVectorParameterValue(TEXT("Tone"), PauseTone);
		PausePaint->SetScalarParameterValue(TEXT("Dim"), PauseDim);
		PausePaint->SetScalarParameterValue(TEXT("Crest"), PauseCrest);
		PausePaint->SetScalarParameterValue(TEXT("Edge"), PauseEdge);
		// Первые секунды игры проход считается вхолостую (серости ноль, кадр выходит как был): движок успевает
		// подготовить его под затемнением старта, и первая пауза не запинается.
		PausePaint->SetScalarParameterValue(TEXT("Radius"), 0);
		PausePaint->SetScalarParameterValue(TEXT("Amount"), 0);
		PostProcess.WeightedBlendables.Array[PauseBlendable].Weight = 1.f;
	}
#if !UE_BUILD_SHIPPING
	FParse::Value(FCommandLine::Get(), TEXT("-Fear="), ForcedFear);  // ключи запуска для кадров, см. Debug/DebugKeys.h
	FParse::Value(FCommandLine::Get(), TEXT("-NoAir="), ForcedStifle);
#endif

	Chase = Cast<AWhaleChase>(UGameplayStatics::GetActorOfClass(this, AWhaleChase::StaticClass()));  // режим игры создал его раньше пешки
	if (Chase)
	{
		StrikesSeen = Chase->GetStrikeCount();
	}
}

void ABridgePawn::SetHighlightColors(const FLinearColor& Press, const FLinearColor& Locked, const FLinearColor& Guide)
{
	if (!HighlightPaint)
	{
		return;
	}
	HighlightPaint->SetVectorParameterValue(TEXT("Press"), Press);
	HighlightPaint->SetVectorParameterValue(TEXT("Locked"), Locked);
	HighlightPaint->SetVectorParameterValue(TEXT("Guide"), Guide);
	const bool bAny = !Press.IsAlmostBlack() || !Locked.IsAlmostBlack() || !Guide.IsAlmostBlack();
	Camera->PostProcessSettings.WeightedBlendables.Array[HighlightBlendable].Weight = bAny ? 1.f : 0.f;
}

void ABridgePawn::ShowPause(float Up, const FVector2D& Center, float Radius, float Amount, const FLinearColor& Veil, float FocusCm)
{
	FPostProcessSettings& PostProcess = Camera->PostProcessSettings;
	const float Share = FMath::Clamp(Up, 0.f, 1.f);
	if (PausePaint)
	{
		PausePaint->SetVectorParameterValue(TEXT("Center"), FLinearColor(Center.X, Center.Y, 0, 0));
		PausePaint->SetScalarParameterValue(TEXT("Radius"), Radius);
		PausePaint->SetScalarParameterValue(TEXT("Amount"), Amount);
		PausePaint->SetScalarParameterValue(TEXT("Phase"), float(FMath::Fmod(FPlatformTime::Seconds(), 1000.0)) * PauseWobble);
		PausePaint->SetVectorParameterValue(TEXT("Veil"), Veil);
		PostProcess.WeightedBlendables.Array[PauseBlendable].Weight = (Radius > 0 && Amount > 0) || Veil.A > 0 ? 1.f : 0.f;
	}
	PaintScare(Share);
	// Мутный кадр пробуждения: резкость переходит на прибор, мир за ним расплывается сильнее.
	if (PostProcess.DepthOfFieldFstop < 32.f)
	{
		PostProcess.DepthOfFieldFocalDistance = FMath::Lerp(BlurFocusCm, FocusCm, Share);
	}
}

float ABridgePawn::GetExposureBias() const
{
	return Camera->PostProcessSettings.AutoExposureBias;
}

void ABridgePawn::ApplySettings()
{
	// Фильтр PSX — настройка: выключен — вес прохода ноль, и он не считается.
	if (PsxBlendable != INDEX_NONE)
	{
		Camera->PostProcessSettings.WeightedBlendables.Array[PsxBlendable].Weight = GetGameInstance()->GetSubsystem<UProgressSave>()->GetSettings().bPsx ? 1.f : 0.f;
	}
}

void ABridgePawn::SetOutsideView(const FTransform& View, float FovDegrees, float ExposureDrop)
{
	bOutside = true;
	OutsideView = View;
	OutsideExposure = ExposureDrop;
	Spot = nullptr;
	MoveShare = 1;
	Camera->ClearAdditiveOffset();
	Camera->SetWorldLocationAndRotation(View.GetLocation(), View.GetRotation());
	Camera->SetFieldOfView(FovDegrees);
}

void ABridgePawn::EndOutsideView()
{
	if (bOutside)
	{
		bOutside = false;
		OutsideExposure = 0;
		Camera->SetRelativeTransform(GetHomeView());
		Camera->SetFieldOfView(HorizontalFovDegrees * AppliedZoom);
	}
}

void ABridgePawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ApplySettings();
	if (PauseWarmSeconds > 0 && PausePaint)
	{
		PauseWarmSeconds -= float(FApp::GetDeltaTime());
		Camera->PostProcessSettings.WeightedBlendables.Array[PauseBlendable].Weight = PauseWarmSeconds > 0 ? 1.f : 0.f;
	}
	// Пока игрок не дышит, края кадра темнеют тем сильнее, чем меньше осталось воздуха.
	const FLookData& Look = GetGameInstance()->GetSubsystem<UGameData>()->GetLook();
	const UMonsterSystem* Monster = GetWorld()->GetSubsystem<UMonsterSystem>();
	const float Breath = (Monster && Monster->IsHoldingBreath()) ? Look.BreathVignette * (1.f - Monster->GetAirShare() * 0.5f) : 0.f;
	ScareFrame();
	// Кадр бьётся в такт своему сердцу (Sound/Heartbeat): углы мягко темнеют после каждого удара — без вспышек, середина
	// кадра, курсор и круг тишины не меняются.
	if (!CabinSound.IsValid())
	{
		CabinSound = Cast<ACabinSound>(UGameplayStatics::GetActorOfClass(this, ACabinSound::StaticClass()));
	}
	const float Beat = CabinSound.IsValid() ? Look.HeartVignette * CabinSound->GetHeartPulse() : 0.f;
	Camera->PostProcessSettings.VignetteIntensity = Look.Vignette + Breath + Look.FearVignette * Fear + Beat + Look.DimVignette * FMath::SmoothStep(0.f, 1.f, Dim);
	GradeFrame();
	if (bOutside)
	{
		// Вид снаружи: камера там, куда её поставила сцена меню; кадр резкий.
		Camera->ClearAdditiveOffset();
		Camera->SetWorldLocationAndRotation(OutsideView.GetLocation(), OutsideView.GetRotation());
		Camera->PostProcessSettings.DepthOfFieldFstop = 32.f;
		return;
	}

	// Сцена между вахтами сама ведёт взгляд: камера сразу в центре. Сцена может увести глаза шагами (к иллюминатору,
	// к экрану) — отпустила взгляд, камера снова в центре. Место глаз сцена даёт в осях кабины, а камера — в осях пешки.
	const UCutsceneSystem* Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	float SceneYaw = 0;
	float ScenePitch = 0;
	const bool bSceneView = Cutscene->GetView(SceneYaw, ScenePitch);
	if (bSceneView)
	{
		SnapHome();
		Yaw = FRotator::NormalizeAxis(SceneYaw);
		Pitch = ScenePitch;
		ApplyView();
		Camera->SetRelativeLocation(GetHomeView().GetLocation() + GetActorRotation().UnrotateVector(Cutscene->GetEyeCm()));
		bPushed = true;
	}
	else if (bPushed)
	{
		bPushed = false;
		if (!Spot && MoveShare >= 1)
		{
			Camera->SetRelativeLocation(GetHomeView().GetLocation());
		}
	}
	const bool bHandTurn = Monster && Monster->GetVisitKind() == EMonsterVisit::Hand && (Monster->GetState() == EMonsterState::Approach || Monster->IsReaching());
	bool bHandView = false;
	if (bSceneView)
	{
		HandGaze = FHandGaze();  // сцена взяла взгляд: после неё возвращать некуда
	}
	else if (HandGaze.Step(bHandTurn, bHandTurn ? Monster->GetYaw() : 0.f, DeltaSeconds, Yaw, Pitch))
	{
		// Он тянет руку к лицу: глаза сами к нему — мягко, как в сцене; повернёт игрок — взгляд его (Look).
		bHandView = true;
		ApplyView();
	}
	LookBack(!bSceneView && !bHandTurn && !bHandView);
	// Сцена может сузить угол обзора: взгляд вглядывается в даль. Только по перемене: ключ -CloseUp ставит свой угол.
	const float Zoom = bSceneView ? Cutscene->GetZoom() : 1.f;
	if (Zoom != AppliedZoom)
	{
		AppliedZoom = Zoom;
		Camera->SetFieldOfView(HorizontalFovDegrees * Zoom);
	}
	MoveToSpot();
	MoveCamera(DeltaSeconds);

	// Мутный кадр сцены (пробуждение): глубина резкости, резкий кадр — без неё.
	const float Blur = Cutscene->GetBlurShare();
	FPostProcessSettings& PostProcess = Camera->PostProcessSettings;
	PostProcess.bOverride_DepthOfFieldFocalDistance = true;
	PostProcess.DepthOfFieldFocalDistance = Blur > 0 ? BlurFocusCm : 0.f;
	PostProcess.bOverride_DepthOfFieldFstop = true;
	PostProcess.DepthOfFieldFstop = Blur > 0 ? FMath::Min(BlurFstop / Blur, 32.f) : 32.f;
}

void ABridgePawn::Approach(UApproachSpot* NewSpot)
{
	const FVector From = Camera->GetComponentLocation();
	FVector Eye = NewSpot->GetEyeLocation();
	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, From, Eye, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(ApproachProbeCm),
		FCollisionQueryParams(SCENE_QUERY_STAT(CameraApproach), false, this)))
	{
		Eye = Hit.Location;  // на пути стол или стена: камера встаёт перед ними
	}
	Spot = NewSpot;
	SpotEye = Eye;
	SpotView = (NewSpot->GetLookLocation() - Eye).Rotation().Quaternion();
	StartMove();
}

void ABridgePawn::Return()
{
	if (Spot)
	{
		Spot = nullptr;
		StartMove();
	}
}

void ABridgePawn::StartMove()
{
	MoveFrom = Camera->GetRelativeTransform();  // добавка живой камеры сюда не входит
	MoveShare = 0;
}

void ABridgePawn::SnapHome()
{
	if (Spot || MoveShare < 1)
	{
		Spot = nullptr;
		MoveShare = 1;
		Camera->SetRelativeTransform(GetHomeView());
	}
}

FVector ABridgePawn::GetEyeCenter() const
{
	return GetActorTransform().TransformPosition(FVector(0, 0, EyeHeightCm));
}

FTransform ABridgePawn::GetHomeView() const
{
	return FTransform(FRotator(Pitch, 0, 0), FVector(0, 0, EyeHeightCm));
}

void ABridgePawn::MoveToSpot()
{
	if (!Spot && MoveShare >= 1)
	{
		return;  // камера в центре: её поворачивает ApplyView (и ключ -CloseUp), здесь её не трогаем
	}
	// По настоящему времени: ключи -Speed и -AutoStop подход не ускоряют и не замораживают.
	MoveShare = FMath::Min(1.f, MoveShare + float(FApp::GetDeltaTime()) / ApproachSeconds);
	const float Ease = FMath::SmoothStep(0.f, 1.f, MoveShare);
	const FTransform To = Spot ? FTransform(SpotView, SpotEye).GetRelativeTransform(GetActorTransform()) : GetHomeView();
	Camera->SetRelativeLocationAndRotation(FMath::Lerp(MoveFrom.GetLocation(), To.GetLocation(), Ease),
		FQuat::Slerp(MoveFrom.GetRotation(), To.GetRotation(), Ease));
}

void ABridgePawn::MoveCamera(float DeltaSeconds)
{
	// Кабина стоит, а камера живёт: дышит, чуть следует за качкой моря и отшатывается от удара кракена.
	// Всё это — добавка поверх взгляда (AddAdditiveOffset): взгляд, который ставят сцены и ключ -CloseUp, она не трогает.
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	const FLookData& Look = Data->GetLook();
	const FSeaData& Sea = Data->GetSea();
	const float Now = GetWorld()->GetTimeSeconds();
	const auto Wave = [Now](float Seconds) { return Seconds > 0 ? FMath::Sin(2.f * PI * Now / Seconds) : 0.f; };

	// Дыхание: вдох поднимает камеру и чуть кивает ею. Игрок задержал дыхание — она замирает.
	const UMonsterSystem* Monster = GetWorld()->GetSubsystem<UMonsterSystem>();
	BreathShare = FMath::FInterpTo(BreathShare, (Monster && Monster->IsHoldingBreath()) ? 0.f : 1.f, DeltaSeconds, BreathFadeSpeed);
	const float Breath = Wave(Look.CameraBreathSeconds) * BreathShare;

	// Качка: море в осях кабины повёрнуто так же, как в AOcean::Tick; голова повторяет долю этого поворота,
	// как будто держит равновесие. Поворот — в осях кабины, а добавка камеры — в её собственных осях: переводим.
	const FQuat Sway = FRotator(Look.CameraSeaShare * Sea.PitchDegrees * Wave(Sea.PitchSeconds), 0,
		Look.CameraSeaShare * Sea.RollDegrees * Wave(Sea.RollSeconds)).Quaternion();
	const FQuat Base = Camera->GetComponentQuat();
	FQuat Offset = Base.Inverse() * Sway * Base;

	// Толчок: плавный бросок и спад без колебаний (t/T · e^(1 − t/T): вершина — через CameraJoltSeconds).
	if (Chase && Chase->GetStrikeCount() != StrikesSeen)
	{
		StrikesSeen = Chase->GetStrikeCount();
		JoltStart = Now + Look.CameraJoltDelaySeconds;
	}
	const float JoltTime = Now - JoltStart;
	if (JoltStart >= 0 && JoltTime >= 0 && Look.CameraJoltSeconds > 0)
	{
		const float Share = JoltTime / Look.CameraJoltSeconds;
		const float Jolt = Look.CameraJoltDegrees * Share * FMath::Exp(1.f - Share);
		Offset *= FRotator(0, 0, Jolt).Quaternion();  // удар по борту — камера кренится
	}

	// Шаги сцены: нога встала — голова опустилась и кивнула; за два шага вес уходит на одну ногу, потом на другую.
	// Целое число шагов — ноги рядом: качания нет, поэтому сцена начинает и кончает шаги без рывка.
	const float StepPhase = GetWorld()->GetSubsystem<UCutsceneSystem>()->GetStepPhase();
	const float Stride = FMath::Sin(PI * StepPhase);
	const float Dip = Stride * Stride;
	Offset *= FRotator(Look.CameraBreathDegrees * Breath - Look.CameraStepNodDegrees * Dip, 0, 0).Quaternion();

	// Голова отклоняется от руки монстра: вбок и вниз, в осях камеры (Y — вправо, Z — вверх).
	const FVector2f HeadGoal = (Monster && Monster->IsReaching()) ? Monster->GetHead() : FVector2f::ZeroVector;
	HeadShown = FMath::Vector2DInterpTo(FVector2D(HeadShown), FVector2D(HeadGoal), DeltaSeconds, HeadFollowSpeed);
	Camera->ClearAdditiveOffset();
	Camera->AddAdditiveOffset(FTransform(Offset, FVector(0, HeadShown.X + Look.CameraStepSwayCm * Stride,
		Look.CameraBreathCm * Breath + HeadShown.Y - Look.CameraStepBobCm * Dip)), 0.f);
}

void ABridgePawn::ScareFrame()
{
	// Страх идёт за монстром и шумом (FearTarget), нехватка воздуха — за потраченным запасом, пока игрок не дышит.
	// Оба числа догоняют цель не быстрее, чем за FearRampSeconds настоящего времени: без рывков (12+), и остановка
	// времени ключом -AutoStop их не замораживает.
	const FLookData& Look = GetGameInstance()->GetSubsystem<UGameData>()->GetLook();
	const UMonsterSystem* Monster = GetWorld()->GetSubsystem<UMonsterSystem>();
	float FearGoal = ForcedFear;
	float StifleGoal = ForcedStifle;
	if (!NightFigure.IsValid())
	{
		NightFigure = Cast<AMonsterFigure>(UGameplayStatics::GetActorOfClass(this, AMonsterFigure::StaticClass()));
	}
	const bool bNear = NightFigure.IsValid() && NightFigure->IsNear();
	if (Monster && FearGoal < 0)
	{
		// Уходя, он ещё здесь, пока не закинул руку на поручень (задача 39): страх держится, как пока он слушал в тишине.
		const EMonsterState State = Monster->GetState();
		const bool bListen = State == EMonsterState::Listen;
		const bool bLingering = bNear && (State == EMonsterState::Leave || State == EMonsterState::Away);
		FearGoal = FearTarget(Look, State == EMonsterState::Approach, bListen || bLingering, bListen ? Monster->GetNoise() : 0.f, Monster->GetDread(), Monster->GetStateShare());
		// Главное меню: тот же страх в кадре, пока монстр близко и на борту.
		const UMenuVoyage* Menu = GetWorld()->GetSubsystem<UMenuVoyage>();
		FearGoal = FMath::Max(FearGoal, Menu && Menu->IsShown() ? MenuFear * Menu->GetDread() : 0.f);
	}
	if (Monster && StifleGoal < 0)
	{
		StifleGoal = Monster->IsHoldingBreath() ? 1.f - Monster->GetAirShare() : 0.f;
	}
	// Ушёл — страх спадает дольше, чем рос (FearReleaseSeconds): разрядка, как у сердца (Sound/Heartbeat).
	const float Step = Look.FearRampSeconds > 0 ? float(FApp::GetDeltaTime()) / Look.FearRampSeconds : 1.f;
	const float Release = Look.FearReleaseSeconds > 0 ? float(FApp::GetDeltaTime()) / Look.FearReleaseSeconds : 1.f;
	Fear = FMath::Clamp(FMath::Clamp(FearGoal, 0.f, 1.f), Fear - Release, Fear + Step);
	Stifle = FMath::FInterpConstantTo(Stifle, FMath::Clamp(StifleGoal, 0.f, 1.f), Step, 1.f);
	// Задача 39: он появился — кадр темнеет за DimSeconds; уходя, закинул руку на поручень — светлеет за DimReleaseSeconds.
	Dim = FMath::FInterpConstantTo(Dim, bNear ? 1.f : 0.f, float(FApp::GetDeltaTime()) / FMath::Max(bNear ? Look.DimSeconds : Look.DimReleaseSeconds, 0.01f), 1.f);

	PaintScare(0);
}

void ABridgePawn::PaintScare(float Calm)
{
	// Под паузой страх и удушье уходят из кадра на долю Calm: прибор паузы у самой камеры, и его ЖК должен читаться.
	const FLookData& Look = GetGameInstance()->GetSubsystem<UGameData>()->GetLook();
	const float Shown = 1.f - Calm;
	FPostProcessSettings& PostProcess = Camera->PostProcessSettings;
	PostProcess.FilmGrainIntensity = Look.Grain + Look.FearGrain * Fear;
	if (FearPaint)
	{
		// Hallucination: красный и зелёный каналы кадра медленно плавают в разные стороны, синий стоит.
		FearPaint->SetScalarParameterValue(TEXT("Screen Red Shift"), Look.FearShift * Fear * Shown);
		FearPaint->SetScalarParameterValue(TEXT("Screen Green Shift"), -Look.FearShift * Fear * Shown);
		PostProcess.WeightedBlendables.Array[FearBlendable].Weight = Fear * Shown > 0 ? 1.f : 0.f;
	}
	if (StiflePaint)
	{
		// Distortion: точка кадра на расстоянии r от центра берётся с расстояния r в степени Barrel Distortion,
		// делённого на FOV Correction. Степень 1 — кадр ровный; больше — середина выпирает линзой.
		// Поправка в половину добавки держит углы внутри кадра.
		const float Bulge = Look.BreathDistortion * Stifle * Shown;
		StiflePaint->SetScalarParameterValue(TEXT("Barrel Distortion"), 1.f + Bulge);
		StiflePaint->SetScalarParameterValue(TEXT("FOV Correction"), 1.f + Bulge / 2);
		PostProcess.WeightedBlendables.Array[StifleBlendable].Weight = Bulge > 0 ? 1.f : 0.f;
	}
}

void ABridgePawn::GradeFrame()
{
	// Цвет кадра идёт за фазой: день, ночь или погоня, туман поверх. День и ночь сменяются в сценах сумерек и рассвета:
	// их долю ведёт сцена (UCutsceneSystem::GetDaylight) вместе с небом и морем. Туман и погоня наступают сразу — кадр
	// приходит к ним за GradeBlendSeconds настоящего времени: остановка времени ключом -AutoStop его не замораживает.
	// Рассвет финала и белый свет палаты ведёт сцена своими долями — они уже плавные и в кадрах сцены не скачут.
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	if (!Data->IsLoaded())
	{
		return;  // без данных у хода вахты нет вахт, фазу не спросить
	}
	const FLookData& Look = Data->GetLook();
	const UWatchDirector* Director = GetWorld()->GetSubsystem<UWatchDirector>();
	const float FogGoal = GetWorld()->GetSubsystem<UShipState>()->IsFog() ? 1.f : 0.f;
	const float ChaseGoal = Director->IsWhaleChase() ? 1.f : 0.f;
	const float Speed = Look.GradeBlendSeconds > 0 ? 1.f / Look.GradeBlendSeconds : 1000.f;
	FogShare = bGradeStarted ? FMath::FInterpConstantTo(FogShare, FogGoal, float(FApp::GetDeltaTime()), Speed) : FogGoal;
	ChaseShare = bGradeStarted ? FMath::FInterpConstantTo(ChaseShare, ChaseGoal, float(FApp::GetDeltaTime()), Speed) : ChaseGoal;
	bGradeStarted = true;
	const UCutsceneSystem* Cutscene = GetWorld()->GetSubsystem<UCutsceneSystem>();
	const FGradeData Watch = ChooseGrade(Look, Cutscene->GetDaylight(), ChaseShare, FogShare);
	Grade = MixGrades(MixGrades(Watch, Look.GradeDawn, Cutscene->GetDawnShare()), Look.GradeWard, Cutscene->GetFadeShare());

	FPostProcessSettings& PostProcess = Camera->PostProcessSettings;
	PostProcess.bOverride_AutoExposureBias = true;
	PostProcess.AutoExposureBias = Look.Exposure + Grade.Exposure - OutsideExposure + Look.DimExposure * FMath::SmoothStep(0.f, 1.f, Dim);
	PostProcess.bOverride_WhiteTemp = true;
	PostProcess.WhiteTemp = Grade.WhiteTemp;
	PostProcess.bOverride_WhiteTint = true;
	PostProcess.WhiteTint = Grade.WhiteTint;
	const float Saturation = Look.Saturation * Grade.Saturation * (1.f - Look.FearDesaturate * Fear);  // страх уводит цвет
	PostProcess.bOverride_ColorSaturation = true;
	PostProcess.ColorSaturation = FVector4(Saturation, Saturation, Saturation, 1);
	const float Contrast = Look.Contrast * Grade.Contrast;
	PostProcess.bOverride_ColorContrast = true;
	PostProcess.ColorContrast = FVector4(Contrast, Contrast, Contrast, 1);
	PostProcess.bOverride_ColorOffsetShadows = true;
	PostProcess.ColorOffsetShadows = FVector4(Grade.Shadows.R, Grade.Shadows.G, Grade.Shadows.B, 0);
	PostProcess.bOverride_ColorGainHighlights = true;
	PostProcess.ColorGainHighlights = FVector4(Grade.Highlights.R, Grade.Highlights.G, Grade.Highlights.B, 1);
}

float ABridgePawn::GetLookBackShare(float Time, float TurnSeconds, float HoldSeconds)
{
	return FMath::SmoothStep(0.f, TurnSeconds, Time) * (1.f - FMath::SmoothStep(TurnSeconds + HoldSeconds, 2 * TurnSeconds + HoldSeconds, Time));
}

void ABridgePawn::LookBack(bool bFree)
{
	// Обучение (задача 39): уходя, он закинул руку на поручень — герой сам оглядывается на окно (или дверь), где он был,
	// если не смотрел туда и так, и возвращает взгляд. Сцена, рука монстра или подход к предмету взгляд у него забирают.
	const FLookData& Look = GetGameInstance()->GetSubsystem<UGameData>()->GetLook();
	if (NightFigure.IsValid() && NightFigure->GetLetGoCount() != LetGosSeen)
	{
		LetGosSeen = NightFigure->GetLetGoCount();
		const bool bTutorial = GetWorld()->GetSubsystem<UWatchDirector>()->IsTutorial() && GetGameInstance()->GetSubsystem<UProgressSave>()->IsTutorial();
		const float Turn = FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, NightFigure->GetYaw()));
		if (bTutorial && bFree && !Spot && MoveShare >= 1 && GetWorld()->GetSubsystem<UShipState>()->IsWatchActive()
			&& Turn > Look.GuideArrowDegrees && Look.LookBackDegreesPerSecond > 0)
		{
			LookBackTime = 0;
			LookBackFromYaw = Yaw;
			LookBackFromPitch = Pitch;
			LookBackToYaw = NightFigure->GetYaw();
			LookBackTurnSeconds = FMath::Max(Turn, FMath::Abs(Pitch - Look.LookBackPitchDegrees)) / Look.LookBackDegreesPerSecond;
#if !UE_BUILD_SHIPPING
			UE_LOG(LogUnmoored, Display, TEXT("LookBack: to %.0f from %.0f"), LookBackToYaw, LookBackFromYaw);  // кадры проверки ловят эту строку
#endif
		}
	}
	if (LookBackTime < 0)
	{
		return;
	}
	if (!bFree || Spot || MoveShare < 1)
	{
		LookBackTime = -1;
		return;
	}
	LookBackTime += float(FApp::GetDeltaTime());  // по настоящему времени, как подход к предмету: -Speed поворот не ускоряет
	const float Share = GetLookBackShare(LookBackTime, LookBackTurnSeconds, Look.LookBackHoldSeconds);
	Yaw = FRotator::NormalizeAxis(LookBackFromYaw + FMath::FindDeltaAngleDegrees(LookBackFromYaw, LookBackToYaw) * Share);
	Pitch = FMath::Lerp(LookBackFromPitch, Look.LookBackPitchDegrees, Share);
	ApplyView();
	if (LookBackTime >= 2 * LookBackTurnSeconds + Look.LookBackHoldSeconds)
	{
		LookBackTime = -1;  // взгляд вернулся: управление снова у игрока
	}
}

void ABridgePawn::FaceStation(EStation NewStation)
{
	LookBackTime = -1;
	HandGaze = FHandGaze();
	SnapHome();
	Yaw = GetStationYaw(NewStation);
	Pitch = CameraPitchDegrees;
	ApplyView();
}

bool ABridgePawn::FHandGaze::Step(bool bHand, float MonsterYaw, float DeltaSeconds, float& Yaw, float& Pitch)
{
	if (bHand && !bPulled)
	{
		bPulled = true;
		bTaken = false;
		FromYaw = Yaw;
		FromPitch = Pitch;
	}
	if (!bPulled || bTaken)
	{
		bPulled = bPulled && bHand;  // повернул сам — после прихода взгляд не возвращают
		return false;
	}
	const float GoalYaw = bHand ? MonsterYaw : FromYaw;
	const float GoalPitch = bHand ? HandPitchDegrees : FromPitch;
	const float Turn = FMath::FindDeltaAngleDegrees(Yaw, GoalYaw);
	const float Most = HandTurnDegreesPerSecond * DeltaSeconds;
	Yaw = FRotator::NormalizeAxis(Yaw + FMath::Clamp(Turn, -Most, Most));
	Pitch = FMath::FInterpConstantTo(Pitch, GoalPitch, DeltaSeconds, HandTurnDegreesPerSecond * 0.5f);
	bPulled = bHand || FMath::Abs(Turn) > Most || Pitch != GoalPitch;  // вернулся туда, где был, — взгляд снова у игрока
	return true;
}

void ABridgePawn::Look(FVector2D Push, float DeltaSeconds)
{
	HandGaze.bTaken = true;  // игрок повернул сам: рука монстра взгляд больше не тянет
	const FBalanceData& Balance = GetGameInstance()->GetSubsystem<UGameData>()->GetBalance();
	Yaw = FRotator::NormalizeAxis(Yaw + Push.X * Balance.TurnDegreesPerSecond * DeltaSeconds);
	Pitch = FMath::Clamp(Pitch + Push.Y * Balance.TiltDegreesPerSecond * DeltaSeconds, MinPitchDegrees, MaxPitchDegrees);
	ApplyView();
}

float ABridgePawn::GetYaw() const
{
	// У предмета камера смотрит не туда, куда повёрнута пешка: монстр должен знать, куда игрок смотрит на самом деле.
	return (Spot || MoveShare < 1) ? float(Camera->GetComponentRotation().Yaw) : Yaw;
}

EStation ABridgePawn::GetStation() const
{
	// Посты через каждые 90 градусов, «Эфир» — на минус 90 (GetStationYaw). Граница между соседями — ровно посередине.
	const int32 Index = FMath::RoundToInt(Yaw / 90.f) + 1;
	return EStation((Index + StationCount) % StationCount);
}

void ABridgePawn::ApplyView()
{
	SetActorRotation(FRotator(0, Yaw, 0));
	if (!Spot && MoveShare >= 1)
	{
		Camera->SetRelativeRotation(FRotator(Pitch, 0, 0));  // пока камера у предмета или в пути, её ведёт MoveToSpot
	}
}
