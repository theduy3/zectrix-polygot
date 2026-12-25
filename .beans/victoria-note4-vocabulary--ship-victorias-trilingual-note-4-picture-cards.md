---
title: "Ship Victoria’s trilingual Note 4 picture cards"
status: todo
type: epic
priority: normal
created_at: 2026-11-28T05:03:35Z
updated_at: 2026-11-28T05:03:35Z
blocked_by: 
  - victoria-note4-player
tags:
  - "lane:afk"
verify: formal
---

## Outcome

Deliver a standalone monochrome Zectrix Note 4 picture player for Victoria with four cards per topic per day, on a seven-day repeating schedule. The child sees one picture at a time and hears the word in English, Korean and Vietnamese. The firmware player and asset bundle are the required delivery. The content bean precedes the player bean.

## Approved mockup

- Approval received on 2026-11-28 after the weekly A–Z schedule was confirmed.
- Approved HTML `/Users/theduy/.local/share/salonx-audits/victoria-note4c-vocabulary-20261127/index.html` (`victoria-note4-vocabulary-v10`). Browser rendering previews the approved starter art and sample voices. The mockup date picker illustrates the weekly scheme and the plan defines the full deck. Carry this HTML into `plans/victoria-note4-vocabulary-mock.html` in the next authorized PR so workers can access it.
- References `/Users/theduy/Repo/hearth/docs/BOARD.md` and Hearth’s monochrome display driver for Note 4 hardware, `/Users/theduy/Repo/zectrix-note4c-catthew` for drained audio and shutdown patterns, and `/Users/theduy/Repo/polyglot/docs/source/victoria-12-month-plan.md` for familiar vocabulary.

## evidence

- Deliver the bundle validation and on-device evidence in the child beans. Show a physical-device walkthrough of a daily topic, its four-card wrap, a second weekday’s different deck, and a Front click during speech with uninterrupted audio. Include compile/test results, a hardware and fixture identification, and any outstanding hardware limitations.

## pstack pass

- [ ] ponytail_instructions at seat-start
- [ ] /pstack:tdd
- [ ] implement
- [ ] /pstack:no-comments + /pstack:unslop
- [ ] /pstack:principle-fix-root-causes on debugging
- [ ] /pstack:principle-test-behavior-not-implementation on tests
- [ ] /pstack:show-me-your-work evidence
- [ ] fleet-done DONE
