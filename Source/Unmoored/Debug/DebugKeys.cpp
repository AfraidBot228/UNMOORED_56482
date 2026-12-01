#include "Debug/DebugKeys.h"

#if !UE_BUILD_SHIPPING

#include "Bridge/ApproachSpot.h"
#include "Bridge/BridgePawn.h"
#include "Bridge/BridgeRoom.h"
#include "Bridge/BridgeShapes.h"
#include "Bridge/PortholeGlimpse.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Containers/Ticker.h"
#include "EngineUtils.h"
#include "Cutscene/CutsceneSystem.h"
#include "Data/GameData.h"
#include "Debug/QuotaPilot.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/UnmooredPlayerController.h"
#include "Instruments/InventoryBox.h"
#include "Instruments/PowerSwitch.h"
#include "Instruments/UpgradeInstruments.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Monster/MonsterSystem.h"
#include "Power/PowerSystem.h"
#include "Radio/RadioSystem.h"
#include "Repair/RepairSystem.h"
#include "Ship/ShipState.h"
#include "Unmoored.h"
#include "UnrealClient.h"
#include "Upgrades/UpgradeSystem.h"
#include "Watch/WatchDirector.h"

namespace
{
	const double FpsLogEverySeconds = 10;
	const float FrozenTimeDilation = 0.0001f;  // меньше движок не разрешает
	const float FogSettleSeconds = 6.f;        // сколько ждать после прихода тумана, чтобы пелена проступила
	const double GlimpseAlignCos = 0.9995;     // фигура за дверью — в пределах двух градусов от иллюминатора
	const double DoorLookSeconds = 2;          // -AutoDoor: столько игровых секунд автопилот смотрит на открытую дверь, заметив её
	const float UnloadShotSettleSeconds = 0.6f;  // -UnloadTour: столько настоящих секунд кадр стоит до снимка и после него

	ABridgePawn* GetView(UWorld* World)
	{
		const APlayerController* Player = World->GetFirstPlayerController();
		return Player ? Cast<ABridgePawn>(Player->GetPawn()) : nullptr;
	}

	// Один кадр «игрока». Возвращает true, пока ему есть что делать.
	// StopStation — к какому посту повернуться в момент остановки (-Station вместе с -AutoStop); -1 — остаться, где стоит.
	bool AutoPlayStep(UWorld* World, bool bPlay, const FString& Stop, int32 StopStation, bool bAutoNext, float DeltaSeconds, float& FogSeconds, double& MonsterSince, double& DoorSince)
	{
		UWatchDirector* Director = World->GetSubsystem<UWatchDirector>();
		ABridgePawn* View = GetView(World);
		const auto Freeze = [World, View, StopStation]()
		{
			World->GetWorldSettings()->SetTimeDilation(FrozenTimeDilation);
			if (View && StopStation >= 0)
			{
				View->FaceStation(EStation(StopStation));
			}
			// -Approach=Door|Porthole — ещё раз в момент остановки: автопилот, поворачиваясь к постам, уводит камеру от предмета.
			FString ApproachName;
			TActorIterator<ABridgeRoom> Room(World);
			UApproachSpot* Spot = nullptr;
			if (View && Room && FParse::Value(FCommandLine::Get(), TEXT("Approach="), ApproachName))
			{
				Spot = ApproachName == TEXT("Door") ? Room->GetDoorSpot() : ApproachName == TEXT("Porthole") ? Room->GetPortholeSpot() : nullptr;
			}
			if (Spot)
			{
				View->Approach(Spot);
			}
			int32 CsvFrames = 0;
			if (FParse::Value(FCommandLine::Get(), TEXT("StopCsv="), CsvFrames))
			{
				GEngine->Exec(World, *FString::Printf(TEXT("CsvProfile Frames=%d"), CsvFrames));
			}
			return false;
		};

		// Стрела несёт поднятую находку к воронке у окна (и под итогом вахты): остановить через -StopSeconds от рычага.
		float UnloadStop = 2.5f;
		FParse::Value(FCommandLine::Get(), TEXT("StopSeconds="), UnloadStop);
		if (Stop == TEXT("Unload") && Director->IsUnloading()
			&& Director->GetUnloadShare() * World->GetGameInstance()->GetSubsystem<UGameData>()->GetBalance().WinchUnloadSeconds >= UnloadStop)
		{
			if (View)
			{
				View->FaceStation(EStation::Finds);
			}
			return Freeze();
		}
		if (Director->GetPhase() == EWatchPhase::Summary)
		{
			// На итоге ждём кнопку (итог выполненной вахты — лицом к большому монитору «Эфира») или (-AutoNext) нажимаем
			// её сами; меню и концовку не трогаем.
			AUnmooredPlayerController* Player = Cast<AUnmooredPlayerController>(World->GetFirstPlayerController());
			if (bAutoNext && Player && Player->IsSummaryShown())
			{
				Player->PressScreenButton();
			}
			else if (bPlay && View && Player && Player->IsSummaryWaiting())
			{
				View->FaceStation(EStation::Radio);
			}
			return true;
		}
		if (Stop == TEXT("Journal") && Director->GetWatchIndex() >= 2)
		{
			if (View)
			{
				View->FaceStation(EStation::Radio);  // третья вахта: большой монитор — на столе «Эфир»
			}
			return Freeze();
		}
		if (Stop == TEXT("Fog") && Director->IsCourseLost())
		{
			FogSeconds += DeltaSeconds;
			return FogSeconds < FogSettleSeconds ? true : Freeze();
		}
		if (Stop == TEXT("Rest") && Director->CanRest())
		{
			if (View)
			{
				View->FaceStation(EStation::Course);  // кнопка «Отбой» горит
			}
			return Freeze();
		}
		// Фигура или огонёк за дверью — по направлению на иллюминатор, как его видит камера сейчас. Автопилот не нужен.
		TActorIterator<APortholeGlimpse> Glimpse(World);
		TActorIterator<ABridgeRoom> Cabin(World);
		const UCameraComponent* Camera = View ? View->FindComponentByClass<UCameraComponent>() : nullptr;
		if (Stop == TEXT("Glimpse") && Glimpse && Cabin && Camera && Glimpse->GetShare() > 0)
		{
			const FVector Eye = Camera->GetComponentLocation();
			const FVector ToHole = (Cabin->GetPortholeSpot()->GetComponentLocation() - Eye).GetSafeNormal2D();
			const FVector ToWalker = (Glimpse->GetWalkerLocation() - Eye).GetSafeNormal2D();
			if (FVector::DotProduct(ToHole, ToWalker) > GlimpseAlignCos)
			{
				return Freeze();
			}
		}
		if (!bPlay)
		{
			return true;
		}
		// -WorkOnly: квоту делает автопилот, а замирает игрок сам — пока монстр рядом и когда квота выполнена, автопилот
		// ничего не трогает: шумное остаётся под током, как его оставил бы человек (задача 31).
		const bool bWorkOnly = FParse::Param(FCommandLine::Get(), TEXT("WorkOnly"));
		if (!bWorkOnly || !(World->GetSubsystem<UMonsterSystem>()->IsPresent() || World->GetSubsystem<UShipState>()->IsQuotaDone()))
		{
			// Встаём лицом к нужному посту сразу, без поворота.
			const UGameData* Data = World->GetGameInstance()->GetSubsystem<UGameData>();
			const EStation Face = PilotStep(*World->GetSubsystem<UShipState>(), *World->GetSubsystem<URadioSystem>(), *World->GetSubsystem<UPowerSystem>(),
				*World->GetSubsystem<URepairSystem>(), *World->GetSubsystem<UMonsterSystem>(), *Director, *World->GetSubsystem<UUpgradeSystem>(),
				Data->GetSignals(), Data->GetBalance().HearRange, World->GetDeltaSeconds());
			if (View && View->GetStation() != Face)
			{
				View->FaceStation(Face);
			}
		}
		// -AutoDoor (задача 34): автопилот застаёт дверь открытой. Окно события открыто — он у «Курса», откуда двери не видно;
		// дверь открылась — оборачивается к ней и смотрит DoorLookSeconds; потом — снова к своему посту, и она закрывается.
		const UCutsceneSystem* Cutscene = World->GetSubsystem<UCutsceneSystem>();
		if (View && FParse::Param(FCommandLine::Get(), TEXT("AutoDoor")))
		{
			DoorSince = Cutscene->GetDoorAjar() != EDoorAjar::Seen ? -1.0 : (DoorSince < 0 ? World->GetTimeSeconds() : DoorSince);
			if (Cutscene->IsDoorWindowOpen() && !Cutscene->IsDoorAjar())
			{
				View->FaceStation(EStation::Course);
			}
			else if (Cutscene->GetDoorAjar() == EDoorAjar::Open || (DoorSince >= 0 && World->GetTimeSeconds() - DoorSince < DoorLookSeconds))
			{
				View->FaceStation(EStation::Inventory);
			}
		}

		if (Stop == TEXT("Transit") && Director->IsMoving() && Director->GetPathShare() >= 0.4f)
		{
			return Freeze();
		}
		if (Stop == TEXT("Lift") && Director->GetRopeShare() >= 0.5f)
		{
			return Freeze();
		}
		if (Stop == TEXT("Hook") && Director->GetHook() == EWinchHook::Find && Director->GetRopeShare() <= 0.01f)
		{
			return Freeze();  // находка поднята к блоку за окном, рычаг ещё не отдал её на борт
		}
		if (Stop == TEXT("Monster") && World->GetSubsystem<UMonsterSystem>()->GetState() == EMonsterState::Listen)
		{
			return Freeze();  // монстр слушает; -Station задаёт, куда смотреть в этот момент
		}
		// Монстр подходит или уходит: остановить через -StopSeconds игровых секунд от начала подхода или ухода
		// (уход фигуры длится дольше, чем у системы, — счёт идёт дальше). Мини-игры прихода: Listen — слушает в обычный
		// приход (круг тишины), Bang — ломится в дверь, Reach — тянет руку; Dread — нарастание перед приходом. Check — звон
		// первого скилл-чека у двери, Hit — его итог (с -DoorPress — какой).
		// Shift — сдвиг волны-цели во время приёма, от начала предупреждения. Final — финал ночи: таймер до рассвета, от его начала.
		const UMonsterSystem* Night = World->GetSubsystem<UMonsterSystem>();
		const EMonsterState MonsterState = Night->GetState();
		const bool bListen = MonsterState == EMonsterState::Listen;
		if ((Stop == TEXT("Approach") && MonsterState == EMonsterState::Approach) || (Stop == TEXT("Leave") && MonsterState == EMonsterState::Leave)
			|| (Stop == TEXT("Listen") && bListen && Night->GetVisitKind() == EMonsterVisit::Calm) || (Stop == TEXT("Bang") && Night->IsBanging())
			|| (Stop == TEXT("Reach") && Night->IsReaching()) || (Stop == TEXT("Dread") && Night->GetDread() > 0)
			|| (Stop == TEXT("Check") && Night->IsCheckOpen()) || (Stop == TEXT("Hit") && Night->GetStrikeCount() > 0)
			|| (Stop == TEXT("Shift") && World->GetSubsystem<URadioSystem>()->GetShiftLeft() != 0) || (Stop == TEXT("Final") && Director->IsNightFinal()))
		{
			MonsterSince = MonsterSince < 0 ? World->GetTimeSeconds() : MonsterSince;
		}
		float StopSeconds = 2.5f;
		FParse::Value(FCommandLine::Get(), TEXT("StopSeconds="), StopSeconds);
		// Удар по расписанию вахты: Strike — любой, Grip — кракен схватил судно; остановить через
		// -StopSeconds от удара (меньше нуля — замах перед ним).
		EKrakenStrike Kind = EKrakenStrike::Hull;
		const float StrikeIn = Director->GetNextStrikeIn(&Kind);
		const bool bKind = Stop == TEXT("Strike") || (Stop == TEXT("Grip") && Kind == EKrakenStrike::Grip);
		if (bKind && MonsterSince < 0 && StrikeIn >= 0 && StrikeIn < 3.f)
		{
			MonsterSince = World->GetTimeSeconds() + StrikeIn;
		}
		if (MonsterSince >= 0 && World->GetTimeSeconds() - MonsterSince >= StopSeconds)
		{
			return Freeze();
		}
		const URepairSystem* Repair = World->GetSubsystem<URepairSystem>();
		for (int32 Index = 0; Stop == TEXT("Repair") && Index < ConsumerCount; ++Index)
		{
			const ERepairStep Step = Repair->GetStep(EConsumer(Index));
			TActorIterator<ABridgeRoom> Room(World);
			if ((Step == ERepairStep::Fuse || Step == ERepairStep::Wire) && View && Room)
			{
				// Щиток открыт, неисправность видна: камера подходит к нему, как после щелчка.
				const EStation Stations[ConsumerCount] = { EStation::Inventory, EStation::Radio, EStation::Course, EStation::Finds };  // порядок — как в EConsumer
				View->FaceStation(Stations[Index]);
				View->Approach(Room->GetHatchSpot(Stations[Index]));
				return Freeze();
			}
		}
		return true;
	}
}

void StartDebugKeysFromCommandLine(UWorld* World)
{
	const TCHAR* CommandLine = FCommandLine::Get();
	URadioSystem* Radio = World->GetSubsystem<URadioSystem>();
	UPowerSystem* Power = World->GetSubsystem<UPowerSystem>();

	FString StationName;
	int32 StopStation = -1;
	ABridgePawn* View = GetView(World);
	if (View && FParse::Value(CommandLine, TEXT("Station="), StationName))
	{
		const TCHAR* Names[StationCount] = { TEXT("Radio"), TEXT("Course"), TEXT("Finds"), TEXT("Inventory") };
		for (int32 Index = 0; Index < StationCount; ++Index)
		{
			if (StationName == Names[Index])
			{
				View->FaceStation(EStation(Index));
				StopStation = Index;
			}
		}
	}

	// -CloseUp=<X>,<Y>,<угол>: крупный план — камера каждый кадр смотрит на точку панели поста, к которому повёрнут игрок
	// (X вверх, Y вправо, см), с этим углом обзора. Каждый кадр — потому что автопилот и остановка поворачивают взгляд к посту.
	FString CloseUp;
	TArray<FString> CloseUpParts;
	if (View && FParse::Value(CommandLine, TEXT("CloseUp="), CloseUp, false) && CloseUp.ParseIntoArray(CloseUpParts, TEXT(",")) == 3)
	{
		const FVector Point(FCString::Atod(*CloseUpParts[0]), FCString::Atod(*CloseUpParts[1]), 0);
		const float Fov = FCString::Atof(*CloseUpParts[2]);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(View, [View, Point, Fov](float)
		{
			TActorIterator<ABridgeRoom> Room(View->GetWorld());
			UCameraComponent* Camera = View->FindComponentByClass<UCameraComponent>();
			if (Room && Camera)
			{
				const FVector Target = Room->GetPanelRoot(View->GetStation())->GetComponentTransform().TransformPosition(Point);
				Camera->SetWorldRotation((Target - Camera->GetComponentLocation()).Rotation());
				Camera->SetFieldOfView(Fov);
			}
			return true;
		}));
	}

	// -Outside=<X>,<Y>,<Z>,<угол>,<TX>,<TY>,<TZ>: камера снаружи — в точке (оси кабины, см) смотрит на точку T. Вид снаружи
	// у пешки тот же, что у главного меню (SetOutsideView): его не перебивает и сцена, которая ведёт взгляд.
	FString Outside;
	TArray<FString> OutsideParts;
	if (View && FParse::Value(CommandLine, TEXT("Outside="), Outside, false) && Outside.ParseIntoArray(OutsideParts, TEXT(",")) == 7)
	{
		const FVector Eye(FCString::Atod(*OutsideParts[0]), FCString::Atod(*OutsideParts[1]), FCString::Atod(*OutsideParts[2]));
		const FVector Target(FCString::Atod(*OutsideParts[4]), FCString::Atod(*OutsideParts[5]), FCString::Atod(*OutsideParts[6]));
		const float Fov = FCString::Atof(*OutsideParts[3]);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(View, [View, Eye, Target, Fov](float)
		{
			View->SetOutsideView(FTransform((Target - Eye).Rotation(), Eye), Fov, 0.f);
			return true;
		}));
	}

	// -Approach=Door|Porthole|LightSwitch|Hatch|Socket: камера сразу подходит к предмету, как после щелчка по нему.
	// Hatch — щиток под столом поста, к которому повёрнут игрок (-Station).
	FString ApproachName;
	TActorIterator<ABridgeRoom> ApproachRoom(World);
	if (View && ApproachRoom && FParse::Value(CommandLine, TEXT("Approach="), ApproachName))
	{
		UApproachSpot* Spot = ApproachName == TEXT("Door") ? ApproachRoom->GetDoorSpot()
			: ApproachName == TEXT("Porthole") ? ApproachRoom->GetPortholeSpot()
			: ApproachName == TEXT("LightSwitch") ? ApproachRoom->GetLightSwitchSpot()
			: ApproachName == TEXT("Hatch") ? ApproachRoom->GetHatchSpot(View->GetStation())
			: ApproachName == TEXT("Socket") && TActorIterator<AUpgradeSocket>(World) ? TActorIterator<AUpgradeSocket>(World)->GetSpot() : nullptr;
		if (Spot)
		{
			View->Approach(Spot);
		}
	}

	// -Finds=<число вахт>: все находки стольких первых вахт; просто -Finds — одной.
	int32 FindWatches = FParse::Param(CommandLine, TEXT("Finds")) ? 1 : 0;
	FParse::Value(CommandLine, TEXT("Finds="), FindWatches);
	const TArray<FWatchData>& Watches = World->GetGameInstance()->GetSubsystem<UGameData>()->GetWatches();
	for (int32 Index = 0; Index < FMath::Min(FindWatches, Watches.Num()); ++Index)
	{
		for (const FRouteData& Route : Watches[Index].Routes)
		{
			if (!Route.FindText.IsEmpty())
			{
				World->GetSubsystem<UShipState>()->AddFind({ Route.FindText, Route.FindId });
			}
		}
	}

	int32 Watch = 0;
	if (FParse::Value(CommandLine, TEXT("Watch="), Watch))
	{
		World->GetSubsystem<UWatchDirector>()->StartWatch(Watch - 1);
	}
	// -Visit=<номер>: ночь начинается с этого прихода (с нуля), первый приход — через FirstVisitSeconds.
	int32 Visit = 0;
	if (FParse::Value(CommandLine, TEXT("Visit="), Visit))
	{
		World->GetSubsystem<UMonsterSystem>()->StartFromVisit(Visit);
	}
	// -OpenDoor: событие «дверь открыта» (задача 34) ждёт с этой же вахты. Окно — после предпоследнего прихода: с -Visit=<число
	// приходов ночи − 1> оно наступит после первого же, с -Visit=99 монстр не придёт вовсе — ждать только DoorAjarAfterSeconds.
	if (FParse::Param(CommandLine, TEXT("OpenDoor")))
	{
		World->GetSubsystem<UCutsceneSystem>()->SetDoorNight(World->GetSubsystem<UWatchDirector>()->GetWatchIndex());
	}
	// -Sighting=<место>: существо на палубе (задача 33) в эту вахту, сразу после побудки, на этом месте (даже на виду; −1 — где
	// обычно: там, куда игрок вот-вот посмотрит); -SightingLoop — рассыпалось, и снова (замер частоты кадров);
	// -SightingSeconds=<с> — остановить время через столько секунд после начала рассыпания (меньше нуля — до него, пока оно
	// стоит увиденное).
	int32 SightingPlace = INDEX_NONE;
	UCutsceneSystem* Sighting = World->GetSubsystem<UCutsceneSystem>();
	if (FParse::Value(CommandLine, TEXT("Sighting="), SightingPlace))
	{
		Sighting->ForceSighting(SightingPlace);
		if (FParse::Param(CommandLine, TEXT("SightingLoop")))
		{
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Sighting, [Sighting, SightingPlace](float)
			{
				if (Sighting->GetSighting() == ESighting::Over)
				{
					Sighting->ForceSighting(SightingPlace);
				}
				return true;
			}));
		}
	}
	// -Sweep=<доля>: взгляд всё время поворачивается вправо с этой долей полной скорости (меньше нуля — влево), как с зажатой
	// клавишей; время остановлено — и он стоит. Так существо на палубе появляется само, где обычно (-Sighting=-1).
	float Sweep = 0;
	if (View && FParse::Value(CommandLine, TEXT("Sweep="), Sweep))
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(View, [View, Sweep](float)
		{
			View->Look(FVector2D(Sweep, 0), View->GetWorld()->GetDeltaSeconds());
			return true;
		}));
	}
	// -ChooseAt=<секунды>: в финале (-Scene=finale) в этот миг сцены, глядя на существо у окна «Находок», взять его за руку —
	// концовка «Бесконечность», как от щелчка (с -NoSave ничего не пишется); -ChooseSeconds=<с> — остановить время через
	// столько секунд после выбора.
	float ChooseAt = -1;
	if (FParse::Value(CommandLine, TEXT("ChooseAt="), ChooseAt))
	{
		float ChooseStop = -1;
		FParse::Value(CommandLine, TEXT("ChooseSeconds="), ChooseStop);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Sighting, [World, Sighting, ChooseAt, ChooseStop, Chosen = -1.0](float) mutable
		{
			AUnmooredPlayerController* Player = Cast<AUnmooredPlayerController>(World->GetFirstPlayerController());
			if (Chosen < 0 && Player && Sighting->IsPlaying() && Sighting->GetSceneTime() >= ChooseAt)
			{
				if (ABridgePawn* Eyes = Cast<ABridgePawn>(Player->GetPawn()))
				{
					Eyes->FaceStation(EStation::Finds);  // как игрок, который смотрит на существо у окна «Находок», беря его за руку
				}
				Player->ChooseEnding(TEXT("infinity"));
				Chosen = World->GetTimeSeconds();
			}
			if (Chosen >= 0 && ChooseStop >= 0 && World->GetTimeSeconds() - Chosen >= ChooseStop)
			{
				World->GetWorldSettings()->SetTimeDilation(FrozenTimeDilation);
				return false;
			}
			return Chosen < 0 || ChooseStop >= 0;
		}));
	}
	float SightingStop = 0;
	if (FParse::Value(CommandLine, TEXT("SightingSeconds="), SightingStop))
	{
		const float Beat = World->GetGameInstance()->GetSubsystem<UGameData>()->GetBalance().Sighting.BeatSeconds;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Sighting, [World, Sighting, SightingStop, Beat](float)
		{
			const bool bAt = SightingStop >= 0 ? Sighting->GetSighting() == ESighting::Crumbling && Sighting->GetSightingTime() >= SightingStop
				: Sighting->GetSighting() == ESighting::Seen && Sighting->GetSightingTime() >= Beat + SightingStop;
			if (bAt)
			{
				World->GetWorldSettings()->SetTimeDilation(FrozenTimeDilation);
			}
			return !bAt;
		}));
	}
	if (FParse::Param(CommandLine, TEXT("LightOff")))
	{
		Power->SetPowered(EConsumer::Light, false);
	}
	if (FParse::Param(CommandLine, TEXT("RadioOff")))
	{
		Power->SetPowered(EConsumer::Radio, false);
	}
	if (FParse::Param(CommandLine, TEXT("RadioOn")))
	{
		Power->SetPowered(EConsumer::Radio, true);
	}
	// -SwitchAt=<секунды> (задача 48): через столько игровых секунд от начала подхода монстра — щелчок по тумблеру того шумного,
	// что он слышит, как мышью (кадры без мыши: игрок повернулся к тумблеру и выключил его). Один раз.
	float SwitchAt = -1;
	if (FParse::Value(CommandLine, TEXT("SwitchAt="), SwitchAt))
	{
		UMonsterSystem* Monster = World->GetSubsystem<UMonsterSystem>();
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Monster, [World, Monster, SwitchAt, bSeen = false](float) mutable
		{
			if (Monster->GetState() != EMonsterState::Approach)
			{
				return true;
			}
			if (!bSeen)
			{
				bSeen = true;
				UE_LOG(LogUnmoored, Display, TEXT("SwitchAt: approach"));  // кадры ловят эту строку
			}
			EConsumer Loud = EConsumer::Light;
			if (Monster->GetStateSeconds() < SwitchAt || !Monster->GetLoudDevice(Loud))
			{
				return true;
			}
			for (TActorIterator<APowerSwitch> Switch(World); Switch; ++Switch)
			{
				if (Switch->Consumer == Loud)
				{
					if (Switch->ShowPress(true))
					{
						Monster->OnClick();
					}
					Switch->Pressed();
					Switch->ShowPress(false);
					Switch->Released();
					UE_LOG(LogUnmoored, Display, TEXT("SwitchAt: pressed %s"), *Switch->GetName());
				}
			}
			return false;
		}));
	}
	// -Break=Light|Radio|Engine|Winch: прибор сломан сразу, как от поломки по расписанию.
	FString BreakName;
	if (FParse::Value(CommandLine, TEXT("Break="), BreakName))
	{
		const TCHAR* Consumers[ConsumerCount] = { TEXT("Light"), TEXT("Radio"), TEXT("Engine"), TEXT("Winch") };  // порядок — как в EConsumer
		for (int32 Index = 0; Index < ConsumerCount; ++Index)
		{
			if (BreakName == Consumers[Index])
			{
				World->GetSubsystem<UShipState>()->Break(EConsumer(Index));
			}
		}
	}
	// -FixSteps=1|2: починка щитка сама проходит шаги предохранителя, как щелчками (кадры целого, вынутого и заменённого).
	int32 FixSteps = 0;
	if (FParse::Value(CommandLine, TEXT("FixSteps="), FixSteps))
	{
		URepairSystem* Repair = World->GetSubsystem<URepairSystem>();
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Repair, [Repair, FixSteps](float)
		{
			for (int32 Index = 0; Index < ConsumerCount; ++Index)
			{
				const EConsumer Consumer = EConsumer(Index);
				if (Repair->GetStep(Consumer) == ERepairStep::Fuse)
				{
					Repair->PullFuse(Consumer, Repair->GetBadPart(Consumer));
				}
				else if (Repair->GetStep(Consumer) == ERepairStep::Spare && FixSteps >= 2)
				{
					Repair->InsertSpare(Consumer);
				}
			}
			return true;
		}));
	}
	// -Box: ящик «Инвентаря» открыт, как после рычага.
	TActorIterator<AInventoryBox> Box(World);
	if (Box && FParse::Param(CommandLine, TEXT("Box")))
	{
		Box->Pressed();
	}
	// -Approach=Box: камера у ящика (вместе с -Box). -Inspect=<id>: вещь с этим Id из items.json у глаз, как после
	// щелчка по ней, — как только ящик открылся (вместе с -Finds, -Box и -Approach=Box).
	if (Box && View && FParse::Value(CommandLine, TEXT("Approach="), ApproachName) && ApproachName == TEXT("Box"))
	{
		View->Approach(Box->GetSpot());
	}
	// -Carry (вместе с -Inspect=<id детали>): деталь, взятая из ящика, унесена в руке — камера в центре, как после полосы выхода.
	FString InspectId;
	if (Box && FParse::Value(CommandLine, TEXT("Inspect="), InspectId))
	{
		AInventoryBox* Shelf = *Box;
		const TWeakObjectPtr<ABridgePawn> Carrier = FParse::Param(CommandLine, TEXT("Carry")) ? View : nullptr;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Shelf, [Shelf, InspectId, Carrier](float)
		{
			if (Shelf->GetMotion() < 2)
			{
				return true;  // ящик ещё открывается
			}
			Shelf->Inspect(Shelf->FindItem(InspectId));
			if (Carrier.IsValid())
			{
				Carrier->Return();
			}
			return false;
		}));
	}
	// -InspectTour=<секунды> (вместе с -Finds=10, -Box и -Approach=Box): каждая вещь из items.json по очереди у глаз в четырёх
	// положениях — как лежала (0), на четверть оборота вокруг вертикали кадра (1, бок), на пол-оборота (2, обратная
	// сторона) и на четверть оборота верхом от глаз (3, другой бок), каждое — столько настоящих секунд. В каждом положении
	// снимок, как по F9: Saved/Screenshots/<платформа>/inspect_<Id>_<положение>.png.
	float TourSeconds = 0;
	if (Box && FParse::Value(CommandLine, TEXT("InspectTour="), TourSeconds))
	{
		AInventoryBox* Shelf = *Box;
		TArray<FString> Ids;
		for (const FItemData& Item : World->GetGameInstance()->GetSubsystem<UGameData>()->GetItems())
		{
			Ids.Add(Item.Id);
		}
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Shelf, [Shelf, Ids, TourSeconds, Next = 0, Clock = 0.f, bShot = true](float Delta) mutable
		{
			if (Shelf->GetMotion() < 2)
			{
				return true;  // ящик ещё открывается
			}
			Clock += Delta;
			const int32 Item = (Next - 1) / 4;
			const int32 Pose = (Next - 1) % 4;
			if (!bShot && Clock >= TourSeconds * 0.7f)
			{
				FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("inspect_%s_%d"), *Ids[Item], Pose), true, false);
				bShot = true;
			}
			if (Next > 0 && Clock < TourSeconds)
			{
				return true;
			}
			if (Next == Ids.Num() * 4)
			{
				UE_LOG(LogUnmoored, Display, TEXT("Inspect: tour done"));
				return false;
			}
			const int32 NewPose = Next % 4;
			if (NewPose == 0)
			{
				Shelf->Inspect(Shelf->FindItem(Ids[Next / 4]));
			}
			else if (NewPose < 3)
			{
				Shelf->Turn(FVector2D(-0.25, 0));  // ещё четверть оборота вокруг вертикали кадра
			}
			else
			{
				Shelf->Turn(FVector2D(0.5, 0));    // назад к тому, как лежала,
				Shelf->Turn(FVector2D(0, 0.25));   // и верхом от глаз
			}
			UE_LOG(LogUnmoored, Display, TEXT("Inspect: %s pose %d"), *Ids[Next / 4], NewPose);
			++Next;
			Clock = 0;
			bShot = false;
			return true;
		}));
	}
	// -UnloadTour=<с>,<с>,…: кадры входа находки в воронку за один запуск. В эти секунды от рычага (первая находка, которую
	// стрела несёт к воронке) время встаёт, через UnloadShotSettleSeconds настоящего времени снимается кадр, как по F9
	// (Saved/Screenshots/<платформа>/unload_<номер>.png), потом время идёт дальше со скоростью -Speed.
	FString UnloadTour;
	TArray<FString> UnloadMoments;
	if (FParse::Value(CommandLine, TEXT("UnloadTour="), UnloadTour, false) && UnloadTour.ParseIntoArray(UnloadMoments, TEXT(",")) > 0)
	{
		UWatchDirector* Director = World->GetSubsystem<UWatchDirector>();
		const float UnloadSeconds = World->GetGameInstance()->GetSubsystem<UGameData>()->GetBalance().WinchUnloadSeconds;
		float TourSpeed = 1;
		FParse::Value(CommandLine, TEXT("Speed="), TourSpeed);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Director, [World, Director, UnloadMoments, UnloadSeconds, TourSpeed, Next = 0, Held = -1.f](float Delta) mutable
		{
			if (Held >= 0)
			{
				const float Before = Held;
				Held += Delta;
				if (Before < UnloadShotSettleSeconds && Held >= UnloadShotSettleSeconds)
				{
					FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("unload_%02d"), Next), true, false);
					UE_LOG(LogUnmoored, Display, TEXT("Unload: shot %d at %s s"), Next, *UnloadMoments[Next]);
				}
				if (Held >= 2 * UnloadShotSettleSeconds)
				{
					World->GetWorldSettings()->SetTimeDilation(TourSpeed);
					Held = -1;
					++Next;
				}
				return true;
			}
			if (Next >= UnloadMoments.Num())
			{
				UE_LOG(LogUnmoored, Display, TEXT("Unload: tour done"));
				return false;
			}
			if (Director->IsUnloading() && Director->GetUnloadShare() * UnloadSeconds >= FCString::Atof(*UnloadMoments[Next]))
			{
				World->GetWorldSettings()->SetTimeDilation(FrozenTimeDilation);
				Held = 0;
			}
			return true;
		}));
	}
	// -ShowHits: невидимые фигуры, которые ловят щелчок (AddHitBox приборов, пластина стука, коробки щитков), видны
	// пурпурными: кадр с ними рядом с обычным показывает, совпадает ли область щелчка с видимым прибором.
	if (FParse::Param(CommandLine, TEXT("ShowHits")))
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Radio, [World](float)
		{
			for (TActorIterator<AActor> Actor(World); Actor; ++Actor)
			{
				const bool bHiddenActor = Actor->IsHidden() && Actor->GetActorEnableCollision();  // пластина стука
				for (UStaticMeshComponent* Shape : TInlineComponentArray<UStaticMeshComponent*>(*Actor))
				{
					if ((!Shape->IsVisible() || bHiddenActor) && Shape->IsQueryCollisionEnabled())
					{
						Shape->SetVisibility(true);
						SetBasicShapeColor(Shape, FLinearColor(1, 0, 1));
						Actor->SetActorHiddenInGame(false);
					}
				}
			}
			return false;
		}), 2.f);
	}
	float Charge = 0;
	if (FParse::Value(CommandLine, TEXT("Charge="), Charge))
	{
		UShipState* Ship = World->GetSubsystem<UShipState>();
		Ship->SpendCharge(EConsumer::Light, Ship->GetCharge() - Charge);
	}

	// Средняя частота кадров с начала игры: кадры и настоящие секунды, без замедления и ускорения времени.
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Radio, [Frames = 0, Seconds = 0.0, Logged = 0.0](float DeltaSeconds) mutable
	{
		++Frames;
		Seconds += DeltaSeconds;
		if (Seconds - Logged >= FpsLogEverySeconds)
		{
			Logged = Seconds;
			UE_LOG(LogUnmoored, Display, TEXT("Fps: average %.1f over %.0f s (%d frames)"), Frames / Seconds, Seconds, Frames);
		}
		return true;
	}));
	float Speed = 1;
	if (FParse::Value(CommandLine, TEXT("Speed="), Speed))
	{
		World->GetWorldSettings()->SetTimeDilation(Speed);
	}

	// Тикеры живут, пока жива система: вместе с миром они отключатся сами.
	float Position = 0;
	if (FParse::Value(CommandLine, TEXT("HoldSignal="), Position))
	{
		// Ручки поворачиваются не быстрее своего предела: длина волны идёт к делению, пока сигнал не слышно, потом обе — за ним.
		// -Detune=<деления>: обе ручки держатся на столько делений в стороне от сигнала — волна неровная, приём не идёт.
		// -HoldAmplitude=<деление>: ручка амплитуды стоит на этом делении — у сигнала своя цель, и приём ждёт её (задача 47).
		// Вахта начинается с выключенным приёмником: ключ сам включает его тумблер.
		float Detune = 0;
		FParse::Value(CommandLine, TEXT("Detune="), Detune);
		float HoldAmplitude = -1;
		FParse::Value(CommandLine, TEXT("HoldAmplitude="), HoldAmplitude);
		const UShipState* Ship = World->GetSubsystem<UShipState>();
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Radio, [Radio, Power, Ship, Position, Detune, HoldAmplitude](float)
		{
			if (Ship->IsWatchActive() && !Ship->IsPowered(EConsumer::Radio))
			{
				Power->SetPowered(EConsumer::Radio, true);
			}
			const bool bHeard = Radio->GetClarity() > 0;
			Radio->MoveKnob(bHeard ? Detune - Radio->GetSignalOffset() : Position - Radio->GetKnobPosition());
			Radio->TurnKnob(ERadioKnob::Amplitude, HoldAmplitude >= 0 ? HoldAmplitude - Radio->GetKnobPosition(ERadioKnob::Amplitude)
				: Detune - Radio->GetSignalOffset(ERadioKnob::Amplitude));
			return true;
		}));
	}

	// -Scene=<id>: сыграть сцену сразу; -SceneSeconds=<секунды> — остановить время на этом месте сцены: этой, пробуждения,
	// которое начинает ключ -Opening, или первой, что заиграет сама (финал после погони: -Watch=10 -AutoPlay -AutoNext);
	// с -StopScene=<id> — только этой.
	FString SceneId;
	UCutsceneSystem* Cutscene = World->GetSubsystem<UCutsceneSystem>();
	const bool bScene = FParse::Value(CommandLine, TEXT("Scene="), SceneId);
	if (bScene)
	{
		Cutscene->Play(SceneId, View ? View->GetYaw() : 0.f, View ? View->GetPitch() : 0.f);
	}
	float StopAt = -1;
	FString StopScene;
	FParse::Value(CommandLine, TEXT("SceneSeconds="), StopAt);
	FParse::Value(CommandLine, TEXT("StopScene="), StopScene);
	if (StopAt >= 0)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Cutscene, [World, Cutscene, StopAt, StopScene](float)
		{
			if (Cutscene->IsPlaying() && Cutscene->GetSceneTime() >= StopAt && (StopScene.IsEmpty() || Cutscene->GetSceneId() == StopScene))
			{
				World->GetWorldSettings()->SetTimeDilation(FrozenTimeDilation);
				return false;
			}
			return true;
		}));
	}

	// -AutoPlay: значение после знака равенства (из прежних команд) ничего не меняет.
	FString PlayValue;
	FString Stop;
	const bool bPlay = FParse::Param(CommandLine, TEXT("AutoPlay")) || FParse::Value(CommandLine, TEXT("AutoPlay="), PlayValue);
	FParse::Value(CommandLine, TEXT("AutoStop="), Stop);
	const bool bAutoNext = FParse::Param(CommandLine, TEXT("AutoNext"));
	// -DoorPress: что автопилот выбивает у двери — кадры итогов скилл-чека.
	FString DoorPress;
	if (FParse::Value(CommandLine, TEXT("DoorPress="), DoorPress))
	{
		SetPilotDoorAim(DoorPress == TEXT("Good") ? ECheckResult::Good : (DoorPress == TEXT("Miss") ? ECheckResult::Miss
			: (DoorPress == TEXT("None") ? ECheckResult::None : ECheckResult::Great)));
	}
	if (bPlay || !Stop.IsEmpty())
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(Radio, [World, bPlay, Stop, StopStation, bAutoNext, FogSeconds = 0.f, MonsterSince = -1.0, DoorSince = -1.0](float DeltaSeconds) mutable
		{
			return AutoPlayStep(World, bPlay, Stop, StopStation, bAutoNext, DeltaSeconds, FogSeconds, MonsterSince, DoorSince);
		}));
	}
}

#endif
