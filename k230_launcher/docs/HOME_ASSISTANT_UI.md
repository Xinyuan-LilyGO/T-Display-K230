# Home Assistant Launcher UI

The Home Assistant app uses Launcher chrome, fonts, status bar, theme tracking,
back gestures and the shared hardware/software input dialog. Portrait uses one
card column and stacked configuration fields; landscape uses three columns and
two configuration fields side by side. The page supports all four existing display
rotations. A scrollable entity picker shows server names and entity IDs, excludes
already selected entities, and retains missing selections until explicitly rebound
or removed. Card controls are generated from capability bits and present numeric
attributes; zero is a valid brightness, cover position or temperature.

Entity and room popup lists are bounded to their control width and half the
display height (at most 320 px). Native options stay on one line to preserve
LVGL row hit testing; long names and IDs can scroll horizontally as well as
vertically. A separate bounded detail panel wraps the complete selected name
and ID, with vertical scrolling for long records. Only the closed selector's
caption is shortened, on a UTF-8 boundary; the ID used for binding stays intact.

The Panel tab supports adding, renaming, removing and rebinding cards, assigning
local room names, room filtering, and saving/cancelling a panel draft. Room labels
are UI metadata because core API v1 does not expose HA areas. Selected IDs are
owned by the core; presentation metadata is server-scoped in
`/root/.config/k230_phone_ui/home_assistant_cards.bin`. Missing or unavailable
entities remain visible with disabled controls. Offline snapshots are labelled
and controls are disabled. Empty servers and empty panels have distinct guidance.

The Server tab edits the URL and an always-masked long-lived access token.
Password reveal and the last-character preview are disabled for this field;
sensitive input suppresses key/composition debugging and hardware repeat logging.
Test connection does not persist configuration. Its draft token remains masked
until Save, leaving Server, or page cleanup. Save copies it to the background job
and clears the page copy. No token is returned from the core or put in labels,
metadata, logs, screenshots or error text. Failed saves preserve the active server.

`ui_ha_backend` is the sole scheduling boundary. Its worker owns core startup,
network request submission/poll/release, snapshot ownership, selection persistence,
and atomic metadata writes. LVGL only submits a bounded in-memory job and polls a
cached view every 250 ms. Leaving the page does not abandon an outstanding core
request or block on a worker join. One UI request runs at a time; controls show
pending state until core readback completes. Startup and all file/network work run
outside LVGL. The UI uses only the reviewed `ha_client.h` API v1.

## Build

When `ha_client.c` is present alongside the UI, it is selected automatically.
`-DK230_HA_CORE_DIR=/path/to/core/src` can select a separate checkout. The isolated
UI branch builds an unavailable-service page when the implementation is absent.
The demo fixture requires `-DK230_HA_MOCK=ON`, never contacts HA, and is visibly
marked Demo. Do not enable it for deployment.

```sh
cmake -S k230_launcher/k230_phone_ui/src -B /tmp/k230-ha-build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/sdk/output/CONF/host/share/buildroot/toolchainfile.cmake
cmake --build /tmp/k230-ha-build --target k230_phone_ui k230_phone_ui_fullswitch_test -j8
```

## Headless LVGL verification

Use the same LVGL source revision as the device SDK. These tests run production
page, shared input, theme and layout code with explicit mock entities; hardware
access is stubbed. They never read user credentials or contact a real HA server.

```sh
cmake -S k230_launcher/k230_phone_ui/tests -B /tmp/k230-ha-host-test \
  -DLVGL_SOURCE_DIR=/path/to/sdk/build/lvgl-REV/lvgl
cmake --build /tmp/k230-ha-host-test -j8
ctest --test-dir /tmp/k230-ha-host-test --output-on-failure
```

The test writes synthetic PPM screenshots in its current working directory and
asserts test-before-save, retained credentials, async failures, per-entity power,
zero dimming/cover position, temperature step, card add/edit/rebind/remove/cancel,
persisted metadata, rooms, four orientations, eleven themes, offline/unavailable
controls and an empty server. The headless font build uses Montserrat; device
CJK text uses Launcher's installed CJK fonts.

For authorized device smoke verification, the fullswitch target accepts
`K230_HA_UI_TEST=panel` or `K230_HA_UI_TEST=server`. This opens the normal Launcher
navigation route without changing configuration or submitting service controls.
The normal target does not process this environment variable.
