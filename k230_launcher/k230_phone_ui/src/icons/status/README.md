# Launcher status icons

The PNG files in this directory are embedded runtime copies generated from the
shared originals in `/mnt/code-server/external/work/t-display-k230-resource/icons/common/source/`.

- Source set: Pictogrammers Material Design Icons, Apache-2.0
- Source files: `status-wifi.svg`, `status-bluetooth.svg`, and `status-gps.svg`
- Conversion: `sed 's/viewBox=/width="72" height="72" viewBox=/' <source.svg> | magick -background none svg:- -gravity center -extent 96x96 -depth 8 PNG32:<destination.png>`
- Generated: 2026-12-12 UTC with ImageMagick
- Runtime use: LVGL loads these 96x96 RGBA files and scales them to 20 px

Attribution and license details are kept in the shared resource directory at
`licenses/pictogrammers-material-design/`.

## Launcher weather cloud

- Source: shared `icons/common/source/launcher-weather-cloud-v2.svg`, extracted from the local requested-preview-v2 artwork on 2026-12-12.
- Render: `convert -background none launcher-weather-cloud-v2.svg PNG32:launcher-weather-cloud-v2.png`. Copy the shared rendered PNG to `weather-cloud.png`.

## Outline status icons

The Launcher uses original outline drawings for GPS, headphones, speaker and Bluetooth. Their SVG sources and rendered copies live under the shared `icons/common/source/launcher-status-*-line.svg` and `icons/common/rendered/launcher-status-*-line.png` paths. On 2026-12-12, resvg-js 2.6.2 rendered the SVGs at 192 pixels wide. ImageMagick trimmed the transparent bounds, then used `-filter Lanczos -resize 24x20 -background none -gravity center -extent 24x24 -depth 8 PNG32:<destination.png>`. LVGL displays these PNGs at their native size and applies the status color.
