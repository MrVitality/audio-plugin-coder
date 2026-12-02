# myfirstplugin - DSP Architecture Specification

## System Overview

myfirstplugin is a **multi-threaded sample intelligence workstation** with five major subsystems operating across three execution contexts: the audio thread (real-time), the analysis thread (background), and the UI thread (WebView).

```
┌─────────────────────────────────────────────────────────┐
│                    HOST DAW (VST3)                       │
│                                                         │
│  ┌─────────────────────────────────────────────────┐    │
│  │              PluginProcessor                     │    │
│  │                                                  │    │
│  │  ┌──────────┐ ┌──────────┐ ┌───────────────┐   │    │
│  │  │ Preview   │ │ Stem     │ │ Warp Engine   │   │    │
│  │  │ Engine    │ │ Mixer    │ │               │   │    │
│  │  │          │ │          │ │ ┌───────────┐ │   │    │
│  │  │ load()   │ │ drums    │ │ │ Stretcher │ │   │    │
│  │  │ play()   │ │ bass     │ │ │ Pitcher   │ │   │    │
│  │  │ stop()   │ │ vocals   │ │ │ Slicer    │ │   │    │
│  │  │ seek()   │ │ other    │ │ │ Reverser  │ │   │    │
│  │  └──────────┘ └──────────┘ │ └───────────┘ │   │    │
│  │                             └───────────────┘   │    │
│  │  ┌──────────────────┐  ┌──────────────────┐    │    │
│  │  │ Dirty Engine     │  │ Output Stage     │    │    │
│  │  │ bitcrush/resamp  │  │ master gain      │    │    │
│  │  └──────────────────┘  └──────────────────┘    │    │
│  └─────────────────────────────────────────────────┘    │
│                                                         │
│  ┌─────────────────────────────────────────────────┐    │
│  │         Background Thread Pool                   │    │
│  │                                                  │    │
│  │  ┌──────────────┐  ┌──────────────────────┐     │    │
│  │  │ Scanner      │  │ Analyzer             │     │    │
│  │  │              │  │                      │     │    │
│  │  │ recursive    │  │ BPM detector         │     │    │
│  │  │ file walk    │  │ Key detector         │     │    │
│  │  │ format check │  │ Transient detector   │     │    │
│  │  │ metadata     │  │ Spectral profiler    │     │    │
│  │  │ cache        │  │ Auto-categorizer     │     │    │
│  │  └──────────────┘  └──────────────────────┘     │    │
│  │                                                  │    │
│  │  ┌──────────────────────────────────────────┐   │    │
│  │  │ Stem Separator                           │   │    │
│  │  │ 4-band spectral separation               │   │    │
│  │  │ (drums / bass / vocals / other)          │   │    │
│  │  └──────────────────────────────────────────┘   │    │
│  └─────────────────────────────────────────────────┘    │
│                                                         │
│  ┌─────────────────────────────────────────────────┐    │
│  │              WebView UI                          │    │
│  │                                                  │    │
│  │  ┌────────┐ ┌────────┐ ┌────────┐ ┌────────┐   │    │
│  │  │Scatter │ │Browser │ │Waveform│ │Stem    │   │    │
│  │  │Plot    │ │Panel   │ │Editor  │ │Mixer   │   │    │
│  │  └────────┘ └────────┘ └────────┘ └────────┘   │    │
│  └─────────────────────────────────────────────────┘    │
└─────────────────────────────────────────────────────────┘
```

## Core Components

### 1. Sample Scanner (`SampleScanner`)
**Thread:** Background (juce::Thread)
**Purpose:** Recursively scan directories, identify audio files, read basic metadata.

- Walks file system recursively from user-specified root
- Filters by supported formats: WAV, AIFF, FLAC, MP3, OGG
- Reads file metadata (duration, sample rate, channels, bit depth)
- Sends discovered files to Analyzer queue
- Caches scan results to disk (JSON database) for instant reload
- Reports progress to UI via async messages

### 2. Audio Analyzer (`AudioAnalyzer`)
**Thread:** Background (juce::ThreadPool)
**Purpose:** Extract musical features from each sample.

**Sub-components:**

| Component | Algorithm | Output |
|-----------|-----------|--------|
| BPM Detector | Onset detection + autocorrelation | Float (BPM) |
| Key Detector | Chromagram via FFT + key profile matching | String (e.g., "Am") |
| Transient Detector | Spectral flux + peak picking | Float (hits/sec) |
| Spectral Profiler | FFT → spectral centroid, rolloff, flatness | Float (Hz) |
| Auto-Categorizer | Feature vector → rule-based classification | Enum (kick/snare/etc) |

**Processing per sample:**
```
Load Audio → Normalize → FFT Analysis → Feature Extraction → Classification → Store to DB
```

- Uses juce::AudioFormatManager to read all supported formats
- FFT via juce::dsp::FFT (window size: 2048, hop: 512)
- Chromagram: 12-bin pitch class histogram from FFT magnitudes
- BPM: onset strength envelope → autocorrelation → peak picking
- Category: decision tree on [duration, transient_density, spectral_centroid, spectral_flatness]

### 3. Preview Engine (`PreviewEngine`)
**Thread:** Audio thread (real-time)
**Purpose:** Play back the currently selected sample through the DAW output.

- Maintains a single-sample playback buffer
- Supports play, pause, stop, seek
- Reads from pre-loaded juce::AudioBuffer (loaded on background thread)
- Applies preview gain parameter
- Feeds into Warp Engine if warp is active, otherwise straight to output

### 4. Warp Engine (`WarpEngine`)
**Thread:** Audio thread (real-time)
**Purpose:** Non-destructive time-stretch, pitch-shift, slice, reverse.

**Sub-components:**

| Component | Method | Notes |
|-----------|--------|-------|
| Time Stretcher | Phase vocoder (overlap-add) | juce::dsp compatible |
| Pitch Shifter | Resampling + time-stretch compensation | Independent of tempo |
| Slicer | Transient-based or grid-based markers | Creates slice regions |
| Reverser | Buffer reversal per-slice or whole | Non-destructive flag |

**Signal flow:**
```
Sample Buffer → [Reverse?] → [Slice Select] → Time Stretch → Pitch Shift → Output
```

- Phase vocoder: 4096 FFT, 75% overlap, Hann window
- Pitch shift = resample by ratio, then stretch to compensate duration
- Slice markers stored as sample-position array
- Non-destructive: original buffer never modified, transformations applied at read time

### 5. Stem Separator (`StemSeparator`)
**Thread:** Background (compute-heavy, NOT real-time)
**Purpose:** Split a sample into 4 stems using spectral methods.

**Approach:** Frequency-band isolation with spectral masking
- **Drums:** High transient energy regions + high-frequency content
- **Bass:** Low-frequency band (20-300 Hz) with envelope following
- **Vocals:** Mid-frequency band (300-4000 Hz) with harmonic detection
- **Other:** Residual signal (everything not captured above)

**Method:**
```
Input → STFT → Spectral Analysis → Generate Masks → Apply Masks → ISTFT → 4 Stems
```

- STFT: 4096 window, 75% overlap
- Soft masking (Wiener-style) for cleaner separation
- Results cached per sample (compute once, play many)
- Each stem stored as separate AudioBuffer

### 6. Stem Mixer (`StemMixer`)
**Thread:** Audio thread (real-time)
**Purpose:** Mix 4 separated stems with individual level controls.

- 4 gain parameters (stem_drums, stem_bass, stem_vocals, stem_other)
- Solo/mute logic (stem_solo parameter)
- Simple gain application per-stem, sum to output
- Smoothed gain changes (50ms ramp) to avoid clicks

### 7. Dirty Engine (`DirtyEngine`)
**Thread:** Audio thread (real-time)
**Purpose:** Lo-fi degradation effects.

- **Bit crusher:** Reduce bit depth (dirty_bits: 4-24)
- **Sample rate reducer:** Decimate signal based on dirty_amount
- **Saturation:** Soft-clip waveshaping scaled by dirty_amount
- Wet/dry: dirty_amount controls overall mix (0.0 = bypass)

### 8. Output Stage
**Thread:** Audio thread (real-time)
**Purpose:** Final gain and metering.

- Master gain parameter with smoothing
- Peak metering (sent to UI for display)
- Stereo output to DAW

## Processing Chain (Audio Thread)

```
Preview Engine
      │
      ▼
┌─ Stems Available? ─┐
│YES                  │NO
▼                     ▼
Stem Mixer ──────► Warp Engine
      │                │
      ▼                ▼
   Dirty Engine    Dirty Engine
      │                │
      ▼                ▼
   Output Stage    Output Stage
      │                │
      ▼                ▼
    DAW Output      DAW Output
```

## Parameter Mapping

| Parameter | Component | Function |
|-----------|-----------|----------|
| `master_gain` | Output Stage | Final output level |
| `preview_gain` | Preview Engine | Audition volume |
| `stem_drums` | Stem Mixer | Drum stem level |
| `stem_bass` | Stem Mixer | Bass stem level |
| `stem_vocals` | Stem Mixer | Vocal stem level |
| `stem_other` | Stem Mixer | Other stem level |
| `warp_pitch` | Warp Engine → Pitch Shifter | Semitone shift amount |
| `warp_stretch` | Warp Engine → Time Stretcher | Tempo ratio |
| `dirty_amount` | Dirty Engine | Degradation wet/dry |
| `dirty_bits` | Dirty Engine → Bit Crusher | Bit depth reduction |

## Data Flow (Background → UI)

```
Scanner ──► file_discovered(path, metadata)  ──► Browser Panel
Analyzer ──► analysis_complete(path, features) ──► Scatter Plot + Browser
Separator ──► stems_ready(path, 4x buffers)   ──► Stem Mixer enables
```

All background-to-UI communication via `juce::AsyncUpdater` or message queue.
All UI-to-processor communication via `window.__JUCE__` WebView bridge.

## Sample Database Schema (In-Memory + Cached to JSON)

```json
{
  "samples": [
    {
      "path": "C:\\Samples\\kicks\\808_hard.wav",
      "filename": "808_hard.wav",
      "duration": 0.45,
      "sample_rate": 44100,
      "channels": 2,
      "bpm": 0,
      "key": "C",
      "spectral_centroid": 245.6,
      "transient_density": 1.2,
      "rms_level": -12.3,
      "category": "kick",
      "brightness": 0.35,
      "stems_cached": false,
      "scan_date": "2026-02-19T09:15:00Z"
    }
  ]
}
```

## Complexity Assessment

**Score: 5/5 (Research-Level)**

**Rationale:**
- **DSP complexity:** FFT analysis, phase vocoder, spectral masking separation, multi-algorithm detection
- **Threading:** 3 execution contexts (audio RT, background pool, UI) with lock-free communication
- **Data management:** In-memory sample database with disk caching, file I/O, metadata indexing
- **UI complexity:** Interactive scatter plot, waveform display, file browser, stem mixer - all in WebView
- **State management:** Sample selection, playback state, analysis progress, stem availability, warp state

## JUCE Module Dependencies

**Required:**
- `juce_audio_basics` - Audio buffer, MIDI
- `juce_audio_processors` - Plugin framework
- `juce_audio_formats` - WAV/AIFF/FLAC/MP3 reading
- `juce_audio_utils` - Audio device management
- `juce_dsp` - FFT, windowing, convolution utilities
- `juce_gui_extra` - WebBrowserComponent

**System:**
- WebView2 (Windows) for UI rendering
