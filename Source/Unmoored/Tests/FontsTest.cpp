#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "UI/InterfaceStyle.h"

#if WITH_DEV_AUTOMATION_TESTS

// Шрифты интерфейса: файл каждого лежит на месте. Без файла Slate молча взял бы шрифт движка, и интерфейс потерял бы вид.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFontsTest, "Unmoored.UI.Fonts", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FFontsTest::RunTest(const FString& Parameters)
{
	for (int32 Font = 0; Font < int32(EFont::Count); ++Font)
	{
		const FString File = GetFontFile(EFont(Font));
		TestTrue(*FString::Printf(TEXT("Font file exists: %s"), *File), IFileManager::Get().FileExists(*File));
	}

	// Кто чем говорит: по радио — «Люминофор», остальные — «Лоция».
	TestTrue(TEXT("The radio is on the air"), IsOnAir(TEXT("radio")));
	TestTrue(TEXT("The voice in the ether is on the air"), IsOnAir(TEXT("signal")));
	TestFalse(TEXT("The creature speaks in person"), IsOnAir(TEXT("creature")));
	TestFalse(TEXT("The whisper is not on the air"), IsOnAir(TEXT("monster")));
	return true;
}

#endif
