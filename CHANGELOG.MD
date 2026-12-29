# Changelog

[English](./CHANGELOG.MD) | [中文](./CHANGELOG_CN.MD)

## v0.5.0 - 2026-12-29

- Added configurable Launcher skins with a skin picker, themed status shade and control panels, weather and home summaries, and responsive themed settings. Built-in skins include Christmas, iPhone Glass, Liquid Glass, Mario, EVA, and Minecraft, with custom skin configuration.
- Added Home Assistant integration with background synchronization, themed entity cards, room filtering, and controls for selected services.
- Added a Subsonic-compatible Online Music player with persistent audio sessions, album and artist browsing, queue and repeat controls, direct stream playback, cached cover art, and readable long metadata.
- Added on-device application data backup and restore through MTP for Launcher, Home Assistant, Online Music, Wi-Fi, NES, and Game Boy data.
- Added an nRF9151 signed application XDFU update flow in Cellular with package validation, progress and cancellation controls, and post-update health checks.
- Added Cyber Aquarium, Network Proxy, and File Manager apps. Proxy settings persist, file browsing supports touch gestures, and Aquarium navigation now returns safely to the Launcher.
- Added configurable display timeout presets and large lock-screen clock behavior, with portrait Display layout improvements and charging animation updates.
- Added board pin documentation and schematics for supported T-Display K230 hardware.

## v0.4.0 - 2026-12-02

- Added Game Boy, LR2021 ADS-B radar, RF Explorer waterfall scanning, and
  camera-based number and rock-paper-scissors gesture applications.
- Updated the K230 Linux SDK submodule from the previous `dev` baseline
  `fc6cc2151d54cb307be47f81815023f7ffb0eae6` to upstream `dev`
  commit `330d92a7dce921660308b694efdb7ee1b8d5a1e1`, with T-Display overlay
  adaptations for the merged board device-tree layout.
- Added VFP-timed DRM vblank and computed DSI timing compatibility changes for
  the RM69A10 display, including deferred VO/OSD latching and the board
  address-select compatibility path. The LVGL Buildroot integration now
  handles the SDK's include and preprocessor layout, and the BSP build entry
  supports the `k230-build` wrapper.
- Fixed RF Explorer page cleanup by cancelling and joining its scan worker
  before shared Radio cleanup, preventing a use-after-free crash during rapid
  page transitions.
- The RF Explorer page lifecycle regression completed 10 rounds of 43-app
  entry/exit testing without a new SIGSEGV. The same run still reported three
  DRM `vblank wait timed out` warnings; display stress and independent cellular
  workflows require separate follow-up validation.

## v0.3.2 - 2026-11-25

- Added nRF9151 application firmware version reporting and improved live GNSS
  satellite updates in the cellular information views.
- Restored LTE automatically after foreground GNSS sessions so HTTP and MQTT
  remain usable after switching between positioning and cellular data.
- Changed Meshtastic Map to keep GNSS in priority mode while the map is open,
  pausing LTE until the map closes instead of returning to coexistence after a
  fixed timeout.
- Improved Meshtastic Map cold-start behavior by disabling Debug GPS by default
  and continuing to refresh cached coordinates until a new live GNSS fix arrives.
- Removed the obsolete nRF9151 background-location startup switch; background
  sampling is now managed automatically by the shared modem manager.

## v0.3.1 - 2026-11-21

- Added nRF Cloud setup and A-GNSS provisioning controls to the cellular
  settings flow, with clearer action status and improved LTE, MQTT, and nRF
  Cloud card layouts.
- Fixed microphone capture after selecting external audio output. Mic FFT and
  Xiaozhi recording now stop conflicting playback streams and preserve nested
  input-route ownership.

## v0.3.0 - 2026-11-20

- Fixed audio route handoff so Xiaozhi playback and recording continue to use
  the selected internal or external output after changing the audio setting.
- Serialized LoRa hardware detection with Meshtastic startup and completed
  probe cleanup before publishing hardware availability to the launcher.
- Detects unavailable LoRa hardware before showing the home screen and keeps
  LoRa, Meshtastic, LoRaWAN, and related autostart entries hidden on devices
  without the radio.
- Fixed Wi-Fi toggle crashes caused by overlapping power, scan, and page
  cleanup operations.
- Hardened rapid app entry and exit, including Camera and QR scanner worker
  shutdown, to prevent white screens and stale media resources after quick
  navigation.

## v0.2.9 - 2026-11-02

- Improved nRF9151 LTE/GNSS coexistence by prioritizing LTE registration,
  retrying automatic operator search, and scheduling background GNSS polling
  without holding the GNSS UART continuously.
- Improved modem status reporting with registration reasons, signal validity,
  request throttling, cached background results, and stable complete snapshots
  during LTE refreshes.
- Improved GNSS startup recovery and cold-start handling after modem power
  cycles, including LTE-before-GNSS scheduling.
- Fixed audio output switching while playback is active. The launcher now
  releases the PCM stream, applies the internal or external route immediately,
  and persists the preference only after the route change succeeds.
- Added startup LoRa hardware detection and moved the probe to the background
  so the launcher can reach the home screen without waiting for the radio probe.
- LoRa, FLRC, LoRaWAN, and Meshtastic apps, together with the Meshtastic
  autostart setting, are hidden when no supported LoRa hardware is detected.
- Fixed a stability issue where the background LoRa probe could update LVGL
  objects from its worker thread and crash the UI while opening Settings.

## v0.2.8 - 2026-10-20

- Updated the K230 Linux SDK submodule to upstream `dev` commit
  `fc6cc2151d54cb307be47f81815023f7ffb0eae6` and adapted the BSP image layout
  while preserving the T-Display boot partition offsets.
- Aligned the RM69A10 U-Boot DSI D-PHY timing with the Linux 594 Mbps lane
  configuration so the boot logo and Linux display use consistent timing.
- Added K230 VPU hardware decoding and scaling for H.264 and HEVC video to
  improve playback smoothness and reduce CPU load.
- Added automatic software-decoder fallback for video streams unsupported by
  the hardware decoder. Set `video.hw_decode=0` in `settings.conf` to force
  software decoding.

## v0.2.7 - 2026-10-08

- Fixed the RM69A10 display intermittently shifting the whole image a few
  pixels sideways after a warm boot. The DSI D-PHY frequency range is now
  derived from the 594 Mbps lane rate instead of a fixed value meant for
  about 450 Mbps.

## v0.2.6 - 2026-10-07

- Added NES mapper 163 support and improved unsupported/invalid ROM handling
  before launch.
- Updated LR2021 LILYGO RF switch handling for DIO6/DIO7/DIO8/DIO10 routing.
- Limited LR2021 LILYGO 2.4 GHz HF profile power to 4 dBm and documented
  LR2021 module RF-switch differences.

## v0.2.5 - 2026-09-29

- Added optional DRV2605 haptics support and related settings entries.
- Added camera focus support for DW9714-based modules, including tap focus and
  autofocus stability improvements.
- Added QR code scanning through the camera app flow.
- Improved camera startup reliability and focus settling behavior.
- Improved music and NES list navigation, long-title handling, and portrait
  layout bounds.
- Added invalid NES ROM protection to avoid crashes when a ROM file is empty or
  incomplete.
- Improved MTP storage-space reporting and write-error handling so failed file
  copies are easier to diagnose.

## v0.2.4 - 2026-09-03

- Added PicoClaw chat app with model profiles, API-key storage, SSH profile
  provisioning, and Weixin QR login.
- Added on-device Meshtastic map tile download with built-in tile sources,
  custom source persistence, network checks, and download confirmation.
- Added storage expansion settings for SD cards larger than the flashed image.
- Improved I2C Scan with asynchronous scanning across board and extension buses.
- Improved LoRa tools with radio model persistence and cleaner RF test profile
  controls.
- Updated default hardware F-key actions: F3/F4 keyboard backlight down/up,
  F7 screenshot.
- Refined portrait and landscape layouts for MTP, Motion, LoRa, PicoClaw, and
  related settings pages.

## v0.2.3

- Refined MTP landscape layout bounds.
- Improved Motion app layout in landscape mode.
- Set the default low-battery shutdown threshold.

## v0.2.2

- Added Xiaozhi voice assistant with wake-word entry, push-to-talk, robot face
  mode, and automatic session recovery.
- Improved nRF52840 ownership coordination between Meshtastic BLE and UART DFU.
- Improved first-run charger, battery, and low-voltage shutdown defaults.
- Improved repeatable SD-card image generation.
