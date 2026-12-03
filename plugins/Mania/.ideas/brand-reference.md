# Mania - Brand Reference (from manixentertainment.com)

**Source:** manixentertainment.com, read on 2026-12-02.
**Rule from Mark:** use the site as the template for colour and styling only. **No logos, icons, images or wordmarks.**
The plugin title is the plain text "MANIA" set in the heading font.

## Colour tokens

| Token | Hex | Site usage | Mania usage |
| :--- | :--- | :--- | :--- |
| `--bg` | `#0A0A0F` | Page background, theme-color | Plugin background |
| `--surface` | `#08080D` | Input background | Lane rows, waveform wells |
| `--border` | `#1F1F2A` | Input and secondary-button borders | Lane dividers, control outlines |
| `--text` | `#C8C8D2` | Body text | Labels and values |
| `--text-strong` | `#FAFAFA` | Button text | Titles, active labels |
| `--muted` | `#828997` | Secondary text and icons | Inactive labels, ticks, disabled state |
| `--accent` | `#9333EA` | Primary buttons, links | SPIN button, active LOCK, knob arcs, playhead |
| `--accent-2` | `#AA5AF7` | Highlights | Hover, glow, waveform fill, meters |

Derived for the plugin (keep it restrained, no new hues):
- The waveform fill is `--accent-2` at 55 % opacity, and the peak line is `--accent-2` at 100 %.
- A muted lane is drawn at 35 % opacity.
- The meter runs green (`#22C55E`) to amber (`#F59E0B`) to red (`#EF4444`). These are the only colours outside the palette, because they carry meaning.

## Typography

| Role | Family | Notes |
| :--- | :--- | :--- |
| Headings, lane names, big buttons | **Space Grotesk** | Uppercase, tight tracking, bold. Matches the site's large display headings. |
| Body, values, small labels | **Inter** | Regular/medium, sizes 11-13 px in the plugin |

Both fonts are under the SIL Open Font License, so they can be embedded in a commercial plugin.
Bundle them locally in WebUI; don't load them from a CDN at runtime.

## Shape and spacing

- **Border radius: 0 px everywhere.** The site uses sharp corners; knobs are the only round thing.
- The base spacing unit is 4 px.
- Buttons follow the site:
  - Primary is solid `--accent` with `--text-strong` text.
  - Secondary is transparent with a 1 px `--border` outline.
- No drop shadows. Use a violet glow (`--accent-2`, soft blur) only for the SPIN button and the active playhead.

## Tone

Bold, high energy, modern. The site personality reads as "bold / high-energy". Copy is direct and in sentence case,
except button labels, which are uppercase (SPIN, LOCK, DRAG, ADD PACK).
