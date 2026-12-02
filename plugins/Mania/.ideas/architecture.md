# Mania - DSP & System Architecture

Mania is an **instrument**: it has no audio input and plays nine loop lanes synced to the host transport.
Most of the hard work happens **off the audio thread**: scanning, analysis, time-stretching, pitch-shifting
and export rendering. The audio thread only does playback and light DSP: gate, filter, mix and limiter.

## Core Components

### 1. Library layer (message thread + background threads, no audio)

| Component | Responsibility |
|---|---|
| `PackScanner` | Walks a folder recursively, or a `.zip` via `juce::ZipFile`, and lists audio entries (wav/aif/aiff/mp3/flac/ogg). It runs on a background `juce::Thread`, reports progress to the UI and can be cancelled. |
| `NameParser` | **Pure function** that turns a file name into `{category, bpm?, key?}`. It applies the exclusion list, the lane keywords, BPM tokens, and key / Camelot tokens (parameter-spec §C). It has no JUCE GUI dependencies, so it can be unit-tested. |
| `LoopAnalyzer` | Opens a reader with `AudioFormatManager` and reads **only** length and sample rate, without decoding the whole file. It derives the BPM from length when the name has none, computes the bar count, caps it at 8 bars, and drops anything shorter than 1 bar. |
| `LoopPool` | A list of `LoopInfo` keyed by content hash. It is persisted in the plugin state, and an analysis cache lives at `%APPDATA%\Mania\cache.json` so packs rescan fast. ADD PACK merges into it; NEW clears it. |
| `SpinEngine` | Seeded RNG (`juce::Random`, seed stored in the session). It picks a loop per unlocked lane, or for one lane on re-spin. It applies the KEY candidate filter (BASS/LEAD within ±1 st, tuned PERC within ±2 st toward the root or fifth) and avoids repeating the previous pick when an alternative exists. |

### 2. Render layer (background `juce::ThreadPool`, 2 workers)

| Component | Responsibility |
|---|---|
| `LoopRenderer` | Decodes the source (the first 8 bars only) and resamples it to the host rate. **Signalsmith Stretch** then stretches the loop from its source BPM to the host BPM and pitch-shifts it by the KEY offset in one pass, with transient-friendly settings. The output is a `RenderedLoop`: a stereo `AudioBuffer<float>` exactly `bars × 4 beats` long at the host tempo, plus its onset map. |
| `OnsetDetector` | Runs a spectral-flux onset pass on the rendered buffer and stores the hit positions. The transient gate uses them. |
| `RenderCache` | An LRU cache keyed by `(loopHash, hostBpm, hostSr, semitones)` and capped at about 512 MB. When the host BPM changes, every lane re-renders in the background; the old buffers keep playing until the new ones are ready. |

### 3. Playback layer (audio thread, real-time safe)

| Component | Responsibility |
|---|---|
| `LaneVoice` ×9 | Holds `current` and `pending` `RenderedLoop` pointers. These are published from the message thread with an atomic swap; freeing happens on the message thread via a release queue, so the audio thread never deletes anything. Read position is `(hostPpq − cropStart×4 + nudge/4) mod (cropLen×4)` converted to samples. A pending swap waits for the **next bar line** and then does a 10 ms equal-power crossfade. |
| `TransientGate` | Per lane, and **bypassed for KICK, BASS, LEAD and VOCAL types**. At each onset in the map it opens the gate, holds for `t_mode × trimScale`, then releases with a 5 ms cosine fade. A 1 ms attack ramp prevents clicks. |
| `DjFilter` | Per lane: `juce::dsp::StateVariableTPTFilter` that switches between LP and HP with an exponential cutoff map and a ±0.03 dead zone that bypasses it (parameter-spec §A). The cutoff is smoothed over 20 ms. |
| `LaneMixer` | Smoothed volume, constant-power pan, and mute/solo logic. The result sums into the stereo bus. |
| `SafetyLimiter` | `juce::dsp::Limiter` at −0.3 dBFS with a 50 ms release. It is on by default (`limiter_on`). A smoothed `master_vol` sits before it. |

### 4. Session & export layer (message thread)

| Component | Responsibility |
|---|---|
| `SessionState` | A `juce::ValueTree` holding the packs, the pool reference, the 9 lane states (type, loopId, crop, nudge), the seed and the session name. It is stored in `getStateInformation` together with the APVTS state. |
| `UndoManager` | `juce::UndoManager`, shared between the APVTS (so parameter gestures can be undone) and `SessionState`. Each SPIN / re-spin / crop / nudge / lane-type / pack-load is one transaction. |
| `SessionFile` | Saves and opens `.mania` files: the ValueTree as XML, plus a pack-path list with re-link on open when files have moved. |
| `Exporter` | Renders lanes **offline** through the same chain: RenderedLoop → crop/nudge → gate → filter → volume/pan, at the host rate, with no limiter and no master volume. It writes 24-bit WAV to `Music\Mania\Exports\<session>\`. A single `canExport()` gate (always true in v1) is the seam for licensing. |
| `DragBridge` | Starts the OS file drag via `juce::DragAndDropContainer::performExternalDragDropOfFiles`, called from the editor. Exports are rendered **ahead of time** when the pointer enters a DRAG handle, so the drag can begin instantly on mouse-down. |

### 5. UI layer (WebView2)

- `juce::WebBrowserComponent` with resource-provider serving from `juce_add_binary_data` (files in `plugins/Mania/WebUI/`).
- `WebSliderRelay` / `WebToggleButtonRelay` / `WebComboBoxRelay` + APVTS attachments for all 60 parameters.
- Native functions for non-parameter actions: `spin`, `respin(lane)`, `addPack`, `newSession`, `setLaneType`, `setCrop`, `setNudge`, `undo`, `redo`, `saveSession`, `openSession`, `revealInExplorer`, `prepareDrag(lane|all)`, `startDrag(lane|all)`.
- Events from C++ to JS (30 Hz timer): lane meters, playhead per lane, scan progress, and render status. Waveform peaks (512 points per lane) are sent once per render.

## Processing Chain

```
                      ┌──────── background threads ────────┐
Pack (folder/zip) ─► PackScanner ─► NameParser ─► LoopAnalyzer ─► LoopPool
                                                                  │
SPIN / re-spin / KEY ─► SpinEngine ─► pick loop + semitone offset ┘
                                   │
                                   ▼
                     LoopRenderer (decode → resample → Signalsmith stretch+pitch)
                                   │  + OnsetDetector
                                   ▼
                              RenderCache ──(atomic publish)──┐
                      └──────────────────────────────────────┘│
                                                               ▼
 audio thread, per lane ×9:
 host PPQ ─► LaneVoice (bar-quantised swap, 10 ms xfade, crop/nudge read)
          ─► TransientGate (skipped for KICK/BASS/LEAD/VOCAL)
          ─► DjFilter (LP ◄ 0 ► HP)
          ─► Volume / Pan / Mute / Solo
          ─► Σ stereo bus ─► Master Volume ─► SafetyLimiter ─► Output
```

**When the transport stops,** each lane fades out over 10 ms and holds its position. When the transport starts again, playback resumes at the host PPQ. With no host position available (`getPosition()` empty), Mania outputs silence.

## Parameter Mapping

| Parameter | Component | Function | Range |
|---|---|---|---|
| `master_vol` | Master gain (smoothed) | Output level before the limiter | -60 to +6 dB |
| `limiter_on` | SafetyLimiter | Bypasses the limiter (on by default) | bool |
| `key_on` | SpinEngine + LoopRenderer | Turns KEY filtering and retuning on or off. Changing it re-renders the affected lanes | bool |
| `key_root` | SpinEngine + LoopRenderer | Target root. A change recomputes the semitone offsets for current picks and re-renders | C–B |
| `key_scale` | SpinEngine | Target mode, used for relative major/minor mapping | Minor/Major |
| `transients` | TransientGate | Hold time: OFF / 60 / 120 / 220 ms | choice |
| `trim` | TransientGate | Hold multiplier 0.5×–1.5× | 0–100 % |
| `lane{N}_vol` | LaneMixer | Lane gain (smoothed 20 ms) | -60 to +6 dB |
| `lane{N}_pan` | LaneMixer | Constant-power pan | -1 to +1 |
| `lane{N}_filter` | DjFilter | LP (<0) / bypass / HP (>0) | -1 to +1 |
| `lane{N}_mute` | LaneMixer | Mutes the lane with a 5 ms ramp | bool |
| `lane{N}_solo` | LaneMixer | Solo logic: any solo active mutes non-solo lanes | bool |
| `lane{N}_lock` | SpinEngine | SPIN skips this lane | bool |

Session state (`type`, `loopId`, `cropStartBar`, `cropLengthBars`, `nudgeSteps`) maps to LaneVoice read offsets and is covered by the UndoManager.

**Real-time safety.** Parameters reach the audio thread only through APVTS atomics. Session-state changes reach it only through published immutable lane snapshots: `std::atomic<std::shared_ptr<const LaneSnapshot>>`, or an index into a pre-allocated slot ring if the toolchain lacks it. All deallocation happens on the message thread.

## Complexity Assessment

**Score: 4 / 5 (Expert)**

**Rationale.** The audio DSP on its own is moderate: a gate, an SVF filter, a mixer and a limiter. It uses a proven stretch library instead of a home-grown one. The difficulty is the **system**:

- multi-threaded loading and rendering with lock-free hand-off to the audio thread;
- bar-quantised, click-free buffer swaps synced to the host PPQ;
- a large non-parameter state with full undo/redo;
- zip and multi-format decoding;
- an OS drag-and-drop export that starts from inside a WebView2 child window.

It is not a 5, because no research-grade DSP or ML is involved.
