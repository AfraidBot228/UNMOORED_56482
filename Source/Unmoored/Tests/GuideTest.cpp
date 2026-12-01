#include "Misc/AutomationTest.h"
#include "UI/Guide.h"

#if WITH_DEV_AUTOMATION_TESTS

// Подсказка, куда идти: какой прибор подсветить и где стрелка к посту.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGuideTest, "Unmoored.UI.Guide", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FGuideTest::RunTest(const FString& Parameters)
{
	FGuideMoment First;
	First.GuideWatches = 2;
	First.IdleHintSeconds = 25;
	for (bool& bPowered : First.bPowered)
	{
		bPowered = true;
	}

	// Первая вахта: подсказка видна сразу. Побудка — большой монитор, потом ручка амплитуды (своя у каждого сигнала), а когда она на цели — длины волны.
	First.Step = ENextStep::Listen;
	TestTrue(TEXT("Wake-up points at the monitor on Radio"), ChooseGuide(First).Target == EGuideTarget::Monitor && ChooseGuide(First).Station == EStation::Radio);
	First.Step = ENextStep::Signal;
	TestTrue(TEXT("An unset amplitude is pointed at first"), ChooseGuide(First).Target == EGuideTarget::AmplitudeKnob);
	FGuideMoment Wave = First;
	Wave.bAmplitudeSet = true;
	TestTrue(TEXT("With the amplitude set a signal points at the wave knob"), ChooseGuide(Wave).Target == EGuideTarget::Knob);

	// Итог вахты на мониторе ждёт клавишу «Дальше»: к ней подсказка ведёт в любой вахте, без простоя.
	FGuideMoment Summary;
	Summary.WatchIndex = 7;
	Summary.bSummaryWaiting = true;
	TestTrue(TEXT("A waiting summary points at the next key"), ChooseGuide(Summary).Target == EGuideTarget::NextKey && ChooseGuide(Summary).Station == EStation::Radio);

	// Приёмник обесточен — сначала его тумблер; сломан — щиток под столом, потом рубильник; неисправность игрок ищет сам.
	FGuideMoment Off = First;
	Off.bPowered[int32(EConsumer::Radio)] = false;
	FGuide Guide = ChooseGuide(Off);
	TestTrue(TEXT("An unpowered receiver points at its power switch"), Guide.Target == EGuideTarget::PowerSwitch && Guide.Consumer == EConsumer::Radio && Guide.Station == EStation::Radio);
	Off.Repair[int32(EConsumer::Radio)] = ERepairStep::Closed;
	TestTrue(TEXT("A broken receiver points at its cabinet first"), ChooseGuide(Off).Target == EGuideTarget::RepairHatch);
	Off.Repair[int32(EConsumer::Radio)] = ERepairStep::Fuse;
	TestTrue(TEXT("The blown fuse is not given away"), ChooseGuide(Off).Target == EGuideTarget::RepairFault);
	Off.Repair[int32(EConsumer::Radio)] = ERepairStep::Wire;
	TestTrue(TEXT("The torn wire is not given away"), ChooseGuide(Off).Target == EGuideTarget::RepairFault);
	Off.Repair[int32(EConsumer::Radio)] = ERepairStep::Spare;
	TestTrue(TEXT("An empty socket points at the spare fuse"), ChooseGuide(Off).Target == EGuideTarget::RepairSpare);
	Off.Repair[int32(EConsumer::Radio)] = ERepairStep::Lever;
	TestTrue(TEXT("A fixed fault points at the switch lever"), ChooseGuide(Off).Target == EGuideTarget::RepairLever);

	// Курс: сначала ручка курса, а когда она на курсе точки — «Принять»; выбрать нечего — подсказки нет.
	FGuideMoment Course = First;
	Course.Step = ENextStep::Course;
	Course.bCourseFree = true;
	Guide = ChooseGuide(Course);
	TestTrue(TEXT("A course points at the course dial"), Guide.Target == EGuideTarget::CourseDial && Guide.Station == EStation::Course);
	Course.bDialOnCourse = true;
	TestTrue(TEXT("The dial on a course points at Accept"), ChooseGuide(Course).Target == EGuideTarget::CourseAccept);
	Course.bCourseFree = false;
	TestTrue(TEXT("No known course, no hint"), ChooseGuide(Course).Target == EGuideTarget::None);

	// Ход: двигатель не заведён — его питание, ключ на посту «Курс» (контроллер обводит ключ). Лебёдка — на посту «Находки».
	FGuideMoment Key = First;
	Key.Step = ENextStep::Ignition;
	TestTrue(TEXT("Give way with the ignition key"), ChooseGuide(Key).Target == EGuideTarget::Ignition);
	Key.bPowered[int32(EConsumer::Engine)] = false;
	Guide = ChooseGuide(Key);
	TestTrue(TEXT("An unpowered engine points at its power on Course"), Guide.Target == EGuideTarget::PowerSwitch && Guide.Station == EStation::Course);
	Key.bTripped = true;
	Guide = ChooseGuide(Key);
	TestTrue(TEXT("A tripped breaker: the locked key is not pointed at, the charge flask on Course is"), Guide.Target == EGuideTarget::ChargeGauge && Guide.Station == EStation::Course);
	FGuideMoment Lift = First;
	Lift.Step = ENextStep::Lift;
	TestTrue(TEXT("A find points at the winch crank on Finds"), ChooseGuide(Lift).Target == EGuideTarget::Winch && ChooseGuide(Lift).Station == EStation::Finds);
	Lift.Step = ENextStep::Lifting;
	TestTrue(TEXT("A rope over the side points at the crank"), ChooseGuide(Lift).Target == EGuideTarget::Winch);
	Lift.Step = ENextStep::Grab;
	TestTrue(TEXT("A rope at the bottom or at the top points at the grab lever"), ChooseGuide(Lift).Target == EGuideTarget::WinchLever);
	Lift.bPowered[int32(EConsumer::Winch)] = false;
	TestTrue(TEXT("A lift without power points at the winch switch"), ChooseGuide(Lift).Target == EGuideTarget::PowerSwitch);

	// Починка по квоте: щиток сломанного прибора на его посту (свет — «Инвентарь»).
	FGuideMoment Repair = First;
	Repair.Step = ENextStep::Repair;
	Repair.Repair[int32(EConsumer::Light)] = ERepairStep::Closed;
	Guide = ChooseGuide(Repair);
	TestTrue(TEXT("A broken light points at its cabinet on Inventory"), Guide.Target == EGuideTarget::RepairHatch && Guide.Station == EStation::Inventory);

	// После первых вахт — только после простоя; монстр рядом — никогда; ждать нечего — подсказки нет.
	FGuideMoment Later = First;
	Later.Step = ENextStep::Signal;
	Later.WatchIndex = 2;
	Later.bAmplitudeSet = true;  // амплитуду этого сигнала уже настроили
	Later.IdleSeconds = 10;
	TestTrue(TEXT("Later watches stay quiet while the player acts"), ChooseGuide(Later).Target == EGuideTarget::None);
	Later.IdleSeconds = 25;
	TestTrue(TEXT("Later watches hint after idling"), ChooseGuide(Later).Target == EGuideTarget::Knob);
	Later.bMonsterNear = true;
	TestTrue(TEXT("No hint while the monster is near"), ChooseGuide(Later).Target == EGuideTarget::None);
	// Кроме шумного под током, которое он слышит (задача 31): его тумблер, у двигателя — ключ; в любой вахте, без простоя.
	Later.IdleSeconds = 0;
	Later.bLoud = true;
	Later.Loud = EConsumer::Winch;
	Guide = ChooseGuide(Later);
	TestTrue(TEXT("The monster near: the switch of the powered winch it hears"), Guide.Target == EGuideTarget::PowerSwitch && Guide.Consumer == EConsumer::Winch && Guide.Station == EStation::Finds);
	Later.Loud = EConsumer::Engine;
	TestTrue(TEXT("The monster near: the key of the running engine"), ChooseGuide(Later).Target == EGuideTarget::Ignition);
	Later.bMonsterNear = false;
	Later.IdleSeconds = 10;
	TestTrue(TEXT("Without him the loud device is not hinted"), ChooseGuide(Later).Target == EGuideTarget::None);
	FGuideMoment Moving = First;
	Moving.Step = ENextStep::Moving;
	TestTrue(TEXT("Nothing to do while the ship moves"), ChooseGuide(Moving).Target == EGuideTarget::None);

	// Мини-игра: кракен держит — ключ (хотя двигатель обесточен); видно сразу, и в поздней вахте без простоя,
	// но не при монстре.
	FGuideMoment Late = First;
	Late.WatchIndex = 9;
	Late.Step = ENextStep::BreakFree;
	Late.bPowered[int32(EConsumer::Engine)] = false;
	TestTrue(TEXT("A grip points at the ignition key, not at power"), ChooseGuide(Late).Target == EGuideTarget::Ignition);
	Late.bMonsterNear = true;
	TestTrue(TEXT("The monster near hides even a mini-game hint"), ChooseGuide(Late).Target == EGuideTarget::None);

	// Стрелка: пост в кадре — нет; справа — справа; слева — слева; сзади — в сторону короткого поворота.
	TestEqual(TEXT("Facing the station, no arrow"), GetGuideArrow(0, EStation::Course, 50), 0);
	TestEqual(TEXT("A little off still counts as in view"), GetGuideArrow(40, EStation::Course, 50), 0);
	TestEqual(TEXT("Finds is to the right of Course"), GetGuideArrow(0, EStation::Finds, 50), 1);
	TestEqual(TEXT("Radio is to the left of Course"), GetGuideArrow(0, EStation::Radio, 50), -1);
	TestEqual(TEXT("Across the 180 seam: from Inventory, Radio is to the right"), GetGuideArrow(180, EStation::Radio, 50), 1);
	TestEqual(TEXT("From Radio, Inventory is to the left"), GetGuideArrow(-90, EStation::Inventory, 50), -1);
	TestEqual(TEXT("Nearer Finds, Inventory is to the right"), GetGuideArrow(100, EStation::Inventory, 50), 1);
	return true;
}

#endif
