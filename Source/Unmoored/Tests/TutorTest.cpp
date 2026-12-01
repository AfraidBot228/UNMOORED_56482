#include "Misc/AutomationTest.h"
#include "UI/Guide.h"
#include "UI/Tutor.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	// Уроки первых вахт — как в watches.json; здесь важен порядок, а не тексты.
	const TArray<ETutorStep> DayOne = { ETutorStep::Shift, ETutorStep::Leave, ETutorStep::Approach, ETutorStep::Charge, ETutorStep::RadioPower,
		ETutorStep::Amplitude, ETutorStep::Wave, ETutorStep::Decode, ETutorStep::Look, ETutorStep::Course, ETutorStep::Accept, ETutorStep::Ignition, ETutorStep::Path,
		ETutorStep::Crank, ETutorStep::Grab, ETutorStep::Hoist, ETutorStep::Aboard, ETutorStep::Rest, ETutorStep::Next };
	const TArray<ETutorStep> NightOne = { ETutorStep::Heard, ETutorStep::Passed, ETutorStep::Gaze, ETutorStep::Coming, ETutorStep::Still,
		ETutorStep::Breath, ETutorStep::Freeze, ETutorStep::Shift, ETutorStep::Night, ETutorStep::Signal, ETutorStep::LightOff, ETutorStep::LightOn, ETutorStep::Dawn };
	const TArray<ETutorStep> DayTwo = { ETutorStep::Broken, ETutorStep::Wire, ETutorStep::Fuse, ETutorStep::Spare, ETutorStep::Lever,
		ETutorStep::Install, ETutorStep::Carry, ETutorStep::Plug, ETutorStep::Wiper, ETutorStep::Box, ETutorStep::BoxItem, ETutorStep::Turn, ETutorStep::Shift };
	const TArray<ETutorStep> Notes = { ETutorStep::Breaker, ETutorStep::LowCharge, ETutorStep::Fog, ETutorStep::Midway, ETutorStep::Chase,
		ETutorStep::GazeAlways, ETutorStep::Note, ETutorStep::Glimpse, ETutorStep::Door, ETutorStep::Choice, ETutorStep::DeadAir };

	FTutorMoment MakeWork()
	{
		FTutorMoment Moment;
		Moment.Phase = EWatchPhase::Work;
		Moment.Next = ENextStep::Signal;
		Moment.LowCharge = 20;
		Moment.bPowered[int32(EConsumer::Light)] = true;
		return Moment;
	}
}

// Обучение: какой шаг показать и когда он сделан. Шаги идут по порядку уроков вахты, сделанное раньше пропускается;
// пояснения (Notes) — раньше уроков; приборы без тока и сломанные подменяют строку; шаг сам ведёт подсказку к прибору.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTutorTest, "Unmoored.UI.Tutor", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FTutorTest::RunTest(const FString& Parameters)
{
	TSet<ETutorStep> Learned;
	const auto Find = [&Learned](const TArray<ETutorStep>& Lessons, const FTutorMoment& Moment) { return FindTutorStep(Notes, Lessons, Moment, Learned); };

	// День 1 начинается лицом к «Эфиру»: монитор; камера у предмета — сначала назад полосой.
	FTutorMoment Day = MakeWork();
	Day.bCourseNeeded = true;
	Day.Station = EStation::Radio;
	TestEqual(TEXT("The first lesson is the monitor"), Find(DayOne, Day), ETutorStep::Approach);
	Day.Spot = ETutorSpot::Monitor;
	TestTrue(TEXT("Approaching the monitor is the done approach"), IsTutorStepDone(ETutorStep::Approach, Day));
	TestEqual(TEXT("At an object, the way back comes first"), Find(DayOne, Day), ETutorStep::Leave);
	Learned.Append({ ETutorStep::Approach, ETutorStep::Leave });
	Day.Spot = ETutorSpot::None;
	TestEqual(TEXT("Then the charge flask"), Find(DayOne, Day), ETutorStep::Charge);
	TestTrue(TEXT("The flask is an explanation"), GetTutorKind(ETutorStep::Charge) == ETutorKind::Info);
	Learned.Add(ETutorStep::Charge);

	// Эфир: тумблер, амплитуда (своя у каждого сигнала), длина волны, приём. Нет тока — строка о тумблере, сломан — о щитке.
	TestEqual(TEXT("The receiver switch"), Find(DayOne, Day), ETutorStep::RadioPower);
	TestEqual(TEXT("The switch step speaks for itself"), GetTutorLineStep(ETutorStep::RadioPower, Day), ETutorStep::RadioPower);
	Day.bPowered[int32(EConsumer::Radio)] = true;
	TestEqual(TEXT("Then the amplitude knob"), Find(DayOne, Day), ETutorStep::Amplitude);
	Day.bAmplitudeSet = true;
	TestEqual(TEXT("Then the wave knob"), Find(DayOne, Day), ETutorStep::Wave);
	Day.bPowered[int32(EConsumer::Radio)] = false;
	TestEqual(TEXT("An unpowered receiver turns the line into the power line"), GetTutorLineStep(ETutorStep::Wave, Day), ETutorStep::Power);
	Day.Repair[int32(EConsumer::Radio)] = ERepairStep::Closed;
	TestEqual(TEXT("A broken receiver turns the line into the repair line"), GetTutorLineStep(ETutorStep::Wave, Day), ETutorStep::Broken);
	Day.Repair[int32(EConsumer::Radio)] = ERepairStep::Fine;
	Day.bPowered[int32(EConsumer::Radio)] = true;
	Day.bReceiving = true;
	TestTrue(TEXT("Receiving is the done wave"), IsTutorStepDone(ETutorStep::Wave, Day));
	TestEqual(TEXT("Hold the wave while it decodes"), Find(DayOne, Day), ETutorStep::Decode);
	LearnDoneSteps(Notes, DayOne, Day, Learned);
	TestTrue(TEXT("Steps done ahead of time are learned quietly"), Learned.Contains(ETutorStep::RadioPower) && Learned.Contains(ETutorStep::Amplitude));
	TestFalse(TEXT("The step on screen is not learned before it is done"), Learned.Contains(ETutorStep::Decode));
	Day.bReceiving = false;
	TestEqual(TEXT("Reception stopped (the target drifted away): the wave knob again, not 'hold'"), Find(DayOne, Day), ETutorStep::Wave);
	Day.bReceiving = true;

	// Волна-цель сдвигается: пока сдвиг идёт, строка ведёт ручку за ней — поверх голоса в эфире, на каждый сдвиг.
	Day.bShift = true;
	Day.bReceiving = false;
	TestEqual(TEXT("A shift of the target comes before holding the wave"), Find(DayOne, Day), ETutorStep::Shift);
	TestTrue(TEXT("A shift is a state: shown on every shift, even over the voice on air"), GetTutorKind(ETutorStep::Shift) == ETutorKind::State);
	Day.bShift = false;
	Day.bReceiving = true;
	TestEqual(TEXT("Without a shift the wave is held again"), Find(DayOne, Day), ETutorStep::Decode);
	Day.bSignalsDone = true;
	Day.bReceiving = false;

	// Сигнал принят, других в эфире нет: на экранах помехи — пояснение один раз, раньше уроков.
	Day.bAirEmpty = true;
	TestEqual(TEXT("Dead air is explained once the signal is in"), Find(DayOne, Day), ETutorStep::DeadAir);
	TestTrue(TEXT("Dead air is an explanation"), GetTutorKind(ETutorStep::DeadAir) == ETutorKind::Info);
	Learned.Add(ETutorStep::DeadAir);

	// Осмотр: курсором у края кадра — к «Курсу». Курс, ключ, путь; лебёдка: вниз, захват, вверх, на борт; «Отбой» и «Дальше».
	TestEqual(TEXT("Then look around to Course"), Find(DayOne, Day), ETutorStep::Look);
	Day.Station = EStation::Course;
	LearnDoneSteps(Notes, DayOne, Day, Learned);
	Day.Station = EStation::Radio;
	TestEqual(TEXT("Looking around does not come back once done"), Find(DayOne, Day), ETutorStep::Course);
	TestEqual(TEXT("The course dial onto the bearing"), Find(DayOne, Day), ETutorStep::Course);
	Day.bDialOnCourse = true;
	TestEqual(TEXT("The dial is on the bearing: Accept"), Find(DayOne, Day), ETutorStep::Accept);
	Day.bDialOnCourse = false;
	TestEqual(TEXT("The dial left the bearing before Accept: the dial again"), Find(DayOne, Day), ETutorStep::Course);
	Day.bDialOnCourse = true;
	Day.bCourseChosen = true;
	TestEqual(TEXT("The ignition key"), Find(DayOne, Day), ETutorStep::Ignition);
	TestEqual(TEXT("The key is the engine's power: no power line for it"), GetTutorLineStep(ETutorStep::Ignition, Day), ETutorStep::Ignition);
	Day.RopeShare = 0.3f;
	TestEqual(TEXT("With the rope overboard the ship does not go: no key line, the monitor asks to reel in"), Find(DayOne, Day), ETutorStep::None);
	Day.RopeShare = 0;
	Day.bTripped = true;
	TestEqual(TEXT("A tripped breaker locks the key: the line asks to wait for the charge"), GetTutorLineStep(ETutorStep::Ignition, Day), ETutorStep::Breaker);
	Day.bTripped = false;
	Day.bMoving = true;
	TestEqual(TEXT("Under way, the path"), Find(DayOne, Day), ETutorStep::Path);
	Learned.Append({ ETutorStep::Decode, ETutorStep::Accept, ETutorStep::Ignition });
	Day.bMoving = false;
	Day.bArrived = true;
	Day.bCourseNeeded = false;
	Day.bCanLift = true;
	Learned.Add(ETutorStep::Path);
	TestEqual(TEXT("At the find, the crank"), Find(DayOne, Day), ETutorStep::Crank);
	Day.RopeShare = 1;
	TestEqual(TEXT("At the bottom, the grab lever"), Find(DayOne, Day), ETutorStep::Grab);
	Day.Hook = EWinchHook::Find;
	Learned.Append({ ETutorStep::Crank, ETutorStep::Grab });
	TestEqual(TEXT("With the find, up"), Find(DayOne, Day), ETutorStep::Hoist);
	Day.RopeShare = 0;
	TestEqual(TEXT("At the top, the lever again"), Find(DayOne, Day), ETutorStep::Aboard);
	Learned.Append({ ETutorStep::Hoist, ETutorStep::Aboard });
	Day.Hook = EWinchHook::Open;
	Day.bCanLift = false;
	Day.bLiftsDone = true;
	Day.Next = ENextStep::Rest;
	TestEqual(TEXT("The day ends with lights out"), Find(DayOne, Day), ETutorStep::Rest);
	Learned.Add(ETutorStep::Rest);
	Day.Phase = EWatchPhase::Summary;
	Day.Next = ENextStep::None;
	Day.bSummaryWaiting = true;
	TestEqual(TEXT("The summary waits for the next key"), Find(DayOne, Day), ETutorStep::Next);

	// Ночь 1, учение: шаги — по приходам монстра; пока его нет — пояснение, сигнал, свет.
	FTutorMoment Night = MakeWork();
	Night.GazeFromVisit = 2;
	TestEqual(TEXT("The night starts with the drill note"), Find(NightOne, Night), ETutorStep::Night);
	Learned.Add(ETutorStep::Night);
	TestEqual(TEXT("Then the night's signal"), Find(NightOne, Night), ETutorStep::Signal);
	// Задача 23: строка о питании прятала задачу ночи — новичок, выключивший приёмник от монстра, не узнавал, зачем он.
	TestEqual(TEXT("The radio is off: the line still names the night's task (the switch pulses as a hint)"), GetTutorLineStep(ETutorStep::Signal, Night), ETutorStep::Signal);
	TestEqual(TEXT("Other radio steps without power still ask for power"), GetTutorLineStep(ETutorStep::Wave, Night), ETutorStep::Power);
	Night.Monster = EMonsterState::Approach;
	TestEqual(TEXT("He approaches: power down, let go"), Find(NightOne, Night), ETutorStep::Coming);
	Night.Monster = EMonsterState::Listen;
	TestEqual(TEXT("First visit: keep the mouse still"), Find(NightOne, Night), ETutorStep::Still);
	Night.Visit = 1;
	TestEqual(TEXT("Second visit: hold the breath"), Find(NightOne, Night), ETutorStep::Breath);
	Night.Visit = 2;
	Night.bSensesGaze = true;
	TestEqual(TEXT("Third visit: he senses the gaze"), Find(NightOne, Night), ETutorStep::Gaze);
	Night.Monster = EMonsterState::Approach;
	TestEqual(TEXT("The gaze lesson starts while he approaches"), Find(NightOne, Night), ETutorStep::Gaze);
	Night.Monster = EMonsterState::Listen;
	Night.Visit = 3;
	TestEqual(TEXT("Later visits: everything at once"), Find(NightOne, Night), ETutorStep::Freeze);
	Night.Monster = EMonsterState::Leave;
	Night.bHeard = true;
	TestEqual(TEXT("Heard in the drill: he leaves and comes again"), Find(NightOne, Night), ETutorStep::Heard);
	TestTrue(TEXT("Why he did not touch is read to the end: he leaves in two seconds"), GetTutorKind(ETutorStep::Heard) == ETutorKind::Info);
	Night.bHeard = false;
	TestEqual(TEXT("Not heard: he is gone"), Find(NightOne, Night), ETutorStep::Passed);
	TestTrue(TEXT("Monster lessons are never learned"), GetTutorKind(ETutorStep::Still) == ETutorKind::State);
	Night.Monster = EMonsterState::Away;
	Night.bSignalsDone = true;
	TestEqual(TEXT("Between visits, the light switch"), Find(NightOne, Night), ETutorStep::LightOff);
	Night.bPowered[int32(EConsumer::Light)] = false;
	Learned.Add(ETutorStep::LightOff);
	TestEqual(TEXT("In the dark, the light again"), Find(NightOne, Night), ETutorStep::LightOn);
	Night.bPowered[int32(EConsumer::Light)] = true;
	Learned.Add(ETutorStep::LightOn);
	Night.Next = ENextStep::Dawn;
	TestEqual(TEXT("Then wait for dawn"), Find(NightOne, Night), ETutorStep::Dawn);

	// Ночь 2 (задача 38): задачи выполнены, на мониторе таймер до рассвета — пояснение один раз, пока монстра нет рядом.
	const TArray<ETutorStep> NightTwo = { ETutorStep::Coming, ETutorStep::Window, ETutorStep::Passed, ETutorStep::Final, ETutorStep::Real };
	FTutorMoment Dawn = MakeWork();
	Dawn.Next = ENextStep::Dawn;
	Learned.Add(ETutorStep::Real);
	TestEqual(TEXT("Night 2: no dawn timer yet — nothing to say"), Find(NightTwo, Dawn), ETutorStep::None);
	Dawn.bFinal = true;
	TestEqual(TEXT("Night 2: the dawn timer is explained"), Find(NightTwo, Dawn), ETutorStep::Final);
	TestTrue(TEXT("Night 2: once — it is a note"), GetTutorKind(ETutorStep::Final) == ETutorKind::Info);
	Dawn.Monster = EMonsterState::Approach;
	TestEqual(TEXT("Night 2: not while he comes"), Find(NightTwo, Dawn), ETutorStep::Coming);

	// День 2: щиток раньше остального; деталь ждёт установки — повторяется, пока ждёт; пока судно идёт — ящик.
	FTutorMoment Morning = MakeWork();
	Morning.Repair[int32(EConsumer::Radio)] = ERepairStep::Closed;
	Morning.bInstallPending = true;
	TestEqual(TEXT("A broken device: its cabinet"), Find(DayTwo, Morning), ETutorStep::Broken);
	Morning.Repair[int32(EConsumer::Radio)] = ERepairStep::Wire;
	TestEqual(TEXT("A torn wire"), Find(DayTwo, Morning), ETutorStep::Wire);
	Morning.Repair[int32(EConsumer::Radio)] = ERepairStep::Lever;
	TestEqual(TEXT("The switch lever"), Find(DayTwo, Morning), ETutorStep::Lever);
	Morning.Repair[int32(EConsumer::Radio)] = ERepairStep::Fine;
	Morning.BoxMotion = 2;
	TestEqual(TEXT("Then the find waiting to be installed: take it from the box"), Find(DayTwo, Morning), ETutorStep::Install);
	TestTrue(TEXT("Installing comes back for the next find"), GetTutorKind(ETutorStep::Install) == ETutorKind::Again);
	Morning.bInspecting = true;
	Morning.bPartAtEyes = true;
	TestTrue(TEXT("The part at the eyes: taking is done"), IsTutorStepDone(ETutorStep::Install, Morning));
	TestEqual(TEXT("The part at the eyes: step back with it, not turn it"), Find(DayTwo, Morning), ETutorStep::Carry);
	Morning.bInspecting = false;
	Morning.bPartAtEyes = false;
	TestEqual(TEXT("Put back into the box: take it again"), Find(DayTwo, Morning), ETutorStep::Install);
	Morning.bCarrying = true;
	TestTrue(TEXT("Carried away: stepping back is done"), IsTutorStepDone(ETutorStep::Carry, Morning));
	TestEqual(TEXT("Carried away: into the socket"), Find(DayTwo, Morning), ETutorStep::Plug);
	Morning.bCarrying = false;
	Morning.bPlugging = true;
	TestTrue(TEXT("Done the moment it goes in"), IsTutorStepDone(ETutorStep::Plug, Morning));
	Morning.bPlugging = false;
	Morning.Monster = EMonsterState::Approach;
	Morning.bCarrying = true;
	TestTrue(TEXT("Not into the socket while he comes"), !IsTutorStepOn(ETutorStep::Plug, Morning));
	Morning.Monster = EMonsterState::Away;
	Morning.bCarrying = false;
	Morning.BoxMotion = 0;
	Morning.bInstallPending = false;
	TestEqual(TEXT("Nothing else while the boat stands"), Find(DayTwo, Morning), ETutorStep::None);
	Morning.bMoving = true;
	TestEqual(TEXT("Under way: the wiper"), Find(DayTwo, Morning), ETutorStep::Wiper);
	Learned.Add(ETutorStep::Wiper);
	TestEqual(TEXT("Under way: the box lever"), Find(DayTwo, Morning), ETutorStep::Box);
	Morning.BoxMotion = 2;
	TestEqual(TEXT("An open box: look at a thing"), Find(DayTwo, Morning), ETutorStep::BoxItem);

	// Пояснения — раньше уроков и один раз: заряд на исходе, щиток выбит (пока не включится снова).
	Morning.Charge = 5;
	TestEqual(TEXT("Low charge is explained first"), Find(DayTwo, Morning), ETutorStep::LowCharge);
	Learned.Add(ETutorStep::LowCharge);
	Morning.bTripped = true;
	TestEqual(TEXT("A tripped breaker comes before everything"), Find(DayTwo, Morning), ETutorStep::Breaker);
	Morning.bTripped = false;
	TestTrue(TEXT("The breaker lesson ends when it resets"), IsTutorStepDone(ETutorStep::Breaker, Morning));

	// Подсказка шага: к своему прибору сразу, через ток; шумное, пока он идёт; в руках вещь — ни к чему.
	FGuideMoment Guide;
	for (bool& bPowered : Guide.bPowered)
	{
		bPowered = true;
	}
	Guide.Tutor = ETutorStep::Look;
	TestTrue(TEXT("Looking around points at Course"), ChooseGuide(Guide).Target == EGuideTarget::LookAt && ChooseGuide(Guide).Station == EStation::Course);
	Guide.Tutor = ETutorStep::Leave;
	TestTrue(TEXT("The way back points at the exit strip"), ChooseGuide(Guide).Target == EGuideTarget::Exit);
	Guide.Tutor = ETutorStep::Amplitude;
	Guide.bPowered[int32(EConsumer::Radio)] = false;
	TestTrue(TEXT("An unpowered amplitude step points at the receiver switch"), ChooseGuide(Guide).Target == EGuideTarget::PowerSwitch && ChooseGuide(Guide).Consumer == EConsumer::Radio);
	Guide.bPowered[int32(EConsumer::Radio)] = true;
	Guide.Tutor = ETutorStep::Shift;
	TestTrue(TEXT("A shift points at the wave knob"), ChooseGuide(Guide).Target == EGuideTarget::Knob);
	Guide.bPowered[int32(EConsumer::Radio)] = false;
	Guide.Tutor = ETutorStep::Coming;
	Guide.bMonsterNear = true;
	Guide.bLoud = true;
	Guide.Loud = EConsumer::Engine;
	TestTrue(TEXT("He approaches: the running engine's key"), ChooseGuide(Guide).Target == EGuideTarget::Ignition);
	Guide.Tutor = ETutorStep::Turn;
	Guide.bMonsterNear = false;
	Guide.bLoud = false;
	Guide.Step = ENextStep::Signal;
	TestTrue(TEXT("With a thing in hand, no hint"), ChooseGuide(Guide).Target == EGuideTarget::None);
	Guide.Tutor = ETutorStep::Install;
	TestTrue(TEXT("A waiting part, the box in the desk: its lever"), ChooseGuide(Guide).Target == EGuideTarget::Box);
	Guide.bBoxOpen = true;
	TestTrue(TEXT("The box is out: the arrow to it"), ChooseGuide(Guide).Target == EGuideTarget::LookAt && ChooseGuide(Guide).Station == EStation::Inventory);
	Guide.Tutor = ETutorStep::Carry;
	TestTrue(TEXT("The part at the eyes: the exit strip"), ChooseGuide(Guide).Target == EGuideTarget::Exit);
	Guide.Tutor = ETutorStep::Plug;
	TestTrue(TEXT("The part in hand: the socket by the door"), ChooseGuide(Guide).Target == EGuideTarget::Socket && ChooseGuide(Guide).Station == EStation::Inventory);
	return true;
}

#endif
