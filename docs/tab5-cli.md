# Tab5 USB CLI

Status: semantic CLI expansion in progress on branch `defence`, 23 December
2026. Temporary widget handles remain available for inspection; raw widget
mutations have been disabled pending per-action review. The previous
implementation and its historical device evidence are described below.
See [the construction blueprint](../plans/tab5-cli-tile-coverage.md) for the
remaining tile-by-tile scope.

## Connection and first steps

Connect the Tab5 USB Serial/JTAG port at 115200 baud. The prompt is `tab5>`.
Keep RTS and DTR inactive when using a separate serial monitor. `tab5 help`
prints the firmware command list. `defense help` remains available for the
dedicated Defence session commands.

```text
tab5 tabs
tab5 use internal
tab5 tiles
tab5 open settings
tab5 controls
tab5 run settings.brightness.open
tab5 get settings.brightness
tab5 set settings.brightness 80
tab5 back
```

`tab5 tiles` reports the persisted tile IDs: 1–13 on an external JanOS tab,
and 32–34 on Internal. Use the ID printed by `tiles`; labels may change with
settings. `open` accepts that number or a stable path from `tab5 catalog` and
works when the tile grid is visible and the tile is enabled.
`use` selects `internal`, `grove`, `usb`, or `mbus`, subject to the same module
availability as the GUI. `status` reports the selected port and basic local
Defence counters. `defense status` reports more Defence state.

`tab5 controls [offset]` lists the controls on the current screen and active
overlays, including nested pages and dynamic rows. Each line contains a
`<generation>:<id>` handle, type, enabled state, and visible label. Listings
show 30 entries per page and print `MORE tab5 controls <offset>` when needed.
Running `controls` again creates a new generation and invalidates earlier
handles. Every successful UI mutation also invalidates them. A removed,
changed, hidden, disabled, or covered control is rejected. If `TRUNCATED=1`,
the 512-entry snapshot limit was reached and later entries are unavailable.

## Stable semantic commands

`tab5 catalog` lists the 16 top-level routes, 25 nested routes and nine
reviewed Settings values. Route-only means
the tile can be opened; its functional choices still need individual CLI IDs
and tests. The named Settings routes include `settings.tool-order.open`,
`settings.scan-setup.open`, `settings.wifi-mac.open`,
`settings.red-team.open`, `settings.screen-timeout.open`,
`settings.brightness.open`, `settings.rotation.open`,
`settings.theme.open`, `settings.time.open`,
`settings.screen-lock.open`, `settings.ota.open`,
`settings.sd-admin.open`, and `settings.transfer-speed.open`.
`tab5 describe <tile-path|nested-route>` reports its kind, guard and scope;
it does not open the page.

Named routes also cover the six Global WiFi tiles
(`global-wifi.{blackout,handshaker,portal,snifferdog,beacon-spam,gitm}.open`),
the five Compromised Data tiles (`compromised-data.*.open`), and
`global-wifi.beacon-spam.ssids.open`. These run the existing GUI tile
callback, which may display a confirmation, page or SD warning. The command
reports only `local-gui-dispatched`; it does not report JanOS acceptance.
`global-wifi.beacon-spam.start` is unavailable because its tile callback
immediately calls the active start function. The three Bluetooth subtiles are
also unavailable by semantic path for now: opening AirTag or BT Scan sends a
scan command, and opening Jammer starts a module probe worker. Their command
contracts need an explicit owner, Stop path and result before enabling them.

| Command | Current behavior |
| --- | --- |
| `tab5 describe settings.brightness` | Integer range 1–100 and required page. |
| `tab5 get settings.brightness` | Reads the current local GUI setting. |
| `tab5 run settings.brightness.open` | Opens the popup only from the visible Internal Settings page. |
| `tab5 set settings.brightness <1..100>` | Updates the visible slider through its GUI callbacks. |
| `tab5 set settings.screen-timeout <0..4>` | 10 s, 30 s, 1 min, 5 min, or stays on; requires its popup. |
| `tab5 set settings.screen-lock <0|1>` | Shows or hides the lock button; requires the lock popup. |
| `tab5 set settings.screen-lock.auto <0|1>` | Enables or disables auto lock; requires the lock popup. |
| `tab5 set settings.rotation <0..3>` | Saves a rotation choice; the new orientation takes effect on a later restart, which this command does not initiate. |
| `tab5 set settings.theme.{dark,dashboard,alert-sound} <0|1>` | Uses the Theme popup switch callbacks. Dark mode rebuilds the local GUI. |
| `tab5 set settings.theme.boot-sound <0..3>` | OFF, Nokia, Intel, or Star Wars; requires the Theme popup. |

Each value above supports `get` and `describe`. A `set` reports
`PERSISTENCE=not-verified`: the existing GUI callback may call NVS, but the
CLI does not read NVS back. Firmware reports the local callback result, not a
remote or physical effect. The browser test changed and restored each value;
the physical test on COM18 set only the current value for four options.

Firmware emits `[TAB5/CLI/1]` request IDs for these semantic commands, with a
queued line and a local completion/rejection line. These lines report the
Tab5 GUI action only. They are not JanOS acknowledgement or RF evidence.
The browser emulator reports the same action content without a firmware queue.
The route helper invokes the existing tile callback after checking that the
Settings page and tile are visible, enabled and reachable. It scrolls the
page ancestor for the last tile, Transfer Speed. The first implementation
used a non-recursive scroll call and the last tile failed in the headless
browser; the recursive call fixed that regression.

## Temporary widget handles

| Command | Current behavior |
| --- | --- |
| `tab5 describe <gen:id>` | Reports type, enabled state, label, and choices or value. |
| `tab5 get <gen:id>` | Reads the current GUI value. Sensitive text is redacted. |
| `tab5 options <gen:id>` | Lists dropdown or roller choices by numeric index; otherwise reads the value. |
| `tab5 click/run/long/set/append/newline/commit/secret <gen:id> ...` | Rejected as a raw mutation. Use a reviewed, named semantic action. |
| `tab5 back` | Uses the application's Escape/back navigation. |

The console accepts at most 127 characters per line and at most 95 bytes in
one value. Sensitive text is redacted by `get`. Named secret-setting actions
need a new no-echo path before they are enabled. Older `ACTION dispatched`
and `SET dispatched` transcripts are historical: they never established JanOS
acceptance, transfer completion or RF activity.

## Browser emulator

The Pages emulator has a **Tab5 command console** panel with the same parser
and named Settings GUI actions. Raw secret entry is disabled in this build;
the browser transcript still masks entered values. Emulator
results are synthetic and do not prove UART, JanOS, RF, SD card, or hardware
behavior.

## Historical implementation notes (before raw mutation block)

- The `defense` and `tab5` parsers feed one eight-entry FreeRTOS queue. The
  console task captures the selected tab under the display lock; the 30 ms
  LVGL timer rejects a queued action if touch changed tabs before dispatch.
  The queue contains value copies, never LVGL object pointers.
- The LVGL thread discovers live controls and invokes the same registered
  callbacks used by touch. It checks active screen/overlay, parent, child
  index, type, and displayed-label fingerprint before acting on a snapshot
  handle. This prevents common stale-row mistakes after a screen update.
- The 512-entry control table is allocated on demand in PSRAM. An initial
  version kept it in static internal RAM and caused an early Tab5 boot abort:
  `Could not reserve internal/DMA pool (error 0x101)`. After moving the table
  to PSRAM, the firmware built, flashed and booted on COM18. Ten consecutive
  physical `tab5 controls` snapshots completed without a panic.
- Spinbox ranges are read from the pinned LVGL widget structure because this
  LVGL version exposes a range setter but no public range getter. The CLI
  rejects an out-of-range value before calling the setter; otherwise LVGL
  could emit a transient value-change event while clamping it.
- The browser terminal compiles the same parser and view code. A separate
  adapter invokes the retained emulator tile/tab callbacks. Source inventory
  was regenerated after editing `main/main.c`.
- Dedicated `defense` syntax and the existing old deauth detector remain
  separate. The new generic CLI did not add JanOS commands or RF automation.

## Historical verification on 22 December 2026

- ESP-IDF 5.4.1 firmware build and COM18 app flash succeeded; esptool verified
  the written image hash. Final binary: `build/M5MonsterC5-Tab5.bin`, SHA-256
  `108f97716360d32293a1c31bfc6cee8f66a44d465a7eb64d4a43911b71d8d3dd`.
- The attached Tab5 passed a local, non-RF navigation/value smoke test: help,
  port selection, Settings, brightness readback, setting the same brightness
  value, stale-handle rejection, back navigation, and `defense help`.
- The attached Tab5 passed a no-device-echo test on the Monster OTA password
  field with a disposable value. The value was cleared afterward. No OTA
  Download or Flash button was pressed.
- The attached Tab5 rejected an out-of-range Scan Setup spinbox value and
  returned the unchanged value `100 RANGE=100..1500` afterward.
- Host parser tests and five browser tests passed. Browser tests opened all
  16 top-level tile IDs in offline simulation, checked Settings navigation,
  slider/spinbox access, invalid spinbox input, unavailable USB handling,
  stale handles and secret redaction.
  The Defence emulator regression tests also passed.
- At that time, the source inventory reported 541 firmware event registration
  sites. The refreshed inventory below includes the keyboard sources.

## Current verification on 23 December 2026

- Host C parser compiled with `-std=c11 -Wall -Wextra -Werror` and passed.
- Docker/Emscripten emulator built. Ten headless browser tests passed,
  including all top-level routes, 25 nested routes, the nine Settings values,
  rejected raw widget mutation, and secret readback redaction.
  Existing emulator suites also passed: Settings 5, Settings parity 3, Global
  WiFi 4. The Defence UART contract passed 2 Python tests and its strict C
  host test.
- Fresh inventory: 552 firmware event registrations, 67 tile definitions, 110
  navigation edges, zero source drift. The CLI ledger has 11 mapped event
  registrations, 541 pending, 41 tile routes, 22 pending tiles and four
  blocked nested tiles. `cli_coverage.py --complete` fails as expected.
- ESP-IDF 5.4.1 firmware build passed. `build/M5MonsterC5-Tab5.bin` SHA-256:
  `E5D9FEEAAA1DDF676BE1D87DD2CA1DAFE0EC319944E500CC49A484FC8ADA5158`.
  `idf.py -B build -p COM18 -b 115200 app-flash` verified the written image
  hash and reset the ESP32-P4. COM18 was USB VID 303A, PID 1001.
- Physical USB smoke passed for navigation, brightness and unchanged values
  of screen timeout, auto lock, rotation and boot sound. A separate smoke
  confirmed password readback redaction and raw secret mutation rejection.
  These tests did not verify NVS persistence, the display appearance, JanOS
  results, RF or every functional control.

## Open questions and work for discussion

- Implement stable action IDs and completion signals for the remaining
  controls. The current handles are session snapshots used for inspection.
- Which features need independent `jobs`, `stop <feature>` and remote
  accepted/completed status? Today they are reached through visible GUI
  controls or the dedicated `defense` commands. `tab5 status` is not a full
  feature-status registry.
- Some dynamic rows could be rebuilt with the same visible label and object
  slot. The fingerprint guard handles common changes, but a per-list backend
  generation is needed to prove identity in every case.
- The Wi-Fi Analyzer chart's tap handler requires a physical pointer position.
  The CLI can click its corresponding network rows after a scan; it cannot
  select a trace by coordinates. A direct `SHORT_CLICKED` without a pointer
  would be a no-op, so it is deliberately not exposed.
- The 552 registration sites include navigation, focus, scroll, draw and
  deletion callbacks. Of those, 541 remain pending a semantic decision;
  several are UI mechanics rather than user actions. Nested flows,
  absent modules, each JanOS version and all actual SD/RF operations need
  their own evidence. Do not equate the current browser and COM18 smoke tests
  with that coverage.
