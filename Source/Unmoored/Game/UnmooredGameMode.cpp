#include "Game/UnmooredGameMode.h"

#include "Bridge/ApproachSpot.h"
#include "Bridge/BridgePawn.h"
#include "Bridge/BridgeRoom.h"
#include "Bridge/BridgeWindow.h"
#include "Bridge/KrakenParts.h"
#include "Bridge/MonsterFigure.h"
#include "Bridge/PortholeGlimpse.h"
#include "Bridge/Stage.h"
#include "Bridge/WhaleChase.h"
#include "Cutscene/CutsceneSystem.h"
#include "Bridge/Ocean.h"
#include "Bridge/SeaView.h"
#include "Bridge/ShipExterior.h"
#include "Data/GameData.h"
#include "Debug/DebugKeys.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/UnmooredPlayerController.h"
#include "Instruments/ChargeGauge.h"
#include "Instruments/ChoiceTarget.h"
#include "Instruments/CourseScreen.h"
#include "Instruments/DoorBolt.h"
#include "Instruments/HelmControls.h"
#include "Instruments/IgnitionKey.h"
#include "Instruments/InventoryBox.h"
#include "Instruments/NoteSheet.h"
#include "Instruments/PowerSwitch.h"
#include "Instruments/RadioKnob.h"
#include "Instruments/RadioScreens.h"
#include "Instruments/RepairPanel.h"
#include "Instruments/TaskMonitor.h"
#include "Instruments/UpgradeInstruments.h"
#include "Instruments/WatchGauges.h"
#include "Instruments/WinchControls.h"
#include "Game/ProgressSave.h"
#include "Menu/MenuStage.h"
#include "Menu/PauseDevice.h"
#include "Menu/MenuVoyage.h"
#include "Monster/MonsterSystem.h"
#include "Note/NoteSystem.h"
#include "Power/PowerSystem.h"
#include "Radio/RadioSystem.h"
#include "Repair/RepairSystem.h"
#include "Ship/ShipState.h"
#include "Sound/CabinSound.h"
#include "Unmoored.h"
#include "Upgrades/UpgradeSystem.h"
#include "Watch/WatchDirector.h"

namespace
{
	// Тумблер питания стоит на том посту, которому нужен потребитель. Порядок — как в EStation.
	// У двигателя тумблера нет: его питание — ключ зажигания на посту «Курс».
	const EConsumer StationConsumers[StationCount] = { EConsumer::Radio, EConsumer::Engine, EConsumer::Winch, EConsumer::Light };

	// Окно есть у трёх постов.
	const EStation WindowStations[] = { EStation::Radio, EStation::Course, EStation::Finds };
	const EStation WiperStation = EStation::Course;  // щётки очистителя — на переднем окне, кнопка — на том же посту

	// Записка (повторная игра): на панели «Курса» места нет, поэтому лист приклеен изнутри к левому стеклу переднего окна,
	// в нижний правый угол. Оси поста «Курс»: X — к окну, Y — вправо, Z — вверх (стена — X 190).
	const FVector NoteCenter(189, -72, 128);       // середина листа: низ — над кромкой стола, иначе стол его закрывает
	const FVector2D NotePaperCenter(22, -34);      // середина листа в осях ANoteSheet (PaperCenter в NoteSheet.cpp)
	const double NoteScale = 0.8;
	const double NoteTiltDegrees = -3;             // приклеен чуть косо
	const FVector NoteEye(0, 0, 36);               // подход камеры: глаз перед листом, в осях листа (с его масштабом — 29 см)
}

AUnmooredGameMode::AUnmooredGameMode()
{
	DefaultPawnClass = ABridgePawn::StaticClass();
	PlayerControllerClass = AUnmooredPlayerController::StaticClass();
}

void AUnmooredGameMode::StartPlay()
{
	// Карта пустая: кабина, море вокруг неё и вид из окон целиком строятся кодом.
	// BeginPlay у созданных здесь акторов сработает позже, в Super::StartPlay, поэтому их настройки можно задать сразу после создания.
	ABridgeRoom* Room = GetWorld()->SpawnActor<ABridgeRoom>();
	GetWorld()->SpawnActor<AShipExterior>()->Room = Room;  // бак, мачта и огни судна, кранцы у бортов
	GetWorld()->SpawnActor<AOcean>();
	for (const EStation Station : WindowStations)
	{
		GetWorld()->SpawnActor<ASeaView>(FVector::ZeroVector, FRotator(0, GetStationYaw(Station), 0));
		GetWorld()->SpawnActor<ABridgeWindow>(FVector::ZeroVector, FRotator(0, GetStationYaw(Station), 0))->bWiper = Station == WiperStation;
	}

	// Здесь, в одном месте, системы получают свои зависимости: данные и состояние.
	// Друг о друге системы не знают: всё общее они читают из UShipState.
	const UGameData* Data = GetGameInstance()->GetSubsystem<UGameData>();
	if (Data->IsLoaded())
	{
		UShipState* Ship = GetWorld()->GetSubsystem<UShipState>();
		GetWorld()->GetSubsystem<URadioSystem>()->Setup(Ship, Data->GetBalance(), Data->GetSignals());
		GetWorld()->GetSubsystem<UPowerSystem>()->Setup(Ship, Data->GetBalance());
		GetWorld()->GetSubsystem<UWatchDirector>()->Setup(Ship, Data->GetBalance(), Data->GetWatches());  // первую вахту начнёт главное меню
		GetWorld()->GetSubsystem<UUpgradeSystem>()->Setup(Ship, Data->GetBalance(), Data->GetUpgrades());
		GetWorld()->GetSubsystem<URepairSystem>()->Setup(Ship, Data->GetBalance());
		GetWorld()->GetSubsystem<UMonsterSystem>()->Setup(Ship, Data->GetBalance(), Data->GetWatches());
		GetWorld()->SpawnActor<AMonsterFigure>();
		GetWorld()->GetSubsystem<UCutsceneSystem>()->Setup(Ship, Data->GetScenes(), Data->GetWatches(), Data->GetBalance());
		GetWorld()->SpawnActor<AStage>();
		GetWorld()->SpawnActor<AWhaleChase>();

		// Главное меню — вид на это же судно снаружи: путь по курсу считает UMenuVoyage, показывает AMenuStage.
		GetWorld()->GetSubsystem<UMenuVoyage>()->Setup(Data->GetMenu(), GetMenuViewYaw(Data->GetSea()));
		GetWorld()->SpawnActor<AMenuStage>();
		// Меню паузы — прибор с ЖК перед камерой: собран заранее и спрятан, поднимает его клавиша Esc (контроллер игрока).
		GetWorld()->SpawnActor<APauseDevice>();

		// Записка при повторной игре: пройдена ли игра и получена ли «Бесконечность» — из сохранения.
		const UProgressSave* Progress = GetGameInstance()->GetSubsystem<UProgressSave>();
		GetWorld()->GetSubsystem<UNoteSystem>()->Setup(Ship, Data->GetNote(), Progress->HasFinished(), Progress->HasInfinity());
		GetWorld()->GetSubsystem<UWatchDirector>()->SetDifficulty(Progress->GetSettings().Difficulty);  // часы вахт — по сложности из настроек
		Room->GetDoorSpot()->Actors.Add(GetWorld()->SpawnActor<ADoorKnocker>());  // первый щелчок по двери подводит камеру, дальше — стук
		GetWorld()->SpawnActor<ADoorBolt>();  // засов: щелчок по нему не подводит камеру — его хватают сразу, между ударами
		// Ночью в иллюминаторе двери может мелькнуть фигура или огонёк, пока камера у выключателя или у иллюминатора.
		GetWorld()->SpawnActor<APortholeGlimpse>(FVector::ZeroVector, FRotator(0, GetStationYaw(EStation::Inventory), 0))->Room = Room;

		// Выбор в финале: проём открытой двери на корму — «Побег», ладонь существа у разбитого окна — «Бесконечность».
		const auto AddChoice = [this](const TCHAR* EndingId, float Yaw, float Distance, float Height, const FVector& Size, bool bShown, bool bOutline)
		{
			AChoiceTarget* Target = GetWorld()->SpawnActor<AChoiceTarget>();
			Target->EndingId = EndingId;
			Target->Yaw = Yaw;
			Target->Distance = Distance;
			Target->Height = Height;
			Target->Size = Size;
			Target->bShapeShown = bShown;
			Target->bOutline = bOutline;
		};
		AddChoice(TEXT("escape"), 180, 192, 98, FVector(2, 80, 190), false, true);  // в проёме: невидима, под курсором обводится
		// Ладонь протянутой руки существа (AStage, финал): саму ладонь показывает модель, коробка только ловит щелчок.
		// Рука тянется через разбитое окно ладонью вниз, на высоте груди — над столом «Находок».
		AddChoice(TEXT("infinity"), 85, 159, 141, FVector(30, 30, 24), !UCreatureBody::HasModel(), false);

		// Звук кабины читает состояние и системы, как приборы.
		GetWorld()->SpawnActor<ACabinSound>();

		// Прибор крепится к панели своего поста (или к своей точке на ней) и дальше считает свои координаты от неё.
		const auto MountOn = [this](USceneComponent* Place, UClass* Instrument)
		{
			AActor* Actor = GetWorld()->SpawnActor<AActor>(Instrument);
			Actor->AttachToComponent(Place, FAttachmentTransformRules::KeepRelativeTransform);
			return Actor;
		};
		const auto Mount = [Room, &MountOn](EStation Station, UClass* Instrument) { return MountOn(Room->GetPanelRoot(Station), Instrument); };

		// Раскладка постов: какой прибор где стоит.
		const TPair<EStation, UClass*> Layout[] =
		{
			{ EStation::Radio,     AProgressMonitor::StaticClass() },  // между ручками: круг расшифровки, состояние, пеленг
			{ EStation::Radio,     ATaskMonitor::StaticClass() },    // все тексты вахты: задачи, объявление, сигналы, итог
			{ EStation::Radio,     AMonitorButton::StaticClass() },  // клавиша «Дальше» на его корпусе
			{ EStation::Course,    ACourseScreen::StaticClass() },
			{ EStation::Course,    APathGauge::StaticClass() },
			{ EStation::Course,    AIgnitionKey::StaticClass() },
			{ EStation::Course,    ARestButton::StaticClass() },
			{ WiperStation,        AWiperButton::StaticClass() },
			{ EStation::Finds,     AWinchDrum::StaticClass() },
			{ EStation::Finds,     AWinchCrank::StaticClass() },
			{ EStation::Finds,     AWinchLever::StaticClass() },
			{ EStation::Inventory, AInventoryBox::StaticClass() },  // рычаг и ящик со всем поднятым
		};
		for (const TPair<EStation, UClass*>& Place : Layout)
		{
			Mount(Place.Key, Place.Value);
		}
		for (const ERadioKnob Knob : { ERadioKnob::Wave, ERadioKnob::Amplitude })
		{
			CastChecked<ARadioKnob>(Mount(EStation::Radio, ARadioKnob::StaticClass()))->Knob = Knob;
			CastChecked<ATuningScreen>(Mount(EStation::Radio, ATuningScreen::StaticClass()))->Knob = Knob;  // экран над ручкой
		}
		Mount(EStation::Course, ACourseDial::StaticClass());    // курс задаёт ручка, «Принять» — идти им
		Mount(EStation::Course, ACourseAccept::StaticClass());
		// Лист записки стоит на стекле: его X (вверх по листу) — вверх, Y — вправо, Z (к читающему) — от окна к игроку.
		const FQuat NoteTurn = FQuat(FVector::ForwardVector, FMath::DegreesToRadians(NoteTiltDegrees))
			* FMatrix(FVector::UpVector, FVector::RightVector, FVector::BackwardVector, FVector::ZeroVector).ToQuat();
		const FVector NoteOrigin = NoteCenter - NoteTurn.RotateVector(NoteScale * FVector(NotePaperCenter, 0));
		ANoteSheet* Note = GetWorld()->SpawnActor<ANoteSheet>(NoteOrigin, NoteTurn.Rotator());  // спрятан, пока записки нет
		Note->SetActorScale3D(FVector(NoteScale));
		// Лист далеко и мелкий: щелчок по нему подводит камеру, назад — полоса выхода внизу кадра.
		UApproachSpot* NoteSpot = UApproachSpot::Add(Note, Note->GetRootComponent(), FVector(NotePaperCenter, 0), FRotator::ZeroRotator, NoteEye);
		NoteSpot->Actors.Add(Note);
		MountOn(Room->GetSocketRoot(), AUpgradeSocket::StaticClass());  // гнездо для деталей — на щитке справа от двери

		// На каждом посту: колба заряда со шкалой шума, тумблер питания (у двигателя — ключ) и щиток починки прибора этого поста под столом.
		// Тумблер света — на стене у двери: первый щелчок подводит к нему камеру, второй щёлкает; уходит игрок сам — полосой выхода.
		for (int32 Index = 0; Index < StationCount; ++Index)
		{
			const EStation Station = EStation(Index);
			const EConsumer Consumer = StationConsumers[Index];
			for (UClass* Instrument : { ANoiseGauge::StaticClass(), AChargeGauge::StaticClass() })
			{
				Mount(Station, Instrument);
			}
			if (Consumer != EConsumer::Engine)
			{
				APowerSwitch* Switch = CastChecked<APowerSwitch>(MountOn(Room->GetSwitchRoot(Station), APowerSwitch::StaticClass()));
				Switch->Consumer = Consumer;
				if (Consumer == EConsumer::Light)
				{
					Room->GetLightSwitchSpot()->Actors.Add(Switch);
				}
			}
			// Щиток: дверца (первый щелчок подводит к ней камеру, и она открывается), предохранители с запасным, провода, рубильник.
			ARepairHatch* Hatch = CastChecked<ARepairHatch>(MountOn(Room->GetHatchRoot(Station), ARepairHatch::StaticClass()));
			Hatch->Consumer = Consumer;
			Hatch->Station = Station;
			Hatch->Room = Room;
			Room->GetHatchSpot(Station)->Actors.Add(Hatch);
			for (int32 Socket = ARepairFuse::SpareSocket; Socket < URepairSystem::PartCount; ++Socket)
			{
				ARepairFuse* Fuse = CastChecked<ARepairFuse>(MountOn(Room->GetHatchRoot(Station), ARepairFuse::StaticClass()));
				Fuse->Consumer = Consumer;
				Fuse->Socket = Socket;
				Hatch->Interior.Add(Fuse);
			}
			ARepairWire* Wires = CastChecked<ARepairWire>(MountOn(Room->GetHatchRoot(Station), ARepairWire::StaticClass()));
			Wires->Consumer = Consumer;
			ARepairLever* Lever = CastChecked<ARepairLever>(MountOn(Room->GetHatchRoot(Station), ARepairLever::StaticClass()));
			Lever->Consumer = Consumer;
			Hatch->Interior.Add(Wires);
			Hatch->Interior.Add(Lever);
		}
	}
	else
	{
		UE_LOG(LogUnmoored, Error, TEXT("Game data is not loaded: the panels stay empty. The reason is in the errors above."));
	}

	Super::StartPlay();

#if !UE_BUILD_SHIPPING
	if (Data->IsLoaded())
	{
		StartDebugKeysFromCommandLine(GetWorld());
	}
#endif
}
