# Mania - Style Guide v1

Derived from manixentertainment.com (dark scheme, violet accent, Space Grotesk / Inter, 0 px radius).
No logos, icons from the site, or imagery.

## Color Palette

| Token | Hex | Use |
|---|---|---|
| `--bg` | `#0A0A0F` | Window background |
| `--surface` | `#08080D` | Lane rows, waveform wells, inputs |
| `--surface-2` | `#111118` | Header/footer bands, hover on rows |
| `--border` | `#1F1F2A` | All 1 px outlines and dividers |
| `--border-strong` | `#2E2E3D` | Hovered outlines, knob track |
| `--text` | `#C8C8D2` | Default text, values |
| `--text-strong` | `#FAFAFA` | Title, lane names, primary button text |
| `--muted` | `#828997` | File names, units, inactive labels |
| `--accent` | `#9333EA` | SPIN fill, active toggles, knob value arcs |
| `--accent-2` | `#AA5AF7` | Waveforms, playheads, hover, solo, glow |
| `--wave` | `rgba(170, 90, 247, 0.55)` | Waveform fill |
| `--meter-ok` / `--meter-hot` / `--meter-clip` | `#22C55E` / `#F59E0B` / `#EF4444` | Meters only |

**Glow** (SPIN and the playhead only): `0 0 24px rgba(147, 51, 234, 0.45)`. While SPIN is pressed, the glow intensifies to 0.7 for 180 ms.

## Typography

Fonts are bundled locally (`Design/fonts/`, OFL licences included). They are embedded as base64 in the test HTML and served by the resource provider in production. No CDN is used.

| Role | Font | Size / weight / tracking |
|---|---|---|
| Title "MANIA" | Space Grotesk | 22 px / 700 / 0.18em, uppercase |
| SPIN label | Space Grotesk | 20 px / 700 / 0.2em, uppercase |
| Lane names, buttons, section labels | Space Grotesk | 12–13 px / 600 / 0.08em, uppercase |
| Values, file names, badges | Inter | 11 px / 500, `font-variant-numeric: tabular-nums` |
| Status bar | Inter | 10.5 px / 400, muted |

## Spacing

- Base unit is 4 px. Paddings are 8 / 12 / 16. Gaps between lane rows are 4 px.
- Lane row height is 57 px. The header is 56 px, the footer 80 px and the status bar 22 px.
- The control cluster in each row uses 8 px gaps and stays vertically centred.

## Control Styles

| Control | Style |
|---|---|
| **Knob** | 30 px (lane), 34 px (trim), 40 px (master). 270° sweep. The track is a 3 px `--border-strong` arc; the value arc is 3 px `--accent`. Bipolar knobs (filter, pan) draw from 12 o'clock. The pointer is a 2 px `--text-strong` line from the centre. The face is flat `--surface` with no gradient. |
| **Toggle button** | Square, 1 px `--border`, label in Space Grotesk 11 px. When on: fill `--accent`, text `--text-strong`. Solo-on uses `--accent-2`. |
| **Primary button (SPIN)** | 220 × 52 px, fill `--accent`, square corners, glow. Hover lightens to `--accent-2`. Active presses down 1 px. |
| **Secondary button** | Transparent, 1 px `--border`, text `--text`. Hover: border `--border-strong`, text `--text-strong`. |
| **Segmented** | Joined square cells, 1 px `--border`. The selected cell is filled `--accent`. |
| **Select (ROOT)** | Looks like a secondary button with a caret. The menu is `--surface` with a 1 px border; the hovered row is `--surface-2`. |
| **Waveform** | Mirrored peaks filled with `--wave`, plus a 1 px peak line in `--accent-2`. Bar lines are `--border-strong`, beat ticks are `--border`. Out-of-crop bars sit at 25 % opacity. The playhead is a 2 px `--accent-2` line with glow. |
| **Meter** | A 6 px vertical bar (lane) or 2 × 6 px (master). The gradient changes colour at −12 dBFS (amber) and −3 dBFS (red). A peak-hold tick stays for 1 s. |
| **Badges** | Inter 10 px with a 1 px `--border` and 2 × 6 px padding. A retune badge reads `Am → A♭m`, with the arrow and target in `--accent-2`. |

## UI States (examples)

- **Fresh session:** all lanes are empty and the waveform areas say "Add a pack to start". SPIN is disabled at 35 % until the pool has loops.
- **Scanning:** the status bar reads "Scanning Deep House Vol 3.zip … 214 / 600". ADD PACK shows a spinner. Playback continues.
- **Ready:** the status bar reads "412 loops · 3 packs · seed 7F3A-91C2".
- **Export:** the DRAG handle shows a progress ring, then a toast at the bottom right reads "KICK_126_Am_4f1c.wav saved to Music\Mania\Exports\Session 12".
