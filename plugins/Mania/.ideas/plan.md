# Mania - Implementation Plan

## Complexity Score: 4 / 5 → **Phased implementation**

## UI Framework

**Decision: WebView (WebView2 on Windows)**

**Rationale.** Mark chose WebView during ideation, and the plugin's needs agree. It needs:
- nine waveform lanes with live playheads,
- drag handles, crop/nudge editing and lane-type menus,
- scan progress and an undo history,
- styling that matches manixentertainment.com (Space Grotesk / Inter, violet accent, 0 px corners).

That is dense, interactive, brand-driven UI, which HTML/Canvas does faster and more faithfully than native Visage.
WebView2 is also the path this repo has already shipped (CloudWash).

## File layout

```
plugins/Mania/
├── .ideas/                 (brief, spec, reference, brand, architecture, plan)
├── Design/                 (vN-ui-spec.md, vN-style-guide.md, vN-test.html mockups)
├── WebUI/                  (production index.html + js + fonts → juce_add_binary_data)
├── Source/
│   ├── PluginProcessor.h/.cpp
│   ├── PluginEditor.h/.cpp
│   ├── library/   PackScanner, NameParser, LoopAnalyzer, LoopPool
│   ├── engine/    SpinEngine, LoopRenderer, OnsetDetector, RenderCache, LaneVoice,
│   │              TransientGate, DjFilter, LaneMixer
│   ├── session/   SessionState, SessionFile, Exporter, DragBridge
│   └── third_party/signalsmith-stretch (+ signalsmith-linear), MIT, vendored
├── Tests/        ManiaTests console app (NameParser, BPM/key, SpinEngine, swap timing)
├── CMakeLists.txt
└── status.json
```

## Implementation Strategy

### Phase 4.1 - Skeleton
- [x] `CMakeLists.txt` built from the CloudWash pattern, **adapted to the repo rules**:
  - web assets live in `WebUI/`, not `Source/ui/public`;
  - `IS_SYNTH TRUE`, `NEEDS_MIDI_INPUT FALSE`, `VST3_CATEGORIES Instrument Sampler`;
  - formats: VST3 on Windows, plus VST3/LV2 on Linux for CI;
  - `NEEDS_WEBVIEW2`/`NEEDS_WEB_BROWSER` per platform.
- [x] A processor with all 60 APVTS parameters (parameter-spec §A), a stereo output bus and no input bus.
- [x] An editor that boots the WebView with a placeholder page, the relays and the attachments.
- [x] A `ManiaTests` console target (`juce_add_console_app`).

### Phase 4.2 - Library (test-first)
- [x] `NameParser`: exclusions, lane keywords, BPM tokens, key and Camelot tokens. **Table-driven unit tests** with 100 or more real-world filename patterns.
- [x] `LoopAnalyzer`: length-based BPM, bar count, 8-bar cap, 1-bar minimum.
- [x] `PackScanner`: folder and `.zip`, on a background thread with progress and cancel.
- [x] `LoopPool` plus the JSON analysis cache.

### Phase 4.3 - Engine & playback
- [x] `LoopRenderer` with Signalsmith Stretch (tempo and pitch in one pass), and `RenderCache`.
- [x] `LaneVoice`: host PPQ sync, bar-quantised atomic swap, 10 ms crossfade, crop/nudge read.
- [x] `LaneMixer`, `DjFilter`, master volume and `SafetyLimiter`.
- [x] Re-render all lanes in the background when the host BPM or sample rate changes.

### Phase 4.4 - SPIN & KEY
- [x] `SpinEngine`: seeded picks, LOCK, per-lane re-spin, no immediate repeats.
- [x] KEY candidate filtering and semitone offset (±1 st BASS/LEAD, ±2 st tuned PERC toward root/fifth). Unit tests cover every root and scale.
- [x] Lane type override from the lane-name menu.

### Phase 4.5 - Shaping
- [x] `OnsetDetector` and `TransientGate` (OFF/S/M/L × TRIM), with lane-type bypass rules.
- [x] Crop (start bar and length) and nudge (±15 sixteenths, wrapping).

### Phase 4.6 - Session & undo
- [x] `SessionState` ValueTree, plus get/setStateInformation (APVTS + session + pool).
- [x] `UndoManager` transactions for every user action, with UNDO/REDO native functions.
- [x] Save/Open of `.mania` session files, with re-link for missing packs.

### Phase 4.7 - Export & drag
- [x] `Exporter`: offline render to 24-bit WAV under `Music\Mania\Exports\<session>\`.
- [x] `DragBridge`: pre-render when the pointer hovers a handle, then the OS drag on mouse-down. DRAG ALL drops multiple files.
- [x] A `canExport()` seam for future licensing.

### Phase 4.8 - UI wiring & polish
- [x] Connect the DESIGN-phase `index.html` to the parameters, native functions and the 30 Hz event stream (meters, playheads, waveform peaks).
- [x] Error states: empty lane ("no loop in your packs is named for this lane"), missing file, scan errors.

### Phase 4.9 - Validation
- [x] `ManiaTests` passes.
- [ ] pluginval (`_tools/pluginval`) at strictness 5 or higher.
- [ ] Manual DAW checks in Ableton Live, FL Studio and REAPER: tempo changes, transport loop, offline bounce, drag-out, project reopen.
- [x] CPU budget: under 5 % of one core with 9 lanes playing. Measured 0.73 % on Linux at 48 kHz / 512 samples (ManiaHostTest).

## Dependencies

**Required JUCE modules:**
juce_audio_basics, juce_audio_formats, juce_audio_processors, juce_audio_plugin_client, juce_audio_utils,
juce_core, juce_data_structures, juce_dsp, juce_events, juce_graphics, juce_gui_basics, juce_gui_extra

**JUCE config flags:** `JUCE_WEB_BROWSER=1`, `JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1` (Windows),
`JUCE_USE_MP3AUDIOFORMAT=1` (decode only), `JUCE_USE_FLAC=1`, `JUCE_USE_OGGVORBIS=1`,
`JUCE_VST3_CAN_REPLACE_VST2=0`

**External libraries (vendored):**

| Library | Use | Licence |
|---|---|---|
| Signalsmith Stretch (+ its signalsmith-linear dependency) | Tempo and pitch | MIT. Commercial use is fine. |
| Space Grotesk, Inter | UI fonts | SIL OFL. Embedding is fine. |

Rubber Band was considered and rejected: it is GPL, or needs a paid commercial licence.

## Risk Assessment

### High risk
- **Drag-out from WebView2.** The OS drag (`DoDragDrop`) has to start while the mouse button is down, but the
  WebView2 child HWND owns the mouse.
  - Mitigation: pre-render the files on hover, then call the native `startDrag` synchronously from JS `pointerdown`.
  - Fallback: put a transparent native JUCE component over each DRAG handle, positioned from the rects that JS reports, and start the drag from there.
  - **Prototype this first, in Phase 4.1**, before building the rest on top of it.
- **Lock-free hand-off and bar-quantised swaps.** Mistakes here cause clicks or crashes. Use immutable snapshots, never free memory on the audio thread, and add a swap-timing unit test.
- **Stretch quality on drums.** Phase-vocoder stretching can smear transients. Tune Signalsmith presets per lane type, and fall back to plain resampling when the stretch ratio is within ±2 %.
- **Commercial licensing.** Before selling, confirm which JUCE 8 licence tier applies to Mark's revenue level, and check the VST3 SDK licence terms and trademark guidelines. The plugin UI has no logos, so trademark use is limited to text in docs and installers.

### Medium risk
- **BPM from length on badly bounced loops.** Tolerance and bar-count heuristics, with tests built from real pack files.
- **Filename parsing false positives.** Examples: "A" read as a key, "sub" in "subtle". Token-based matching plus a test corpus.
- **Re-render storms on a tempo ramp.** Debounce host-BPM changes for 250 ms and keep playing the old buffers meanwhile.
- **Memory.** Nine lanes of 8 bars is small, but the cache can grow; cap it with an LRU.
- **Undo granularity.** A knob drag must be one action. Use APVTS gesture begin/end and group transactions.

### Low risk
- Mixer, pan, mute/solo, master volume, limiter.
- The state-variable filter.
- Zip and folder enumeration (`juce::ZipFile`, `RangedDirectoryIterator`).
- Writing WAV.

## Status (2026-12-02)

Phases 4.1-4.8 are implemented. The checks done on Linux: ManiaTests (26 groups) pass, ManiaHostTest
(the built VST3 loaded like a DAW) passes on folder and zip packs, and the Standalone runs on JACK.
Still open, on Windows: Ableton Live 12 checks (especially DRAG from WebView2 into Live), and pluginval.
The plan's "Linux LV2 for CI" was not built; Linux builds are VST3 + Standalone.

## Status (2026-12-03): v0.2

The research round added: groove slots and SPIN history, lane arrows, REVERSE / OCTAVE, PREVIEW, DRAG MIX, ENERGY,
multi-out, performance FX, CHOP, sends, key detection, Build around my loop, a banned-loops list, and shaped waveforms.
Two v0.1 bugs were found and fixed: the LIMIT make-up gain / clipping, and zip loops rendering silent.
ManiaTests has 49 groups, and the host test covers MIDI FX, LIMIT and ENERGY.
macOS: universal VST3 / AU / Standalone test builds come from `.github/workflows/mania-macos.yml` (ad-hoc signed).
Notarisation needs an Apple Developer ID.
Still open: Live 12 on Windows (DRAG, OWN OUT routing), a first macOS CI run, and pluginval.

## Build note

Repo protocol: Windows builds go through `.\scripts\build-and-install.ps1 -PluginName Mania` only.
This cloud workspace is Linux, so Claude can compile and unit-test the shared code here (VST3/LV2 on Linux).
The Windows VST3 still has to be built and DAW-tested on Mark's PC.
