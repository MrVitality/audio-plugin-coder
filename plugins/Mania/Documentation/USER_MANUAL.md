# Mania — User Manual

**Manix Entertainment** · Version 0.3.0 · Windows VST3 · macOS VST3 / AU

Mania builds a full groove out of the sample packs you already own. Point it at a pack, and it sorts every loop into nine lanes, locks them to your project tempo and key, and plays them together. Hit **SPIN** until it grooves, **LOCK** what you like, and **DRAG** the loops straight onto your Live tracks.

---

## 1. Install

### Windows

1. Run **Mania-<version>-Windows-Setup.exe** and follow the steps. It installs the VST3 plug-in to `C:\Program Files\Common Files\VST3\`, and (optionally) the standalone app and this manual to `C:\Program Files\Manix Entertainment\Mania\`, with Start menu shortcuts.
2. If Windows SmartScreen says "Windows protected your PC", click **More info → Run anyway**. The installer isn't code-signed yet.
3. In Ableton Live 12, open **Settings → Plug-Ins**, turn on **Use VST3 Plug-In System Folders** and click **Rescan**.
4. Mania appears under **Plug-Ins → VST3 → Manix Entertainment → Mania**.

To remove Mania, use **Settings → Apps → Installed apps → Mania → Uninstall** (or **Uninstall Mania** in the Start menu).

Mania is an **instrument**. Put it on a MIDI track. It needs no MIDI notes: it plays whenever Live's transport plays, or whenever **PREVIEW** is on.

### macOS

1. Open **Mania-<version>-macOS.dmg** and double-click **Install Mania.pkg**. It installs the VST3 and Audio Unit into `/Library/Audio/Plug-Ins` and the standalone app into Applications. Click **Customize** to leave any of them out. It asks for your Mac password.
2. The installer isn't notarised by Apple yet, so macOS warns the first time:
   - **macOS 15 or later:** click **Done**, open **System Settings → Privacy & Security**, click **Open Anyway** next to "Install Mania.pkg", then **Open**.
   - **macOS 14 or earlier:** right-click the installer, choose **Open**, then **Open** again.
3. In Live, rescan plug-ins. Mania appears under **Plug-Ins → VST3** and **Audio Units → Manix Entertainment**. In Logic or GarageBand: **AU Instruments → Manix Entertainment → Mania**.

Works on macOS 10.15 or later, on both Apple Silicon and Intel. The installer also removes copies that earlier test builds put in your own Library, so Live doesn't list Mania twice.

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
| **Header** | Pack and loop counts · ADD PACK · **FILE** (New, Open, Save, Build around my loop, Banned loops, Exports folder) · **KEY** with root and MIN/MAJ · **SLOTS A–D** · SPIN history ◀ ▶ · Undo / Redo · **PREVIEW** · Live's tempo |
| **Lanes 1–9** | KICK, BASS, HATS, CLAP, PERC, PERC, TOPS, LEAD, VOCAL. Each row shows its loop, tempo, bar count and key, with a waveform and moving playhead |
| **Footer** | TRANSIENTS (OFF/S/M/L) + TRIM · LIMIT · **FILL** (OFF/4/8) + style (SWAP/DROP/ROLL ▾) · **ENERGY** · **STOP / START** + **Q** (start / stop quantise) · DRUMS / MUSIC · **SPIN** · DRAG ALL / **DRAG MIX** · **FX pads** · MASTER |

### Lane controls

| Control | Action |
|---|---|
| **Lane name ▾** | Change what the lane plays (any lane can be any type), mark the loop ☆ **Favourite**, **Ban** it, **Clear all bans**, show the loop's file in Explorer (Finder on Mac), or open the exports folder |
| **LOCK** | SPIN leaves this lane alone. Re-spin still works on it |
| **◀ Dice ▶** | The dice re-spins just this lane. The arrows step to the previous / next loop of the same type, in name order, so you can audition a pack one loop at a time |
| **M / S** | Stop / start the lane (mute) and solo. With **Q** on, the change waits for the next beat or bar line and M blinks until it happens |
| **VOL / FLT** | Lane volume; one-knob DJ filter (left = low-pass, centre = off, right = high-pass) |
| **⌄** | Opens the lane drawer (below) |
| **Waveform** | Drag the crop edges directly on the waveform |
| **DRAG** | Drag this loop into Live as audio |

Knobs: drag up and down (hold **Shift** for fine control), use the mouse wheel, or **double-click** to reset.

### The lane drawer (⌄)

| Row | Controls |
|---|---|
| **Sound** | PAN · **SWING** · **CHOP** · **VERB** send · **DELAY** send · **OCTAVE** −1 / 0 / +1 · **REV** · **OWN OUT** |
| **Loop** | CROP START · LENGTH (1/2/4/8 bars) · NUDGE (±15 sixteenths) · SHOW IN EXPLORER / FINDER |

Badges under the file name show what's active: `Rev · +8va · Out`. A key shown as `~Dm` was **heard in the audio**, because the file name had no key. **Yours** marks a loop you brought in with *Build around my loop*.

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

## 8. Performance tools

**Starting and stopping lanes on the bar (Q).** Every way of starting or stopping a lane (the lane's **M** and **S** buttons, the **STOP / START** button, MIDI notes and Live automation) waits for the next grid line, so lanes drop in and out in time, the way clips do in Live.

- **Q** (footer, under STOP) sets the grid: **Off** (straight away), **1 Beat**, **1 Bar** (the default), **2 Bars** or **4 Bars**.
- While a lane is waiting, its **M** button blinks. The row dims when the lane actually stops.
- Changed your mind? Click again before the line and nothing happens.
- **STOP / START** stops or starts every lane together, on the same grid. The lanes' own M / S settings are kept, so START brings back exactly what was playing.
- Lanes stay in time while stopped, so a lane always comes back at the right place in its loop, in step with the others.
- A start or stop fades over 3 ms from the line itself, so it doesn't click and the downbeat still hits.
- With Live stopped, changes happen straight away.
- A MIDI note placed on the bar line (for example in a clip) starts or stops the lane on that exact bar.

**Groove slots A–D.**
- Click an empty slot to store the current groove: every lane's type, loop, crop, nudge, reverse and octave. A dot marks a filled slot.
- Click a filled slot to bring that groove back. It lands on the next bar, like any loop change.
- Right-click a slot to store over it or clear it.
- Slots are saved with your Live set and with `.mania` files. Mixer settings (volume, filter, sends) aren't part of a slot.

**SPIN history ◀ ▶.** Mania remembers your last 32 spins. If you spun past a groove you liked, step back to it. The counter shows where you are, for example `3/7`.

**PREVIEW.** Normally Mania only plays while Live plays. Turn on PREVIEW and it also plays while Live is stopped, at Live's tempo, starting from bar 1. That's handy for browsing packs. While it's running, the tempo box says PREVIEW. When Live plays, Live's clock takes over again.

**ENERGY.** One knob for the whole groove. At 100% every lane plays. Turn it down and lanes drop out one by one: vocals and tops first, then lead, percussion, hats, clap and bass. The kick always stays. Automate it in Live for instant build-ups and breakdowns.

**CHOP.** Re-orders a lane's 16th notes into a new pattern that repeats every 2 bars. 0% is the original loop; 100% is fully chopped. Each lane gets its own pattern, and it's the same every time you open the set. Great on vocals and tops. Exports include it.

**REVERSE and OCTAVE.** REV plays the loop backwards; it stays in time and on the bar. OCTAVE shifts the loop down or up 12 semitones, on top of KEY, which suits bass and leads. Both are rendered in the background like a KEY change, and both are included when you drag.

**VERB and DELAY sends.** Every lane can send to one shared reverb and one dotted-8th ping-pong delay. The delay is synced to Live's tempo and darkened a little. Their returns go into the main mix. The tails ring out after you turn a send down. Exports are dry.

**FX pads** (footer). Hold a pad for a momentary effect on the whole mix. Let go and it's gone.

| Pad | Key | MIDI | What it does |
|---|---|---|---|
| **STUTTER** | Q | C4 | Repeats the last 16th note |
| **REVERSE** | W | C#4 | Plays backwards from the moment you press |
| **FILTER** | E | D4 | Sweeps a low-pass filter down over 2 beats |
| **TAPE STOP** | R | D#4 | Slows the whole mix to a stop |

The keys work when Mania's window has focus. MIDI notes work from a clip or a keyboard on Mania's track, so you can record the FX into an arrangement.

**DRAG MIX** (under DRAG ALL). Drags the whole groove into Live as **one** stereo file, exactly as the audible lanes sound with ENERGY applied, sized to the longest lane. It's handy for a quick sketch or a sample. The file is called `MIX_<bpm>_<key>_<id>.wav`.

**OWN OUT: separate outputs in Live.** Turn on **OWN OUT** in a lane's drawer and that lane leaves Mania's main mix and goes to its own output. To hear it in Live:
1. Create a new **audio track**.
2. Set its **Audio From** to the Mania track, then choose **Lane N** in the second menu.
3. Set **Monitor** to **In**.

Each lane can then have its own Live effects, sends and mixing. Turn OWN OUT off and the lane is back in the main mix. If Live hasn't connected the output, the lane stays in the main mix, so you never lose it. Reverb and delay returns always come out of the main output.

**Build around my loop** (FILE menu). Pick any audio file of your own, such as a bassline, a chord loop or a vocal.
1. Mania works out its tempo from the name or length. If the name has no key, it listens for one.
2. It puts the loop on a matching lane and locks it. A bass goes to BASS; something unknown goes to LEAD.
3. It sets KEY to the loop's key, then spins everything else to fit around it.

Your loop stays in that set's pool as a one-file pack.

**Key detection.** When a bass or lead loop's file name has no key, Mania listens to it and works the key out. Detected keys show with `~`, for example `~Dm`. If the loop is too noisy or ambiguous to call, Mania leaves it without a key rather than guess.

**Banned loops** (FILE menu). Lists every loop you've banned, with its pack. Click one to bring it back.

## 9. MIDI control

Mania listens to MIDI notes on its own track. In Live, arm the track or play a MIDI clip on it.

| Note | Action |
|---|---|
| **C1** | SPIN |
| **C#1** | SPIN drums |
| **D1** | SPIN music |
| **C2 – G#2** | Stop / start lanes 1 – 9 (on the Q grid) |
| **A2** | STOP / START all lanes (on the Q grid) |
| **C3 – G#3** | Re-spin lanes 1 – 9 |
| **C4 – D#4** | Hold for STUTTER, REVERSE, FILTER, TAPE STOP (released when the note ends) |

Tip: put C1 at the start of every 8th bar in a MIDI clip and the groove changes itself through the track. Lane notes on the bar line drop lanes in and out right on that bar. Start / stop changes show up in Live like a knob move, so you can record them as automation too.

## 10. Exporting to Live (DRAG)

- **DRAG** on a lane renders that loop exactly as you hear it: tempo, key, octave, reverse, crop, nudge, gate, swing, chop, filter, volume and pan all included. It renders the cropped length. Sends and ENERGY are not included; DRAG MIX includes ENERGY.
- **DRAG ALL** does the same for every lane that's audible. Muted lanes, and non-solo lanes while something is soloed, are left out.
- Every export is saved permanently to `Music\Mania\Exports\<session name>\` (on a Mac, `Music/Mania/Exports/<session name>/`), so your Live set always finds its audio. You don't need **Collect All and Save**.
- The file name shows the lane, BPM and key, for example `BASS_126_Am_3f9c21.wav`. The same settings reuse the same file.

> If dragging from the plugin window doesn't drop into Live on your system, open **FILE → Open exports folder** and drag the file from Explorer (Finder on Mac). The audio is identical.

## 11. Sessions and undo

- **Undo / Redo** (buttons, or **Ctrl+Z** / **Ctrl+Shift+Z**; **Cmd** on a Mac) steps back through:
  - SPIN and re-spins;
  - locks and lane types;
  - crop and nudge;
  - knob moves;
  - KEY changes;
  - slot recalls, history steps, reverse, octave and OWN OUT;
  - adding a pack and NEW.
- **Your Live set remembers everything:** packs, lanes, loops, crop and nudge, slots A–D, and all settings.
- **FILE → Save / Open** writes or reads a `.mania` session file, so you can move a groove between sets.
- **FILE → New** clears packs and lanes. Undo brings them back.

## 12. Keyboard (when Mania's window has focus)

| Key | Action |
|---|---|
| Space | SPIN |
| 1–9 | Re-spin that lane |
| Shift + 1–9 | LOCK / unlock that lane |
| Ctrl+Z / Ctrl+Shift+Z (Cmd on Mac) | Undo / Redo |
| Q / W / E / R (hold) | STUTTER / REVERSE / FILTER / TAPE STOP |
| Esc | Close the open menu or drawer |

## 13. Sound and safety

- **Loop changes are quantised.** A new loop starts on the next bar line with a 10 ms crossfade, so nothing clicks or jumps.
- **Starts and stops are quantised too** (Q, default 1 bar), with a 3 ms fade from the line.
- **The mix bus has 6 dB of headroom** before MASTER. The **LIMIT** safety limiter (on by default) holds peaks at −0.3 dBFS. It adds no extra loudness.
- **New in 0.2:** the old limiter quietly added about 6 dB of gain and could clip. Sets made with 0.1 will sound about 6 dB quieter and cleaner. Turn up MASTER (or the track) if you want the old level back.
- **Following Live's tempo:** Mania re-renders loops in the background, and the old ones keep playing until the new ones are ready.

## 14. Honest limits

- **File names decide the lane and the key.** Badly named packs put loops in the wrong lane, or in no lane. If a lane says "No loop in your packs is named for VOCAL", click the lane name and pick another type.
- **Loops must be bounced to whole bars.** Badly cut loops can drift. Packs with the BPM in the file name load most reliably.
- **Mania builds the groove; you finish the track.**

## 15. Troubleshooting

| Problem | Fix |
|---|---|
| Mania isn't in Live | Rescan plug-ins (Settings → Plug-Ins). Check `Mania.vst3` is in `C:\Program Files\Common Files\VST3\` (macOS: `/Library/Audio/Plug-Ins/VST3`) and that **Use VST3 Plug-In System Folders** is on |
| No sound | Press Play in Live. Mania follows Live's transport. Check MASTER, STOP / START, mute/solo, and that lanes show loops |
| A lane is empty | No file in your packs is named for that lane type. Change the lane type or add a pack |
| "Loop missing" | The pack was moved or renamed. Add it again, or spin |
| Drag doesn't drop into Live | Use **▾ → Open exports folder** and drag from Explorer |
| MIDI notes do nothing | Arm Mania's track (or play a clip on it), and check the notes are C1 / C2 / C3 as Live names them |
| SWAP fill sounds the same | That lane's pack has only one loop of its type, so there's no alternate. Add a pack |
| OWN OUT lane is silent | The lane left the main mix, so listen on the Live audio track set to **Audio From: Mania → Lane N** with Monitor **In**. Or turn OWN OUT off |
| Nothing plays with Live stopped | That's normal. Turn on **PREVIEW** to play without Live's transport |
| A lane keeps playing after I press M | **Q** is on: it stops on the next beat or bar line (M blinks until then). Set **Q** to **Off** for instant |
| Everything went quiet, meters show nothing | Check the **STOP / START** button. If it says START, all lanes are stopped (MIDI A2 toggles it) |
| Mac: "Mania can't be opened" | Right-click → Open, or run `xattr -dr com.apple.quarantine` on the plug-in (see README-macOS.txt) |
