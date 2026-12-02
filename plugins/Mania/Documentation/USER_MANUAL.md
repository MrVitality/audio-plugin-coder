# Mania — User Manual

**Manix Entertainment** · Version 0.1.0 · Windows VST3

Mania builds a full groove out of the sample packs you already own. Point it at a pack, and it sorts every loop into nine lanes, locks them to your project tempo and key, and plays them together. Hit **SPIN** until it grooves, **LOCK** what you like, and **DRAG** the loops straight onto your Live tracks.

---

## 1. Install

1. Copy `Mania.vst3` into `C:\Program Files\Common Files\VST3\`. The build script does this for you when it runs as administrator.
2. In Ableton Live 12, open **Settings → Plug-Ins** and click **Rescan**. Check that **Use VST3 Plug-In System Folders** is turned on.
3. Mania appears under **Plug-Ins → VST3 → Manix Entertainment → Mania**.

Mania is an **instrument**. Put it on a MIDI track. It needs no MIDI notes: it plays whenever Live's transport plays.

## 2. Quick start (Ableton Live 12)

1. Drag Mania onto a new MIDI track.
2. Click **+ ADD PACK** and choose **Folder…** or **.zip file…**.
3. Mania scans the pack and spins your first groove automatically. Press **Play** in Live.
4. Press **SPIN** (or **Space** while Mania's window has focus) to roll a new groove.
5. Click **LOCK** on the lanes you like, then keep spinning. The locked lanes stay put.
6. Happy with it? Drag a lane's **DRAG** handle, or **DRAG ALL**, onto Live's Arrangement or Session view.

## 3. The screen

| Area | What it does |
|---|---|
| **Header** | Pack and loop counts · ADD PACK · NEW · OPEN · SAVE · **KEY** with root and MIN/MAJ · Undo / Redo · Live's tempo |
| **Lanes 1–9** | KICK, BASS, HATS, CLAP, PERC, PERC, TOPS, LEAD, VOCAL. Each row shows its loop, tempo, bar count and key, with a waveform and moving playhead |
| **Footer** | TRANSIENTS (OFF/S/M/L) + TRIM · LIMIT (safety limiter) · **FILL** (OFF/4/8) + STYLE (SWAP/DROP/ROLL) · **DRUMS / MUSIC** · **SPIN** · DRAG ALL · MASTER |

### Lane controls

| Control | Action |
|---|---|
| **Lane name ▾** | Change what the lane plays (any lane can be any type), mark the loop ☆ **Favourite**, **Ban** it, **Clear all bans**, show the loop's file in Explorer, or open the exports folder |
| **LOCK** | SPIN leaves this lane alone. Re-spin still works on it |
| **Dice** | Re-spin just this lane |
| **M / S** | Mute / solo |
| **VOL / FLT** | Lane volume; one-knob DJ filter (left = low-pass, centre = off, right = high-pass) |
| **⌄** | Opens PAN, **SWING**, CROP START, LENGTH (1/2/4/8 bars), NUDGE (±15 sixteenths) and SHOW IN EXPLORER |
| **Waveform** | Drag the crop edges directly on the waveform |
| **DRAG** | Drag this loop into Live as audio |

Knobs: drag up and down (hold **Shift** for fine control), use the mouse wheel, or **double-click** to reset.

## 4. How Mania reads your packs

**File names decide the lane.** Mania reads the words in each loop's file name:

| Lane | Words it looks for |
|---|---|
| KICK | kick, kik, bd, bass drum |
| CLAP | clap, snare, snr, rim |
| HATS | hat, hats, hihat, hh, open hat, shaker (without "perc") |
| TOPS | top, tops, top loop, ride, cymbal |
| PERC | perc, percussion, conga, bongo, tom, tamb, clave, cowbell, bell, shaker |
| BASS | bass, bassline, sub, 808, reese |
| VOCAL | vocal, vox, voice, acapella, chant, spoken, adlib |
| LEAD | lead, synth, melody, chord(s), stab, arp, pluck, keys, piano, organ, hook, riff |

Mania leaves some files out:
- one-shots and hits;
- FX, risers and sweeps;
- textures, atmospheres and pads;
- fills;
- full drum loops;
- anything shorter than one bar.

Loops longer than 8 bars play their first 8.

- **Tempo** comes from a number in the name, such as `126` or `126bpm`. Without one, Mania works it out from the length, assuming the loop is bounced to whole bars.
- **Key** comes from the name, such as `Am`, `F#m`, `C Major`, or Camelot codes like `8A`.
- **Best naming:** `Bass_126_Am_Loop.wav` gives the sound, the BPM and the key.
- **Formats:** WAV, AIFF, MP3, FLAC, OGG. Packs can be folders, including sub-folders, or `.zip` files.
- **ADD PACK** blends another pack into the pool without changing what's playing.

## 5. KEY

Turn **KEY** on (it's on by default), then pick a root and MIN or MAJ.

- **BASS and LEAD:** SPIN picks loops that are in key, or within one semitone of it, and tunes them the last step.
- **Tuned percussion:** loops whose name has a key lean onto the root or the fifth, moving up to 2 semitones.
- **Never retuned:** KICK, HATS, TOPS and VOCAL.
- **No key in the name:** the loop is left as it is.

A retuned loop shows its badge as `G#m → Am`.

## 6. TRANSIENTS and TRIM

TRANSIENTS shortens each drum hit: **S** is snappy (~60 ms), **M** is medium (~120 ms) and **L** is loose (~220 ms). **TRIM** scales that time from 50% to 150%. KICK, BASS, LEAD and VOCAL lanes are never gated, so the low end and melodies stay whole.

## 7. Groove extras

**Swing.** Each lane has a SWING knob in its ⌄ drawer, from 0 to 100%. It pushes every off-beat 16th later; 100% is a triplet shuffle. The slices keep their pitch, so it works best on hats, percussion and tops. Exports include swing.

**SPIN DRUMS / SPIN MUSIC.** DRUMS re-rolls KICK, HATS, CLAP, PERC and TOPS. MUSIC re-rolls BASS, LEAD and VOCAL. Both leave locked lanes alone and count lanes by their current type.

**Favourite / ban.** In a lane's ▾ menu:
- **☆ Favourite** makes SPIN pick that loop about three times as often.
- **Ban this loop** makes SPIN never pick it again, and re-spins the lane straight away.
- **Clear all bans** brings every banned loop back.

Ratings stick across all your Live sets.

**Fills.** Set **FILL** to 4 or 8. The last bar of every 4- or 8-bar phrase becomes a fill on the drum lanes:
- **SWAP**: each drum lane plays an alternate loop that SPIN picked for it (hover the file name to see which).
- **DROP**: the kick drops out for the bar.
- **ROLL**: beat 3 stutters in 8ths and beat 4 in 16ths, a classic build.

Fills follow Live's bars, so they land where your arrangement's phrases do. Exports never include fills.

## 8. MIDI control

Mania listens to MIDI notes on its own track. In Live, arm the track or play a MIDI clip on it.

| Note | Action |
|---|---|
| **C1** | SPIN |
| **C#1** | SPIN drums |
| **D1** | SPIN music |
| **C2 – G#2** | Mute / unmute lanes 1 – 9 |
| **C3 – G#3** | Re-spin lanes 1 – 9 |

Tip: put C1 at the start of every 8th bar in a MIDI clip and the groove changes itself through the track. Mute changes show up in Live like a knob move.

## 9. Exporting to Live (DRAG)

- **DRAG** on a lane renders that loop exactly as you hear it: tempo, key, crop, nudge, gate, filter, volume and pan all included. It renders the cropped length.
- **DRAG ALL** does the same for every lane that's audible. Muted lanes, and non-solo lanes while something is soloed, are left out.
- Every export is saved permanently to `Music\Mania\Exports\<session name>\`, so your Live set always finds its audio. You don't need **Collect All and Save**.
- The file name shows the lane, BPM and key, for example `BASS_126_Am_3f9c21.wav`. The same settings reuse the same file.

> If dragging from the plugin window doesn't drop into Live on your system, open the lane menu (**▾ → Open exports folder**) and drag the file from Explorer. The audio is identical.

## 10. Sessions and undo

- **Undo / Redo** (buttons, or **Ctrl+Z** / **Ctrl+Shift+Z**) steps back through:
  - SPIN and re-spins;
  - locks and lane types;
  - crop and nudge;
  - knob moves;
  - KEY changes;
  - adding a pack and NEW.
- **Your Live set remembers everything:** packs, lanes, loops, crop and nudge, and all settings.
- **SAVE / OPEN** writes or reads a `.mania` session file, so you can move a groove between sets.
- **NEW** clears packs and lanes. Undo brings them back.

## 11. Keyboard (when Mania's window has focus)

| Key | Action |
|---|---|
| Space | SPIN |
| 1–9 | Re-spin that lane |
| Shift + 1–9 | LOCK / unlock that lane |
| Ctrl+Z / Ctrl+Shift+Z | Undo / Redo |
| Esc | Close the open menu or drawer |

## 12. Sound and safety

- **Loop changes are quantised.** A new loop starts on the next bar line with a 10 ms crossfade, so nothing clicks or jumps.
- **The mix bus has 6 dB of headroom** before MASTER. The **LIMIT** safety limiter (on by default) holds peaks at −0.3 dBFS.
- **Following Live's tempo:** Mania re-renders loops in the background, and the old ones keep playing until the new ones are ready.

## 13. Honest limits

- **File names decide the lane and the key.** Badly named packs put loops in the wrong lane, or in no lane. If a lane says "No loop in your packs is named for VOCAL", click the lane name and pick another type.
- **Loops must be bounced to whole bars.** Badly cut loops can drift. Packs with the BPM in the file name load most reliably.
- **Mania builds the groove; you finish the track.**

## 14. Troubleshooting

| Problem | Fix |
|---|---|
| Mania isn't in Live | Rescan plug-ins (Settings → Plug-Ins). Check `Mania.vst3` is in `C:\Program Files\Common Files\VST3\` |
| No sound | Press Play in Live. Mania follows Live's transport. Check MASTER, mute/solo, and that lanes show loops |
| A lane is empty | No file in your packs is named for that lane type. Change the lane type or add a pack |
| "Loop missing" | The pack was moved or renamed. Add it again, or spin |
| Drag doesn't drop into Live | Use **▾ → Open exports folder** and drag from Explorer |
| MIDI notes do nothing | Arm Mania's track (or play a clip on it), and check the notes are C1 / C2 / C3 as Live names them |
| SWAP fill sounds the same | That lane's pack has only one loop of its type, so there's no alternate. Add a pack |
