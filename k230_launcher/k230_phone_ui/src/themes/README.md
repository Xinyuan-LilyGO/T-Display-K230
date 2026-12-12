# Launcher themes

Copy and edit `custom.json` to define the Custom skin. The Launcher loads
`/root/app/k230_phone_ui/themes/custom.json` when Custom is selected. Selecting
Custom again reloads the file.

Colors use six-digit hex strings. Opacity values are percentages. `font_path`
must point to an installed font file. `font_delta` accepts values from -3 to 3.
`success`, `warning`, and `danger` control semantic status colors. The
`status_*` fields are booleans. Application scrollbars remain hidden.

The status icon fields are `status_volume`, `status_gnss`, `status_lte`,
`status_wifi`, `status_bluetooth`, and `status_battery`. Semantic glyph colors
use `semantic_0` through `semantic_5`.

Christmas is a built-in skin available from the pull-down control panel's
Choose skin picker. It uses a pine green surface, burgundy status bar and
red, green and gold ornaments. Snowflakes, trees and ornament frames are
drawn with LVGL primitives and require no extra runtime assets. The theme
id persisted in the settings is `christmas`.

The built-in iPhone Glass skin is selected through Control center → Skin
and persists as `ui.theme=iphone-glass`. It uses an original procedural
blue-violet wallpaper, translucent cards and icon plates. The desktop's
BATTERY and IP ADDRESS captions stay English in every language; their values
continue to refresh. Wallpaper pixels are cached on first use (about 1.4 MB),
with no additional file assets or network requests.

Liquid Glass is an independent built-in skin (`ui.theme=liquid-glass`), with
cyan/teal light trails, translucent surfaces and double refractive rims on the
launcher, control center and notification center. Notifications use the real
notification model. Each glass wallpaper caches 1.4 MB RGB565 on first use;
no live blur, screenshots or external textures are used.

All built-in skins and Custom share vertical brightness/media-volume capsules.
In landscape they sit side by side on the right (brightness left, volume right);
in portrait they sit below the toggles. Tap/drag the capsule to adjust. The
fill uses the actual percentage and clips the whole capsule, including the
bottom arc; colors and icon contrast follow the current skin. Brightness keeps
its 8–100% range, volume keeps the existing hardware range and persistence.

Mario (`ui.theme=mario`) and EVA Unit-01 (`ui.theme=eva`) are independent
built-in skins. Mario uses a sky/cream palette, pixel blocks, a plumber and
pipe; Unit-01 uses violet panels, clipped corners, lime/orange highlights and
a stylized helmet. Their decorative art is drawn with LVGL primitives and
uses no added file assets. Landscape keeps three complete application rows;
BATTERY / IP ADDRESS remain English in every language. Both skins use the
same brightness and volume capsules with their own theme palette.

Control center → Skin has a vertically scrollable card viewport. The title
and Done button stay fixed; swipe over a card to scroll, then tap to select.
The final row, including Custom, scrolls fully into view. The selection border
updates without rebuilding the picker, and reopening scrolls the selected
card into view. Theme IDs persist in the existing settings file, including
across process restarts; existing IDs, including `custom`, remain compatible.
