# Home Assistant client core

`k230_phone_ui/src/ha_client.h` is the C/C++ public contract (API version 1).
The implementation is independent of LVGL and uses the SDK's existing libcurl,
TLS trust bundle and cJSON. Both launcher build targets link the core. The
Buildroot package selects curl with TLS, cJSON and CA certificates and declares
their build dependencies, so clean builds cannot race the cJSON installation.
The UI must initialize it once, and call `ha_client_shutdown()` when the launcher exits.
No network request runs on the LVGL thread.

## UI integration

- Call `ha_client_init(NULL)` for the default configuration. A `STORAGE` return
  means corrupt/unreadable persisted settings: the client still runs, so the
  configuration page can repair the file with a successful save.
- `get_config()` returns the normalized URL and `token_configured`, never a token.
  `test_connection()` and `save_config()` copy their URL/token inputs immediately.
  Use an empty string to retain the current token at the same URL. A different
  URL requires a new token. Test does not change the current configuration.
- Save validates `/api/config` and `/api/states` before committing. Failed network
  validation or persistence leaves the previous configuration and selection in
  place. A successful save replaces the snapshot and increments its generation.
  Changing the server URL clears the ordered selection. Previously queued
  requests for an older configuration finish with `CONFIG_CHANGED`.
- Poll request results on the LVGL thread. An accepted ID stays valid until the
  request reaches `DONE` and the UI explicitly calls `release_request(id)`.
  Polling does not consume it. There are 64 slots and no automatic expiration;
  `BUSY` at submission means release completed requests or retry later.
- Poll `get_snapshot(&snapshot)` into a fresh or released output. It allocates a
  private entity array; call `release_snapshot(&snapshot)` after reading it.
  Older copies stay valid across background refresh and configuration changes.
  Use `config_generation` to identify the server and `version` to detect updates.
- `stale` is true before the initial snapshot, after failed synchronization, or
  when the last successful read is older than twice the configured interval.
  Failed background requests retain the last known entities with `stale=true`.
  Background synchronization retries every 15 seconds by default.
- `available` distinguishes `unknown`/`unavailable`. Numeric fields have a
  separate `present` flag: missing/null values never become a valid zero.
  `capabilities` describes actions; availability independently gates execution.
- Selection is an ordered, unique list of at most 64 entity IDs, separate from
  UI card styles. Its setter synchronously persists a small local transaction.
  Configuration save/test/refresh and all service actions are asynchronous.

## Service mapping

| Capability | API | HA service and payload |
| --- | --- | --- |
| Power | `set_entity_power` | `light.turn_on/off`, `switch.turn_on/off`; `entity_id` |
| Brightness | `set_light_brightness` | `light.turn_on`; `entity_id`, `brightness` (0–255) |
| Cover position | `set_cover_position` | `cover.set_cover_position`; `entity_id`, `position` (0–100) |
| Target temperature | `set_climate_temperature` | `climate.set_temperature`; `entity_id`, `temperature` |

Light brightness capability follows `supported_color_modes`, with the legacy
brightness feature as fallback when that attribute is absent. Cover position
requires feature bit 4; a single climate target temperature requires bit 1.
Climate temperature uses HA's configured temperature unit, with an entity unit
override if present. Target, minimum, maximum and step are separately optional;
range validation uses the reported limits. The core supports light/switch power,
not generic power operations on other entity types.

After an accepted control service, the core fetches a new snapshot. `DONE/OK`
means readback succeeded, although hardware may still be transitioning. A service
can take effect and its readback fail: the result reports the readback error,
the prior snapshot becomes stale, and background synchronization recovers.

## Storage and transport

The default secret file is
`/root/.config/k230_phone_ui/home_assistant.json`. It follows the existing
`ui_prefs` directory and temporary-file/rename convention, but is separate from
shared `settings.conf` and written with mode 0600. Data is serialized, checked
for write/close/fsync errors, then atomically renamed in the same directory.
There is no rollback file containing an extra token copy. This is local plaintext
storage protected by filesystem permissions; it is not a hardware secret store.

Bearer credentials are only sent in the Authorization header. The core does
not log them, return them to the UI, include server response text in errors, or
follow any redirect. HTTPS always verifies the peer chain and hostname using the
system trust bundle. It has no insecure certificate fallback. The URL must be
HTTP(S) without userinfo/query/fragment; reverse proxy subpaths are supported.
Timeout defaults to 10 seconds per HTTP operation (config, states or service).
Shutdown interrupts transfers and joins the worker; DNS/transport waits remain
bounded by the configured timeout. The launcher process owns libcurl's global
lifetime, so shutdown does not call `curl_global_cleanup()`.

Limits: 1024 entities, 16 MiB per HTTP response, 64 selected entities and 64
outstanding/unreleased request results. Over-limit responses return `LIMIT`
instead of publishing an incomplete snapshot. Options may override the storage
path, refresh interval (1–3600 seconds) and timeout (1–120 seconds).

## Validation

Native systems with libcurl and cJSON development packages can run:

```sh
cc -std=c99 -Wall -Wextra -Werror -shared -fPIC \
  k230_launcher/k230_phone_ui/src/ha_client.c \
  -lcurl -lcjson -pthread -lm -o /tmp/libha_client_test.so
python3 k230_launcher/k230_phone_ui/tests/ha_client_integration.py /tmp/libha_client_test.so
```

The suite creates local HTTP and untrusted HTTPS servers; no real HA token is
needed. It covers authentication failure, missing attributes versus zero,
availability and capabilities, all supported controls and readback failure,
ordered selection, empty-token retention, server switching and queued request
generation, restart loading, atomic-save failure, corrupt-file recovery, bounded
request lifecycle, timeout, disconnect/recovery, malformed responses, redirect
refusal, and rejection of an untrusted certificate.

The K230 build uses the existing SDK toolchain:

```sh
cmake -G Ninja -S k230_launcher/k230_phone_ui/src -B build \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$SDK_HOST/share/buildroot/toolchainfile.cmake"
cmake --build build --target k230_phone_ui k230_phone_ui_fullswitch_test -j6
```

On 2026-12-12 both targets compiled and linked with the existing SDK's curl and
cJSON. The isolated build is at
`/mnt/code-server/external/work/ha-core-validation-20261212/build`.
The test board `192.168.100.137` has libcurl, cJSON and the system CA bundle;
its unauthenticated `GET http://192.168.50.211:8123/api/` returned HTTP 401.
No launcher deployment or real entity write was performed by this core worker.
UI integration, real-token read-only queries, actual entity capability behavior,
and authorized test-entity control require the integrated UI on the board.
