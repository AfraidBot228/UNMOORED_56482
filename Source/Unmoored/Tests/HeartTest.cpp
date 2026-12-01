#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Sound/Heartbeat.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const float Step = 1.f / 60;  // кадр игры

	struct FBeats
	{
		int32 Count = 0;
		float Loudness = 0;  // громкость последнего удара
		float Interval = 0;  // между последними двумя ударами, секунд
		float Bpm = 0;       // частота в конце
	};

	// Сердце Seconds секунд при неизменном моменте.
	FBeats Beat(FHeart& Heart, const FHeartMoment& Moment, bool bHolding, float Seconds, const FSoundData& Mix)
	{
		FBeats Beats;
		float Last = -1;
		for (int32 Frame = 0; Frame < FMath::RoundToInt32(Seconds / Step); ++Frame)
		{
			if (Heart.Advance(Step, GetTensionGoal(Moment, Mix), bHolding, Mix))
			{
				++Beats.Count;
				Beats.Interval = Last >= 0 ? (Frame - Last) * Step : 0.f;
				Last = Frame;
				Beats.Loudness = Heart.GetLoudness(Mix);
			}
		}
		Beats.Bpm = Heart.GetBpm(Mix);
		return Beats;
	}
}

// Своё сердце и туннель слуха на настоящем sound.json (задача 24): по фазам прихода — предвестие, подход, слушает,
// ушёл. Днём и в покое сердца нет; перед приходом оно уже слышно — тихо и медленно, и мир начинает отступать; к концу
// подхода — около 120 ударов в минуту; пока он слушает — чаще и громче, не дышишь — ещё, шум у предела — бег, но громче
// своей строки в sound.json сердце не бывает. Ушёл — разрядка: сердце успокаивается и мир возвращается за 5–10 секунд,
// а не обрывается. Без рывков (12+): напряжение меняется плавно, кадр в такт — мягко и гаснет до следующего удара.
// Упал на числах — править sound.json, а не тест.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHeartTest, "Unmoored.Sound.Heart", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FHeartTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const FSoundData& Mix = Data->GetSound();
	FHeart Heart;

	// 1. Днём, в меню и на экранах сердца нет; ночью в покое — тоже, и мир звучит как обычно.
	FHeartMoment Day;
	Day.Monster = EMonsterState::Listen;
	Day.Noise = 1;
	TestEqual(TEXT("No heartbeat by day or on screens"), Beat(Heart, Day, true, 5, Mix).Count, 0);
	FHeartMoment Calm;
	Calm.bNight = true;
	TestEqual(TEXT("A calm night: no heartbeat"), Beat(Heart, Calm, false, 5, Mix).Count, 0);
	TestEqual(TEXT("A calm night: the world is not muffled"), Heart.GetTunnel(), 0.f);

	// 2. Предвестие: он ещё не показался, а сердце уже слышно — тихо и медленно; море и ветер отступают.
	FHeartMoment Dread = Calm;
	Dread.Dread = 1;
	const FBeats Early = Beat(Heart, Dread, false, 6, Mix);
	TestTrue(TEXT("Before he comes the heart is heard"), Early.Count > 0);
	TestTrue(TEXT("Before he comes the heart is quiet"), Early.Loudness > 0 && Early.Loudness < 0.5f);
	TestTrue(TEXT("Before he comes the heart is slow"), Early.Bpm < 80);
	TestTrue(TEXT("Before he comes the world starts to recede"), Heart.GetTunnel() > 0.2f && Heart.GetTunnel() < 0.6f);

	// 3. Подход: к концу — около 120 ударов в минуту и громче.
	FHeartMoment Coming = Calm;
	Coming.Monster = EMonsterState::Approach;
	Coming.MonsterShare = 1;
	const FBeats Near = Beat(Heart, Coming, false, 4, Mix);
	TestTrue(TEXT("At the end of the approach about 120 beats a minute"), Near.Bpm >= 110 && Near.Bpm <= 130);
	TestTrue(TEXT("At the end of the approach louder than before"), Near.Loudness > Early.Loudness);

	// 4. Слушает: в тишине — часто и громко; не дышишь — ещё чаще и громче; шум у предела — бег.
	FHeartMoment Still = Calm;
	Still.Monster = EMonsterState::Listen;
	const FBeats Quiet = Beat(Heart, Still, false, 4, Mix);
	TestTrue(TEXT("Listening in silence: at least 125 beats a minute"), Quiet.Bpm >= 125);
	const FBeats Holding = Beat(Heart, Still, true, 4, Mix);
	TestTrue(TEXT("Not breathing: faster"), Holding.Bpm > Quiet.Bpm);
	TestTrue(TEXT("Not breathing: louder"), Holding.Loudness > Quiet.Loudness);
	FHeartMoment Loud = Still;
	Loud.Noise = 1;
	const FBeats Racing = Beat(Heart, Loud, true, 4, Mix);
	TestTrue(TEXT("Noise at the limit: the heart races"), Racing.Bpm >= Holding.Bpm && Racing.Bpm >= 150);
	TestTrue(TEXT("Never louder than its line in sound.json"), Racing.Loudness <= 1);
	TestTrue(TEXT("The beats keep the rate"), FMath::Abs(Racing.Interval - 60 / Racing.Bpm) <= 2 * Step);
	TestTrue(TEXT("A faster beat is shorter"), Heart.GetRate(Mix) > 1 && Heart.GetRate(Mix) <= Mix.HeartFastRate);
	TestTrue(TEXT("Listening, the world is almost silent"), Heart.GetTunnel() > 0.95f);

	// 5. Ушёл — разрядка: сердце не обрывается, а успокаивается; за TensionReleaseSeconds — тихо, мир вернулся.
	FHeartMoment Gone = Calm;
	Gone.Monster = EMonsterState::Leave;
	const FBeats After = Beat(Heart, Gone, false, 3, Mix);
	TestTrue(TEXT("Three seconds after he left the heart still beats"), After.Count > 0);
	TestTrue(TEXT("...slower than at the limit"), After.Bpm < Racing.Bpm);
	Beat(Heart, Calm, false, Mix.TensionReleaseSeconds, Mix);
	TestEqual(TEXT("After the release the heart is calm"), Heart.GetTension(), 0.f);
	TestEqual(TEXT("After the release the world is back"), Heart.GetTunnel(), 0.f);
	TestTrue(TEXT("The release takes 5 to 10 seconds"), Mix.TensionReleaseSeconds >= 5 && Mix.TensionReleaseSeconds <= 10);

	// 5а. Задача 39: уходя, пока он не закинул руку на поручень, сердце колотится, как пока он слушал, и мир глух; закинул —
	// разрядка.
	FHeart Leaving;
	Beat(Leaving, Loud, false, 4, Mix);
	FHeartMoment Lingering = Gone;
	Lingering.bLingering = true;
	Beat(Leaving, Lingering, false, 3, Mix);
	TestTrue(TEXT("Leaving, before his hand is on the rail, the heart does not calm down"), Leaving.GetTension() >= Mix.TensionListen - 0.01f);
	TestTrue(TEXT("...and the world stays muffled"), Leaving.GetTunnel() > 0.85f);
	Beat(Leaving, Gone, false, Mix.TensionReleaseSeconds, Mix);
	TestEqual(TEXT("His hand on the rail: the release"), Leaving.GetTension(), 0.f);

	// 6. Без рывков: напряжение за кадр меняется не быстрее TensionRiseSeconds; кадр в такт — мягко и гаснет до
	// следующего удара (не мигает).
	FHeart Smooth;
	float LastTension = 0;
	float BiggestStep = 0;
	float LastPulse = 0;
	float PulseStep = 0;
	float PulseMax = 0;
	for (int32 Frame = 0; Frame < 1200; ++Frame)
	{
		const FHeartMoment& Moment = Frame < 200 ? Calm : (Frame < 800 ? Loud : Gone);
		Smooth.Advance(Step, GetTensionGoal(Moment, Mix), Frame >= 500 && Frame < 800, Mix);
		BiggestStep = FMath::Max(BiggestStep, FMath::Abs(Smooth.GetTension() - LastTension));
		LastTension = Smooth.GetTension();
		const float Pulse = Smooth.GetPulse(Mix);
		PulseStep = FMath::Max(PulseStep, FMath::Abs(Pulse - LastPulse));
		PulseMax = FMath::Max(PulseMax, Pulse);
		LastPulse = Pulse;
	}
	TestTrue(TEXT("The tension never jumps"), BiggestStep <= Step / Mix.TensionRiseSeconds + 1e-4f);
	TestTrue(TEXT("The frame beats softly: no flash"), PulseMax > 0 && PulseMax <= 1 && PulseStep <= 0.25f);
	TestTrue(TEXT("The frame beat fades before the fastest next beat"), Mix.HeartPulseSeconds * (Mix.HeartPeakBpm + Mix.HeartHoldBpm) <= 60);
	return true;
}

// Гул на грани слышимости и диссонанс страха (задача 51) на настоящем sound.json: днём их нет, даже если бы монстр
// слушал; ночью в покое — тоже. Предвестие — гул уже слышен, диссонанс тише гула; слушает — оба сильнее всего; уходя
// до поручня — держатся, рука на поручне — спадают за разрядку. Под красным таймером до рассвета без монстра — тихо, но есть.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreadDroneTest, "Unmoored.Sound.Drone", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FDreadDroneTest::RunTest(const FString& Parameters)
{
	UGameData* Data = NewObject<UGameData>(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Data files are loaded"), Data->Load()))
	{
		return false;
	}
	const FSoundData& Mix = Data->GetSound();
	FHeart Heart;

	FHeartMoment Day;
	Day.Monster = EMonsterState::Listen;
	Day.Noise = 1;
	Beat(Heart, Day, true, 5, Mix);
	TestEqual(TEXT("No drone by day"), Heart.GetDrone(false, Mix), 0.f);
	TestEqual(TEXT("No discord by day"), Heart.GetDiscord(false, Mix), 0.f);
	FHeartMoment Calm;
	Calm.bNight = true;
	Beat(Heart, Calm, false, 5, Mix);
	TestEqual(TEXT("A calm night: no drone"), Heart.GetDrone(false, Mix), 0.f);

	FHeartMoment Dread = Calm;
	Dread.Dread = 1;
	Beat(Heart, Dread, false, 6, Mix);
	const float DreadDrone = Heart.GetDrone(false, Mix);
	TestTrue(TEXT("Before he comes the drone is heard"), DreadDrone > 0.3f);
	TestTrue(TEXT("...and the discord is quieter than the drone"), Heart.GetDiscord(false, Mix) < DreadDrone);

	FHeartMoment Listening = Calm;
	Listening.Monster = EMonsterState::Listen;
	Beat(Heart, Listening, false, 4, Mix);
	TestTrue(TEXT("Listening: the drone is strongest"), Heart.GetDrone(false, Mix) > 0.85f && Heart.GetDrone(false, Mix) > DreadDrone);
	TestTrue(TEXT("Listening: the discord is strong"), Heart.GetDiscord(false, Mix) >= Mix.TensionListen - 0.01f);

	FHeartMoment Lingering = Calm;
	Lingering.Monster = EMonsterState::Leave;
	Lingering.bLingering = true;
	Beat(Heart, Lingering, false, 3, Mix);
	TestTrue(TEXT("Leaving, before his hand is on the rail, the drone holds"), Heart.GetDrone(false, Mix) > 0.85f);
	FHeartMoment Gone = Lingering;
	Gone.bLingering = false;
	Beat(Heart, Gone, false, 3, Mix);
	TestTrue(TEXT("His hand on the rail: the drone falls, not cut"), Heart.GetDrone(false, Mix) > 0 && Heart.GetDrone(false, Mix) < 0.85f);
	Beat(Heart, Gone, false, Mix.TensionReleaseSeconds, Mix);
	TestEqual(TEXT("After the release: silence"), Heart.GetDrone(false, Mix), 0.f);

	TestTrue(TEXT("Under the dawn timer: quiet, but there"), Heart.GetDrone(true, Mix) > 0 && Heart.GetDrone(true, Mix) < 0.6f);
	TestTrue(TEXT("Under the dawn timer: the discord is quieter still"), Heart.GetDiscord(true, Mix) < Heart.GetDrone(true, Mix));
	TestTrue(TEXT("The drone rises over a second at least"), Mix.DroneRampSeconds >= 1);
	return true;
}

#endif
