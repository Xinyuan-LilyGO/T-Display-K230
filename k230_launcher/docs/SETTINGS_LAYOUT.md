# Launcher settings layout

Wi-Fi, RTSP, About, Display, Battery, System, Bluetooth, Ethernet, Sensors,
Weather, Notifications and Audio use native themed cards. Landscape uses two
columns (three charts on Sensors); portrait stacks the same controls and keeps
long content scrollable. Existing managers, input dialogs, navigation and
preferences remain the source of state and actions.

Brightness is displayed as a percentage of the detected driver's raw maximum.
The existing minimum brightness is enforced after conversion; moving below it
snaps to the applied value. Battery uses a read-only bar, and System capacity bars
use actual available/total memory and filesystem capacity, with unknown values
shown explicitly.

Sensors are sampled in the hardware worker at ten-second intervals. A bounded
181-entry ring retains up to thirty minutes using monotonic timestamps, including
missing samples. Charts use the actual sampled window on startup, independent
scales and units; missing values break the line. Opening or leaving a page does
not reset the process history. History is not persisted across Launcher restarts.

Weather reuses the existing licensed weather icon family and condition mapping.
The page scales the 384-pixel assets with LVGL; the desktop's smaller assets and
weather refresh/city input remain unchanged.

The fullswitch test target accepts `K230_LAYOUT_V4_TEST=1` to enable native page
navigation from `/tmp/k230_layout_v4_command` (page index and theme index).
Indices 0–11 follow the page order above; 12–14 open Home, Settings and Home
Assistant. Capture uses the standard Screenshot action/SIGUSR1. This test entry
is compiled out of the production executable.
