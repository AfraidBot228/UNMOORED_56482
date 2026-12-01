"""Шрифты интерфейса: скачивает их из репозитория Google Fonts и кладёт в Content/Data/Fonts.

Все шрифты — SIL Open Font License 1.1; текст лицензии каждого семейства ложится рядом (OFL-<семейство>.txt).
Handjet и Martian Mono — вариативные (один файл на все начертания), а Slate осей не понимает, поэтому из них
вырезаются нужные срезы: оси и значения — в таблице FONTS.

Запуск из корня репозитория обычным Python с fonttools (pip install fonttools):
    python -P Tools/import_fonts.py
Скачанное лежит в Saved/FontSource (в репозиторий не попадает), готовые файлы — в Content/Data/Fonts.
"""
import shutil
import sys
import urllib.parse
import urllib.request
from pathlib import Path

from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

SOURCE = "https://raw.githubusercontent.com/google/fonts/main/ofl/"
ROOT = Path(__file__).resolve().parent.parent
DOWNLOADS = ROOT / "Saved" / "FontSource"
FONTS_DIR = ROOT / "Content" / "Data" / "Fonts"

# Папка семейства в google/fonts -> файлы. У вариативного файла — срезы: имя готового файла -> значения осей.
FONTS = {
    "handjet": {"Handjet[ELGR,ELSH,wght].ttf": {
        "Handjet-SemiBold.ttf": {"wght": 600},               # метки и заголовки люминофора; форма точки — как задумал автор
        "Handjet-SemiBoldRound.ttf": {"wght": 600, "ELSH": 16},  # крупные цифры и титры: круглая точка
    }},
    "martianmono": {"MartianMono[wdth,wght].ttf": {
        "MartianMono-Condensed.ttf": {"wdth": 75, "wght": 400},
        "MartianMono-CondensedMedium.ttf": {"wdth": 75, "wght": 500},
        "MartianMono-CondensedSemiBold.ttf": {"wdth": 75, "wght": 600},
    }},
    "spectral": {"Spectral-Light.ttf": None, "Spectral-Regular.ttf": None, "Spectral-Italic.ttf": None, "Spectral-SemiBold.ttf": None},
    "spectralsc": {"SpectralSC-Medium.ttf": None, "SpectralSC-SemiBold.ttf": None},
    "oranienbaum": {"Oranienbaum-Regular.ttf": None},
    "oldstandardtt": {"OldStandard-Italic.ttf": None},
    "badscript": {"BadScript-Regular.ttf": None},
}


def download(family, name):
    target = DOWNLOADS / family / name
    if not target.exists():
        target.parent.mkdir(parents=True, exist_ok=True)
        url = SOURCE + family + "/" + urllib.parse.quote(name)
        print("скачиваю", url)
        with urllib.request.urlopen(url, timeout=60) as reply:
            target.write_bytes(reply.read())
    return target


def main():
    FONTS_DIR.mkdir(parents=True, exist_ok=True)
    for family, files in FONTS.items():
        shutil.copyfile(download(family, "OFL.txt"), FONTS_DIR / f"OFL-{family}.txt")
        for name, cuts in files.items():
            source = download(family, name)
            if cuts is None:
                shutil.copyfile(source, FONTS_DIR / name)
                continue
            for cut_name, axes in cuts.items():
                font = TTFont(source)
                # Оси, которые срез не называет, остаются на значении автора.
                defaults = {axis.axisTag: axis.defaultValue for axis in font["fvar"].axes}
                instancer.instantiateVariableFont(font, {**defaults, **axes}, inplace=True)
                font.save(FONTS_DIR / cut_name)
                print("срез", cut_name, {**defaults, **axes})
    # Самопроверка: в каждом готовом шрифте есть русские и латинские буквы.
    for path in sorted(FONTS_DIR.glob("*.ttf")):
        cmap = TTFont(path).getBestCmap()
        assert all(ord(letter) in cmap for letter in "ЖяЁёQz09"), f"{path.name}: нет кириллицы или латиницы"
        print("готово", path.name, f"{path.stat().st_size // 1024} КБ")


if __name__ == "__main__":
    sys.exit(main())
