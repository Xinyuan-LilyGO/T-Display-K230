# Launcher weather artwork

Original SVGs and rendered PNGs are in the shared resource directory under
`icons/weather/source/weather-icons` and `icons/weather/rendered/weather-icons`.
The Launcher's CMake icon install rule packages the 26, 56, 112, and 384 pixel
variants. LVGL applies the theme color. The settings page scales down the 384px variant
for its 184px landscape and 280px portrait illustrations.

Weather Icons by Lukas Bischoff and Erik Flowers, from
[upstream commit bb80982](https://github.com/erikflowers/weather-icons/tree/bb80982bf1f43f2d57f9dd753e7413bf88beb9ed/svg).
[SIL OFL 1.1](weather-icons/OFL-1.1.txt).

384px variants regenerated 2026-12-13; smaller variants generated 2026-12-12 from the source SVGs using ImageMagick.
`size` is the target canvas width and `inner` is `size * 7 / 8` rounded down.

```sh
magick -density 1536 -background none "$svg" -trim +repage -filter Lanczos \
  -resize "${inner}x${inner}" -gravity center -extent "${size}x${size}" \
  -depth 8 "PNG32:$png"
```

`overcast` uses `wi-cloudy.svg` and `haze` uses `wi-day-haze.svg`.
