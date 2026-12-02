# Mania - UI Specification v1

**Framework:** WebView (WebView2). **Style source:** manixentertainment.com (see `v1-style-guide.md`).
**Branding:** no logos or images. The title is the text "MANIA" set in Space Grotesk.

## Layout

- **Window:** 1100 × 720 px design size. It can be resized from 900 × 600 to 1600 × 1040 with the aspect ratio locked.
  The whole UI scales uniformly, so the HTML is laid out at 1100 × 720 and scaled with a CSS transform.
- **Sections (top to bottom):**

| Section | Height | Contents |
|---|---|---|
| Header | 56 px | MANIA title · pack info · ADD PACK / NEW / OPEN / SAVE · KEY toggle + ROOT + SCALE · UNDO / REDO · host BPM readout |
| Lane area | 9 rows × 57 px + 8 × 4 px gaps + 2 × 8 px padding (561 px) | Nine lane rows (see below) |
| Footer | 80 px | TRANSIENTS + TRIM + LIMITER · **SPIN** · DRAG ALL · MASTER + stereo meter |
| Status bar | 22 px | Scan status / pool count / seed · build number |

### Lane row (1084 px wide, 57 px tall)

```
| idx | NAME ▾ / loop file / [126] [Am→A] | ▕▕ waveform with 8-bar grid, crop region, playhead ▏▏ | LOCK | 🎲 | M | S | ◉VOL | ◉FLT | ▮meter | ⌄ | DRAG |
  28    140                                 flexible (~560)                                     ~330 total controls
```

- **Name block.** The lane type (Space Grotesk, 13 px, uppercase) opens the lane menu when clicked: change lane type, or "Show in Explorer".
  Under it sits the loop file name (Inter 11 px, muted, truncated with an ellipsis). The badges show source BPM and key, with an arrow and the target when KEY retunes the loop.
- **Waveform.** A canvas showing peaks of the rendered loop, with bar lines every bar and beat ticks.
  The crop region is drawn at full strength; bars outside it are dimmed to 25 %. A violet playhead moves across.
  You can drag the crop edges directly on the waveform.
- **Controls:** LOCK (toggle), re-spin (dice), M (mute), S (solo), VOL knob, FILTER knob (bipolar, centre detent), a 6 px vertical meter, an expand chevron, and DRAG.
- **Expand drawer.** The chevron opens a 44 px drawer under the row, overlaying the next row. It holds PAN (knob), CROP START (bar stepper 1–8), LENGTH (1 / 2 / 4 / 8 segmented), NUDGE (−15…+15 sixteenths stepper) and SHOW IN EXPLORER. Only one drawer is open at a time, and Esc closes it.

### Lane states

| State | Visual |
|---|---|
| Normal | Surface `#08080D`, 1 px border `#1F1F2A` |
| Locked | 3 px violet left edge, LOCK button filled violet |
| Muted | Waveform and name at 35 % opacity |
| Soloed | S button filled `#AA5AF7`; non-solo lanes dim to 35 % |
| Empty | Waveform area shows "No loop in your packs is named for VOCAL. Click the name to choose another type." |
| Re-rendering | Thin indeterminate bar along the bottom edge of the waveform |
| Just spun | 180 ms violet flash on the waveform border |

## Controls

### Header / global

| Parameter | Element id | Type | Position | Range | Default |
|---|---|---|---|---|---|
| `key_on` | `key_on` | Toggle button "KEY" | Header centre | off/on | on |
| `key_root` | `key_root` | Select | Right of KEY | C–B | A |
| `key_scale` | `key_scale` | Segmented MIN / MAJ | Right of ROOT | Minor/Major | Minor |
| (action) undo / redo | `btn_undo`, `btn_redo` | Icon buttons | Header right | - | - |
| (action) add pack / new / open / save | `btn_add_pack`, `btn_new`, `btn_open`, `btn_save` | Secondary buttons | Header left-centre | - | - |

### Per lane (N = 1–9)

| Parameter | Element id | Type | Position | Range | Default |
|---|---|---|---|---|---|
| `lane{N}_lock` | `lane{N}_lock` | Toggle "LOCK" | Row controls | off/on | off |
| (action) re-spin | `lane{N}_respin` | Dice icon button | Row controls | - | - |
| `lane{N}_mute` | `lane{N}_mute` | Toggle "M" | Row controls | off/on | off |
| `lane{N}_solo` | `lane{N}_solo` | Toggle "S" | Row controls | off/on | off |
| `lane{N}_vol` | `lane{N}_vol` | Knob 30 px | Row controls | -60…+6 dB | 0 dB |
| `lane{N}_filter` | `lane{N}_filter` | Bipolar knob 30 px | Row controls | LP ◄ 0 ► HP | 0 |
| `lane{N}_pan` | `lane{N}_pan` | Knob 26 px | Drawer | L…R | C |
| crop / nudge (session) | `lane{N}_crop_start`, `lane{N}_crop_len`, `lane{N}_nudge` | Stepper / segmented / stepper | Drawer | 1–8 / 1,2,4,8 / ±15 | 1 / full / 0 |
| (action) drag | `lane{N}_drag` | Drag handle "DRAG" | Row right edge | - | - |

### Footer

| Parameter | Element id | Type | Position | Range | Default |
|---|---|---|---|---|---|
| `transients` | `transients` | Segmented OFF / S / M / L | Footer left | choice | OFF |
| `trim` | `trim` | Knob 34 px | Footer left | 0–100 % | 50 % |
| `limiter_on` | `limiter_on` | Toggle "LIMIT" | Footer left | off/on | on |
| (action) spin | `btn_spin` | Primary button 220 × 52 | Footer centre | - | - |
| (action) drag all | `btn_drag_all` | Secondary button | Right of SPIN | - | - |
| `master_vol` | `master_vol` | Knob 40 px | Footer right | -60…+6 dB | 0 dB |
| (meter) | `master_meter` | Stereo bar meter | Footer far right | - | - |

## Interaction rules

- **Knobs:** drag vertically (shift for fine), mouse wheel steps, double-click resets to default. A value tooltip shows while dragging.
- **Keyboard:** SPACE = SPIN, Ctrl+Z / Ctrl+Shift+Z = undo / redo, 1–9 = re-spin that lane, Shift+1–9 = toggle LOCK.
  Keys only work while the plugin window has focus.
- **DRAG:** when the pointer enters a handle, Mania pre-renders the file and the handle shows a progress ring. On pointer-down it starts the OS drag. A toast confirms "Saved to Music\Mania\Exports\…".
- **No modal dialogs** except the native folder/zip picker and Save/Open dialogs.

## Color Palette

- Background: `#0A0A0F`
- Surface: `#08080D`
- Border: `#1F1F2A`
- Text: `#C8C8D2` / strong `#FAFAFA` / muted `#828997`
- Primary accent: `#9333EA`
- Secondary accent: `#AA5AF7`
- Meter: `#22C55E` → `#F59E0B` → `#EF4444`

## Style Notes

- Sharp, flat and dark, like the Manix site: square corners, 1 px borders, no shadows.
  The **SPIN button and the playheads** are the only elements that glow.
- Violet is used sparingly: SPIN, active toggles, knob arcs, playheads and waveforms. Everything else is grayscale.
- Uppercase Space Grotesk for labels with intent (lane names, buttons). Inter for values and file names.
- Original layout; it does not follow the reference product's interface.
