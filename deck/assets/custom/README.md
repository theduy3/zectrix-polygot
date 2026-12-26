# Custom pictogram artwork

Monochrome pictograms for the custom TALK and SHAPE cards: one 400x300 mode-1
PNG per card ID, white background, black ink. These replace the earlier scratch
placeholders.

## Canvas conventions (matches the deck pipeline)

- 400x300, Pillow mode `1`, strictly black/white pixels (no grayscale
  dependence); each frame is exactly 400*300/8 = 15000 bytes when packed.
- The bottom 48 px are the caption strip (Korean / English / Vietnamese) and the
  top 12 px are hop headroom (`captions.py`: `HOP_HEADROOM = 12`,
  `PICTURE_HEIGHT = HEIGHT - CAPTION_HEIGHT`). Artwork is centered in the active
  picture area, x in [0, 400), y in [12, 252), whose center is (200, 132). No
  ink touches the frame edges, the hop headroom, or the caption strip.
- Simple thick vector-like shapes, no text inside the artwork.

## Generation

The PNGs are drawn programmatically with Pillow (4x supersampled vectors
thresholded to mode 1) by `deck/build_custom_art.py`, which needs only Python
and Pillow:

```sh
uv run --with pillow==13.0.0 python deck/build_custom_art.py
```

The command regenerates all 42 PNGs into this directory and validates them.
Validation on its own (exit code 1 on any failure):

```sh
uv run --with pillow==13.0.0 python deck/build_custom_art.py --check
```

Use `--out DIR` to render or check a different directory. The script shares the
frame geometry constants with `deck/validate.py` and does not modify the
existing deck pipeline; these files are drop-in assets loaded by ID filename.

## Card inventory

### TALK — core toddler words and signs

| File | Word | Artwork |
|---|---|---|
| TALK001.png | hello | smiling face with a hand waving beside it |
| TALK002.png | bye-bye | small figure walking away, hand raised waving with motion arcs |
| TALK003.png | yes | thumbs-up hand |
| TALK004.png | no | palm-out hand with side-to-side wag arcs (small counterpart of stop) |
| TALK005.png | thank you | two hands pressed together, fingertips up |
| TALK006.png | please | open upturned hand |
| TALK007.png | more | two hands with bunched fingertips meeting at the center |
| TALK008.png | all done | two open hands flipped outward, small motion arcs |
| TALK009.png | help | child figure raising one arm high |
| TALK010.png | mine | child with the hand pressed back on its own chest |
| TALK011.png | again | circular arrow around a small ball |
| TALK012.png | pick me up | child figure with both arms raised |
| TALK013.png | mommy | female bust, long hair framing the face |
| TALK014.png | daddy | male bust, short hair cap, wide shoulders |
| TALK015.png | grandma | hair in a bun, glasses |
| TALK016.png | grandpa | bald head with white side-hair puffs, thin mustache |
| TALK017.png | baby | small swaddled baby with one hair curl |
| TALK018.png | love | big and small faces cheek to cheek, one heart above |
| TALK019.png | wave | large close-up waving hand with motion arcs on both sides |
| TALK020.png | clap | two hands angled inward, fingertips meeting, motion arcs |
| TALK021.png | kiss | lips with a small heart |
| TALK022.png | hug | two figures facing each other, arms wrapped at staggered heights |
| TALK023.png | stop | large bold centered palm |
| TALK024.png | wait | raised index finger on a fist plus a small clock |
| TALK025.png | come here | hand with the index finger curling inward, motion arc |
| TALK026.png | go | figure striding right with motion lines |

### SHAPE — large centered silhouettes and thick outlines

| File | Shape |
|---|---|
| SHAPE001.png | circle (ring) |
| SHAPE002.png | square (thick outline) |
| SHAPE003.png | triangle (thick outline) |
| SHAPE004.png | heart (solid) |
| SHAPE005.png | rectangle, clearly wider than tall (thick outline) |
| SHAPE006.png | star (solid) |
| SHAPE007.png | diamond (thick outline) |
| SHAPE008.png | oval, horizontal (ring) |
| SHAPE009.png | line, thick horizontal bar |
| SHAPE010.png | cross / plus (solid, rounded arms) |
| SHAPE011.png | arrow pointing right |
| SHAPE012.png | dot, small filled circle |
| SHAPE013.png | zigzag (bold) |
| SHAPE014.png | spiral (bold) |
| SHAPE015.png | crescent moon |
| SHAPE016.png | oval, vertical variant (ring) |

SHAPE016 was kept (rather than omitted) because the integration placeholders
already referenced it; a vertical oval reads distinctly from SHAPE008 at a
glance.

## Design notes

- No and stop intentionally share the palm vocabulary: no is smaller with
  side-to-side wag arcs, stop is the largest palm on the sheet, bold and
  centered.
- Hello, bye-bye and wave all wave, but read distinctly: hello pairs the wave
  with a face, bye-bye shows a figure walking away, wave is the close-up hand
  alone.
- Faces are white with black features inside black hair silhouettes; age cues
  are shapes only (bun, glasses, side puffs, mustache) since gray is not
  available.
- Overlapping same-color limbs (mine, hug) are separated with thin white
  cut lines so the monochrome merge stays readable.
