# Four themed status shades

The Mario, Minecraft, EVA and Christmas notification/control shades opt into
`ui_shade_skins.c`. The notification page retains its clock/date/summary,
clear button, bounded scrolling list and canonical notification source IDs.
The existing model, screenshot/gallery navigation, unread handling and
translations remain the data path. Mario uses sky, pipes, brick edges and
coin/pipe slider fills; Minecraft uses block clouds/hills, sandstone cards,
stone surfaces and stepped capsules. Decoration objects do not consume input.

The control page uses the existing toggle callbacks, LVGL sliders and hardware
manager worker. Brightness retains its 8–100 range and media volume its 0–100
range. Fill height uses the actual slider percentage from the bottom, including
brightness's minimum. The stepped outline and highlights share the silhouette
and intersect the inherited LVGL clipping area. Adjacent bands with equal width
are batched into rectangles. The existing theme-change path rebuilds the sheet
after the picker closes and reads the current hardware values again.

Home, weather, the Minecraft character chase, Home Assistant, the production
status bar and other skins are preserved by this implementation.

## Local verification

Build both SDK targets as in `HOME_ASSISTANT_UI.md`:

```sh
cmake --build /tmp/k230-minecraft-build \
  --target k230_phone_ui k230_phone_ui_fullswitch_test -j8
```

Configure host tests with the SDK's LVGL source. Standard host testing needs a
C/C++ compiler; Chinese/Japanese screenshot evidence additionally uses FreeType
headers/library and project fonts:

```sh
cmake -G Ninja -S k230_launcher/k230_phone_ui/tests -B /tmp/k230-shade-host \
  -DLVGL_SOURCE_DIR=/path/to/sdk/build/lvgl-REV/lvgl -DUI_TEST_FREETYPE=ON
cmake --build /tmp/k230-shade-host -j12
ctest --test-dir /tmp/k230-shade-host --output-on-failure
python3 k230_launcher/k230_phone_ui/tests/status_shade_evidence.py \
  --build-dir /tmp/k230-shade-host --output-dir /path/to/evidence \
  --reference-dir /path/to/plan
```

`status_shade_skins` exercises the production shade, notification model, theme,
fonts and LVGL pointer handling in twelve combinations (two skins, two
orientations, three languages). Only device managers and the surrounding
`main.c` status bar are fixture adapters. It verifies the opening gesture,
screenshot navigation, notification capacity/scroll/clear/empty state,
brightness/volume taps and drags, minimum/middle/maximum values, asynchronous
volume writes, mute/restore and live picker changes retaining values.
The evidence script checks 228 rendered pixels for fill, empty track, clipped
corners and horizontal stair borders. It exports the 96 shade screenshots,
existing Minecraft regression frames, a CSV inventory with SHA-256, and four
reference pairs, each preserving both 1232×568 images at their original scale.
These local tests do not verify physical hardware or deploy the launcher.

## EVA and Christmas panels (2026-12-13)

The same adapter now also supports EVA and Christmas. EVA uses purple surfaces,
fluorescent green active states, cut corners and a native polygon Unit-01 bust;
Christmas uses pine green, berry red, warm gold, snow and native pixel Santa,
reindeer and gift artwork. The surrounding production status bar stays shared.
Both themes use smooth vertical brightness/media capsules driven by the actual
slider percentage; all existing callbacks and device-manager operations remain.

The control artwork occupies the space below the shortcuts. Notification art
is an input-transparent object behind the scrolling list. It is hidden whenever
the measured notification content reaches its reserved area; extra rows keep the
whole list viewport. EVA/Christmas rows grow to fit the complete stored body
(up to the model's existing 383-byte UTF-8 boundary), with the action below it.
The left summary and Clear button remain in their existing hierarchy. Object
positions/heights are measured only after LVGL layout, including before deciding
whether artwork fits. Closing either sheet clears the artwork pointer.

The host test now covers 4 themes × 2 orientations × 3 languages (24 cases),
including complete long bodies, unobscured actions, noninteractive decoration,
content-driven decoration visibility, scroll/clear/navigation, slider limits,
real pointer drags, mute/restore and theme-picker value retention. The evidence
script checks 444 capsule fill/clip pixels and exports eight reference pairs.
FreeType is required for the Chinese/Japanese visual evidence. The latest
integrated device evidence and deployment hashes are in
`/mnt/code-server/external/work/t-display-k230/verify/four-theme-panels-20261213/`.
