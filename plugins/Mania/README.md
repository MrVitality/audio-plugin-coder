# Mania

A nine-lane loop groove instrument for **Manix Entertainment**. Point it at your sample packs and it sorts, tempo-locks and key-locks every loop into nine lanes; SPIN until it grooves, then drag the loops into your DAW.

- **Format:** VST3 instrument (Windows); VST3 + AU (macOS test builds, see below). Linux VST3 / Standalone builds are for development and CI.
- **UI:** WebView2. The production UI is in `WebUI/`; the design mockup is in `Design/v1-test.html`.
- **User manual:** `Documentation/USER_MANUAL.md`

## Build

From the repo root (Windows, PowerShell):

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build-and-install.ps1 -PluginName Mania -SkipTests
```

## Installers

The GitHub Actions workflow `.github/workflows/mania-installers.yml` builds both installers and tests each one by installing (and on Windows, uninstalling) it on the runner. It runs on pushes that touch `plugins/Mania/**`, or by hand from the Actions tab ("Mania installers"). The version comes from `VERSION` in `CMakeLists.txt`.

| Artifact | What | Made by |
|---|---|---|
| `Mania-Windows-Installer` | `Mania-<version>-Windows-Setup.exe`: VST3 (Common Files), optional Standalone + manual, Start menu, uninstaller, WebView2 check | Inno Setup, `Installer/Windows/Mania.iss` |
| `Mania-macOS-Installer` | `Mania-<version>-macOS.dmg`: `Install Mania.pkg` (VST3, AU, Standalone as separate choices; universal), Read Me, manual | `Installer/macOS/build-pkg.sh` (pkgbuild + productbuild + hdiutil) |

`Installer/make-docs.py` turns `Documentation/USER_MANUAL.md` into HTML and gathers the third-party licence notices for both.

Neither installer is code-signed yet, so SmartScreen (Windows) and Gatekeeper (macOS) warn the first time. Before selling: sign the Windows setup and plug-in with a code-signing certificate, and sign the macOS bundles with a Developer ID Application certificate, the pkg with a Developer ID Installer certificate, then notarise and staple.

## Layout

| Path | What |
|---|---|
| `Source/library/` | File-name parsing (lane, BPM, key), tempo from length, key detection from audio, KEY rules, pack scanning (folders, .zip, single files) |
| `Source/engine/` | `LoopRenderer`: decode, resample, Signalsmith Stretch for tempo + KEY + octave, reverse, onsets, peaks. `LanePlayer`: host-synced playback, bar-quantised swaps, start/stop ramp, gate, swing, chop, ENERGY, DJ filter, offline export. `MasterFX`: send reverb/delay, performance FX, safety limiter. `LaunchQuantiser`: lane + master start/stop on the beat / bar grid |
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
