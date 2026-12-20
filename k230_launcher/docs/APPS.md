<div align="center" markdown="1">
  <img src="../../.github/LilyGo_logo.png" alt="LilyGo logo" width="100"/>
</div>

<h1 align = "center">🌟 T-Display K230 Launcher App Guide 🌟</h1>

This guide explains the apps shipped with the T-Display K230 LVGL launcher.

## General Controls

- The home screen is a scrollable app grid. Tap an icon to open an app.
- Back navigation is available from the top-left back button, the edge-swipe gesture, or `Esc` on the hardware keyboard when keyboard back navigation is enabled.
- Edge-swipe back is enabled by default. Swipe inward from the left or right screen edge to return to the previous page. On rotated screens, use the visible left/right edge of the current display orientation.
- Display orientation, font size, page transition effects, brightness, and screen timeout are configured in `Settings` > `Display`.
- Language is configured in `Settings` > `Language`. The default language is English, and the default configuration includes Chinese, English, and Japanese.
- Audio output and default volume are configured in `Settings` > `Audio`. The default output uses an external I2S device.
- Incoming message notification sound is configured in `Settings` > `Notifications`.
- If the keyboard base is attached, hardware keyboard input can replace the on-screen keyboard.

## Storage Folders

The launcher creates these folders in the target root filesystem:

| Folder | Used by |
| --- | --- |
| `/root/music` | Local music player |
| `/root/videos` | Video player |
| `/root/nes` | NES ROM browser |
| `/root/gameboy` | Game Boy and Game Boy Color ROM browser and `.sav` files |
| `/root/photos` | Camera captures and gallery |
| `/root/screenshots` | Screenshot app and keyboard screenshot shortcut |
| `/root/qrcode` | QR scanner result file |
| `/root/recordings` | Recorder app |
| `/root/lorawan` | LoRaWAN profile files |
| `/root/meshtastic` | Meshtastic channel/profile/cache files |
| `/root/notification` | Notification sound files |
| `/root/nrf52840/firmware` | nRF52840 DFU application update packages |
| `/root/nrf9151` | nRF9151 nRF Cloud attestation token exported for MTP |
| `/root/maps` | Optional offline map tiles for Meshtastic map view |
| `/root/picoclaw` | PicoClaw runtime, configuration, and workspace |
| `/tmp/k230_adsb.log`, `/tmp/k230_adsb.log.1` | ADS-B receive debug logs with raw frames, RSSI, CRC/decode results, and errors; rotates at 2 MiB per file |

Use the `MTP` app to expose these folders to a host computer over USB.
See [MAPS.md](MAPS.md) for offline map tile download and install instructions.

## Apps

| App | What it does | Basic use |
| --- | --- | --- |
| `Camera` | Shows a live camera preview, captures photos, opens the photo viewer, and can overlay face-detection boxes when the model files are installed. | Stop `RTSP` first if it is active. Tap the shutter button to save a photo to `/root/photos`. Use the flip buttons to adjust preview orientation. Tap the thumbnail to browse photos. |
| `QR Scan` | Scans normal QR codes with the camera and shows the decoded text. | The scanner starts when the app opens. Tap Save after a successful scan to write `/root/qrcode/last.txt`, then export it through MTP. Stop RTSP first if it is active. |
| `Music` | Plays local audio files from `/root/music` with album art, playlist browsing, seek bar, volume control, repeat, and shuffle modes. | Select a song from the playlist, then use previous, play/pause, next, repeat, and shuffle controls. Playback can continue after leaving the app. |
| `Video` | Browses videos from `/root/videos` as thumbnails and plays them full screen without stretching the picture. H.264 and HEVC are decoded on the K230 hardware video decoder; files it can't play fall back to software decoding. | Tap a video thumbnail to play. Swipe left or right during playback to move to the next or previous video. Audio follows the selected audio output route. Set `video.hw_decode=0` in `/root/.config/k230_phone_ui/settings.conf` to always decode in software. |
| `Radio` | Plays network radio streams and custom stream URLs. | Select a preset or enter a custom URL, then use play/pause and volume controls. Network access must be available. |
| `Record` | Records from the board microphone, lists recording files, plays them back, and deletes recordings. | Tap record to start and stop. Open the list to play or delete files from `/root/recordings`. |
| `Mic FFT` | Displays a live microphone spectrum and basic level information. | Use it to check microphone input and adjust the displayed gain for easier signal inspection. |
| `LoRa` | Controls SX1262 or LR2021 modules with profile-based RF test modes, Listen, Auto TX, and Continuous TX. | Select or edit a profile, then choose the operating mode. Continuous TX is for engineering RF testing only, is not recommended for normal use, and must only be used with a suitable antenna connected. |
| `ADS-B` | Appears when an LR2021 is detected and passively receives 1090 MHz ADS-B Extended Squitter, showing ICAO address, callsign, altitude, speed, track, RSSI, the raw frame, and the last-capture age. With an nRF9151 GNSS fix it also shows a 100 km radar view, relative range/bearing, and a short track history. | The bundled 868/915 MHz antenna can also receive 1090 MHz aircraft broadcasts. A dedicated antenna tuned for 1090 MHz can improve sensitivity and range. Reception starts when the page opens; each aircraft card shows how many seconds ago its last valid frame was captured. With nRF9151 GNSS available, the radar is centered on the device and plots aircraft with decoded CPR positions; without GNSS the list mode remains usable. Use the top-right button to stop/restart and the refresh button to clear the current targets and tracks. Debug records are written to `/tmp/k230_adsb.log` for SSH export. This feature is receive-only and does not transmit ADS-B or any 1090 MHz interference signal. |
| `RF Explorer` | Receive-only RSSI sweeps through the SX1262 or LR2021, with a continuously updating SDR-style waterfall, peak/noise-floor summary, and CSV export. | Choose a 433/868/915 MHz or 2.4 GHz profile; scanning starts when the page opens. Tap `Stop` to pause it, then use `Export CSV` to write `/root/rf_explorer`. Results are limited by the radio RSSI path, bandwidth, sweep speed, and frequency error; this is not a calibrated spectrum analyzer and it never transmits automatically. |
| `Meshtastic` | Beta app that controls the standalone `k230_meshtastic_probe` daemon for Meshtastic-style LoRa mesh text, LR2021-only voice/photo transfer between K230 boards, node cache, maps, channel profiles, and profile settings. SX1262 boards support basic text mesh messages only. | The daemon starts when the app opens. Use the settings icon to set region, preset, channel, PSK, TX power, node/from/to/hop/ACK. Type in the message field to send text, hold the voice button to record on LR2021 boards, and open the node page to inspect the node cache. Use `Channel` to save/load K230 channel profiles, save the official Meshtastic channel URL, or import a URL manually. Camera QR scanning is experimental; URL import is recommended. New received messages play the sound selected in `Settings` > `Notifications`. Offline map tiles are loaded from `/root/maps`; see [MAPS.md](MAPS.md). |
| `LoRaWAN` | Manages LoRaWAN profiles and runs OTAA profile tests through the LoRa module. | Load an existing profile, create or edit a profile, validate key lengths, save it, then run the selected profile. Optional simulated telemetry can be enabled. |
| `NES` | Loads `.nes` ROMs from `/root/nes` and runs them with touch controls or the hardware keyboard. | NES ROMs are not bundled by default. Add your own ROM files to `/root/nes`, then select a ROM from the list. Keyboard controls: arrows or `W/A/S/D` for direction, `Enter` for Start, `Space` or `Shift` for Select, `U/I/O` for A, `H/J/K` for B, and `Esc` to stop or return to the ROM list. |
| `Game Boy` | Loads `.gb` and `.gbc` ROMs from `/root/gameboy` and runs them with the SameBoy core. | ROMs are not bundled by default. Battery RAM and RTC are saved beside each ROM as `<name>.sav`. Keyboard controls: arrows or `W/A/S/D` for direction, `Enter` or `Space` for Start, `U/I/O` for A/B/Select, and `Esc` to stop or return to the ROM list. |
| `Number Gesture` | Runs a live number-gesture camera. Recognition starts automatically, continuously detects hands at about 3 FPS, locates 21 hand keypoints on the KPU, and shows the camera overlay on the right with a large recognized number on the left. | Open `Number Gesture` and place one hand clearly inside the right-hand camera view; no button is required. Supported number poses are fist `0`, one finger `1`, victory `2`, three fingers `3`, four fingers `4`, open palm `5`, and the thumb-and-little-finger pose `6`. Leave the page to stop recognition and release the camera. Close Camera, QR Scan, or RTSP first if it is using the camera. |
| `Rock Paper Scissors` | Continuously recognizes rock, paper, and scissors hand poses. The left panel shows only a large matching icon while the right panel shows the live camera overlay. | Open the app and hold up a fist for rock, an open palm for paper, or a V sign for scissors. Recognition starts automatically; leave the page to stop it and release the camera. |
| `Xiaozhi` | Voice assistant client for a Xiaozhi-compatible WebSocket service. The app supports the official 6-digit device binding flow, wake-word entry, push-to-talk, hardware MIC key input, a chat-style transcript, full-screen robot face mode, and automatic session recovery. | For first use, open the xiaozhi.me console and choose Add device. Then send the first voice turn from the K230 Xiaozhi page; the service will return a 6-digit binding code on the device. Enter that code in the webpage. After binding, the app saves the server URL and token automatically. Say the wake word `xiaozhi`, hold `PTT`, or press the hardware MIC key to talk. Tap `Face` to enter the full-screen robot face view, and tap `New chat` to clear the current conversation. Xiaozhi owns the microphone only while the app is open. |
| `PicoClaw` | Chat-style control page for the lightweight PicoClaw agent. It can use OpenAI-compatible model profiles, save an API key, send text prompts, and link Weixin through QR login. | Connect the board to the network, open PicoClaw settings, choose a model profile, set the API key, or provision the profile quickly over SSH. Then send text from the chat input. To link Weixin, tap `Weixin login` and scan the on-screen QR code with the WeChat mobile app. |
| `RTSP` | Starts or stops camera RTSP streaming and shows the stream address. | Enable streaming, then open the displayed URL from a computer on the same network. Stop RTSP before using the `Camera` app. |
| `Wi-Fi` | Scans Wi-Fi networks, saves passwords, connects, and reconnects saved networks. | Turn Wi-Fi on, tap a network, enter a password of at least 8 characters, and wait for the connection result. |
| `Bluetooth` | Manages BLE behavior. `Meshtastic` mode reserves the nRF52840 BLE link for the Meshtastic phone bridge. `Custom BLE` mode disables Meshtastic BLE ownership and allows normal BLE scanning, connection, and GATT inspection. The two modes are mutually exclusive. | Turn Bluetooth on, choose the required mode, then tap a device in `Custom BLE` mode to connect and inspect its GATT data. Use `Meshtastic` mode when the Meshtastic phone app should connect to the K230 board. |
| `nRF DFU` | Updates the onboard nRF52840 AT firmware over the K230 UART link. | Open `MTP`, copy the K230 nRF52840 AT update package as `/root/nrf52840/firmware/firmware.zip`, return to `nRF DFU`, then tap `Update`. The app checks the current AT version and the package version before writing; non-K230 packages and identical versions are rejected. The UI is locked during the update and shows progress; do not power off the board. On failure, check `/tmp/k230_nrf52840_dfu_ui.log`. |
| `MTP` | Enables USB MTP file access for the SD-card/root filesystem folders. | Tap the MTP control, connect USB to a host computer, and manage files such as photos, screenshots, music, videos, and ROMs. |
| `Gallery` | Shows captured photos as thumbnails and opens them in a full-screen viewer. | Tap a thumbnail to view it. Swipe left or right to browse adjacent photos. |
| `Screenshot` | Saves the current screen as a PNG under `/root/screenshots`. | Tap the app icon, press the default `F7` hotkey, or press `FN + LILYGO` on the hardware keyboard. Export files with `MTP`. |
| `Terminal` | Provides an on-device terminal with special keys and persistent font-size controls. | Type commands with the on-screen keyboard or hardware keyboard. The terminal viewport follows the selected font size. |
| `I2S Test` | Generates audio test output for the internal audio route or the MAX98357A external amplifier. | Select the audio output in `Settings` > `Audio`, then run the tone test. |
| `I2C Scan` | Scans available I2C buses asynchronously and highlights detected device addresses. | Use it to verify AHT20, BQ25896, BQ27220, XL9555, TCA8418, and other board devices. |
| `Battery` | Shows battery gauge, charger, voltage, current, capacity, and related telemetry when supported devices are present. | Open the page to view current battery and charging state. Charger controls are available through Settings when supported. |
| `Keyboard` | Tests the TCA8418 keyboard matrix, keyboard interrupt path, key mapping, and keyboard backlight. | Press hardware keys to light the matching key. Adjust keyboard backlight from the page or Settings. |
| `Hotkeys` | Opens the F1-F11 hardware-key shortcut editor. | Tap a function key, choose its action, and return. Defaults: F1 Home, F2 Settings, F3/F4 keyboard backlight down/up, F5/F6 volume down/up, F7 Screenshot, F8 Terminal, F9 Meshtastic, F10/F11 brightness down/up. Hotkey settings are persisted. |
| `LED Test` | Controls XL9555-driven LEDs. | Toggle LEDs from the page. The board LED logic is active-low where noted by the UI. |
| `Cellular` | Tests the nRF9151 serial modem path, SIM state, LTE status, GNSS, HTTP/HTTPS, MQTT, NMEA output, satellite C/N0 bars, and application XDFU updates. | Open the `nRF Cloud` card directly on the `nRF9151 Cellular` home page for provisioning, or use the `nRF9151 update` card to validate and apply a signed package copied through MTP to `/root/nrf9151/firmware`. The update card shows product, hardware, version, counter, digest and key ID, acquires the existing `ui_nrf9151_manager` UART lock, persists state in `/tmp/k230_nrf9151_xdfu.state`, locks navigation while active, supports cancellation, and reports discovery, verification, transfer, apply, reboot, health confirmation, and MCUboot health/revert results. `DEVELOPMENT_ONLY` packages remain blocked by the device UI. Host/sim fixtures may inspect these packages with the documented dry-run tools. After pairing, GNSS automatically uses nRF Cloud A-GNSS; unpaired devices use ordinary GNSS. HTTPS and MQTT TLS/mTLS require credentials already provisioned in the modem `sec_tag`. |
| `USB Modem` | Debug page for USB modem detection and connection status. | This page is currently for engineering/debug visibility only. It does not provide a complete end-user dialing or data-session workflow yet. |
| `Settings` | Groups network, display, language, time, audio, keyboard, sensor, and system settings. | Open a category, adjust values, and return. Most user settings are persisted. |
| `System` | Shows system information such as memory, CPU, thermal, display, and network state. | Open it for a compact runtime status overview. |
| `Display` | Adjusts brightness, orientation, font size, transition effects, and screen timeout. | Select the desired display behavior. Screen timeout also turns off keyboard backlight when a keyboard is present. |
| `Screen Test` | Shows solid colors and patterns for display color and bad-pixel checks. | Cycle through the test screens and inspect the panel. |
| `HDMI` | Shows HDMI status and controls the optional HDMI boot/test path when the matching hardware is present. | Use it only with an attached HDMI bridge/display path. AMOLED remains the normal launcher display. |
| `Touch` | Visualizes touchscreen contacts and touch trails. | Place one or more fingers on the panel to check touch reporting. |
| `Motion` | Runs a simple animation scene for display refresh and UI smoothness checks. | Open it to visually inspect animation stability and the reported LVGL frame rate. |
| `About` | Shows board, software, and build information. | Open it to identify the installed launcher/BSP image. |
| `Reboot` | Reboots the board after confirmation. | Use it when a clean software reboot is needed. |

> [!IMPORTANT]
> LR2021 LILYGO 2.4 GHz HF profiles are capped at 4 dBm. The 868/915 MHz
> LR2021 hardware uses the DPX205850DT-4055A1 duplexer instead of an MXD8721 RF
> switch; DIO8/DIO10 RF-switch control only applies to the 433 MHz LR2021
> variant.

## LoRaWAN Profile Setup

The `LoRaWAN` app stores profile files under `/root/lorawan`.

1. Open `LoRaWAN`.
2. Tap `New` to create a profile, or `Load` to select an existing `*.json` profile.
3. Choose the `Region` button that matches your LoRaWAN network. Supported region buttons are `EU868`, `US915`, `AU915`, `EU433`, `CN470`, `AS923`, `AS923_2`, `AS923_3`, `AS923_4`, `KR920`, and `IN865`.
4. Fill in `JoinEUI`, `DevEUI`, `AppKey`, and `NwkKey`.
5. `JoinEUI` and `DevEUI` must be 16 hexadecimal digits. `AppKey` and `NwkKey` must be 32 hexadecimal digits.
6. Set `Sub-band` when required by the selected region or network server. Use `0` for the default.
7. Set `Interval` in seconds. The app enforces a minimum interval of 60 seconds.
8. Set `FPort` from `1` to `223`.
9. Enable `Confirmed uplink` only when the network expects confirmed frames. Enable `ADR` when the network should manage data rate.
10. Enable simulated temperature upload if you want the app to send generated temperature payloads for testing.
11. Tap `Save profile`, enter or accept a file name such as `lora_wan_0.json`, then return to the main LoRaWAN page.
12. Tap `Run` to prepare the radio, join through OTAA, and send payloads with the saved profile.

Save the profile before running it. The app refuses to run profiles with unsaved changes or invalid key lengths.

## PicoClaw Profile CLI

You can add or update a profile over SSH:

```sh
/root/app/k230_phone_ui/k230_picoclaw_ctl.sh profile-add \
  deepseek-chat \
  deepseek/deepseek-chat \
  https://api.deepseek.com/v1 \
  'sk-xxxx' \
  'DeepSeek Chat'
```

The arguments are `MODEL_NAME`, `MODEL_ID`, `API_BASE`, `API_KEY`, and an
optional display name. If a matching `MODEL_NAME + MODEL_ID + API_BASE` profile
already exists, it is updated; otherwise a new profile is created. The profile
is made active automatically.

Useful helpers:

```sh
/root/app/k230_phone_ui/k230_picoclaw_ctl.sh profile-list
/root/app/k230_phone_ui/k230_picoclaw_ctl.sh status
/root/app/k230_phone_ui/k230_picoclaw_ctl.sh profile-use 0
```

Expected checks:

- `profile-list` marks the active profile with `*`.
- `model_key=ready` in `status` means the active profile has an API key.

## Settings Pages

Some functions are reached through `Settings` instead of direct home icons:

| Settings page | Purpose |
| --- | --- |
| `Network` | Entry point for Wi-Fi, Ethernet, and Bluetooth settings. |
| `Ethernet` | Shows wired network status when an Ethernet adapter is present. |
| `Language` | Selects the launcher language. |
| `Date & time` | Sets NTP and timezone options. |
| `Audio` | Selects output route and default volume. |
| `Haptics` | Configures optional DRV2605 vibration effects for hardware keyboard presses and useful touch controls. |
| `Keyboard settings` | Controls keyboard detection, keyboard back navigation, keyboard backlight behavior, and F1-F11 hotkey actions. |
| `Expand storage` | Expands the root filesystem to use the available SD-card capacity. |
| `Sensors` | Shows AHT20 temperature/humidity and related sensor status. |
| `Charger` | Shows and configures BQ25896 charger options when present. |
