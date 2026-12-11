# Launcher App Icons

Generated launcher icons for the K230 phone UI.

Base glyphs: [Material Design Icons by Pictogrammers](https://github.com/Templarian/MaterialDesign-SVG), Apache-2.0.
The generated app-icon SVG files use a themed background plus the MDI glyph path. The
Launcher embeds 96×96 A8 glyph masks generated from the SVG paths by
`k230_launcher/scripts/generate_ui_icon_assets.py`. LVGL applies each app's semantic color,
while the selected skin supplies the icon background and shape. PNG files remain fallback assets.

| Source file | Runtime file | MDI source | Color |
| --- | --- | --- |
| `camera.svg` | `camera.png` | `camera` | `#3DA5FF` |
| `qrcode.svg` | `qrcode.png` | `qrcode-scan` | `#22C55E` |
| `music.svg` | `music.png` | `music-circle` | `#2563EB` |
| `video.svg` | `video.png` | `filmstrip` | `#F43F5E` |
| `radio.svg` | `radio.png` | `radio` | `#25C281` |
| `i2s.svg` | `i2s.png` | `audio-input-rca` | `#14B8A6` |
| `i2c.svg` | `i2c.png` | `integrated-circuit-chip` | `#22C55E` |
| `battery.svg` | `battery.png` | `battery-high` | `#A3E635` |
| `keyboard.svg` | `keyboard.png` | `keyboard-settings` | `#F97316` |
| `led.svg` | `led.png` | `led-on` | `#22D3EE` |
| `cellular.svg` | `cellular.png` | `cellphone-wireless` | `#60A5FA` |
| `usb_modem.svg` | `usb_modem.png` | `usb` | `#38BDF8` |
| `terminal.svg` | `terminal.png` | `console` | `#CBD5E1` |
| `record.svg` | `record.png` | `record-circle` | `#EF4D5A` |
| `mic_fft.svg` | `mic_fft.png` | `chart-bar` | `#22D3EE` |
| `lora.svg` | `lora.png` | `access-point` | `#7C3AED` |
| `meshtastic.svg` | `meshtastic.png` | `hub` | `#10B981` |
| `lora_flrc.svg` | `lora_flrc.png` | `broadcast` | `#A855F7` |
| `halow.svg` | `halow.png` | `router-wireless` | `#25C281` |
| `lorawan.svg` | `lorawan.png` | `access-point-network` | `#14B8A6` |
| `adsb.svg` | `adsb.png` | `radar` | `#F59E0B` |
| `nes.svg` | `nes.png` | `nintendo-game-boy` | `#F97316` |
| `gameboy.svg` | `gameboy.png` | `nintendo-game-boy` | `#8CBF3F` |
| `ai.svg` | `ai.png` | `brain` | `#FF6B6B` |
| `number_gesture.svg` | `number_gesture.png` | `hand-back-right` | `#FF6B6B` |
| `rps.svg` | `rps.png` | `hand-peace` | `#EF4D5A` |
| `rtsp.svg` | `rtsp.png` | `cctv` | `#22C55E` |
| `wifi.svg` | `wifi.png` | `wifi` | `#25C281` |
| `wifi_test.svg` | `wifi_test.png` | `speedometer` | `#10B981` |
| `bluetooth.svg` | `bluetooth.png` | `bluetooth` | `#3B82F6` |
| `dfu.svg` | `dfu.png` | `update` | `#3B82F6` |
| `mtp.svg` | `mtp.png` | `folder` | `#41C7C7` |
| `gallery.svg` | `gallery.png` | `image-multiple` | `#EC4899` |
| `screenshot.svg` | `screenshot.png` | `monitor-screenshot` | `#22C55E` |
| `settings.svg` | `settings.png` | `cog` | `#94A3B8` |
| `system.svg` | `system.png` | `view-list` | `#F5A524` |
| `display.svg` | `display.png` | `eye` | `#8B5CF6` |
| `screen_test.svg` | `screen_test.png` | `palette` | `#22C55E` |
| `hdmi.svg` | `hdmi.png` | `hdmi-port` | `#60A5FA` |
| `touch.svg` | `touch.png` | `gesture-tap` | `#22D3EE` |
| `motion.svg` | `motion.png` | `play-circle` | `#F97316` |
| `about.svg` | `about.png` | `information` | `#A3E635` |
| `reboot.svg` | `reboot.png` | `restart` | `#EF4D5A` |
| `network.svg` | `network.png` | `network` | `#25C281` |
| `ethernet.svg` | `ethernet.png` | `ethernet` | `#22D3EE` |
| `language.svg` | `language.png` | `translate` | `#F59E0B` |
| `time.svg` | `time.png` | `clock-outline` | `#38BDF8` |
| `audio.svg` | `audio.png` | `volume-high` | `#60A5FA` |
| `notifications.svg` | `notifications.png` | `bell-ring` | `#EC4899` |
| `fan.svg` | `fan.png` | `fan` | `#22D3EE` |
| `sensors.svg` | `sensors.png` | `thermometer` | `#F97316` |
| `charger.svg` | `charger.png` | `battery-charging` | `#A3E635` |
| `startup.svg` | `startup.png` | `apps` | `#10B981` |
| `logs.svg` | `logs.png` | `file-document-outline` | `#CBD5E1` |
