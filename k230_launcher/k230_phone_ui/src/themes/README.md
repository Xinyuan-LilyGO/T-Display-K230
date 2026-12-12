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
