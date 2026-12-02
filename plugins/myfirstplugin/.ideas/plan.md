# myfirstplugin - Implementation Plan

## Complexity Score: 5/5

## UI Framework: WebView

**Rationale:** The scatter plot visualization, interactive file browser, waveform editor, and stem mixer demand rich, flexible UI that would be extremely difficult to build in pure C++. WebView gives us Canvas API for the scatter plot, HTML/CSS for the browser panel, and JavaScript for responsive interactivity.

## Implementation Strategy: Phased (5 Phases)

Given the extreme complexity, this must be built incrementally with each phase producing a testable, functional result.

---

### Phase 4.1: Foundation & Preview Engine
**Goal:** Load a sample, play it back through the DAW, and display a basic WebView UI.

**Tasks:**
- [ ] Project scaffolding (CMakeLists.txt, PluginProcessor, PluginEditor)
- [ ] WebView2 integration with basic HTML shell
- [ ] AudioFormatManager setup (WAV, AIFF, FLAC, MP3)
- [ ] PreviewEngine: load file → AudioBuffer → playback on audio thread
- [ ] Basic transport: play, stop, seek
- [ ] master_gain and preview_gain parameters
- [ ] WebView ↔ C++ bridge: file selection, transport controls
- [ ] Basic waveform display (Canvas) for loaded sample

**Deliverable:** Plugin that loads a single audio file and plays it back with gain control and waveform display.

---

### Phase 4.2: Scanner & Analyzer
**Goal:** Scan directories, analyze samples, populate database.

**Tasks:**
- [ ] SampleScanner: recursive directory walk on background thread
- [ ] AudioAnalyzer thread pool setup
- [ ] BPM detection (onset + autocorrelation)
- [ ] Key detection (chromagram + key profiles)
- [ ] Transient density scoring
- [ ] Spectral centroid/brightness profiling
- [ ] Auto-categorizer (rule-based decision tree)
- [ ] Sample database (in-memory std::vector + JSON cache to disk)
- [ ] Progress reporting to UI
- [ ] Browser panel: list view with sortable columns
- [ ] Filter controls: BPM range, key, category
- [ ] Click-to-preview in browser

**Deliverable:** Plugin scans a folder, shows analyzed samples in a filterable list, click to preview any sample.

---

### Phase 4.3: Scatter Plot & Visualization
**Goal:** XO-style 2D scatter visualization of analyzed samples.

**Tasks:**
- [ ] Scatter plot Canvas rendering (dots on dark background)
- [ ] Dimensionality mapping: spectral_centroid vs transient_density (or user-selectable axes)
- [ ] Color-coding by category
- [ ] Hover tooltips (filename, BPM, key)
- [ ] Click-to-select (loads into preview)
- [ ] Zoom and pan controls
- [ ] Glow/pulse effect on dots (the "edgy" aesthetic)
- [ ] Smooth transitions when filtering
- [ ] View mode switching (Scatter / List / Grid)

**Deliverable:** Full sample browser with scatter visualization, list view, and grid view.

---

### Phase 4.4: Warp Engine
**Goal:** Non-destructive time-stretch, pitch-shift, slice, reverse.

**Tasks:**
- [ ] Phase vocoder implementation (STFT → modify → ISTFT)
- [ ] Time stretch (overlap-add with phase correction)
- [ ] Pitch shift (resample + stretch compensation)
- [ ] Slice engine: transient-based and grid-based markers
- [ ] Reverse (per-slice and whole-sample)
- [ ] Warp parameter integration (warp_pitch, warp_stretch)
- [ ] Waveform editor UI: zoom, scroll, slice markers
- [ ] Loop playback mode
- [ ] Warp mode selector (Elastique-style / Granular / Repitch)

**Deliverable:** Loaded sample can be time-stretched, pitched, sliced, and reversed in real-time.

---

### Phase 4.5: Stem Separation & Dirty Engine
**Goal:** 4-stem separation and lo-fi processing.

**Tasks:**
- [ ] STFT-based spectral analysis for separation
- [ ] Frequency band masks: drums, bass, vocals, other
- [ ] Wiener-style soft masking
- [ ] ISTFT reconstruction per stem
- [ ] Stem caching (compute once per sample)
- [ ] Stem mixer UI: 4 faders + solo/mute buttons
- [ ] Per-stem waveform display
- [ ] Export stems as individual files
- [ ] Dirty Engine: bit crusher
- [ ] Dirty Engine: sample rate reducer
- [ ] Dirty Engine: soft-clip saturation
- [ ] dirty_amount / dirty_bits parameter binding
- [ ] Export warped/processed sample to disk

**Deliverable:** Full-featured sample workstation with stem separation, warp editing, and lo-fi processing.

---

## Dependencies

**Required JUCE Modules:**
- juce_audio_basics
- juce_audio_processors
- juce_audio_formats
- juce_audio_utils
- juce_dsp
- juce_gui_extra (WebBrowserComponent)

**External:**
- WebView2 SDK (bundled via JUCE for Windows)

**No external ML frameworks** - stem separation uses classical spectral methods (STFT + masking), not neural networks. This keeps the build simple and the plugin lightweight.

---

## Risk Assessment

**High Risk:**
- **Phase vocoder quality** - Time-stretching artifacts at extreme ratios. Mitigation: limit range (0.25x-4x), use larger FFT for quality mode.
- **Stem separation quality** - Spectral masking is limited vs. ML-based approaches. Mitigation: set user expectations, label as "spectral separation" not "AI stems". Good enough for creative use.
- **Thread safety** - Audio thread, analysis threads, and UI thread all touching shared state. Mitigation: lock-free queues, atomic flags, clear ownership model.

**Medium Risk:**
- **Large library performance** - Scanning 10k+ samples takes time. Mitigation: progress UI, incremental loading, JSON cache for re-opens.
- **WebView ↔ C++ bridge bandwidth** - Sending scatter plot data for thousands of samples. Mitigation: batch updates, only send visible data.
- **FFT performance** - Analyzing many samples simultaneously. Mitigation: thread pool with limited concurrency (4 workers max).

**Low Risk:**
- **File format support** - JUCE handles WAV/AIFF/FLAC/MP3 natively.
- **Basic playback** - Well-understood JUCE pattern.
- **UI layout** - WebView gives full CSS flexibility.

---

## Build & Test Strategy

Each phase should be:
1. **Built** via `.\scripts\build-and-install.ps1 -PluginName "myfirstplugin"`
2. **Tested** in a DAW (load VST3, verify functionality)
3. **UI previewed** via `plugins/myfirstplugin/Design/index.html` in browser during development

---

## File Structure (Final)

```
plugins/myfirstplugin/
├── .ideas/
│   ├── creative-brief.md
│   ├── parameter-spec.md
│   ├── architecture.md
│   └── plan.md
├── Design/
│   └── index.html          # WebView UI (inline CSS/JS)
├── Source/
│   ├── PluginProcessor.h
│   ├── PluginProcessor.cpp
│   ├── PluginEditor.h
│   ├── PluginEditor.cpp
│   ├── SampleScanner.h      # Background file scanner
│   ├── AudioAnalyzer.h      # Feature extraction
│   ├── PreviewEngine.h      # Sample playback
│   ├── WarpEngine.h         # Time-stretch/pitch/slice
│   ├── StemSeparator.h      # Spectral stem separation
│   ├── DirtyEngine.h        # Lo-fi effects
│   └── SampleDatabase.h     # In-memory DB + JSON cache
├── status.json
└── CMakeLists.txt
```
