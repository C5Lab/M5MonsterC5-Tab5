# Full Tab5 CLI coverage plan

Status: historical draft from 22 December 2026. The source-backed ECC
Blueprint and live coverage ledger are now in
[plans/tab5-cli-tile-coverage.md](../plans/tab5-cli-tile-coverage.md) and
[cli-coverage.json](ui-emulator/cli-coverage.json). See
[tab5-cli.md](tab5-cli.md) for implemented syntax and 23 December build,
device and emulator results. The older counts and single-command description
below describe the baseline only.

## Goal and scope

Make every user-facing Tab5 tile, nested page action, and configurable option
available through the USB Serial/JTAG console. The CLI must report the same
availability, validation, state transition, and result that the touchscreen
uses. This includes external JanOS tabs (Grove, USB, MBus), the Internal tab,
dynamic network/file/device rows, optional hardware modules, Settings, and
the existing `defense` command. Focus, scrolling, animation, and decorative
events are UI mechanics; every functional choice behind them is in scope.

The existing `defense` syntax stays supported. A new `tab5` command family
provides navigation and typed access to the rest of the application. This is
Tab5 control, not a raw passthrough to the JanOS console.

## Current evidence and constraints

- `main/tile_order.h` defines 13 persistent external tile IDs and three
  Internal IDs. Their numeric values must remain stable. The Sub-GHz and NFC
  tiles are conditional on detected modules. Display labels can change with
  Red Team settings; commands must use stable IDs, not label strings.
- The external grid contains WiFi Scan & Attack/Test, Global WiFi
  Attacks/Tests, Compromised Data, Defence, Bluetooth, Network Observer,
  Karma, Wardrive, Anti-Surv, Mesh Recon, Sub-GHz, NFC, and WiFi Analyzer.
  Internal contains WPA PSK Auditor, Settings, and Ad Hoc Portal & Karma.
- Nested tile groups currently include Global WiFi, Compromised Data,
  Bluetooth, Settings, Sub-GHz, and the per-network action bar. Pages also
  contain buttons, checkboxes, sliders, text inputs, lists, and dialogs.
- `main/main.c` has a single `esp_console` command, `defense`. Its parser
  enqueues an eight-slot request to a 30 ms LVGL timer. The console line
  limit is 128 characters. The GUI thread currently executes each request
  using the same page and detector state as touch. It uses `current_tab` at
  execution time, so a general CLI needs an explicit tab binding per request.
- `docs/ui-emulator/inventory-summary.json` reports 541 event registration
  sites. `docs/ui-emulator/ui-scope-inventory.json` reports 67 tile definitions
  and 518 firmware control registrations, but its recorded `main/main.c`
  SHA-256 differs from the current file. These counts are planning context,
  not a current coverage claim. Regenerate and review the source inventory
  before assigning final control IDs.
- The Stop retry regression showed why UART mutex ownership matters: the
  task that takes the mutex must release it. New CLI actions must use the
  established operation/task path, including uncertain remote Stop states.

## Proposed command contract

Use stable, documented IDs with typed arguments. The grammar below is a
proposal for implementation, not a command set present in current firmware.

```text
tab5 help [path]
tab5 tabs
tab5 use <internal|grove|usb|mbus>
tab5 tiles [path]
tab5 open <tile-id>
tab5 page
tab5 controls [path]
tab5 describe <control-id>
tab5 get <control-id>
tab5 set <control-id> <typed-value>
tab5 list <collection-id>
tab5 run <action-id> [typed-arguments]
tab5 back
tab5 status [feature-id]
tab5 jobs [id]
tab5 stop [feature-id]
```

`tiles`, `controls`, and `describe` expose available IDs, accepted values,
required state, and reason when unavailable. `get` reads values without
changing them. `set` applies one validated option and returns the readback.
`run` invokes a named action. Dynamic entries use an ID plus the scan/list
generation; a stale index must fail instead of selecting a different target.
`back` follows the page's actual navigation behavior. `status` distinguishes
local Tab5 state from the last confirmed JanOS state and includes its age.

Every command gets one bounded immediate response (`rejected`, `queued`, or
`completed`) with a request ID. Asynchronous operations emit a later,
versioned completion/event line with that ID, owner tab, final outcome, and
reason. `queued` never means JanOS accepted the operation. Status fields
continue to distinguish `remote_unknown`, missing hardware, unsupported
firmware, timeout, and user cancellation. Responses must be parseable amid
normal ESP-IDF logs and remain useful to a human at the `tab5>` prompt.

Keep `defense help/use/open/scan/networks/status/start/stop` as a compatibility
alias. Both spellings dispatch through the same shared actions. In particular,
`defense status` remains the Tab5 view of JanOS, not a direct C5 query.

## Implementation sequence

### 1. Refresh the complete action inventory

Regenerate the source and emulator inventories against the current tree.
For every firmware tile and functional control, record: stable CLI ID,
owning tab/page, UI callback, underlying operation, input type/range,
visibility/enable guards, asynchronous owner, backend effect, status/readback,
test case, and emulator mapping. Include all dynamic rows and modal choices.
Track UI-only focus/scroll handlers explicitly as non-actions. Diff the
inventory in CI so a new GUI action cannot be added without a CLI decision.
Review source hash freshness before trusting any coverage percentage.

### 2. Add a shared typed action layer

Move each user operation behind a small action function called by both its
touch handler and the CLI dispatcher. Keep LVGL creation and mutation on the
LVGL thread; run long scans, transfers, network work, and radio operations in
their existing worker/task path. The console task parses bounded input and
enqueues a value-only request; it never stores an LVGL pointer. Capture the
selected transport and relevant page/list generation when accepting a
request, then reject it if they have changed before execution. Preserve UART
mutex ownership and existing busy/cancel/Stop cleanup rules. Keep the
persisted tile-order IDs intact.

### 3. Cover navigation and read-only state first

Implement tab selection, tile tree, open/back, current page, control
discovery, current values, visible lists, and feature status. Cover all 13
external tile IDs and the three Internal tile IDs; optional modules return
`unavailable` with the detected reason. Add read-only views for nested groups:
Global WiFi, Compromised Data, Bluetooth, Settings, Sub-GHz, and the
per-network action bar. A route is complete only when CLI and touch reach the
same page and enabled-control set.

### 4. Cover passive and data operations

Map scan, filter, selection, observation, capture/list/export, and ordinary
start/stop flows in WiFi Scan, Defence, Network Observer, WiFi Analyzer,
Bluetooth, Wardrive, Anti-Surv, Mesh Recon, Sub-GHz, NFC, Compromised Data,
WPA PSK Auditor, and their nested pages. Review each option in the refreshed
inventory; do not infer an operation from its label. Verify stale selections,
missing SD/media/module, absent JanOS, old JanOS command support, and a
second conflicting operation. Preserve each screen's distinction between
requested, confirmed running, stopping, and confirmed stopped.

### 5. Cover settings and state-changing operations

Expose every Settings value (including the current 13 Settings tiles) with
typed `get/set`, range checks, persistence readback, and a reset or restore
path where the GUI has one. Map file deletion, SD administration, OTA,
portal settings, device management, and other mutations to their existing
GUI checks. Match the GUI's confirmation for irreversible operations; return
the exact target and outcome. Sensitive values are accepted through a
verified no-echo input path, redacted in logs/status/history, and never
returned by `get`.

### 6. Cover active and Red Team operations

Map active operations exposed by Global WiFi, the network action bar,
Karma, portal tools, Sub-GHz, Bluetooth, and other conditional screens.
Retain the GUI's Red Team setting, target selection, ownership, module,
channel, and confirmation gates. Never treat a successful CLI parse as proof
of a started JanOS session or RF action. `stop` must work from the same
bound owner even if the UI page changes. Add no automatic RF transmission or
requests as part of CLI discovery or tests.

### 7. Emulator, device verification, and documentation

Expose the same IDs and action results in the Pages emulator through a small
terminal panel. Drive GUI and CLI paths against the same synthetic scenario
and compare resulting state, including disabled controls, errors, dialogs,
Stop retries, and asynchronous completion. Emulator results are simulation
evidence only. Build Tab5 with the available ESP-IDF configuration; then test
USB CLI, MBus/Grove/USB binding, reconnects, and repeated Start/Stop on a
physical Tab5. On the tested COM18 setup, keep monitor RTS/DTR inactive while
observing the CLI. Use owned hardware and an explicitly chosen target for
any active-device test. Record firmware hash, JanOS version, port, input
sequence, and serial result.

## Verification gates for every slice

1. Parser host tests cover valid grammar, invalid values, quoting, line
   limits, queue saturation, stale generation, and duplicate requests.
2. Action tests compare CLI and GUI state transitions and ensure a disabled
   GUI action is also unavailable through CLI. They exercise tab switching
   between enqueue and dispatch, cancellation, timeout, and remote uncertainty.
3. Inventory audit reports every current user-facing action and setting as
   covered by a stable CLI ID and a test. Any focus/scroll/decorative
   exemption is listed with its source location. No functional action is
   silently marked complete.
4. Browser emulator tests verify route and option parity for each functional
   family; firmware build verifies integration. Device/UART evidence is
   reported separately from host/browser/build evidence.
5. Review the diff and update the CLI manual, command help, emulator guide,
   and per-slice implementation notes before moving to the next family.

## Implementation result (22 December 2026)

The first implementation exposes all 16 persistent top-level tile IDs and
discovers live controls on the active GUI screen, including nested pages and
dynamic rows. It reuses existing LVGL callbacks, validates generation-bound
handles, provides type-aware get/set, protects sensitive text with a no-echo
prompt, preserves the dedicated `defense` CLI and has a browser emulator
terminal. See [tab5-cli.md](tab5-cli.md) for the actual command contract and
implementation notes.

ESP-IDF 5.4.1 built `build/M5MonsterC5-Tab5.bin` (SHA-256
`108f97716360d32293a1c31bfc6cee8f66a44d465a7eb64d4a43911b71d8d3dd`),
and the app was flashed and hash-verified on COM18. Device smoke checks passed
for navigation, brightness readback, stale handles, hidden secret input and
invalid spinbox input. Host parser, five offline browser CLI tests and three
Defence emulator tests passed. The refreshed structural inventory reports 67
tile definitions, 541 firmware event registrations, 110 reviewed navigation
edges and zero source hash drift. None of those counts proves end-to-end
operation of every nested action or a JanOS/RF effect.

The proposed semantic contract above is **not complete**: permanent nested
action IDs, per-feature job/stop/status queries, request IDs, asynchronous
completion events and a reviewed test case for every registration site are
still missing. The current CLI dispatches a visible GUI event and reports that
dispatch; it does not claim that a remote operation succeeded. Pointer-only
gestures such as tapping a Wi-Fi Analyzer trace cannot be reproduced by a
coordinate-free command; the same network can be selected from a row.

## Decisions and questions for later discussion

- Scope assumption: "every tile and option" means all user-facing firmware
  functionality, including nested dialogs and optional modules when present.
  Developer-only diagnostics and GUI mechanics are outside that phrase.
- Decide the public machine-readable line format after checking serial log
  interleaving and memory cost. The plan requires versioning and request IDs;
  it does not prescribe JSON versus key/value lines yet.
- The no-echo prompt was verified on the attached Tab5's OTA password field.
  Other sensitive input callbacks and their logging paths still need
  per-feature review before claiming whole-app secret handling.
- Recheck the regenerated inventory for controls whose GUI result depends on
  an external service or hardware module. Record the exact unavailable
  outcome; do not invent a CLI success path for them.
