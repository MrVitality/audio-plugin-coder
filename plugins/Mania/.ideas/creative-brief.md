# Mania - Creative Brief

**Brand:** Manix Entertainment
**Type:** Loop-groove instrument (VST3, Windows)
**Reference:** Functional behaviour modelled on a commercial loop-groove generator
(see `reference-analysis.md`). All code, artwork, copy and naming in Mania are original.

## Hook

**"Point it at your packs. Spin until the floor moves."**

Mania turns any pile of sample packs into a full, nine-lane groove that is in time and in key, with one button.
Built for producers and DJs who need a starting groove fast: house, tech house, EDM, open-format edits.

## Description

Mania is a loop instrument that sits on a track in your DAW. You load one or more sample packs
(folders or `.zip` files). Mania scans every audio file, keeps only the **loops**, reads each file name
to decide what the loop is (kick, bass, hats, and so on), works out its tempo and key, and drops it
into a pool. Press **SPIN** and Mania picks one loop for each of nine lanes and plays them together,
locked to the host tempo and the project key. Keep spinning until something grooves, **LOCK** the lanes
you like, and re-spin the rest. When it works, **drag** one loop or the whole groove straight into
your DAW as audio.

### The nine lanes

| # | Lane | Retuned by KEY? | Gated by TRANSIENTS? |
|---|------|-----------------|----------------------|
| 1 | KICK   | Never | Never |
| 2 | BASS   | Yes, ±1 semitone max | Never |
| 3 | HATS   | Never | Yes |
| 4 | CLAP   | No (only if tuned) | Yes |
| 5 | PERC 1 | Tuned perc only, ±2 st toward root or fifth | Yes |
| 6 | PERC 2 | Tuned perc only, ±2 st toward root or fifth | Yes |
| 7 | TOPS   | Never | Yes |
| 8 | LEAD   | Yes, ±1 semitone max | Never |
| 9 | VOCAL  | Never | Never |

### Core behaviour

1. **Pack loading.** You can load a folder (recursive) or a `.zip`. Supported files are WAV, AIFF, MP3, FLAC and OGG.
   **ADD PACK** blends another pack into the pool without changing what is playing.
   **NEW** (clear pool) starts fresh. The whole pool is saved with the DAW project.
2. **Sorting by file name.** Keywords in each file name decide the lane (full table in `parameter-spec.md`).
   Some files are left out: one-shots, hits, FX, risers, textures, pads, fills and full drum loops.
   A file whose name doesn't say what it is goes into no lane. Mania doesn't guess lanes from the audio.
3. **Tempo lock.** Each loop is time-stretched on its own to the host BPM. Its source BPM comes from the
   file name when it's there (e.g. `126`, `126bpm`). Otherwise Mania works it out from the file length,
   assuming whole bars of 4/4 and choosing the bar count that gives a BPM between 70 and 180.
   Small bounce errors are corrected. Loops longer than 8 bars are trimmed to their first 8.
4. **KEY.** Pick a root and a scale (major or minor). KEY is on by default and one click turns it off.
   - Each loop's key comes from its file name. Supported forms are `C`, `Am`, `F#m`, `Bb min`, `C Major` and Camelot codes (`8A`).
   - For BASS and LEAD, SPIN prefers loops already in key, or loops that can reach it within ±1 semitone,
     and pitch-shifts them the last step.
   - Tuned percussion leans into the root or the fifth, within ±2 semitones.
   - KICK, HATS, TOPS and VOCAL are never retuned. A loop with no key in its name is left as it is.
5. **SPIN, LOCK and re-spin.** SPIN re-rolls every unlocked lane. Each lane has its own re-spin (dice) button.
   Spins are seeded randomly per session, so two users never get the same first groove.
6. **Lane type.** Click a lane name to change which kind of sound it plays (any lane can be any type),
   or to show the loop's file in Explorer.
7. **Shaping.** For each lane:
   - **CROP** to a bar range: which bar it starts on and how many bars play (1/2/4/8).
   - **NUDGE** the beats through the file in 1/16 steps.
   - A **volume** dial, pan, mute and solo.
   - A one-knob DJ **FILTER** (left = low-pass, right = high-pass, centre = off).
8. **TRANSIENTS + TRIM.** TRANSIENTS (OFF / S / M / L) gates each drum hit shorter, from snappy to loose,
   and TRIM fine-tunes the gate. KICK, BASS, LEAD and VOCAL are never gated.
9. **Drag out (export).** Each lane has a **DRAG** handle, and the header has **DRAG ALL**. Dragging renders
   the loop as you hear it (tempo, key, crop, nudge, gate, volume and filter baked in) to a WAV and starts
   an OS drag onto DAW tracks. Every rendered clip is kept in a permanent folder,
   `Music\Mania\Exports\<session>\`, so DAW projects find their audio again later.
10. **Session + undo.** UNDO and REDO step back through every action: spin, lock, crop, nudge, volume,
    FX, key, pack loads and lane-type changes. **SAVE** / **OPEN** writes or reads a `.mania` session file
    (pack paths, pool, lanes, mix and settings).

### Safety principle (non-negotiable)

**Mania never makes a sudden loud sound.**
- Loop switches crossfade (≈10 ms) and wait for the next bar line.
- A soft limiter sits on the output.
- A missing file is skipped quietly; it is never replaced with noise.

## Sonic character

Clean and transparent. Mania is a groove builder, not a colour box. Time-stretching and pitch-shifting
should sound clean on drums (transient-preserving) and on tonal material (formant-safe for vocals,
which are never pitched anyway). The only character is the DJ filter and the gate.

## Visual direction (Manix)

Dark mode first, high-energy and modern, for an EDM / house / club audience with no pastel clichés.
The interface should read well in screenshots for Instagram and TikTok.
**The style template is manixentertainment.com.** Its tokens are in `brand-reference.md`:
a near-black base, a violet accent, Space Grotesk for headings, Inter for body text, and sharp 0 px corners.
**No logos, wordmarks or brand images go in the UI.** Only the plain word "MANIA" in the type style.
The layout is original Manix work and does not copy the reference product's interface.

## Naming (Mania vocabulary)

| Function | Mania name |
|----------|------------|
| Generate a groove | **SPIN** |
| Hold a lane | **LOCK** |
| Per-lane re-roll | **re-spin** (dice icon) |
| Add another pack | **ADD PACK** |
| Export as audio | **DRAG** / **DRAG ALL** |
| Key lock | **KEY** |

## Business notes

- Mark may sell Mania later. Keep it fully original: no reference assets, text, artwork or trademarks.
- v1 has no licence or demo system. Leave a clean seam in the code (export gate) for adding one later.
- Platform: Windows 10/11 64-bit, VST3 only.

## Out of scope (v1)

- macOS / AU / AAX
- A licensing, demo timer or crash REPORT system
- Guessing lanes from the audio (classification is by file name only)
- Detecting key from the audio
