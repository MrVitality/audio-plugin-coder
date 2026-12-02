# myfirstplugin - Sample Intelligence Workstation

**Version 1.0.0**

## Overview

myfirstplugin is a sample browser and manipulation workstation inspired by XO and Serato Sample. It combines intelligent sample analysis with real-time audio processing to help you discover, preview, and transform your sample library.

## Features

### Sample Scanner & Analyzer
- Scans directories recursively for audio files (WAV, AIFF, FLAC, MP3, OGG)
- Automatic BPM detection via onset detection + autocorrelation
- Key detection using chromagram analysis
- Spectral profiling (brightness, transient density)
- Auto-categorization (Kick, Snare, HiHat, Bass, Vocal, Pad, FX, Loop, OneShot)

### Scatter Plot Visualization
- XO-style 2D scatter plot of your sample library
- Color-coded dots by category
- User-selectable X/Y axes (Brightness, BPM, Duration, Transients)
- Zoom and pan controls
- Click to preview any sample

### View Modes
- **Scatter**: 2D plot visualization
- **List**: Sortable table with all metadata columns
- **Grid**: Card-based visual browser

### Warp Engine
- **Repitch**: Simple resampling (linked pitch/tempo)
- **Granular**: Overlapping grain playback (independent pitch/tempo)
- **Elastique**: Phase vocoder STFT-based processing
- Transient-based and BPM grid slicing
- Non-destructive processing

### Stem Separator
- 4-band spectral separation: Drums, Bass, Vocals, Other
- Individual stem level faders
- Solo/Mute per stem
- STFT-based with Wiener-style soft masking

### Dirty Engine
- Bit crusher (4-24 bit depth)
- Saturation/waveshaping
- Wet/dry mix control

## Parameters

| Parameter | Range | Description |
|-----------|-------|-------------|
| Master Gain | -60 to +12 dB | Output level |
| Preview Gain | -60 to +12 dB | Audition level |
| Drums Level | 0-100% | Drum stem volume |
| Bass Level | 0-100% | Bass stem volume |
| Vocals Level | 0-100% | Vocal stem volume |
| Other Level | 0-100% | Other stem volume |
| Pitch Shift | -24 to +24 semitones | Independent pitch shift |
| Time Stretch | 0.25x to 4.0x | Tempo multiplier |
| Dirty Amount | 0-100% | Lo-fi degradation |
| Bit Depth | 4-24 bits | Bit reduction |

## Installation

### Windows
1. Run the installer or copy `myfirstplugin.vst3` to your VST3 folder
2. Default VST3 path: `C:\Program Files\Common Files\VST3\`
3. Rescan plugins in your DAW

## System Requirements

- Windows 10/11 (64-bit)
- DAW with VST3 support
- WebView2 Runtime (included with Windows 10/11)

## Credits

Built with JUCE 8 and Audio Plugin Coder (APC)

https://noizefield.com
