# myfirstplugin - Creative Brief

## Hook
**"Your sample library just got a brain."**
A sample intelligence workstation that scans, analyzes, categorizes, separates, and warps your entire collection - turning chaos into creativity.

## Description
myfirstplugin is a hybrid sample utility that combines intelligent analysis with hands-on editing. At its core, it scans directories of audio files and extracts deep metadata: BPM, musical key, transient density, spectral profile, and tonal characteristics. Samples are then auto-categorized and displayed in an interactive map (inspired by XO's neural clustering) where similar sounds cluster together visually.

Beyond analysis, it provides Serato Stems-style source separation, splitting any sample into stems (drums, bass, vocals, other) for isolated playback and export. A built-in warp engine allows time-stretching, pitch-shifting, reversing, and slicing - all non-destructive.

## Core Pillars

### 1. Scan & Analyze
- Recursive directory scanning with drag-and-drop support
- BPM detection (beat tracking algorithm)
- Key/note detection (chromagram analysis)
- Transient density scoring (percussive vs tonal classification)
- Spectral centroid & brightness profiling
- Auto-tagging: kick, snare, hihat, bass, vocal, pad, fx, loop, one-shot

### 2. Categorize & Visualize
- 2D scatter plot clustering (XO-style) based on spectral similarity
- Filter by BPM range, key, category, brightness, length
- Smart collections: "Kicks under 100ms", "Loops in Am at 128 BPM"
- Color-coded category overlays
- Search with instant preview

### 3. Separate & Stem
- 4-stem separation: Drums, Bass, Vocals, Other
- Per-stem solo/mute/volume
- Export individual stems as new files
- Real-time preview of isolated stems

### 4. Edit & Warp
- Time-stretch (elastique-style or granular)
- Pitch-shift (independent of tempo)
- Slice to grid (auto-chop by transients or beats)
- Reverse, fade in/out, trim
- Non-destructive editing with undo history
- Export warped result as new sample

## Sonic Character
Utility-first, but with attitude. The audio engine should be transparent when needed (clean stretching, accurate analysis) but offer a "dirty" mode for lo-fi resampling, bit-crushing, and tape-style degradation on exports.

## Visual Aesthetic
**Clean but edgy.** Think dark matte backgrounds with sharp accent colors (electric blue, hot coral). Geometric UI with subtle grit textures. Typography is modern and tight. The scatter plot is the visual centerpiece - glowing dots on a dark canvas. Controls feel industrial but precise. No skeuomorphism, no fluff - just raw capability with style.

## Target User
Producers, beat-makers, and sound designers who have massive sample libraries and want to stop scrolling and start creating. Someone who uses Splice, collects sample packs, and needs a better way to find, reshape, and deploy sounds.

## Complexity Assessment
**HIGH** - This is a multi-system plugin requiring:
- DSP: FFT analysis, beat detection, pitch detection, time-stretching, source separation
- UI: Interactive 2D visualization, file browser, waveform editor, stem mixer
- I/O: File system scanning, metadata caching, audio file read/write
- State: Large sample database with search/filter indexing

## Inspirations
- **XLN Audio XO** - Neural sample clustering and visualization
- **Serato Stems** - Real-time source separation
- **Ableton Simpler/Sampler** - Warp modes and slice editing
- **Algonaut Atlas** - Sample organization and intelligent browsing
