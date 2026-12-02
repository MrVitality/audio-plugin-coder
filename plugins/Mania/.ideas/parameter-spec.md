# Mania - Parameter Specification

Mania has two kinds of control:

- **A. Automatable parameters.** These are APVTS host parameters. The host saves and automates them.
- **B. Session state.** This is non-automatable data: loops, pool and per-lane edits. It is saved in the plugin
  state chunk and in `.mania` session files, and it is covered by UNDO/REDO.

Lane index `N` runs from 1 to 9: KICK, BASS, HATS, CLAP, PERC1, PERC2, TOPS, LEAD, VOCAL.

---

## A. Automatable parameters

### Global

| ID | Name | Type | Range | Default | Unit |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `master_vol` | Master | Float | -60.0 to +6.0 | 0.0 | dB |
| `key_on` | KEY | Bool | off / on | on | - |
| `key_root` | Root | Choice | C, C#, D, D#, E, F, F#, G, G#, A, A#, B | A | - |
| `key_scale` | Scale | Choice | Minor, Major | Minor | - |
| `transients` | Transients | Choice | OFF, S, M, L | OFF | - |
| `trim` | Trim | Float | 0.0 to 100.0 | 50.0 | % |
| `limiter_on` | Safety Limiter | Bool | off / on | on | - |
| `fill_every` | Fill Every | Choice | Off, 4 bars, 8 bars | Off | - |
| `fill_style` | Fill Style | Choice | Swap, Drop, Roll | Swap | - |

### Per lane (×9, `N` = 1-9)

| ID | Name | Type | Range | Default | Unit |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `lane{N}_vol` | Lane Volume | Float | -60.0 to +6.0 | 0.0 | dB |
| `lane{N}_pan` | Lane Pan | Float | -1.0 to +1.0 | 0.0 | L/R |
| `lane{N}_filter` | Lane Filter | Float | -1.0 to +1.0 (−: LP, +: HP, 0: bypass) | 0.0 | - |
| `lane{N}_mute` | Lane Mute | Bool | off / on | off | - |
| `lane{N}_solo` | Lane Solo | Bool | off / on | off | - |
| `lane{N}_lock` | Lane Lock | Bool | off / on | off | - |
| `lane{N}_swing` | Lane Swing | Float | 0.0 to 100.0 | 0.0 | % |

That makes 9 + (7 × 9) = **72 parameters**. The VST3 adds a bypass parameter, and MIDI-CC parameter emulation is turned off.

**Parameter notes**
- `transients` sets the gate hold per hit: S ≈ 60 ms, M ≈ 120 ms, L ≈ 220 ms. `trim` scales it between 0.5× and 1.5×.
  It is never applied to KICK, BASS, LEAD or VOCAL, whatever the lane type.
- The `lane{N}_filter` curve is exponential. Full left gives a 200 Hz LP, full right a 4 kHz HP, at resonance 0.7.
  Around 0 there is a ±0.03 dead zone where the filter is fully bypassed.
- `lane{N}_lock` stops SPIN from replacing that lane. The per-lane re-spin still works on a locked lane.

---

## B. Session state (non-automatable, undoable)

### Per lane

| Field | Type | Range | Default |
| :--- | :--- | :--- | :--- |
| `type` | Enum | KICK, BASS, HATS, CLAP, PERC, TOPS, LEAD, VOCAL | the lane's own type |
| `loopId` | String (pool hash) | any pool entry or empty | empty |
| `cropStartBar` | Int | 0 to 7 | 0 |
| `cropLengthBars` | Int | 1, 2, 4, 8 | the loop's full length |
| `nudgeSteps` | Int | -15 to +15 (1/16 notes, wraps) | 0 |
| `alt` | String (pool id) | Drum lanes: the alternate loop FILL "Swap" plays (picked at SPIN) | empty |

### Global

| Field | Type | Notes |
| :--- | :--- | :--- |
| `packs` | List of paths | Folders or `.zip` files, in load order |
| `pool` | List of LoopInfo | Cached analysis (see below) |
| `seed` | uint64 | Random per session, advances with each spin |
| `sessionName` | String | Names the exports sub-folder |

### LoopInfo (cached analysis per file)

| Field | Source |
| :--- | :--- |
| `path` / `zipEntry` | file system |
| `hash` | path + size + mtime |
| `category` | file-name keywords |
| `bpm` | file name, else derived from length |
| `bars` | length × bpm / 240 (assumes 4/4), capped at 8 |
| `keyRoot`, `keyMode` | file name (may be unknown) |
| `isTunedPerc` | a PERC loop whose name carries a key |

---

## C. Classification rules (by file name)

Names are matched case-insensitively on word tokens. The separators `_ - . space` split tokens, and digits next
to words are split off (`Bass01` gives `bass`). The checks run in the order below.

**1. Exclude a file if any of these match:**
`one shot`, `oneshot`, `one-shot`, `hit`, `shot`, `fx`, `sfx`, `riser`, `uplifter`, `downlifter`, `sweep`, `impact`,
`crash`, `texture`, `atmos`, `atmosphere`, `ambience`, `pad`, `drone`, `fill`, `full`, `drum loop`, `drumloop`,
`drums`, `beat`, `kit`, `stem` (when combined with `mix`), and also any file shorter than 1 bar at its detected BPM.

**2. Map to a lane (first match wins):**

| Lane | Keywords |
| :--- | :--- |
| KICK | `kick`, `kik`, `bd`, `bassdrum` |
| CLAP | `clap`, `snare`, `snr`, `sd`, `rim` |
| HATS | `hat`, `hats`, `hihat`, `hh`, `openhat`, `oh`, `ch`, `closedhat`, `shaker` (if no `perc`) |
| TOPS | `top`, `tops`, `toploop`, `ride`, `cymbal`, `cym` |
| PERC | `perc`, `percussion`, `conga`, `bongo`, `tom`, `tambourine`, `tamb`, `clave`, `cowbell`, `block`, `bell`, `shaker` |
| BASS | `bass`, `bassline`, `sub`, `808`, `reese` |
| LEAD | `lead`, `synth`, `melody`, `chord`, `chords`, `stab`, `arp`, `pluck`, `keys`, `piano`, `organ`, `hook`, `riff` |
| VOCAL | `vocal`, `vox`, `voice`, `acapella`, `chant`, `spoken`, `adlib` |

The rule `bass` + `drum` resolves to KICK. VOCAL is checked before LEAD, so "Vocal Hook" goes to VOCAL. A PERC loop can go into either PERC1 or PERC2.

**3. BPM from the name.** Look for a number from 60 to 200 that stands alone or comes before `bpm`
(`126`, `126bpm`, `126_BPM`). Numbers that are part of a key or Camelot code are skipped.

**4. BPM from the length** (when step 3 fails). Try 1, 2, 4 and 8 bars of 4/4 and keep the candidate BPM that
falls in 70-180 and sits closest to a whole number. If the computed BPM is within ±0.5 % of a whole number, round it to that number.

**5. Key from the name.** Recognised forms:
- `C`, `C#`, `Db` followed by `m`, `min`, `minor`, `maj` or `major`
- `Am`, `F#m`
- Camelot `1A`-`12A` (minor) and `1B`-`12B` (major)

Single-letter tokens such as `A` or `E` count as keys only next to a mode word or a BPM token, to avoid false matches.

---

## D. KEY logic

When `key_on` is on, for each lane picked by SPIN or re-spin:

| Lane type | Rule |
| :--- | :--- |
| BASS, LEAD | Pick from loops whose key is within ±1 semitone of the target, after mapping relative major/minor to the target scale. Pitch-shift by the remaining distance. If none qualify, fall back to any loop and play it unshifted. |
| PERC (tuned) | Shift up to ±2 st so the loop's root lands on the target root or its fifth, whichever is closer. |
| PERC (untuned), CLAP | Never shifted. |
| KICK, HATS, TOPS, VOCAL | Never shifted, never filtered by key. |

## E. Export (DRAG)

- Output is a 24-bit WAV at the host sample rate, length `cropLengthBars` at host BPM, with every per-lane process baked in.
  Master volume is **not** applied.
- Files go to `%USERPROFILE%\Music\Mania\Exports\<sessionName>\<Lane>_<bpm>_<key>_<shortHash>.wav`.
- DRAG ALL renders all non-empty, non-muted lanes and drags them as a multi-file drop.
- There is a single `canExport()` check that always returns true in v1. It is the seam for future licensing.

## F. Extras (v0.1 additions)

**Swing** (`lane{N}_swing`)
- Swing works on the 16th grid inside each 8th note. The off-beat 16th starts swing/3 of a 16th later, so 100 % is a triplet shuffle.
- The off-beat slice plays at normal speed, so pitch never changes. The gap before it is a 3 ms fade.
- It works best on drum lanes. It applies to playback and to exports.

**SPIN groups**
- Drums: KICK, HATS, CLAP, PERC, TOPS.
- Music: BASS, LEAD, VOCAL.
- The group is decided by each lane's current type. LOCK is respected.

**Fills** (`fill_every`, `fill_style`)
- A fill plays in the last bar of every 4- or 8-bar phrase, counted from the host's bar 1. Only drum lanes take part.
- Swap: drum lanes play their alternate loop (`alt`). A lane with no alternate plays normally.
- Drop: the KICK lane fades out over 5 ms for the bar.
- Roll: beat 3 repeats its first 8th, then beat 4 repeats its first 16th, with 2 ms slice fades.
- Exports never include fills.

**Favourite / ban**
- Ratings are global, stored at `<user app data>/Mania/LoopRatings.xml` and keyed by loop id.
- Banned loops are never picked. Favourites are 3 times as likely. "Ban" also re-spins the lane.
- Ratings are not part of a session's undo history.

**MIDI map** (note-on, any channel; C1 = 36, as Ableton Live labels it)

| Note | Action |
| :--- | :--- |
| C1 (36) | SPIN |
| C#1 (37) | SPIN drums |
| D1 (38) | SPIN music |
| C2-G#2 (48-56) | Toggle mute, lanes 1-9 (the change shows in the DAW like a knob move) |
| C3-G#3 (60-68) | Re-spin lanes 1-9 |

Notes are queued on the audio thread and handled on the message thread at 50 Hz. Loop changes still land on the next bar line.
