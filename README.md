# Zectrix Polygot

Monica is an offline picture-card player for Victoria on the black-and-white Zectrix NOTE4 Developer Kit (ESP32-S3 N16R8). It opens on the day’s topic and loops through four pictures. Hold Up or Down to browse the other topics for that day. The sets change every day and repeat the following week. The ABC sets cover A–Z, with E and T repeated on Sunday.

Each picture says the word once in English, once in Korean, and once in Vietnamese at codec volume 100. The slower voices pause for 750 ms between languages. Monica starts with quiet viewing time, centers the speech within the 10-second card window, and leaves at least 1.5 seconds after the voice ends.

| Buttons | Click | Hold |
|---|---|---|
| Front | Wiggle the picture, including during speech | Wiggle the picture once |
| Up | Next picture | Next topic |
| Down | Previous picture | Previous topic |
| Up + Down together | | Sleep or wake |
| Front + Up + Down together | | Wi-Fi update |

Navigation and sleep work in either quiet window. The three-button update chord must be held for two seconds; it intentionally overrides the two-button sleep chord while all three buttons are down. Start a fresh gesture after speech if you pressed a button while the voice was playing. The hop leaves speech and card timing alone. Sleep displays a moon, the word Sleeping, and the wake shortcut.

## Build and check on the Mac

The firmware uses ESP-IDF 6.1 and the monochrome board and display components from the sibling [Hearth](https://github.com/shantanugoel/hearth) checkout (`edd75fd7ea7e9879b141a84aa39ce2c74b6c92bc` was used for verification). On a fresh checkout, generate the picture and speech deck before building. Install `ffmpeg`, `librsvg`, and `uv` on macOS, and make the Samantha, Yuna, and Linh voices available to `say`.

```sh
uv run --with pillow==13.0.0 python deck/build.py
python3 deck/validate.py
PYTHONPATH=deck uv run --with pillow==13.0.0 python -m unittest discover -s deck/tests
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

The Yomimon deck uses the approved month-1 curriculum: one repeating week with five slots per day. It combines 86 starter Yomimon pictures with 18 Talk cards and 8 shape cards for communication, greetings, family members and black-and-white-friendly form words. Talk is deliberately prioritized: the day starts with the four core greetings — Hello, Bye-bye, Yes and No — plus two focus words, so greetings and communication repeat every day and more often than the other topics. On non-shape days the day ends with a two-card Talk review; on Wednesday, Thursday and Sunday the last slot is Shapes instead. Later words unlock in four-week intervals using the NOTE4 clock. Months 2–4 add gentler animals, household words, vehicles, food, nature, body parts, useful jobs, gestures/action words and shape words; Colors, advanced insects and advanced jobs stay out. Colors cannot be taught on the monochrome panel.

| Day | Slot 1 | Slot 2 | Slot 3 | Slot 4 | Slot 5 |
|---|---|---|---|---|---|
| Monday | Talk | Animals | Objects | Fruit & Vegetables | Talk review |
| Tuesday | Talk | Body Parts | Animals | Transport | Talk review |
| Wednesday | Talk | Transport | Fruit & Vegetables | Animals | Shapes |
| Thursday | Talk | Nature | Objects | Transport | Shapes |
| Friday | Talk | Objects | Transport | Animals | Talk review |
| Saturday | Talk | Food | Fruit & Vegetables | Objects | Talk review |
| Sunday | Talk | Fruit & Vegetables | Animals | Transport | Shapes |

The 18 month-1 Talk cards are greetings, everyday routines and family members: Hello, Bye-bye, Yes, No, Thank you, Please, More, All done, Help, Mine, Again, Pick me up, Mommy, Daddy, Grandma, Grandpa, Baby and Love. Shapes are Circle, Square and Triangle on Wednesday; Heart and Rectangle on Thursday; Star, Diamond and Oval on Sunday. These custom cards use generated speech because Yomimon has no greetings or shapes lessons. The greeting and word pictograms (TALK001-TALK012, TALK017-TALK026) are composed from OpenMoji black-line artwork by `deck/build_talk_openmoji.py`; the four family faces and the shapes stay hand-drawn in `deck/build_custom_art.py`.

Monica automatically walks through every active picture in the current topic, continues into the next topic, and loops the day for a longer hands-off session. Click Up or Down to move one picture backward or forward within the topic. Hold either side button to jump backward or forward a whole topic, after which autoplay continues. Click or hold Front to wiggle the picture. Hold both side buttons to sleep at any time, including while speech is playing. A date change applies at the next card boundary. December 28, 2026 is day one; every 28 days unlocks another month, capped at month 4. An unset clock opens the month-1 Monday lesson.

Month-1 starter words are [data-driven](deck/yomimon_curriculum.py), custom labels live in `deck/custom_cards.py`, and the schedule is generated into `firmware/main/yomimon_schedule.inc`; do not edit that generated include by hand. The catalog has no generic bird or toilet-paper card, so Parrot and Tissue are the closest included cards.

To switch back to the original weekly rotation, rebuild with `deck/build.py` and flash that deck.

## Add private family portraits

Run the portrait generator with the photos that contain each person. Every input is optional, so one portrait can be refreshed without the others. The crop coordinates are specific to the current photo compositions: Grandpa and Grandma come from the mall Christmas-tree photos, and the same Grandpa photo also provides Victoria's Baby-card portrait. Pass the Christmas cutout as `--victoria`; the sleep screen uses the complete uncropped artwork with its transparent background preserved. Pass the original group photo as `--group` when regenerating the uncle, aunt, and Kem crops. The family build opens each day with the portraits, then continues into the regular lesson. Its sleep screen shows the artwork, multilingual wake instructions in the top right, and a motion-lined arrow toward the side buttons.

```sh
uv run --with pillow==13.0.0 python deck/family_portraits.py \
  --victoria VICTORIA.jpg --grandpa GRANDPA.jpg --grandma GRANDMA.jpg --group GROUP.jpg
uv run --with pillow==13.0.0 python deck/build_yomimon.py --family
uv run --with pillow==13.0.0 python deck/build_yomimon.py --family --validate
idf.py -C firmware -B "$PWD/firmware/build-family" -DMONICA_FAMILY_DECK=ON build
```

The portrait crops, private lesson data, and sleep-screen data stay in the ignored `deck/generated/family/` directory. The firmware and merged flash image from `firmware/build-family/` also contain the private portrait data. Keep those files local.

To include the two worksheet sets in the private build, use `pdftoppm` from Poppler to crop the supplied PDFs, then use both flags when building and validating the deck.

```sh
uv run --with pillow==13.0.0 python deck/calming_cards.py CALMING.pdf
uv run --with pillow==13.0.0 python deck/bedtime_cards.py BEDTIME.pdf
uv run --with pillow==13.0.0 python deck/build_yomimon.py --family --calming --bedtime
uv run --with pillow==13.0.0 python deck/build_yomimon.py --family --calming --bedtime --validate
idf.py -C firmware -B "$PWD/firmware/build-family" -DMONICA_FAMILY_DECK=ON build
```

The calming cards follow the family cards. The bedtime cards appear at the end of the last topic. Each set rotates through three cards a day. The worksheet illustrations stay in `deck/generated/family/` with the other private assets.

## Wireless updates

The firmware uses two OTA app slots plus a writable deck partition. Migrating from the original single-slot layout requires one final USB flash; after that, firmware and deck updates can come from a server on the local network. Back up the 16 MB flash before the migration. The migration flash writes the new partition table, `ota_0`, initial OTA data, and the selected deck.

```sh
mkdir -p backups
esptool --chip esp32s3 -p PORT read-flash 0 0x1000000 backups/note4-before-ota-migration.bin
idf.py -C firmware -B "$PWD/firmware/build-family" -DMONICA_FAMILY_DECK=ON -p PORT flash
```

If the serial monitor stops at `waiting for download` after the flash, the USB-Serial/JTAG hard reset did not re-sample the boot strapping pins. Reset once with the watchdog, which does re-sample them, then open the monitor again:

```sh
esptool --chip esp32s3 -p PORT --after watchdog-reset read-mac
```

Wireless updates use plain HTTP inside the LAN, but every manifest is authenticated with a 32-byte HMAC key. This prevents a network attacker who does not know the key from substituting firmware or deck data. It does not hide the family deck from someone who can already inspect local network traffic. Wi-Fi credentials and the update key are stored in the device NVS; do not put them in Git. WPA2/WPA3-personal networks are supported; enterprise networks, captive portals, IPv6-only networks, HTTPS servers, redirects, and chunked responses are not.

Generate one random key, save it somewhere private outside Git, and keep it in the shell environment while publishing updates. The same key is needed for every future manifest:

```sh
export MONICA_UPDATE_KEY="$(openssl rand -hex 32)"
```

With the Note 4 awake and the USB serial monitor open, enter these commands one at a time, replacing the network name, password, server address, and key. Send `show-update-config` afterward to verify the non-secret settings.

```text
wifi-ssid NETWORK_NAME
wifi-password NETWORK_PASSWORD
update-url http://DELL_SERVER:8000/manifest.json
update-key 64_HEX_CHARACTERS_FROM_MONICA_UPDATE_KEY
show-update-config
```

Publish a signed manifest and copies of the artifacts with:

```sh
python3 deck/make_update_manifest.py \
  --firmware firmware/build-family/monica.bin \
  --deck deck/generated/family/deck.bin \
  --screen deck/generated/family/sleep-screen.rle \
  --url-prefix http://DELL_SERVER:8000 \
  --key "$MONICA_UPDATE_KEY"
```

The output directory is `deck/generated/update/`, which is ignored because it contains the private deck. Serve that directory from the Dell server at the same URL prefix, or copy it there and use nginx/Caddy. For a small local test, `cd deck/generated/update && python3 -m http.server 8000` is enough. Use a new monotonically increasing `--version` for each release; the default is the current Unix time.

### Automatic publication after GitHub merges

The `Firmware` GitHub Actions workflow builds `monica.bin` for each pull request and each push to `main`. The workflow deliberately publishes only firmware: the family deck cannot be built in the public CI job because it contains private portraits and depends on local macOS voices and media caches. The Dell server polls `origin/main` once a minute, waits for the successful workflow run for that exact commit, downloads the public firmware artifact, combines it with the private deck stored outside Git, signs a new manifest, and atomically switches the directory served on the LAN.

The Dell machine needs Python 3, Git, and an authenticated GitHub CLI (`gh auth login`) able to read public workflow artifacts. Its systemd user instance must already be running; the installer enables the update services but does not install those prerequisites.

Install the server-side publisher once on the Dell machine, substituting its LAN address:

```sh
git clone https://github.com/theduy3/zectrix-polygot.git
cd zectrix-polygot
server/install_dell.sh http://192.168.1.180:8000
```

The installer creates `~/monica-update/update-key` with mode 600. Use that key, rather than a second manually generated key, when entering `update-key` on the Note 4. The service serves `~/monica-update/current` on port 8000, while `~/monica-update/repo` remains a public Git checkout; secrets and private deck data never enter that checkout.

Seed or refresh the private deck input from this Mac, then run the publisher once instead of waiting for the next timer tick:

```sh
scp deck/generated/family/deck.bin dell-server:monica-update/incoming/deck.bin
scp deck/generated/family/sleep-screen.rle dell-server:monica-update/incoming/sleep-screen.rle
ssh dell-server systemctl --user start monica-update-publish.service
```

The publisher republishes when the GitHub commit, `incoming/deck.bin`, or `incoming/sleep-screen.rle` changes. Useful status commands are:

```sh
ssh dell-server systemctl --user status monica-update-server.service monica-update-publish.timer
ssh dell-server journalctl --user -u monica-update-publish.service -n 100 --no-pager
```

When the sleep screen is drawn, the Note 4 samples its battery and briefly checks the configured Wi-Fi connection. The Wi-Fi logo and battery percentage along the top edge are a snapshot from that moment; the radio disconnects afterward to save power. A missing Wi-Fi logo means the device is not configured or could not join the home network at that time.

To update, hold **Front + Up + Down** together for two seconds. If the Note 4 is asleep, keep holding; the same buttons wake it first, then the two-second update hold starts. The multilingual update screen appears, then the device joins Wi-Fi, downloads the signed manifest, hashes the currently installed firmware and deck, and downloads only artifacts whose SHA-256 differs. A successful update reboots automatically. If the settings, Wi-Fi, server, signature, or checksums fail, a multilingual failure screen appears briefly and normal playback resumes.

The family sleep screen is not built by public CI. Instead, the signed `sleep-screen.rle` artifact is stored in the small `update` partition with its own length and SHA-256 header. Firmware uses that published screen when valid and falls back to its embedded non-family screen otherwise, so routine public firmware updates do not erase Victoria's portrait. Power loss during this small screen write is also safe: the checksum no longer matches and the firmware uses the fallback until the update is repeated. The firmware selects the public or family lesson schedule from the authenticated deck's record count, so the same public CI firmware artifact can run either deck layout.

Firmware writes go to the inactive OTA slot and are not made bootable until all update steps finish. A newly booted OTA image must confirm itself before another update; power loss or a crash on that first boot rolls back to the previous app. There is only one copy of the 14 MB deck, so power loss during the deck write can leave cards temporarily invalid. Re-trigger the update with power connected; the signed deck will be downloaded again.

## Install and set the clock

On the original monochrome NOTE4, back up the existing 16 MB of flash before the first install. Substitute its USB serial device for `PORT`. The `flash` command writes the bootloader, partition table, app, and deck.

```sh
mkdir -p backups
esptool --chip esp32s3 -p PORT read-flash 0 0x1000000 backups/note4-before-monica.bin
idf.py -C firmware -p PORT flash
idf.py -C firmware -p PORT monitor
```

With the Note 4 awake, send `set-time YYYY-MM-DD HH:MM:SS` over the serial monitor using local time. Wait for `RTC set to local time`. The new date applies at the next card boundary. An unset clock opens the Monday deck.

The [approved mockup](plans/victoria-note4-vocabulary-mock.html) shows the starter illustrations and voice pacing. Use the [verification checklist](plans/verification.md) for the physical device walkthrough.
