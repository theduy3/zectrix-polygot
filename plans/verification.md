# Monica verification

Monica runs on the original black-and-white Zectrix NOTE4 Developer Kit with the ESP32-S3 N16R8. Check the physical board identity before writing flash. Save a backup of the device’s existing flash before installing Monica. The approved interaction and art reference is [the browser mockup](victoria-note4-vocabulary-mock.html).

## Verify on the Mac

1. Run the deck validator against the binary that will be flashed. Keep the word, card, letter, voice and size counts with the build record.
2. Run the firmware host tests, including the gesture and card progression tests. Confirm the firmware build uses `esp32s3` and 16 MB flash. Keep the build output and checksums of the bootloader, application, partition table and deck.
3. Compare the deck size to the partition table. Confirm the address used for the deck image belongs to the deck data partition in that build.

## Player state analysis

- A card enters Drawing with a fresh request ID. A successful draw completion for that ID starts quiet viewing. The player starts one audio job at the centered deadline, after any in-progress navigation gesture resolves. Stale and duplicate completions have no effect.
- While Speaking, the audio task is the sole codec owner. It writes three clips in order and then writes silence larger than the DMA ring. The state accepts only the current card’s successful speech completion. Up and Down presses started during speech stay suppressed through release. A Front press started during speech can produce one hop on click or hold.
- In Viewing, the next automatic transition uses the later of the visible-frame and drain deadlines. A fresh navigation gesture already in progress can resolve first. Hop is a display job, carries the current draw ID, and does not reset the deadline. A queued next-card job takes precedence over the return pose. A display or speech error prevents automatic advance and leaves a fresh navigation gesture available for recovery.
- The Up and Down hold supersedes individual gestures. The app stays asleep until both buttons have been released and a new two-button hold qualifies. An individual press can wake the CPU to check the buttons while the app and panel remain asleep.

## Verify on the Note 4

| Check | Expected result |
|---|---|
| Cold boot on Monday | Animals opens on the first card. The four cards advance in sequence and wrap to the first. The device operates offline. |
| Boot with the clock set to Tuesday | Fruit opens first. Hold Down to reach Animals and confirm that the Tuesday pictures differ from Monday's. Repeat on the following Tuesday and confirm the same set. |
| English alphabet | Hold Up or Down to reach ABC across the seven test dates. Each card shows a letter and a picture. The week covers A through Z and Sunday reviews E and T. |
| Short and long words | Record the first fully drawn frame, first spoken word, last audible syllable and start of the next draw. Each card speaks English, Korean and Vietnamese once each at codec volume 100, with slower voices and a pause between languages. The view stays at least 10 seconds after the draw and at least 1.5 seconds after audio drains. |
| Front click and hold | Click and hold during speech and after speech. The picture hops once per gesture and returns to rest. Compare the audio and next-card start against a recording without button presses. Check for visible ghosting after repeated clicks. |
| Movement | Up click advances one picture and Down click goes back one. In Yomimon, clicks can cross set boundaries within the day’s topic. Up and Down holds move to the following and preceding topic. The first and last pictures and topics wrap. Side-button navigation requires a fresh gesture after speech. |
| Sleep and wake | Hold Up and Down together after speech. The screen shows a moon, Sleeping, and the wake shortcut before the device sleeps. Try waking with either button alone, then release and hold both at once. A same-day wake replays the retained card. A wake on another day opens the new day's default topic. |

Record the board revision, flash checksums, verification date, test clock settings, measured full and partial refresh times, and observed results for each row. Keep the physical run separate from Mac test results.
