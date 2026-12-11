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
