# myfirstplugin - Parameter Spec

## Audio Parameters (Automatable in DAW)

| ID | Name | Type | Range | Default | Unit | Description |
|:---|:-----|:-----|:------|:--------|:-----|:------------|
| `master_gain` | Master Gain | Float | -inf - +12.0 | 0.0 | dB | Output level |
| `preview_gain` | Preview Gain | Float | -inf - +12.0 | 0.0 | dB | Audition level |
| `stem_drums` | Drums Level | Float | 0.0 - 1.0 | 1.0 | linear | Drum stem volume |
| `stem_bass` | Bass Level | Float | 0.0 - 1.0 | 1.0 | linear | Bass stem volume |
| `stem_vocals` | Vocals Level | Float | 0.0 - 1.0 | 1.0 | linear | Vocal stem volume |
| `stem_other` | Other Level | Float | 0.0 - 1.0 | 1.0 | linear | Other stem volume |
| `warp_pitch` | Pitch Shift | Float | -24.0 - +24.0 | 0.0 | semitones | Independent pitch shift |
| `warp_stretch` | Time Stretch | Float | 0.25 - 4.0 | 1.0 | ratio | Tempo multiplier (1.0 = original) |
| `dirty_amount` | Dirty Mode | Float | 0.0 - 1.0 | 0.0 | % | Lo-fi degradation amount |
| `dirty_bits` | Bit Depth | Int | 4 - 24 | 24 | bits | Bit reduction for dirty mode |

## UI-Only Parameters (Non-Automatable)

| ID | Name | Type | Range | Default | Description |
|:---|:-----|:-----|:------|:--------|:------------|
| `scan_path` | Scan Directory | String | file path | "" | Root folder to scan |
| `filter_bpm_min` | BPM Min | Int | 20 - 300 | 60 | Filter: minimum BPM |
| `filter_bpm_max` | BPM Max | Int | 20 - 300 | 200 | Filter: maximum BPM |
| `filter_key` | Key Filter | Enum | All/C-B + maj/min | All | Filter by musical key |
| `filter_category` | Category | Enum | All/Kick/Snare/HiHat/Bass/Vocal/Pad/FX/Loop/OneShot | All | Filter by auto-tag |
| `view_mode` | View Mode | Enum | Scatter/List/Grid | Scatter | Sample browser layout |
| `warp_mode` | Warp Algorithm | Enum | Elastique/Granular/Repitch | Elastique | Time-stretch algorithm |
| `sort_by` | Sort Field | Enum | Name/BPM/Key/Length/Brightness | Name | List/grid sort order |
| `zoom_scatter` | Scatter Zoom | Float | 0.1 - 10.0 | 1.0 | Scatter plot zoom level |
| `selected_sample` | Active Sample | String | file path | "" | Currently loaded sample |

## Stem Separation Config

| ID | Name | Type | Range | Default | Description |
|:---|:-----|:-----|:------|:--------|:------------|
| `stem_model` | Separation Model | Enum | Fast/Quality | Fast | Speed vs quality tradeoff |
| `stem_solo` | Solo Stem | Enum | None/Drums/Bass/Vocals/Other | None | Isolate single stem |

## Warp Editor Config

| ID | Name | Type | Range | Default | Description |
|:---|:-----|:-----|:------|:--------|:------------|
| `slice_mode` | Slice Mode | Enum | Off/Transient/Grid/Manual | Off | Auto-slice method |
| `slice_sensitivity` | Slice Sensitivity | Float | 0.0 - 1.0 | 0.5 | Transient detection threshold |
| `grid_division` | Grid Division | Enum | 1/4/1/8/1/16/1/32 | 1/16 | Beat grid slice resolution |
| `loop_enabled` | Loop | Bool | on/off | off | Loop playback of selection |
| `reverse` | Reverse | Bool | on/off | off | Reverse sample playback |

## Analysis Output (Read-Only Metadata)

| Field | Type | Description |
|:------|:-----|:------------|
| `detected_bpm` | Float | Analyzed BPM |
| `detected_key` | String | Analyzed musical key (e.g., "Am", "F#") |
| `spectral_centroid` | Float | Brightness metric (Hz) |
| `transient_density` | Float | Hits per second |
| `duration` | Float | Sample length in seconds |
| `sample_rate` | Int | Original sample rate |
| `channels` | Int | Mono/Stereo |
| `auto_category` | String | AI-assigned category tag |
| `rms_level` | Float | Average loudness |
