# Звон перед кольцом скилл-чека у двери (задача 42) — свой синтез, аддитивный, по замерам эталона.
# Эталон (звон скилл-чека Dead by Daylight) только измерен: в звук не входит ни одного его сэмпла — от него взяты
# 30 уровней спектра (REF_BANDS ниже) и описание: гроздь близких тонов 1,0–1,2 кГц с биениями, обертоны 1,65–2,0 кГц,
# яркая атака, пик через ~0,1 с, хвост до −40 дБ к ~2,4 с. Пользователь выбрал вариант B: ding2(seed=3, tone_mix=0.25).
# Пишет Content/Data/Sounds/skillcheck.wav: моно, 16 бит, 44,1 кГц (как одобренный вариант: при другой частоте шумовое
# тело было бы другим), пик −1 дБ — как у разовых записей Tools/prepare_sounds.py; громкость в игре — строка skillcheck
# в Effects (Content/Data/sound.json).
# Запуск из корня репозитория: python -I Tools\make_skillcheck.py
import os
import wave

import numpy as np

SR = 44100
LENGTH = 2.8
PEAK_DB = -1.0
OUT = os.path.join("Content", "Data", "Sounds", "skillcheck.wav")

# Грубый спектральный портрет эталона: уровни в 30 полосах по 1/6 октавы от 250 Гц (дБ, среднее вычтено).
# Это числа замера, а не запись: из них строится форма шумового «тела» звона.
REF_BANDS = [-15.27, -11.96, -9.23, -7.23, -6.8, -9.4, -10.16, -2.6, 5.23, 10.13, 10.03, 13.6, 20.29, 23.09, 11.2,
             8.42, 16.4, 9.68, 10.47, 1.42, -1.05, -3.73, -2.37, -0.85, -3.74, -5.36, -9.42, -11.68, -12.47, -16.67]


def shaped_noise(rng, n, tilt_db_per_oct=0.0):
    spec = np.fft.rfft(rng.standard_normal(n))
    fq = np.fft.rfftfreq(n, 1 / SR)
    centers = np.array([250 * 2 ** ((j + 0.5) / 6) for j in range(30)])
    gain_db = np.interp(np.log2(np.maximum(fq, 1)), np.log2(centers), REF_BANDS, left=-40, right=-40)
    gain_db += tilt_db_per_oct * np.log2(np.maximum(fq, 1) / 1100)
    spec *= 10 ** (gain_db / 20)
    return np.fft.irfft(spec, n)


def ding2(seed=11, tone_mix=0.55):
    rng = np.random.default_rng(seed)
    t = np.arange(int(LENGTH * SR)) / SR
    n = len(t)
    # Тело звона: шум по спектральному портрету; яркий слой гаснет быстрее тёплого — центроид сползает вниз, как у эталона.
    bright = shaped_noise(rng, n, +3.0) * np.exp(-t / 0.35)
    warm = shaped_noise(rng, n, -2.0) * np.exp(-t / 0.75)
    body = bright / np.abs(bright).max() + warm / np.abs(warm).max()
    # Тон: гроздь близких частот — даёт «звон» и биения поверх тела.
    tone = np.zeros(n)
    for f, a, tau in [(1036, 1.0, 0.9), (1078, 0.8, 0.8), (1136, 0.9, 0.75), (1192, 0.7, 0.7), (1211, 0.55, 0.65),
                      (1647, 0.35, 0.45), (1688, 0.3, 0.42), (2007, 0.3, 0.3)]:
        tone += a * np.exp(-t / tau) * np.sin(2 * np.pi * f * t + rng.uniform(0, 6.28))
    out = (1 - tone_mix) * body / np.abs(body).max() + tone_mix * tone / np.abs(tone).max()
    out *= np.clip(t / 0.07, 0, 1) ** 1.5
    # Ранняя «комната»: несколько отражений, чтобы хвост не звучал сухо.
    for delay, gain in ((0.019, 0.3), (0.037, 0.22), (0.059, 0.16), (0.083, 0.11)):
        d = int(delay * SR)
        out[d:] += gain * out[:-d]
    tail = int(0.3 * SR)
    out[-tail:] *= np.linspace(1, 0, tail)
    return out / np.abs(out).max()


if __name__ == "__main__":
    sound = ding2(seed=3, tone_mix=0.25) * 10 ** (PEAK_DB / 20)
    with wave.open(OUT, "wb") as file:
        file.setnchannels(1)
        file.setsampwidth(2)
        file.setframerate(SR)
        file.writeframes((np.clip(sound, -1, 1) * 32767).astype("<i2").tobytes())
    print("%s: %.2f с, пик %.1f дБ" % (OUT, len(sound) / SR, 20 * np.log10(np.abs(sound).max())))
