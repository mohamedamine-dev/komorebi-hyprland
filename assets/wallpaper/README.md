# Prepare the pagoda artwork

Komorebi ships the renderer and its hand-mapped shapes. Supply the artwork locally. The showcase uses [pagoda-sunset.jpg in Shifaz’s dotfiles](https://github.com/shifaz-dev/noctalia-v5-dotfiles/blob/HEAD/wallpapers/pagoda-sunset.jpg). Check the artwork’s terms before reusing or redistributing it. The project MIT license covers code, and grants no rights to the wallpaper.

## One image in, twelve scenes and layers out

1. Save the original as `~/Pictures/pagoda-sunset.jpg`. Use the full image, at least 1920×1080. The reference source is 5376×3584. A screenshot includes widgets and will misalign the masks.
2. After building `scenery` as described in the [main guide](../../README.md), run the following in Bash. The center crop preserves the composition. The renderer expects an **opaque 1920×1080 RGB PNG** at **`~/.local/share/komorebi-desktop/sunset.png`**, even for higher-resolution input.

```bash
(
  set -eu
  cd "$HOME/.local/share/komorebi-desktop"
  ffmpeg -n -v error -i "$HOME/Pictures/pagoda-sunset.jpg" \
    -vf 'scale=1920:1080:force_original_aspect_ratio=increase:flags=lanczos,crop=1920:1080,setsar=1,format=rgb24' \
    -frames:v 1 sunset.png
  bash source/render.sh
  mkdir -p lighting
  cp source/lighting/*.png lighting/
  ./scenery mask
  test "$(stat -c %s canopy.bin)" = 518400
)
```

Already have a matching PNG? Place it at the exact path above and skip the FFmpeg line. The `-n` flag protects an existing base. For a replacement, save your old files elsewhere first. Regenerating replaces the local derivatives.

| Output under the desktop directory | Purpose |
| --- | --- |
| `lighting/{dawn,day,sunset,night}.png` | Noctalia displays one graded scene at a time. |
| `lighting/lock-*.png` | Full-size, pre-blurred lock backgrounds. Noctalia adds a dark tint. |
| `lighting/glass-*.png` | Pre-blurred 440×356 crops behind the clock and forecast. |
| `canopy.bin` | 960×540 tree hit map for pointer clicks and falling leaves. |

`source/render.cpp` grades the image offline. The `apertures` table is in a 2× detail view starting at pixel (180, 180). `windowLight` clips the amber glow and dark window frames to those openings. The skyline and luminance checks place static stars in the night sky. `source/render.sh` then uses FFmpeg for both blur sizes.

For different artwork, redraw `apertures`, `skyline` and the `zones` in `source/scenery.cpp`. Rebuild after C++ edits, regenerate all layers and the mask, then restart `komorebi.service`. The scene and click coordinates assume a 16:9 canvas.

For a local burst preview, run `~/.local/share/komorebi-desktop/scenery preview sunset` in an empty scratch directory. It writes `preview.png` there and leaves the active wallpaper alone.
