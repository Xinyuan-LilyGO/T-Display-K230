# Minecraft Launcher skin

The `minecraft` theme is a built-in skin in the existing scrollable skin picker.
Its localized name is Minecraft / 我的世界 / マインクラフト. The picker persists
`ui.theme=minecraft` through the existing preference path. All previous theme IDs,
Home Assistant behavior, the three complete home app rows and shared capsule
controls are retained.

`ui_minecraft.c` paints parchment, stone/wood/grass tiles and block scenery with
LVGL primitives. The home animation uses four integer pixel sprites with four
alternating leg poses, mirrored as a whole to match movement direction. There are
no external images, decoders or background animation workers.

The deterministic timeline starts with Steve, the pig and the creeper running
left. Steve and the pig cross screen x=0 completely; the creeper remains alone,
turns right and is chased by an ocelot entering from negative x. Both leave at the
summary card's right edge before the next left chase enters from that edge. The
last position joins the initial position without a reset jump. A 30 ms LVGL timer
advances by elapsed time and a 120 ms stride clock selects the foot pose.

The transparent sprite strip belongs to the page rather than the summary card,
so it clips at screen x=0 on the left and at the card's right edge on the right.
Its 66 px height ends at the grass above BATTERY, with the weather translated
upward only during this theme. The 112 px weather icon starts at summary y=3
and moves up by only 3 px, keeping its whole canvas inside the summary clip.
Temperature and city move up by 8 and 20 px respectively, leaving space between
the icon, readings and unchanged chase band. Theme changes pause the timer and hide the strip;
leaving Home deletes its timer and object before page teardown. Returning Home
creates fresh animation state. Compact portrait uses the skin without the chase,
leaving its weather and battery/IP layout unobscured.

Build both normal SDK targets as documented in HOME_ASSISTANT_UI.md. The host
CTest suite adds `minecraft_chase_lifecycle`: real LVGL rendering of distinct
stride frames, an unclipped 112 px image inside the nested summary, complete character exits, turn/chase/loop coordinates, 40 theme
changes, preference restoration, 100 Home/app lifecycles and parent deletion.
`ha_ui_flows` also iterates all twelve themes.

The fullswitch target additionally accepts `K230_MINECRAFT_UI_TEST=1`. It applies
Minecraft through the regular theme path, then saves 18 seconds of real-time
native Launcher screenshots at a nominal 120 ms interval, without screenshot
toasts. The normal target does not inspect this environment variable. Capture
filenames and actual elapsed times are recorded as `MINECRAFT_CAPTURE` in the
normal touch trace. This mode never changes saved theme or HA configuration.
