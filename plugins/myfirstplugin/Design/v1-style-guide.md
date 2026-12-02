# myfirstplugin - Style Guide v1

## Color Palette

### Core Colors
| Name | Hex | Usage |
|------|-----|-------|
| Background | `#0D0D12` | Main plugin background |
| Surface | `#16161E` | Panel backgrounds |
| Surface Raised | `#1E1E28` | Cards, elevated elements |
| Border | `#2A2A36` | Panel dividers, subtle borders |

### Accent Colors
| Name | Hex | Usage |
|------|-----|-------|
| Electric Blue | `#00BBFF` | Primary accent, waveform, selected states |
| Hot Coral | `#FF4466` | Secondary accent, playhead, alerts, kicks |
| Electric Blue Dim | `#006688` | Inactive blue elements, hover states |
| Hot Coral Dim | `#882233` | Inactive coral elements |

### Category Colors (Scatter Plot)
| Category | Hex | Description |
|----------|-----|-------------|
| Kick | `#FF4466` | Hot coral |
| Snare | `#00BBFF` | Electric blue |
| HiHat | `#FFD700` | Gold |
| Bass | `#FF6B35` | Orange |
| Vocal | `#BB66FF` | Purple |
| Pad | `#00FFAA` | Mint |
| FX | `#FF00AA` | Magenta |
| Loop | `#66CCFF` | Light blue |
| OneShot | `#888888` | Gray |

### Text Colors
| Name | Hex | Usage |
|------|-----|-------|
| Text Primary | `#E8E8EE` | Main text, labels |
| Text Secondary | `#8888AA` | Sublabels, metadata, dimmed |
| Text Accent | `#00BBFF` | Highlighted text, links |
| Text Value | `#FFFFFF` | Parameter values, readouts |

## Typography

### Font Stack
- **Primary:** `'JetBrains Mono', 'Fira Code', 'SF Mono', 'Consolas', monospace`
- **Fallback:** System monospace

### Scale
| Role | Size | Weight | Letter Spacing |
|------|------|--------|----------------|
| Header/Title | 14px | 700 (Bold) | 2px |
| Section Label | 11px | 600 (SemiBold) | 1.5px |
| Control Label | 10px | 400 (Regular) | 0.5px |
| Value Display | 11px | 500 (Medium) | 0px |
| Status Text | 9px | 400 (Regular) | 0.5px |
| Table Body | 10px | 400 (Regular) | 0px |
| Table Header | 10px | 600 (SemiBold) | 1px |

### Text Transform
- Section labels: UPPERCASE
- Control labels: lowercase or Title Case
- Header: UPPERCASE with letter-spacing

## Spacing System

| Token | Value | Usage |
|-------|-------|-------|
| `--gap-xs` | 4px | Inline element spacing |
| `--gap-sm` | 8px | Control spacing, inner padding |
| `--gap-md` | 12px | Section inner padding |
| `--gap-lg` | 16px | Panel padding |
| `--gap-xl` | 20px | Major section gaps |

## Panel Styling

### Panel Background
```css
background: #16161E;
border: 1px solid #2A2A36;
border-radius: 4px;
```

### Panel Header
```css
background: #1A1A24;
border-bottom: 1px solid #2A2A36;
padding: 6px 12px;
font-size: 11px;
font-weight: 600;
letter-spacing: 1.5px;
text-transform: uppercase;
color: #8888AA;
```

## Grit Texture (Subtle)

### Background Noise Overlay
```css
/* Applied to main background */
background-image: url("data:image/svg+xml,..."); /* inline noise SVG */
/* OR via CSS: */
position: relative;
&::after {
  content: '';
  position: absolute;
  inset: 0;
  background: repeating-conic-gradient(#ffffff03 0 25%, transparent 0 50%) 0 0 / 2px 2px;
  pointer-events: none;
  opacity: 0.4;
}
```

### Panel Texture
- Faint 1px noise pattern at 3-5% opacity
- Only on main background and scatter plot area
- Never on text or interactive elements

## Control Styles

### Rotary Knob
- **Track:** 3px arc, #2A2A36
- **Active arc:** 3px, electric blue (#00BBFF) or contextual color
- **Pointer:** 2px line from center to edge, #E8E8EE
- **Size:** 50x50px standard, 60x60px large (master)
- **Interaction:** Vertical drag to change value
- **Hover:** Subtle glow (0 0 8px rgba(0,187,255,0.3))

### Vertical Fader
- **Track:** 4px wide, #2A2A36, rounded caps
- **Fill:** Bottom-up fill with category color
- **Thumb:** 12px wide, 6px tall, #E8E8EE
- **Size:** 30px wide, 80px tall
- **Label below:** Category initial (D, B, V, O)

### Toggle/Button
- **Default:** #1E1E28 background, #2A2A36 border
- **Active:** Electric blue background at 20% opacity, blue border
- **Text:** 10px, uppercase
- **Size:** Auto-width, 24px height
- **Border-radius:** 3px

### Solo/Mute Buttons
- **Solo (S):** Active = #FFD700 (gold) background
- **Mute (M):** Active = #FF4466 (coral) background
- **Size:** 20x20px, rounded 2px

## Canvas Elements

### Scatter Plot
- **Background:** #0D0D12 with subtle noise
- **Grid:** #2A2A36 at 0.15 opacity, dashed
- **Axis labels:** #8888AA, 9px
- **Dots:** 6px radius, filled with category color
- **Dot glow:** box-shadow: 0 0 6px [category-color] at 50% opacity
- **Selected dot:** 8px radius, white border (2px), pulsing glow animation
- **Hover tooltip:** Dark popup (#1E1E28), white text, 10px

### Waveform
- **Background:** #0D0D12
- **Waveform fill:** Electric blue (#00BBFF) at 60% opacity
- **Waveform outline:** Electric blue at 100%
- **Center line:** #2A2A36
- **Playhead:** Hot coral (#FF4466), 2px, full height
- **Selection:** Electric blue at 10% fill, blue dashed border
- **Slice markers:** #FFD700 (gold), 1px dashed
- **Time ruler:** #8888AA text, tick marks at #2A2A36

### Peak Meter
- **Background:** #1E1E28
- **Green zone:** #00FF88 (0 to -12dB)
- **Yellow zone:** #FFD700 (-12 to -3dB)
- **Red zone:** #FF4466 (-3 to 0dB)
- **Size:** 200x8px horizontal bar

## Animation

### Transitions
- Control hover: 150ms ease
- Panel transitions: 200ms ease
- Value changes: 100ms linear
- Scatter dot hover: 200ms ease (scale 1 → 1.5)

### Scatter Dot Pulse (Selected)
```css
@keyframes dot-pulse {
  0%, 100% { box-shadow: 0 0 6px currentColor; }
  50% { box-shadow: 0 0 14px currentColor; }
}
animation: dot-pulse 2s ease-in-out infinite;
```

### Dirty Indicator
- Amount 0%: Clean LED (dim green)
- Amount 25%: Warm LED (yellow)
- Amount 50%: Overdriven LED (orange, slight flicker)
- Amount 75%+: Broken LED (red, heavy flicker, glitch effect)

## Responsive Rules
- Fixed 1200x800 window, no responsive breakpoints
- Scroll only within browser panel and waveform zoom
- No font scaling
