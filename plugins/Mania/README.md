# Mania

A nine-lane loop groove instrument for **Manix Entertainment**. Point it at your sample packs and it sorts, tempo-locks and key-locks every loop into nine lanes; SPIN until it grooves, then drag the loops into your DAW.

- **Format:** VST3 instrument (Windows). Linux VST3 / Standalone builds are for development and CI.
- **UI:** WebView2. The production UI is in `WebUI/`; the design mockup is in `Design/v1-test.html`.
- **User manual:** `Documentation/USER_MANUAL.md`

## Build

From the repo root (Windows, PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build-and-install.ps1 -PluginName Mania -SkipTests
```

## Layout

| Path | What |
|---|---|
| `Source/library/` | File-name parsing (lane, BPM, key), tempo from length, KEY rules, pack scanning (folders + .zip) |
| `Source/engine/` | `LoopRenderer`: decode, resample, Signalsmith Stretch for tempo + KEY, onsets, peaks. `LanePlayer`: host-synced playback, bar-quantised swaps, gate, DJ filter, mix, offline export |
| `Source/session/` | `ManiaSession`: undoable lane state, SPIN / LOCK, render cache, snapshots for the audio thread, export, state + `.mania` files |
| `Source/Plugin*.cpp` | Processor (transport, mixer, limiter, state) and WebView editor (native functions + events) |
| `Source/third_party/signalsmith/` | Signalsmith Stretch 1.3.2 + linear 0.6.6 (MIT, vendored) |
| `WebUI/` | Production UI (`index.html`, `js/mania.js`, JUCE frontend library, fonts) |
| `Tests/` | `ManiaTests` (unit + session tests) and `ManiaHostTest` (loads the built VST3 like a DAW) |

## Tests

```bash
cmake --build <build> --target ManiaTests ManiaHostTest
<build>/plugins/Mania/ManiaTests_artefacts/Release/ManiaTests
<build>/plugins/Mania/ManiaHostTest_artefacts/Release/ManiaHostTest <Mania.vst3> <pack folder or zip> [lanes expected]
```

## Licences

- Inter and Space Grotesk fonts: SIL Open Font License (`WebUI/fonts/`).
- Signalsmith Stretch / Linear: MIT.
- JUCE 8: check which JUCE licence tier applies before selling.
