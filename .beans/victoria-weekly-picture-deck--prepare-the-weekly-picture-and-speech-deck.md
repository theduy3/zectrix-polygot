---
title: "Prepare the weekly picture and speech deck"
status: todo
type: task
priority: normal
created_at: 2026-11-28T05:03:35Z
updated_at: 2026-11-28T05:03:35Z
blocked_by: []
tags:
  - "lane:afk"
---

## Scope

Build the offline content bundle and its asset validation in Monica. Use Polyglot’s family vocabulary and the approved 28 starter drawings as references. Select the remaining familiar, drawable words for an 18-month-old. Keep each card to a bold black-and-white picture-book illustration of one subject on white. On ABC cards pair the uppercase English letter with a recognizable illustration. Store no child data.

- Curriculum reference `/Users/theduy/Repo/polyglot/docs/source/victoria-12-month-plan.md`.
- Approved starter deck `/Users/theduy/.local/share/salonx-audits/victoria-note4c-vocabulary-20261127/full-deck-review/all-28.png`. Individual source frames are embedded in the approved HTML referenced by the epic.
- Produce a manifest indexed by Monday-based weekday, topic, and card index. Use Animals, Fruit, ABC, Toys, Body Parts, Food & Drinks, Everyday Objects in that order. Each of the 49 weekday/topic combinations has four cards, for 196 slots. Topic sets change from one weekday to the next, including Sunday to Monday. Reuse a picture or audio asset across categories when the subject and spoken label are identical. Preserve the approved starter sets in the weekly deck.
- ABC covers A–D Monday, E–H Tuesday, I–L Wednesday, M–P Thursday, Q–T Friday, U–X Saturday, and Y, Z, E, T Sunday. E and T are review picks. Pair each letter with an English word beginning with that letter, such as X with xylophone. Say the pictured word in the three languages.
- Export 400 × 300 packed black-and-white frames with Hearth’s 1bpp convention, MSB first with 1 for white. Generate natural synthesized voice assets offline with a permitted voice source. Store each language clip once per word and normalize it to mono 16 kHz signed 16-bit PCM for playback. Measure the full bundle against the planned partition on Hearth’s 16 MB flash layout. If raw clips exceed the budget, encode all clips as IMA ADPCM and decode them to the same PCM format during playback. Record the selected format in the manifest and deliver one format. Synthesize at a rate of 115 words per minute and leave 750 ms between languages during playback. Keep pronunciation and pauses intact on longer cards.

## evidence

- Manifest validation shows 7 weekdays × 7 topics × 4 cards, seven distinct sets per topic, complete A–Z, named Sunday review letters, and valid picture and three audio references per slot.
- Asset validation reports 15,000-byte native frames and expected audio format. Report bundle size against the selected Note 4 flash layout and any reuse. Include a pronunciation and pacing spot-check across the three languages and representative ABC art from beyond A–D.

## pstack pass

- [ ] ponytail_instructions at seat-start
- [ ] /pstack:tdd
- [ ] implement
- [ ] /pstack:no-comments + /pstack:unslop
- [ ] /pstack:principle-fix-root-causes on debugging
- [ ] /pstack:principle-test-behavior-not-implementation on tests
- [ ] /pstack:show-me-your-work evidence
- [ ] fleet-done DONE
