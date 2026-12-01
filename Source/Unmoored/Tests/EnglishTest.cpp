#include "Data/GameData.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

// Английский язык на настоящих файлах: у каждой русской строки данных есть перевод в en.json,
// и после загрузки на английском в данных не остаётся кириллицы. Упал — дописать перевод в en.json.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnglishTest, "Unmoored.Data.English", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FEnglishTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	Data->SetLanguage(TEXT("en"));
	if (!TestTrue(TEXT("Data files are loaded in English"), Data->IsLoaded()))
	{
		return false;
	}
	for (const FString& Missing : Data->GetMissingTranslations())
	{
		AddError(FString::Printf(TEXT("No English for: %s"), *Missing));
	}
	TestEqual(TEXT("The menu button is translated"), Data->GetMenu().NewGame, FString(TEXT("New game")));
	TestEqual(TEXT("The first watch is a day in English"), Data->GetWatches()[0].Title, FString(TEXT("DAY 1")));
	TestEqual(TEXT("Russian is named in Russian in the settings"), Data->GetMenu().LanguageRu, FString(TEXT("Русский")));

	// Обратно на русский — те же файлы без перевода.
	Data->SetLanguage(TEXT("ru"));
	TestEqual(TEXT("Back in Russian"), Data->GetMenu().NewGame, FString(TEXT("Новая игра")));
	return true;
}

#endif
