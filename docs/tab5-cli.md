# Tab5 USB CLI

Status: implemented GUI control interface on branch `defence`, 22 December
2026. This document describes the commands present in the current source and
the limits of their verification. The original, broader semantic CLI contract
and outstanding work are in [tab5-full-cli-plan.md](tab5-full-cli-plan.md).

## Connection and first steps

Connect the Tab5 USB Serial/JTAG port at 115200 baud. The prompt is `tab5>`.
Keep RTS and DTR inactive when using a separate serial monitor. `tab5 help`
prints the firmware command list. `defense help` remains available for the
dedicated Defence session commands.

```text
tab5 tabs
tab5 use internal
tab5 tiles
tab5 open 33
tab5 controls
tab5 click <gen:id>
tab5 controls
tab5 get <gen:id>
tab5 back
```

`tab5 tiles` reports the persisted tile IDs: 1–13 on an external JanOS tab,
and 32–34 on Internal. Use the ID printed by `tiles`; labels may change with
settings. `open` works when the tile grid is visible and the tile is enabled.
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

## Control commands

| Command | Current behavior |
| --- | --- |
| `tab5 describe <gen:id>` | Reports type, enabled state, label, and choices or value. |
| `tab5 get <gen:id>` | Reads the current GUI value. Sensitive text is redacted. |
| `tab5 options <gen:id>` | Lists dropdown or roller choices by numeric index; otherwise reads the value. |
| `tab5 click <gen:id>` or `tab5 run <gen:id>` | Sends the button's `CLICKED` event to its existing GUI callback. |
| `tab5 long <gen:id>` | Sends `LONG_PRESSED`, where the GUI uses it. |
| `tab5 set <gen:id> <value>` | Sets a checkbox/switch (`0` or `1`), dropdown/roller (choice index), slider/arc/spinbox (number), or ordinary text field. |
| `tab5 append <gen:id> <text>` | Adds text to an ordinary text field. |
| `tab5 newline <gen:id>` | Adds a newline to a multiline text field. |
| `tab5 commit <gen:id>` | Sends a text field's `READY` event. |
| `tab5 secret <gen:id>` | Opens a no-device-echo prompt for a sensitive text field. |
| `tab5 back` | Uses the application's Escape/back navigation. |

Quote values that contain spaces, for example `tab5 set 12:4 "Test SSID"`.
The console accepts at most 127 characters per line and at most 95 bytes in
one value. Long ordinary text can be built with `append`; hidden values have
the same 95-byte limit. `secret` requires a live sensitive text control and
does not print its value. It is also redacted by `get`. Use one Enter key for
the hidden prompt; automated serial clients should send CR alone because this
ESP-IDF linenoise configuration treats CR and LF as separate Enters.

`ACTION dispatched` and `SET dispatched` mean a GUI callback/event ran. They
do not establish that JanOS accepted a request, a transfer completed, or RF
activity occurred. Re-run `controls`, inspect `get` and the GUI status, and
use the relevant dedicated status command where available. Confirmation
dialogs and the GUI's existing feature gates still apply.

## Browser emulator

The Pages emulator has a **Tab5 command console** panel with the same parser
and LVGL control operations. It offers a hidden password input for `tab5
secret`. The browser transcript masks `set` and `append` values. Emulator
results are synthetic and do not prove UART, JanOS, RF, SD card, or hardware
behavior.

## Implementation notes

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

## Verification on 22 December 2026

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
- Source inventory currently reports 67 tile definitions and 541 firmware
  event registration sites with no source hash drift. These are structural
  counts, not proof that each nested option works through the CLI.

## Open questions and work for discussion

- Should the next contract expose permanent, feature-specific action IDs,
  asynchronous request IDs and completion events, or keep the generic GUI
  handles as the public interface? The current handles are session snapshots.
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
- The 541 registration sites include navigation, focus, scroll, draw and
  deletion callbacks, and were not individually exercised. Nested flows,
  absent modules, each JanOS version and all actual SD/RF operations need
  their own evidence. Do not equate the current browser and COM18 smoke tests
  with that coverage.
