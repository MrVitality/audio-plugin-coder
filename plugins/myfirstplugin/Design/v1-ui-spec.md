# myfirstplugin - UI Specification v1

## Window
- **Size:** 1200 x 800 px
- **Resizable:** No (fixed)
- **Framework:** WebView2

## Layout Structure (Top-Bottom Split)

```
┌──────────────────────────────────────────────────────────┐
│ HEADER BAR (40px)                                        │
│ [Logo] myfirstplugin    [Scan] [View: Scatter|List|Grid] │
├────────────────────────────────┬─────────────────────────┤
│                                │                         │
│   SCATTER PLOT (Canvas)        │   BROWSER PANEL         │
│   700 x 360px                  │   480 x 360px           │
│                                │                         │
│   Glowing dots on dark canvas  │   Sortable columns:     │
│   Color = category             │   Name|BPM|Key|Cat|Dur  │
│   X = brightness               │                         │
│   Y = transient density        │   Click = preview       │
│   Hover = tooltip              │   Filter bar at top     │
│   Click = select               │                         │
│                                │                         │
├────────────────────────────────┼─────────────────────────┤
│                                │                         │
│   WAVEFORM EDITOR (Canvas)     │   CONTROL PANEL         │
│   700 x 360px                  │   480 x 360px           │
│                                │                         │
│   Waveform display             │   ┌─STEMS──────────┐   │
│   Playhead + transport         │   │ D  B  V  O     │   │
│   Slice markers (if active)    │   │ ┃  ┃  ┃  ┃     │   │
│   Zoom + scroll                │   │ ┃  ┃  ┃  ┃     │   │
│   Loop region                  │   │ S  S  S  S     │   │
│                                │   └─────────────────┘   │
│   [Play][Stop][Loop][Rev]      │   ┌─WARP────────────┐   │
│                                │   │ Pitch  Stretch   │   │
│                                │   │ Mode   Slice     │   │
│                                │   └─────────────────┘   │
│                                │   ┌─DIRTY───────────┐   │
│                                │   │ Amount  Bits     │   │
│                                │   └─────────────────┘   │
│                                │   ┌─OUTPUT──────────┐   │
│                                │   │ Master  Preview  │   │
│                                │   └─────────────────┘   │
├──────────────────────────────────────────────────────────┤
│ STATUS BAR (24px)                                        │
│ [Scan progress] | [Sample: filename.wav] | [44.1kHz/16b] │
└──────────────────────────────────────────────────────────┘
```

## Section Breakdown

### Header Bar (40px height)
- Left: Plugin name "myfirstplugin" in monospace, small logo mark
- Center: Scan button (folder icon + "Scan"), scan path display
- Right: View mode toggle (Scatter | List | Grid), settings gear icon

### Scatter Plot Panel (700 x 360px)
- Canvas-based 2D visualization
- X-axis: Spectral centroid (brightness) - labeled
- Y-axis: Transient density - labeled
- Each sample = glowing dot (6px radius, 2px glow)
- Dot color mapped to category:
  - Kick: #FF4466 (hot coral)
  - Snare: #00BBFF (electric blue)
  - HiHat: #FFD700 (gold)
  - Bass: #FF6B35 (orange)
  - Vocal: #BB66FF (purple)
  - Pad: #00FFAA (mint)
  - FX: #FF00AA (magenta)
  - Loop: #66CCFF (light blue)
  - OneShot: #AAAAAA (gray)
- Hover: tooltip with filename, BPM, key
- Click: selects sample, loads into waveform editor
- Mouse wheel: zoom
- Click + drag on background: pan
- Subtle grid lines at 0.25 opacity

### Browser Panel (480 x 360px)
- Top: Filter bar (BPM range, Key dropdown, Category dropdown, search text)
- Body: Scrollable table with columns:
  - Name (filename, truncated)
  - BPM (detected)
  - Key (detected)
  - Category (auto-tag)
  - Duration (seconds)
- Row click: preview sample + select
- Double-click: load into editor
- Sort by clicking column headers
- Selected row highlighted with accent color
- Alternating row colors for readability

### Waveform Editor (700 x 360px)
- Canvas-based waveform rendering
- Waveform color: electric blue (#00BBFF) on dark background
- Playhead: vertical line, hot coral (#FF4466)
- Transport controls below waveform:
  - Play (triangle), Stop (square), Loop (loop icon), Reverse (arrows)
- Slice markers: vertical dashed lines (gold #FFD700)
- Selection region: semi-transparent blue overlay
- Zoom: horizontal zoom bar below waveform
- Time ruler at top of waveform area
- If stems loaded: option to show stem waveforms stacked or overlaid

### Control Panel (480 x 360px)
Divided into 4 sub-sections:

**Stems Section (top, ~100px)**
- 4 vertical mini-faders: Drums, Bass, Vocals, Other
- Solo button (S) under each fader
- Mute button (M) under each fader
- Fader color matches category color
- "Separate" button to trigger stem analysis
- Disabled/grayed out until stems are computed

**Warp Section (~90px)**
- Pitch knob: -24 to +24 semitones (rotary)
- Stretch knob: 0.25x to 4x (rotary)
- Warp mode selector: Elastique | Granular | Repitch (3-way toggle)
- Slice mode selector: Off | Transient | Grid | Manual (4-way toggle)

**Dirty Section (~70px)**
- Amount knob: 0-100% (rotary, with grit ring animation)
- Bits display: 4-24 (stepper or small knob)
- LED-style indicator that gets more "broken" as amount increases

**Output Section (~60px)**
- Master gain knob (larger, prominent)
- Preview gain knob (smaller)
- Peak meter (horizontal bar, green→yellow→red)

## Controls Summary

| Parameter | Control Type | Section | Size |
|-----------|-------------|---------|------|
| stem_drums | Vertical fader | Stems | 30x80px |
| stem_bass | Vertical fader | Stems | 30x80px |
| stem_vocals | Vertical fader | Stems | 30x80px |
| stem_other | Vertical fader | Stems | 30x80px |
| warp_pitch | Rotary knob | Warp | 50x50px |
| warp_stretch | Rotary knob | Warp | 50x50px |
| dirty_amount | Rotary knob | Dirty | 50x50px |
| dirty_bits | Stepper | Dirty | 60x30px |
| master_gain | Rotary knob | Output | 60x60px |
| preview_gain | Rotary knob | Output | 40x40px |

### Status Bar (24px height)
- Left: Scan progress bar + count ("Scanning... 234/1,502")
- Center: Currently selected sample name + detected info
- Right: Sample rate, bit depth, channels, duration
