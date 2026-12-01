#include "Misc/AutomationTest.h"
#include "UI/ExitStrip.h"

#if WITH_DEV_AUTOMATION_TESTS

// Полоса выхода из приближения: попадание курсора считается по низу кадра 1280x720, вписанного в окно любого размера.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FExitStripTest, "Unmoored.UI.ExitStrip", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FExitStripTest::RunTest(const FString& Parameters)
{
	// Окно 16:9 — кадр во всё окно: полоса — нижние 46 точек кадра.
	const FVector2D Small(1280, 720);
	TestTrue(TEXT("The bottom edge of the frame is the strip"), SExitStrip::Holds(FVector2D(640, 719), Small));
	TestTrue(TEXT("The strip runs the whole width"), SExitStrip::Holds(FVector2D(3, 690), Small));
	TestFalse(TEXT("Above the strip is the cabin"), SExitStrip::Holds(FVector2D(640, 660), Small));
	TestTrue(TEXT("At 1920x1080 the strip grows with the frame"), SExitStrip::Holds(FVector2D(960, 1020), FVector2D(1920, 1080)));
	TestFalse(TEXT("At 1920x1080 it is not taller than its share"), SExitStrip::Holds(FVector2D(960, 1000), FVector2D(1920, 1080)));

	// Окно 16:10 — кадр по середине, сверху и снизу поля по 60 точек окна: полоса — над нижним полем, и само поле.
	const FVector2D Tall(1920, 1200);
	TestTrue(TEXT("The strip sits on the bottom of the letterboxed frame"), SExitStrip::Holds(FVector2D(960, 1130), Tall));
	TestTrue(TEXT("The black field below the frame counts as the strip"), SExitStrip::Holds(FVector2D(960, 1190), Tall));
	TestFalse(TEXT("Above the letterboxed strip is the cabin"), SExitStrip::Holds(FVector2D(960, 1060), Tall));

	// Окно ещё не измерено — полосы нет.
	TestFalse(TEXT("No window, no strip"), SExitStrip::Holds(FVector2D(0, 0), FVector2D::ZeroVector));
	return true;
}

#endif
