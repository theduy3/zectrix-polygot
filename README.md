# Zectrix Polygot

Monica is an offline picture-card player for Victoria on the black-and-white Zectrix NOTE4 Developer Kit (ESP32-S3 N16R8). It opens on the day’s topic and loops through four pictures. Hold Up or Down to browse the other topics for that day. The sets change every day and repeat the following week. The ABC sets cover A–Z, with E and T repeated on Sunday.

Each picture says the word once in English, once in Korean, and once in Vietnamese at codec volume 100. The slower voices pause for 750 ms between languages. Monica starts with quiet viewing time, centers the speech within the 10-second card window, and leaves at least 1.5 seconds after the voice ends.

| Buttons | Click | Hold |
|---|---|---|
| Front | Wiggle the picture, including during speech | Wiggle the picture once |
| Up | Next picture | Next topic |
| Down | Previous picture | Previous topic |
| Up + Down together | | Sleep or wake |

Navigation and sleep work in either quiet window. Start a fresh gesture after speech if you pressed a button while the voice was playing. The hop leaves speech and card timing alone. Sleep displays a moon, the word Sleeping, and the wake shortcut.

## Build and check on the Mac

The firmware uses ESP-IDF 6.1 and the monochrome board and display components from the sibling [Hearth](https://github.com/shantanugoel/hearth) checkout (`edd75fd7ea7e9879b141a84aa39ce2c74b6c92bc` was used for verification). On a fresh checkout, generate the picture and speech deck before building. Install `ffmpeg`, `librsvg`, and `uv` on macOS, and make the Samantha, Yuna, and Linh voices available to `say`.

```sh
uv run --with pillow==13.0.0 python deck/build.py
python3 deck/validate.py
PYTHONPATH=deck python3 -m unittest discover -s deck/tests
cmake -S firmware/host -B firmware/build-host
cmake --build firmware/build-host
ctest --test-dir firmware/build-host --output-on-failure
idf.py -C firmware build
```

The bundle uses the approved Option 2 drawings with thicker outlines and black accents. Some additional drawings use black-line [OpenMoji](https://openmoji.org/) assets from revision `2038866215b0d8217cc3f62e595ddef88edf9656`, under [CC BY-SA 4.0](deck/assets/openmoji/LICENSE.txt). Monica crops, scales, and converts those drawings to 1-bit, and adds the uppercase letter to the ABC cards.

## Build Victoria’s Yomimon photo deck

The Yomimon build uses all 240 companion images and Yomimon’s own Korean and English word recordings from the **YM-FC01** set, followed by the Vietnamese Linh voice. While the card plays, Korean appears below the picture on the left, English in the center, and Vietnamese on the right. Each word stays visible alongside the ones that follow until the next picture. [Publisher and card sources](plans/korean-vocabulary-card-sources.md)

```sh
uv run --with pillow==13.0.0 python deck/build_yomimon.py --photos-only
uv run --with pillow==13.0.0 python deck/build_yomimon.py
uv run --with pillow==13.0.0 python deck/build_yomimon.py --validate
idf.py -C firmware build
```

The photo-only command writes the card PNGs to `deck/generated/yomimon-previews/`. The full build caches the companion JPEGs and word recordings under `deck/generated/`, uses `ffmpeg` and the macOS Linh voice, and writes `deck/generated/deck.bin`. The caption renderer uses Arial Bold and Apple SD Gothic Neo by default. Set `MONICA_CAPTION_FONT` to the path of a font covering Hangul and Vietnamese if the default fonts are unavailable.

The Yomimon deck uses the approved month-1 curriculum: one repeating week with three topics per day and 86 starter pictures. Later words unlock in four-week intervals using the NOTE4 clock. Months 2–4 add gentler animals, household words, vehicles, food, nature, body parts and useful jobs; Colors, advanced insects and advanced jobs stay out. Colors cannot be taught on the monochrome panel.

| Day | Topic 1 | Topic 2 | Topic 3 |
|---|---|---|---|
| Monday | Animals | Objects | Fruit & Vegetables |
| Tuesday | Body Parts | Animals | Transport |
| Wednesday | Transport | Fruit & Vegetables | Animals |
| Thursday | Nature | Objects | Transport |
| Friday | Objects | Transport | Animals |
| Saturday | Food | Fruit & Vegetables | Objects |
| Sunday | Fruit & Vegetables | Animals | Transport |

Monica automatically walks through every active picture in the current topic, continues into the next topic, and loops the day for a longer hands-off session. Click Up or Down to move one picture backward or forward within the topic. Hold either side button to jump backward or forward a whole topic, after which autoplay continues. Click or hold Front to wiggle the picture. A date change applies at the next card boundary. December 28, 2026 is day one; every 28 days unlocks another month, capped at month 4. An unset clock opens the month-1 Monday lesson.

Month-1 starter words are [data-driven](deck/yomimon_curriculum.py) and generated into `firmware/main/yomimon_schedule.inc`; do not edit that generated include by hand. The catalog has no generic bird or toilet-paper card, so Parrot and Tissue are the closest included cards.

To switch back to the original weekly rotation, rebuild with `deck/build.py` and flash that deck.

## Install and set the clock

On the original monochrome NOTE4, back up the existing 16 MB of flash before the first install. Substitute its USB serial device for `PORT`. The `flash` command writes the bootloader, partition table, app, and deck.

```sh
python -m esptool --chip esp32s3 -p PORT read-flash 0 0x1000000 note4-before-monica.bin
idf.py -C firmware -p PORT flash
idf.py -C firmware -p PORT monitor
```

With the Note 4 awake, send `set-time YYYY-MM-DD HH:MM:SS` over the serial monitor using local time. Wait for `RTC set to local time`. The new date applies at the next card boundary. An unset clock opens the Monday deck.

The [approved mockup](plans/victoria-note4-vocabulary-mock.html) shows the starter illustrations and voice pacing. Use the [verification checklist](plans/verification.md) for the physical device walkthrough.
