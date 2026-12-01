#include "Sound/MusicChoice.h"

#include "Data/GameData.h"

EMusic ChooseMusic(const FMusicMoment& Moment)
{
	if (Moment.bScene && !Moment.SceneMusic.IsEmpty())
	{
		const TPair<FString, EMusic> Ids[] = { { MusicIds::Menu, EMusic::Menu }, { MusicIds::Day, EMusic::Day },
			{ MusicIds::Night, EMusic::Night }, { MusicIds::Chase, EMusic::Chase } };
		for (const TPair<FString, EMusic>& Id : Ids)
		{
			if (Id.Key == Moment.SceneMusic)
			{
				return Id.Value;
			}
		}
		return EMusic::None;  // MusicIds::None — тишина
	}
	if (!Moment.bScene && !Moment.bWatch)
	{
		return EMusic::Menu;
	}
	if (Moment.bWhaleChase)
	{
		return EMusic::Chase;
	}
	if (Moment.bNight)
	{
		return Moment.bMonsterNear ? EMusic::None : EMusic::Night;
	}
	return EMusic::Day;
}
