# Skin picker

The control center's Skin action opens `ui_skin_picker.c` above the existing
shade. The shared launcher status bar stays in its normal overlay parent.
At 1232×568, 12 cards fit a four-column, three-row grid. Portrait uses one
column with larger previews and vertical scrolling; short landscape views
use two columns. Header and Done are outside the scroll viewport.

Each card contains a complete, proportional desktop sample, localized skin
name and a selected marker. Caption space uses the active font line metrics,
so Japanese/CJK names stay fully below the thumbnail. Selecting updates only the in-memory draft,
blurred/dimmed sample background, border, marker, Done accent, and shared
status-bar preview. The real status bar is rebuilt in a synchronous theme
rendering scope, including live clock/icons and theme decoration; its periodic
updates retain that preview. The desktop and committed theme stay unchanged.
Closing restores committed status chrome before releasing the picker. Short-click
handling plus explicit movement tracking prevents scroll gestures selecting
cards. Opening scrolls the committed skin fully into view.

Only Done calls `ui_theme_apply()` and saves `ui.theme` via `ui_prefs_set()`.
On success the shade closes and the caller navigates to PAGE_HOME. Back,
parent deletion, force close, screen-off and shutdown fade discard drafts;
the latter two are handled in the shade poll on the LVGL thread. Preference
write failure keeps the picker open and restores the preceding live theme.

The approved HTML's inline samples are the asset source, generated with
`tools/generate_skin_previews.py` (Pillow at generation time only). Embedded
samples replace source addresses with documentation address `192.0.2.10` and
cities with `Demo City`. Runtime has no image file or PNG/WebP decoder dependency.
Thumbnails are RGB565, 352×163; blurred backgrounds are RGB888, 308×142, to
avoid excessive gradient banding. A bounded RLE stream holds 1,345,006 bytes;
opening decodes 2,951,520 bytes and closing releases buffers and image caches.
Custom blur generation uses another 349,888 bytes of transient stack scratch.

Each opening independently reads the existing custom JSON path (including
K230_THEME_JSON override) using `ui_theme_config_load()`. Missing/invalid JSON
uses the approved default sample. Valid configuration regenerates the sample
palette, panel/control opacity and status icon visibility, and its blurred
background; its configured accent also colors the selection and Done. This
is a representative desktop preview: it retains sample icon geometry and
text, and does not reflow custom font_path/font_delta typography or mirror
live applications, time, network addresses, weather, or battery values.
Configuration edits become visible on the next opening.

Local validation is `tests/skin_picker_test.c`, using production LVGL, picker,
shade, theme, i18n and file preferences, with hardware/status adapters. It
covers 36 preselected views (12 skins × zh/en/ja), no-save dismissal, power
blocking, Done/home, final row access, 568×1232 portrait and 740×400 landscape
scrolling, custom configuration regeneration, and restoration in a new process.
Caption bounds are also checked against the scaled thumbnail in all three
languages. The existing four-theme panel, Minecraft chase/weather, and accepted HA suites
remain part of CTest. Host screenshots demonstrate actual LVGL rendering;
device deployment and live HA service calls are separate validation steps.

Integration: add `ui_skin_picker.c` to both Launcher targets, link it into
status/picker host tests, and add the two translations `12 skins` and
`Skin selected`. `ui_status_shade.c` contains only the entry, completion/home,
and lifecycle wiring in addition to removal of the old immediate-save picker.
Status preview additionally uses main.c status-bar construction/refresh and
ui_theme rendering scopes declared through ui_common.h/ui_theme.h. It does
not call the global theme apply hook while drafting. Custom preview colors
and status visibility load separately from the committed custom palette.
Home Assistant, desktop/weather and power manager implementation stay outside
this integration boundary.
