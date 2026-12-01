# Готовит записи звука для игры (источники и лицензии — в README.md, раздел «Источники»).
#
# Скачанные записи лежат в Saved\SoundSource\<папка>\, по одному файлу в папке; в репозиторий они не входят.
# Скрипт берёт из каждой записи кусок, сводит в моно (48, 32 или 24 кГц), выравнивает громкость и пишет 16-битный WAV
# в Content\Data\Sounds\<имя>.wav. Оттуда его читает игра (Source/Unmoored/Sound/CabinSynth.cpp); в билд он попадает
# файлом, как JSON. Скачанное — чужие данные: скрипт только читает их ffmpeg, ничего из них не запускает.
#
#   python -I Tools\prepare_sounds.py                 подготовить все записи из таблицы SOUNDS
#   python -I Tools\prepare_sounds.py scan <папка>    громкость записи по отрезкам времени: по ней выбирают кусок
#   python -I Tools\prepare_sounds.py unpack <.uasset> <папка>   достать WAV из звука пака Fab в Saved\SoundSource\<папка>#   python -I Tools\prepare_sounds.py loop <папка> <секунд>      где вырезать петлю музыки: её конец звучит как начало
#
# Петля склеена без щелчка: её последняя секунда плавно перетекает в первую. Разовый звук нарастает за 5 мс
# и затихает за 30 мс. Громкость: петли — −20 дБ RMS, разовые звуки — пик −1 дБ; громкость голоса в игре —
# поправка к этому уровню в Content/Data/sound.json. Нужны ffmpeg в PATH и numpy.

import glob
import os
import subprocess
import sys
import wave

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = os.path.join(ROOT, "Saved", "SoundSource")
TARGET = os.path.join(ROOT, "Content", "Data", "Sounds")
RATE = 48000
LOOP_RMS_DB = -20.0
ONESHOT_PEAK_DB = -1.0
LOOP_PEAK_DB = -1.0     # громче пика петлю не поднимаем, даже если RMS ещё не дотянул
CROSSFADE = 1.0         # секунд склейки петли
EDGE_IN = 0.005
EDGE_OUT = 0.03

LOOP, ONESHOT = True, False

MUSIC_RATE = 24000      # музыка — 24 кГц: в тёмном эмбиенте почти всё ниже 10 кГц, а в 40 МБ её влезает вдвое больше
MUSIC_CROSSFADE = 4.0   # у музыки склейка петли длиннее: тембр перетекает незаметнее

# Имя в игре, папка в Saved\SoundSource, начало и длина куска в секундах, петля или разовый звук, фильтр ffmpeg,
# частота. Куски выбраны по `scan`: ровные места без ударов и перегрузки. Частота — 48 кГц, где в записи есть верх;
# 32 или 24 кГц, где выше 16 или 12 кГц энергии меньше −40 дБ от всей (слух разницы не заметит, а места вдвое меньше).
# Длинные разовые звуки нарастают и затихают фильтром afade: 5 и 30 мс краёв скрипта для них слишком резки.
SOUNDS = [
    ("water", "water", 84, 40, LOOP, "", 48000),
    ("wind", "wind", 810, 60, LOOP, "", 32000),              # тихий отрезок без сильных порывов; выше 16 кГц −81 дБ
    ("creaks", "creaks", 72, 60, LOOP, "", 48000),           # редкие скрипы, без самых громких ударов
    ("hum", "hum", 20, 15, LOOP, "", 24000),                 # выше 12 кГц −56 дБ
    ("engine_idle", "engine", 10, 30, LOOP, "", 24000),      # первые 100 с записи — холостой ход; выше 12 кГц −56 дБ
    ("engine_moving", "engine", 152, 28, LOOP, "", 24000),   # с 150 по 185 с — малый ход; выше 12 кГц −63 дБ
    # В шуме эфира стоит ровный тон 389 Гц (и слабее 349 Гц) — его можно принять за сигнал, поэтому он вырезан.
    # 24 кГц: в игре эфир звучит через динамик с полосой до 2,4 кГц.
    ("static", "static", 5, 20, LOOP,
     "bandreject=f=389:width_type=h:w=10,bandreject=f=389:width_type=h:w=10,bandreject=f=349:width_type=h:w=10", 24000),
    ("winch", "winch", 20, 10, LOOP, "", 48000),             # цепь идёт ровно, без рывков начала
    ("switch", "switch", 4.232, 0.3, ONESHOT, "", 48000),    # один щелчок тяжёлого тумблера
    ("breaker", "breaker", 0, 0.42, ONESHOT, "", 48000),
    ("spotlight", "spotlight", 0, 2.75, ONESHOT, "", 48000),
    # Монстр. Дыхание — две медленные волны вдоха и выдоха; окон с явным голосом 1% — это дыхание, не рык.
    ("monster_breath", "monster_breath_main", 8.1, 13.1, LOOP, "lowpass=f=3000", 24000),
    ("monster_steps", "monster_steps_main", 0.6, 3.5, LOOP, "", 24000),          # глухие шаги по железу
    ("glass_squeak", "glass_squeak_main", 0.5, 4.1, ONESHOT, "afade=t=in:d=0.3,afade=t=out:st=3.6:d=0.5", 32000),
    ("splash", "rise_splash", 3.3, 1.4, ONESHOT, "lowpass=f=6000", 32000),       # один всплеск и капли
    ("bubbles", "rise_bubbles", 1.25, 2.5, ONESHOT, "afade=t=in:d=0.3,afade=t=out:st=1.8:d=0.7", 24000),
    # Кракен. Зов — песня кита на 0,7 тона ниже (asetrate от 44,1 кГц записи): кусок 5,5 с звучит 7,9 с.
    ("kraken_call", "creature_call_whalesong", 7.75, 5.5, ONESHOT,
     "asetrate=30870,lowpass=f=1200,afade=t=in:d=1,afade=t=out:st=5.9:d=2", 24000),
    ("hull_hit", "hull_hit_alt", 0, 1.45, ONESHOT, "afade=t=out:st=0.8:d=0.65", 24000),  # глухой удар без звона
    ("hull_groan", "hull_groan_main", 0.75, 7, ONESHOT, "afade=t=in:d=0.5,afade=t=out:st=5:d=2", 24000),
    ("tentacle_slap", "tentacle_slap_main", 1.05, 0.55, ONESHOT, "lowpass=f=5000", 32000),
    ("suction", "tentacle_suction", 17.5, 2, ONESHOT, "afade=t=in:d=0.2,afade=t=out:st=1.5:d=0.5", 32000),
    # Погода
    ("rain", "rain_window", 17.75, 8, LOOP, "", 32000),                         # самый ровный отрезок
    ("thunder", "thunder_distant", 114.75, 7, ONESHOT, "lowpass=f=1500,afade=t=in:d=1,afade=t=out:st=5:d=2", 24000),
    ("foghorn", "foghorn_main", 683.5, 8, ONESHOT, "lowpass=f=1200,afade=t=in:d=0.5,afade=t=out:st=6:d=2", 24000),
    # Кабина
    ("teletype", "teletype", 4.75, 3, LOOP, "", 32000),
    ("lamp_buzz", "lamp_buzz_main", 7.9, 4, LOOP, "", 32000),                   # гул с двумя щелчками мерцания
    ("crank", "hull_groan_main", 1.5, 4, LOOP, "", 24000),                      # ровный скрип металла: ручка лебёдки
    ("door", "door_creak", 0.3, 5.5, ONESHOT, "afade=t=out:st=4:d=1.5", 32000),
    ("bolt", "door_bolt", 0.15, 0.9, ONESHOT, "", 32000),                        # засов отъезжает и встаёт
    ("knock", "door_knock", 0.05, 0.4, ONESHOT, "", 32000),                      # один стук костяшками
    # Мебель — мягко: кусок скрипа без визга (верх срезан) с плавным началом — дверца щитка и створка ящика;
    # глухой щелчок защёлки — дверца закрылась, ящик тронулся или сел в стол.
    ("hatch", "door_creak", 1.15, 0.9, ONESHOT, "highpass=f=90,lowpass=f=1500,afade=t=in:d=0.1,afade=t=out:st=0.5:d=0.4", 24000),
    ("latch", "door_bolt", 0.9, 0.35, ONESHOT, "lowpass=f=700,afade=t=in:d=0.015,afade=t=out:st=0.15:d=0.2", 24000),
    ("glass_break", "glass_crack_main", 0, 0.7, ONESHOT, "lowpass=f=5000,afade=t=in:d=0.015", 32000),  # без звона верха
    # Игрок: спокойный вдох перед задержкой, резкий вдох, когда воздух кончился, выдох после
    ("breath_in", "breath_hold_main", 19.6, 1.0, ONESHOT, "highpass=f=80", 32000),
    ("gasp", "breath_hold_main", 25.6, 0.8, ONESHOT, "highpass=f=80", 32000),
    ("breath_out", "breath_exhale", 1.05, 1.4, ONESHOT, "", 32000),
    ("heartbeat", "heartbeat", 0, 0.75, ONESHOT, "lowpass=f=400", 24000),        # один удар «тук-тук»; темп задаёт игра
]

# Музыка — петли из пака Fab «Dark Ambient Music - Into Insanity Vol. 1» (juanjo_sound): имя в игре, папка, начало
# и длина куска. Номер — трек в плейлисте автора на YouTube. Куски выбраны командой `loop`: ровная громкость без ударов,
# конец по спектру и громкости переходит в начало.
MUSIC = [
    ("music_menu", "music_undream", 177, 60),       # №39 Undream: меню, итог вахты, концовки
    ("music_day", "music_mothers_eye", 89.5, 85),   # №32 Mother's Eye: дни
    ("music_night", "music_infected", 75, 85),      # №42 Infected: ночи
    ("music_chase", "music_unroot", 47.5, 90),      # №41 Unroot: погоня кита и финал
]


def source_file(folder):
    files = [path for path in glob.glob(os.path.join(SOURCE, folder, "*")) if os.path.isfile(path)]
    if len(files) != 1:
        raise SystemExit("В %s должен лежать ровно один файл, а их %d" % (os.path.join(SOURCE, folder), len(files)))
    return files[0]


def decode(path, start=None, length=None, filters="", rate=RATE):
    args = ["ffmpeg", "-v", "error"]
    if start is not None:
        args += ["-ss", str(start), "-t", str(length)]
    args += ["-i", path, "-ac", "1", "-ar", str(rate)]
    if filters:
        args += ["-af", filters]
    args += ["-f", "f32le", "-"]
    return np.frombuffer(subprocess.run(args, check=True, capture_output=True).stdout, dtype=np.float32).astype(np.float64)


def db(value):
    return 20 * np.log10(max(value, 1e-9))


def make_loop(samples, rate, crossfade):
    # Конец куска (последняя секунда) накладывается на начало с равной мощностью: шум не проседает на стыке.
    fade = int(crossfade * rate)
    body = len(samples) - fade
    ramp = np.linspace(0, 1, fade)
    loop = samples[:body].copy()
    loop[:fade] = samples[:fade] * np.sqrt(ramp) + samples[body:] * np.sqrt(1 - ramp)
    return loop


def prepare():
    os.makedirs(TARGET, exist_ok=True)
    total = 0
    rows = [row + (CROSSFADE,) for row in SOUNDS]
    rows += [(name, folder, start, length, LOOP, "", MUSIC_RATE, MUSIC_CROSSFADE) for name, folder, start, length in MUSIC]
    for name, folder, start, length, is_loop, filters, rate, crossfade in rows:
        path = source_file(folder)
        samples = decode(path, start, length + (crossfade if is_loop else 0), filters, rate)
        if is_loop:
            samples = make_loop(samples, rate, crossfade)
            gain = 10 ** (LOOP_RMS_DB / 20) / np.sqrt(np.mean(samples ** 2))
            gain = min(gain, 10 ** (LOOP_PEAK_DB / 20) / np.max(np.abs(samples)))
        else:
            edge_in, edge_out = int(EDGE_IN * rate), int(EDGE_OUT * rate)
            samples[:edge_in] *= np.linspace(0, 1, edge_in)
            samples[-edge_out:] *= np.linspace(1, 0, edge_out)
            gain = 10 ** (ONESHOT_PEAK_DB / 20) / np.max(np.abs(samples))
        samples = samples * gain

        out = os.path.join(TARGET, name + ".wav")
        with wave.open(out, "wb") as file:
            file.setnchannels(1)
            file.setsampwidth(2)
            file.setframerate(rate)
            file.writeframes(np.clip(np.round(samples * 32767), -32768, 32767).astype("<i2").tobytes())
        size = os.path.getsize(out)
        total += size
        print("%-11s %5.1f с  RMS %6.1f дБ  пик %5.1f дБ  %6.0f КБ  из %s" % (
            name, len(samples) / rate, db(np.sqrt(np.mean(samples ** 2))), db(np.max(np.abs(samples))), size / 1024, os.path.basename(path)))
    print("Всего: %.1f МБ" % (total / 1024 / 1024))


def scan(folder):
    path = source_file(folder)
    samples = decode(path)
    seconds = len(samples) / RATE
    step = max(1, int(seconds / 60))  # не больше 60 строк
    print("%s: %.1f с" % (os.path.basename(path), seconds))
    for begin in range(0, int(seconds), step):
        part = samples[begin * RATE:(begin + step) * RATE]
        print("%6d с  RMS %6.1f дБ  пик %6.1f дБ" % (begin, db(np.sqrt(np.mean(part ** 2))), db(np.max(np.abs(part)))))


def unpack(uasset, folder):
    # Звук пака Fab — ассет Unreal, но импортированный WAV лежит в нём целиком, с заголовком RIFF: его и вырезаем.
    data = open(uasset, "rb").read()
    start = data.find(b"RIFF")
    if start < 0 or data[start + 8:start + 12] != b"WAVE":
        raise SystemExit("В %s нет WAV" % uasset)
    end = start + 8 + int.from_bytes(data[start + 4:start + 8], "little")
    os.makedirs(os.path.join(SOURCE, folder), exist_ok=True)
    out = os.path.join(SOURCE, folder, os.path.splitext(os.path.basename(uasset))[0] + ".wav")
    with open(out, "wb") as file:
        file.write(data[start:end])
    print(out)


def loop(folder, seconds):
    # Петля склеивается на стыке конца с началом: ищем кусок, у которого MUSIC_CROSSFADE секунд после конца звучат
    # как первые секунды — по громкости 24 полос от 40 Гц до 10 кГц; и громкость внутри ровная.
    samples = decode(source_file(folder), rate=MUSIC_RATE)
    hop = MUSIC_RATE // 2
    window = np.hanning(hop)
    freqs = np.fft.rfftfreq(hop, 1 / MUSIC_RATE)
    edges = np.geomspace(40, 10000, 25)
    bands = []
    for begin in range(0, len(samples) - hop, hop):
        power = np.abs(np.fft.rfft(samples[begin:begin + hop] * window)) ** 2
        bands.append([power[(freqs >= low) & (freqs < high)].sum() for low, high in zip(edges[:-1], edges[1:])])
    bands = 10 * np.log10(np.array(bands) + 1e-12)
    level = 10 * np.log10((10 ** (bands / 10)).sum(axis=1))
    fade, length = int(MUSIC_CROSSFADE * 2), int(seconds * 2)
    found = []
    for begin in range(8, len(bands) - length - fade - 8):  # не с самого начала трека и не до самого конца
        spectrum = np.sqrt(np.mean((bands[begin:begin + fade].mean(axis=0) - bands[begin + length:begin + length + fade].mean(axis=0)) ** 2))
        jump = abs(level[begin:begin + fade].mean() - level[begin + length:begin + length + fade].mean())
        spread = np.std(level[begin:begin + length])
        found.append((spectrum + jump + 0.5 * spread, begin / 2, spectrum, jump, spread))
    for score, begin, spectrum, jump, spread in sorted(found)[:5]:
        print("начало %6.1f с  стык: спектр %4.1f дБ, громкость %4.1f дБ;  разброс громкости %4.1f дБ" % (begin, spectrum, jump, spread))


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "scan":
        scan(sys.argv[2])
    elif len(sys.argv) == 4 and sys.argv[1] == "unpack":
        unpack(sys.argv[2], sys.argv[3])
    elif len(sys.argv) == 4 and sys.argv[1] == "loop":
        loop(sys.argv[2], float(sys.argv[3]))
    else:
        prepare()
