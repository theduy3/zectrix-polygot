---
title: "Build the offline monochrome Note 4 player"
status: todo
type: task
priority: normal
created_at: 2026-11-28T05:03:35Z
updated_at: 2026-11-28T05:03:35Z
blocked_by: 
  - victoria-weekly-picture-deck
tags:
  - "lane:afk"
verify: formal
---

## Scope

Create Monica firmware for the monochrome Note 4. Use Hearth’s board and 1bpp display path. Reuse the board gesture tracker and codec ownership patterns from the references and Catthew’s drained media completion behavior. Use Catthew as a reference for speaker completion and shutdown; target Hearth’s panel. Keep playback and display updates independent. Bundle the deck locally and stream its selected audio format as mono 16 kHz PCM to the codec. Use the board RTC for the local weekday. Boot or wake into the day’s opening topic when the date has changed. Seed the RTC from local time during setup and default to Monday if the clock is invalid. Apply a date change during a session at the next card boundary after speech finishes. A manual topic change applies for the current day/session.

## Acceptance criteria

- The daily default cycles Animals Monday through Everyday Objects Sunday in manifest order. Open at the first card of the default or newly selected topic. Loop within its four cards with wrapping in both directions. Topic navigation wraps too.
- Start speech after a new picture has finished drawing. Play the word once in each language, in English → Korean → Vietnamese order, at codec volume 100. Use one audio owner and wait for actual output drain. Retain the picture until the later of 10 seconds after it becomes visible and 1.5 seconds after audio drains. With no action, start the next picture. Speech asset and display failures must not be counted as successfully presented cards. A display failure retains the last good frame and stops automatic advancement until a fresh navigation gesture retries a draw.
- Front click animates the current picture only, during speech and during the post-speech window. Animate with one raised pose and a return to rest using bounded, byte-aligned monochrome partial refresh following a full 1bpp baseline. Use one display owner, coalesce rapid taps into the current hop and let navigation or auto-advance supersede stale hop frames. The gesture never starts, restarts, interrupts, delays or queues speech, changes the selected card, or resets the advance deadline.
- Front hold and Up click advance. Down click goes back. Up hold and Down hold change topics in the respective direction. A held Up + Down chord takes precedence over individual events and toggles sleep/wake. Use GPIO light-sleep wake plus fresh chord recognition; individual wake signals must leave the app asleep. Same-day wake resumes the retained card and gives it a fresh playback. Require release before accepting a new gesture. Navigation and sleep gestures begun during speech are discarded through release. Do not queue them. If a fresh hold starts in the post-speech window, allow it to resolve before automatic advance so the hold thresholds remain usable.
- Leave the child-facing screen to the picture and the ABC letter where relevant. Run without Wi-Fi, upload, microphone capture, or a server.

## evidence

- Report the reproducible firmware build and host test counts. Demonstrate card and category wrap, seven-day recurrence and rollover, ABC A–Z reachability, independent timing and ordering of audio and hop under rapid taps, playback input suppression including presses spanning drain, gesture precedence, and hold resolution at the advance deadline. Include formal state analysis of speech ownership, stale frames, progress and chord sleep/wake transitions.
- On a confirmed monochrome Note 4, report measured full and partial refresh times, hop readability and ghosting after repeated taps, visible-to-advance timings for a short and long card, complete passes at configured codec volume 100, and two-button sleep/wake including attempted single-button wake. Document the exact board, firmware build and observed results.

## pstack pass

- [ ] ponytail_instructions at seat-start
- [ ] /pstack:tdd
- [ ] implement
- [ ] /pstack:no-comments + /pstack:unslop
- [ ] /pstack:principle-fix-root-causes on debugging
- [ ] /pstack:principle-test-behavior-not-implementation on tests
- [ ] /pstack:show-me-your-work evidence
- [ ] fleet-done DONE
