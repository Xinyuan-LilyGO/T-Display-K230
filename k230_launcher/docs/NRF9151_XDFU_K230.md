# K230 nRF9151 XDFU updater

`k230_nrf9151_xdfu` is the K230 host-side application updater described by
the nRF9151 worker package contract. It accepts a directory manifest and a
signed MCUboot application `.bin`. Modem delta/full packages and bootloader
images are rejected by the application image type gate.

The updater calls `k230_nrf9151_stop_gnss_monitor_wait()` and
`k230_nrf9151_status_monitor_stop()` before acquiring the manager's
`/tmp/k230_nrf9151_uart.lock` lease. It then opens the manager-selected
`/dev/ttyS3` at 115200 8N1 with `CRTSCTS` cleared. The updater never opens the
UART without first acquiring that manager lease. The manager restarts its
status monitor and releases the lease on every success and failure path.

`nrf9151_update_prepare()` performs manifest parsing, product and hardware
matching, monotonic counter gating, allow-listed key ID checking, detached
signature verification, exact image length checking and SHA-256 verification.
The production signature algorithm is Ed25519 with a PEM public key path. The
`sim-hmac-sha256` algorithm is retained only for host fixtures and requires an
explicit test secret.

`nrf9151_update_run()` performs `AT#XDFUINIT`, contiguous
`AT#XDFUWRITE=0,address,length` blocks, raw data mode, `#XDFU` ACK/URC parsing,
bounded block retries, a total deadline, cancellation and `AT#XDFUAPPLY=0`.
After reboot it checks `AT#XSMVER`, `AT#XBOOTINFO` and `AT+CGMR` for package
identity, version counter, bootloader minimum, ABI and health fields. State is
atomically persisted to JSON at `state_path` and mirrored through `ui_prefs`.

Host regression uses the dependency-free worker fixture and the C++ simulation
at `tests/run_nrf9151_xdfu_host_test.sh`. These tests do not open a device,
flash firmware or deploy an image.

The current `serial_modem_k230` nRF9151 image has `CONFIG_SM_XDFU=n`. A real
update requires a separately released signed sysbuild/MCUboot application with
the XDFU commands enabled and a board-approved product/hardware policy.

## MTP application package contract

The K230 nRF9151 MTP page scans `/root/nrf9151/firmware` recursively for JSON
manifest files. The image named by `image.file` must be a sibling regular file
with a basename only. The manifest uses schema `1` and has the following
fields.

```json
{
  "schema": 1,
  "channel": "nrf9151",
  "product_id": "t-display-k230",
  "hardware_id": 91,
  "image_type": "application",
  "version": {"semver": "1.2.3", "counter": 10},
  "image": {"file": "application.bin", "size": 1234,
             "sha256": "<lowercase sha256>"},
  "signature": {"algorithm": "ed25519", "key_id": "production-key",
                "value": "<base64 detached signature>"},
  "bootloader": {"min_version": 1},
  "app_abi": 1,
  "build": {"commit": "<source commit>"},
  "release_class": "PRODUCTION"
}
```

`release_class: DEVELOPMENT_ONLY` or `development_only: true` is accepted for
host package discovery and dry-run inspection. The device UI always keeps the
production update policy active and rejects these packages before UART access.
The host fixtures and dry-run tools are the controlled test entry point. The
nRF9151 policy requires product ID
`t-display-k230`, hardware ID `91`, channel `nrf9151`, a strictly newer counter,
the configured signature key ID, a valid detached signature, exact size and
SHA-256. Nordic modem ZIPs, raw HEX files and nRF52840 packages are not valid
MTP application packages.

The package directory can be copied to the K230 over MTP. A test fixture may
use `sim-hmac-sha256` and the explicit `fixture-signing-key` secret only in
host/demo tests. The secret is passed directly as HMAC material. The
`/etc/k230/nrf9151/test-key.pub` path is an Ed25519 public-key path and must
never be passed to the HMAC verifier. Such fixtures remain `DEVELOPMENT_ONLY`
and remain restricted to the host/sim test entry point described above.
