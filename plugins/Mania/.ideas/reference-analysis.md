# Reference Analysis (behavioural teardown)

**Reference:** Groove Source "Loopworm" v1.1.5 (commercial, Mac AU/VST3 + Win VST3).
**Method:** The only source is the public product page (Dec 2026). No binary, assets or code from the reference were used.
This file records only *what it does*, so Mania can match the behaviour with its own original implementation.

## Observed features → Mania equivalent

| Reference behaviour | Mania |
|---|---|
| Loads multiple packs (zip or folder) | ADD PACK (folder + .zip) |
| 9 lanes: kick, bass, hats, clap, perc ×2, tops, lead, vocal | Same 9 lanes |
| Lanes chosen by file-name words only, not by how the audio sounds | Same (Section C of parameter-spec) |
| Skips one-shots, textures, pads, fills, full drum loops | Same exclusion list |
| One button rolls a groove; hold lanes; per-lane dice | SPIN / LOCK / re-spin |
| Different first groove per user | Random per-session seed |
| Key lock: root + scale; bass/lead ±1 st, tuned perc ±2 st toward root/fifth; kick/hats/tops/vocal never | Same limits |
| Key read from the name, including Camelot codes | Same |
| Each loop stretched to host tempo on its own; BPM from the name, else from the audio | Same (length-based fallback) |
| Loops over 8 bars trimmed to 8 | Same |
| Crop to bars, nudge beats, per-lane volume + FX | CROP, NUDGE, vol/pan/mute/solo + DJ filter |
| Transient gate OFF/S/M/L + TRIM; kick/bass/lead/vocal never gated | Same |
| Drag one or all loops to DAW as audio; permanent folder under Music | DRAG / DRAG ALL → `Music\Mania\Exports` |
| Save/open session file; undo/redo for every action | `.mania` files + full undo |
| Pool saved with the project | Saved in plugin state |
| "Nothing can make a sudden loud sound" | Safety principle: bar-quantised crossfades + limiter |
| Demo timer, offline licence, REPORT button | **Not in v1** (export gate seam only) |

## Unknowns (decided by Mania, not copied)

- **What the per-lane "FX" contain.** Mania uses a one-knob DJ filter, which suits the Manix club audience.
- **Exact gate times for S/M/L.** Mania uses 60, 120 and 220 ms.
- **Time-stretch algorithm.** To be decided in PLAN (e.g. Signalsmith Stretch, MIT licence, or Rubber Band, GPL/commercial).
- **UI layout.** The Manix layout is original.
