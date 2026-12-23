# Tab5 CLI: complete tile and option coverage

Status: in progress on local `defence`, 23 December 2026. This is the
construction blueprint; [the existing CLI manual](../docs/tab5-cli.md) records
commands that already work. No commit, push, or PR is part of this request.

## Objective and current baseline

Give every functional choice reachable from Tab5's 16 persistent top-level
tiles a stable, discoverable USB CLI command with the same guard, input
validation, state change, confirmation, and outcome as touch. Include nested
tiles, dialogs, dynamic rows, Settings and conditional hardware. Keep `defense`
as an alias, the old deauth detector, BLE tools and router/isolation audits.
CLI discovery and automated tests must be passive; an active radio command is
only run after the operator explicitly names a target and action.

The current `tab5` console in `main/main.c` queues value-only requests for the
LVGL timer and exposes all top-level IDs 1–13 and 32–34. It discovers visible
widgets and uses temporary `<generation>:<id>` handles. Those handles are
useful for inspection but are not stable action IDs or evidence that JanOS
accepted an operation. The dedicated `defense` parser remains separate.
`docs/ui-emulator/ui-scope-inventory.json` currently lists 67 tile definitions,
552 firmware event registration sites (the 11 added registrations are in
`main/app_keyboard*.c`)
and 110 reviewed navigation edges. These are source inventory numbers, not
semantic coverage or hardware evidence. Re-run the inventory whenever source
changes. `origin/main` is the remote default; edit the local `defence` branch
and leave work uncommitted unless the user asks for a commit.

## Contract and safety rules

- Stable IDs use lower-case paths, such as `wifi-scan.scan`,
  `settings.brightness`, `defence.start`, and `bluetooth.scan`. Once published,
  an ID is not silently reused. Display labels and tile order are never IDs.
- `tab5 catalog [tile-id]`, `tab5 describe <path>`, `tab5 get <path>`,
  `tab5 set <path> <typed-value>`, `tab5 run <path> [args]`,
  `tab5 list <path>`, `tab5 status [path]`, `tab5 jobs [id]`, and
  `tab5 stop <job-id>` (or `<path> --port <port>`) are the intended semantic surface. Preserve existing
  `tabs/use/tiles/open/controls/<gen:id>/back` commands and `defense` syntax.
- Every command states availability, required tab/page/hardware, value type
  and range, and whether it is read-only, local mutation, JanOS request, or
  active RF. Do not equate GUI callback dispatch, JanOS API acceptance and
  observed RF transmission.
- Capture tab/port and dynamic list generation when accepting a request.
  Reject stale selections or changed tabs before dispatch. Include BSSID or
  another stable identity in dynamic-row selection. Bound arguments, queue
  entries and serial output. Never retain LVGL pointers across threads.
- A versioned `[TAB5/CLI/1]` line carries request ID, bound tab, action,
  immediate `rejected|queued|completed` outcome and reason. A later line
  carries the terminal outcome of any queued operation. Keep ESP-IDF logs
  human-readable. A request being queued does not mean JanOS started.
- Keep LVGL mutations on its thread and existing worker ownership for UART,
  SD, networking and radio work. A Stop is bound to the operation owner even
  after navigation; preserve remote-unknown and retry behavior.
- `tab5 stop <job-id>` resolves the captured owner port. Alternatively,
  `tab5 stop <path> --port <grove|usb|mbus>` names it explicitly. A bare
  `stop <path>` is rejected when more than one owner could match. `defense
  stop` remains the compatibility alias for the currently selected port.
- The old `tab5 click/run/long/set/... <gen:id>` raw widget mutations are
  disabled until each action is reviewed and replaced by a named semantic
  command. A raw handle is never sufficient authorization for active RF or a
  destructive GUI action. Raw inspection (`controls/get/describe/options`)
  stays available. Test that `Start Spam` cannot be launched through a raw
  handle while `tab5 open`/`back` still navigate.
- Secret values use the existing no-echo path, never appear in status, logs,
  history, browser transcript or readback. Destructive actions use the same
  explicit target and confirmation as the GUI. No automatic RF or requests
  to third-party APs.

## Tile ledger

The order below is the implementation order. A checked route alone does not
close a tile: all functional controls, dialogs and dynamic rows in its source
inventory must have an action ID and a passing test or an explicit,
source-backed exclusion. The top-level persisted numeric IDs remain intact.

| Step | Tile ID and scope | Known nested groups from current source | State |
| --- | --- | --- | --- |
| M02 | 33 Settings | Tool Order, Scan Setup, Wi-Fi MAC, Red Team, Screen Timeout, Brightness, Rotation, Theme, Time, Lock, Monster OTA, SD Admin, Transfer Speed | partial: 13 routes, 9 values |
| M03 | 1 WiFi Scan & Attack/Test | scan list, network action bar: Deauth, Evil Twin, SAE Overflow, Handshake, ARP, RogueAP, MITM, Nmap, Karma, Radar, GITM, Rogue GITM | open |
| M04 | 2 Global WiFi Attacks/Tests | Blackout, Handshaker, Portal, SnifferDog, Beacon Spam (List SSIDs, Start Spam), GITM | partial: routes only; Start Spam blocked |
| M05 | 3 Compromised Data | Evil Twin Passwords, Portal Data, Handshakes, ESPShark, Wardrive Files | partial: routes only |
| M06 | 4 Defence | existing `defense` alias, scan/selection/start/stop/status/export/clear/Forensics | partial: dedicated alias retained |
| M07 | 5 Bluetooth | AirTag Scan, BT Scan & Locate, Jammer | open: three auto-start routes blocked |
| M08 | 6 Network Observer | capture, filters, details, export, exit | open |
| M09 | 7 Karma | start/stop, target and portal options | open |
| M10 | 8 Wardrive | GPS, capture, files and export | open |
| M11 | 9 Anti-Surv | scan, results, configuration | open |
| M12 | 10 Mesh Recon | IoT discovery and results | open |
| M13 | 11 Sub-GHz | Quick Scan, Hunter, Listen, SD Signals, Weather, Jammer, Tesla, Settings | open |
| M14 | 12 NFC | scan/read/list/detail/emulate | open |
| M15 | 13 WiFi Analyzer | scan, target, trace, detail, guide | open |
| M16 | 32 WPA PSK Auditor | job, target, result and evidence | open |
| M17 | 34 Ad Hoc Portal & Karma | portal and Karma options | open |

## Implementation checkpoint: 23 December 2026

M00 is implemented as a reproducible source inventory and a separate CLI
decision ledger. `inventory_inputs.py` now includes the `app_keyboard*.c`
event sources. `inventory.py`, `control_contracts.py --enroll`, the emulator
build, and `inventory_scope.py` regenerated the source hashes and identities.
`cli_coverage.py --sync` preserved decisions and added the new source rows.
The audit reports 552 registrations and 67 tile definitions without drift.
Only 11 registrations are mapped to tested semantic Settings actions. 541
registrations and 22 tile definitions remain pending; four nested tiles have
source-backed blockers. A route-only tile is not complete.

M01 has a partial semantic contract. `tab5 catalog`, stable top-level paths,
`describe/get/set/run <path>` and 25 named nested `.open` routes were added.
`describe` now covers advertised top-level and nested routes without
dispatching them.
Firmware adds a bounded request ID and a queued and local terminal line for
semantic commands; the existing value-copy queue and tab binding remain.
Temporary widget handles can inspect visible controls, but all raw mutations
are rejected because an arbitrary callback can start active RF, delete data
or change credentials. A named route resolves the exact existing callback and
user data, checks visibility and reachability, scrolls the parent page, and
dispatches on the LVGL thread. The first scroll helper failed for offscreen
Transfer Speed; recursive scrolling passed the browser regression.

M02 Settings is partial. Thirteen nested tile openings are available. Nine
typed values now use the original slider, switch or dropdown callbacks:
brightness, screen timeout, lock button, auto lock, rotation, dark mode,
dashboard, boot sound and alert sound. The screen rotation choice explicitly
requires a later restart. The callback result is reported as local GUI state;
NVS persistence is not verified. Tool Order, Scan Setup, Wi-Fi MAC, Red Team,
Time, OTA, SD Admin, Transfer Speed and the rest of the Settings controls
still need per-action IDs, readback and tests. The original password path
remains read-only and redacted via the CLI.

M04 and M05 are route-only: six Global WiFi tiles, five Compromised Data tiles,
and the Beacon Spam SSID list tile can be opened through their existing
callbacks. The emulator test checks that these openings do not create an
active synthetic job. Beacon Spam Start is blocked from generic dispatch:
its callback immediately calls the active start function. M07's AirTag and
BT Scan openings immediately send scan commands, and its Jammer opening
starts the nRF24 probe worker. They remain blocked until explicit operation,
owner, Stop and completion contracts exist. No RF operation was exercised
in this checkpoint.

Verification: strict host parser test passed; Docker/Emscripten emulator
built; 10 headless browser tests passed; ESP-IDF 5.4.1 firmware built and
app-flashed on COM18 with esptool hash verification; read-only/unchanged-value
physical smoke and password-redaction smoke passed. Settings (5), Settings
parity (3), Global WiFi (4), Defence UART contract (2) and the dedicated
Defence C parser test also passed. Binary SHA-256:
`E5D9FEEAAA1DDF676BE1D87DD2CA1DAFE0EC319944E500CC49A484FC8ADA5158`.
The physical tests did not validate changed Settings values, NVS durability,
GUI appearance, JanOS acceptance or RF behavior. `git diff --check` passed.
The `--complete` audit fails with 541 pending events, 22 pending tiles and
four blocked tiles, which correctly prevents claiming a complete CLI.

Discussion points for the next slice: the firmware queues a command before
printing its queued line, so a fast local completion can theoretically print
first; consumers should correlate by ID, and the ordering contract should be
made explicit. Stop after navigation needs an owner-bound job registry; a
global Stop would repeat the ambiguity seen in Defence. Dynamic network and
file rows need a backend generation plus stable identity, not only a visible
label. Resolve these from source and tests before enabling active paths.

Test harness notes: the physical password smoke initially assumed the home
grid after a prior smoke left Settings open; it now walks back to the home
tile grid before opening OTA. The browser terminal truncates old transcript
lines after a long all-tile run. The all-tile test now reloads its isolated
emulator page for each tile; 10/10 tests passed on the final run. Neither
change weakens an application guard or claims new device behavior.

## Dependencies, verification and execution

M00 inventory precedes M01 shared contract. Each tile step depends on M01;
perform them in ledger order as requested. Separate host tests and emulator
scenarios can be developed in parallel with a tile only when they do not edit
the same source files. M18 integration depends on every tile disposition.
`main/main.c` is a shared hotspot, so do not edit different tile slices there
in parallel. Use the strongest reviewer for the blueprint and the shared
contract; regular implementation and tests can use the default model.

For **every** tile step: read its `ui-scope-inventory.json` registrations and
the live callback/worker paths; record an action matrix with source location,
ID, guard, input, side effect, readback, test and disposition; implement via
the same operation used by touch; run a host parser/action test and an offline
emulator route/state test; run the applicable existing feature tests; review
`git diff --check` and the full relevant diff; update `docs/tab5-cli.md` and
this ledger. A missing module, absent JanOS, or missing SD gives a tested
`unavailable` reason. Such a test is not device or RF proof. Do not run
active-attack test cases in the emulator or on hardware unless explicitly
requested for an owned target; synthetic scenarios may check guards without
transmission.

Common commands (adapt the Python path if the local environment changes):

```powershell
tools\ui_emulator\.venv\Scripts\python.exe tools\ui_emulator\inventory.py
tools\ui_emulator\.venv\Scripts\python.exe tools\ui_emulator\control_contracts.py
# Review new control identities; only if changed, run control_contracts.py --enroll.
# Review and refresh slice-policy.json source_sha256 if main/main.c changed.
powershell -ExecutionPolicy Bypass -File tools\ui_emulator\build.ps1 -Jobs 8
tools\ui_emulator\.venv\Scripts\python.exe tools\ui_emulator\inventory_scope.py
tools\ui_emulator\.venv\Scripts\python.exe tools\ui_emulator\cli_coverage.py
tools\ui_emulator\.venv\Scripts\python.exe -m pytest tests\test_tab5_ui_cli_browser.py -q
git diff --check
git status --short
```

If `main/main.c` changes, update the reviewed emulator policy source hash only
after inspecting source drift. Firmware build uses the available ESP-IDF 5.4.1
configuration: export `C:\Users\mati\esp\v5.4.1\esp-idf\export.ps1`, then
`idf.py -B build build`. Device smoke and optional flash are separate gates;
check port ownership before touching the board. Record binary hash, port,
command transcript, GUI observation and JanOS response independently.

### M00 — Fresh action inventory

Context: the 552 registrations mix actions, input handlers and UI mechanics.
Task: regenerate the source inventory; create a source-keyed CLI decision
ledger with a `pending` entry for every registration. For each tile step,
replace `pending` with a stable action ID, test and guard, or an explicit
source-backed nonfunctional/blocked reason. Verification: run the inventory
and coverage scripts above; the audit fails when the source changes without
an explicit resync. Exit: 16 top-level routes and all 552 source events have
an entry; no source-hash drift. Compare `inventory_inputs.py` with GUI sources
in `main/CMakeLists.txt` and `tools/ui_emulator/CMakeLists.txt`. `pending` is not a coverage claim and M18
cannot pass with pending entries. Rollback: remove only the newly added
ledger/audit files.

### M01 — Shared semantic dispatcher and outcome protocol

Context: the current queue has 8 slots and temporary GUI handles. Task: add
bounded parse/dispatch for stable paths, captured tab/port/list generation,
request IDs, `rejected|queued|completed` lines, terminal job outcomes and
feature Stop; keep legacy commands. Route touch and CLI to the same action
function where practical, never to an invented RF path. Verification: host
tests for grammar, queue full, stale binding, duplicate/timeout, no-echo and
Stop after navigation; emulator parity; firmware build. Exit: one passive
read-only and one local mutation can be driven by stable ID with truthful
outcomes; legacy CLI tests pass. Rollback: retain legacy parser and disable
semantic dispatch without changing persisted IDs or GUI behavior.

### M02–M17 — One tile at a time

Each step's context is its ledger row and the current source inventory for
that tile. Task: cover the named nested groups and **all** functional controls
in their callbacks, including modal choices, dynamic rows and Stop paths.
Verification is the per-tile gate above plus feature-specific existing tests.
Exit: the tile action matrix has zero unmapped functional controls, all stable
IDs are discoverable, touch/CLI parity tests pass, unavailable conditions and
terminal outcomes are represented, and docs/diff review are complete. No
later tile is declared complete because a generic `<gen:id>` click worked.
Rollback: revert only the tile adapter and its IDs/tests, retaining the shared
contract and previous tiles. Specific risks to review at each step:

- M02 Settings: ranges, persistence, no-echo fields, OTA/SD destructive
  confirmation and Tool Order IDs. Test readback and reboot persistence where
  hardware is available; host persistence models alone are insufficient.
- M03 WiFi Scan: scan generation, BSSID identity, row reuse, disabled action
  bar, active/Red Team guards and in-flight Stop.
- M04 Global WiFi: every subtool and Beacon Spam nested page, job ownership,
  channel/target checks and truthful remote acceptance.
- M05 Compromised Data: file/SD absence, export/delete confirmation, bounded
  rows and redaction of captured credentials.
- M06 Defence: preserve `defense` syntax and remote-unknown retry; expose the
  producer-confirmed campaign state, alerts, events and Forensics without
  claiming an attacker identity or RF effect from TX API counts.
- M07 Bluetooth: keep BLE scan and other Bluetooth modes distinct; test
  module/port availability and exclusive worker ownership.
- M08 Observer: capture/filter/detail/export/exit with current capture
  generation and SD errors.
- M09 Karma: explicit target and Red Team gates, portal ownership, Stop from
  another page; no automatic discovery-to-transmission chain.
- M10 Wardrive: GPS availability, capture/file state and safe Stop.
- M11 Anti-Surv: scan/results/configuration and truthful unavailable state.
- M12 Mesh Recon: discovery generations and result identity.
- M13 Sub-GHz: module presence, RF mode exclusivity, all eight nested pages,
  SD signal identity and explicit TX guard.
- M14 NFC: module presence, tag generation, read/list/detail/emulate and
  explicit emulate action.
- M15 Analyzer: chart gestures need a semantic target alternative; test row
  selection, traces and guide without relying on pointer coordinates.
- M16 Auditor: job start/cancel/progress, target binding, result evidence and
  secret redaction.
- M17 Ad Hoc Portal: portal config, lifecycle, Karma integration and Stop.

Each card below is an independent reviewable implementation unit after M01.
Run the common inventory, CLI audit and diff commands above for **each** card.
The named feature tests are existing tests unless a new test is explicitly
requested. A card exits only when its ledger entries are `mapped` or have a
reviewed `nonfunctional` reason; `blocked` and `pending` remain open.

#### M02 — Settings (tile 33)

Context: `main/main.c::show_settings_page` owns 13 nested tiles; brightness
uses `show_screen_brightness_popup`, while OTA and SD Admin have external
effects. Task: map every nested value/action, including persistence, secret
input, Tool Order and confirmation dialogs. Verify:
`tools/ui_emulator/.venv/Scripts/python.exe -u tests/test_emulator_settings_parity.py -v`
and `tests/test_tab5_ui_cli_browser.py`, plus source audit/build. Exit: 13
subtiles and their functional dialogs have named IDs and tests; no raw widget
mutation is needed. Rollback: remove only Settings adapters/IDs/tests.

#### M03 — WiFi Scan & Attack/Test (tile 1)

Context: `main/main.c::show_scan_page` renders changing network rows and a
12-action network bar. Task: bind scan generation, BSSID, selection and every
bar action; preserve Red Team and Stop guards. Verify:
`tools/ui_emulator/.venv/Scripts/python.exe -u tests/test_emulator_attacks_deauth_arp.py -v`
and new `tests/test_tab5_cli_wifi_scan.py`. Exit: stale rows cannot retarget
and each action reports local/JanOS outcome correctly. Rollback: tile-1
adapter and tests only.

#### M04 — Global WiFi Attacks/Tests (tile 2)

Context: `main/main.c::show_global_attacks_page` contains six nested tools,
including two Beacon Spam subtiles. Task: map all nested options, lifecycle,
target/channel guards and Stop by captured job owner. Verify:
`tools/ui_emulator/.venv/Scripts/python.exe -u tests/test_emulator_global_attacks.py -v`
and new `tests/test_tab5_cli_global_wifi.py`. Exit: every subtool and modal
choice has a reviewed ID/test without implicit RF. Rollback: tile-2 adapter.

#### M05 — Compromised Data (tile 3)

Context: `main/main.c::show_compromised_data_page` opens five file/data
groups. Task: map list/detail/export/delete, SD absence, redaction and
confirmation. Verify:
`tools/ui_emulator/.venv/Scripts/python.exe -u tests/test_emulator_compromised_passwords.py -v`
and new `tests/test_tab5_cli_compromised.py`. Exit: all file rows use stable
identity/generation and destructive actions name their target. Rollback:
tile-3 adapter.

#### M06 — Defence (tile 4)

Context: `main/main.c::show_deauth_detector_page` and `defense_cli_execute`
already expose a compatibility CLI; it must retain producer-confirmed state.
Task: map its remaining buttons/Forensics/export, bind Stop to port/job and
keep the old deauth detector separate. Verify:
`tools/ui_emulator/.venv/Scripts/python.exe -u tests/test_deauth_detector_v2_browser.py -v`
and `tests/test_defense_uart_contract.py`. Exit: semantic and legacy syntax
agree on state/owner, including remote-unknown retry. Rollback: semantic
adapter only; never remove the legacy alias.

#### M07 — Bluetooth (tile 5)

Context: `main/main.c::show_bluetooth_menu_page` opens AirTag, BT Scan &
Locate and Jammer. Task: map each mode and worker independently, with port,
module and target guards. Verify:
`tools/ui_emulator/.venv/Scripts/python.exe -u tests/test_emulator_bluetooth_parity.py -v`
and new `tests/test_tab5_cli_bluetooth.py`. Exit: no BLE mode is conflated
with another or with router audits. Rollback: tile-5 adapter.

#### M08 — Network Observer (tile 6)

Context: `main/main.c::show_observer_page`, `observer_view.inc` and
`observer_details.inc` own capture, filters, details, export and exit. Task:
map these actions with capture generation and SD errors. Verify:
`tools/ui_emulator/.venv/Scripts/python.exe -u tests/test_emulator_observer_exit.py -v`
and new `tests/test_tab5_cli_observer.py`. Exit: Stop/exit and selections
match touch across navigation. Rollback: tile-6 adapter.

#### M09 — Karma (tile 7)

Context: `main/main.c::show_karma_page` owns a potentially active campaign.
Task: map configuration and explicit target-bound lifecycle/Stop. Verify:
`tools/ui_emulator/.venv/Scripts/python.exe -u tests/test_emulator_attacks_karma_beacon.py -v`
and new `tests/test_tab5_cli_karma.py` using synthetic guards only. Exit:
discovery never starts TX and owner-bound Stop works. Rollback: tile-7 adapter.

#### M10 — Wardrive (tile 8)

Context: `main/main.c::show_wardrive_page` relies on GPS, files and upload
workers. Task: map setup/capture/results/upload/Stop and media failures.
Verify: `tools/ui_emulator/.venv/Scripts/python.exe -u tests/test_emulator_phase4_wardrive.py -v`
and new `tests/test_tab5_cli_wardrive.py`. Exit: file/GPS identity and
worker outcome are observable without claiming an upload from a GUI click.
Rollback: tile-8 adapter.

#### M11 — Anti-Surv (tile 9)

Context: `main/main.c::show_antisurv_page` owns scan/config/results.
Task: map each functional control and its availability guard. Verify: add and
run `tests/test_tab5_cli_antisurv.py` and the common emulator/build gate.
Exit: all controls in this page have ID, test and honest unavailable state.
Rollback: tile-9 adapter.

#### M12 — Mesh Recon (tile 10)

Context: the IoT/Mesh tile is routed from `main/main.c::main_tile_event_cb`.
Task: map discovery generation, selection and result actions. Verify:
`tools/ui_emulator/.venv/Scripts/python.exe -u tests/test_emulator_mesh_monitor.py -v`
and new `tests/test_tab5_cli_mesh.py`. Exit: stale results cannot select a
different entity and all actions have evidence. Rollback: tile-10 adapter.

#### M13a/M13b — Sub-GHz (tile 11)

Context: `main/screens/subghz_*_screen.c` has eight nested pages and a
conditional module. M13a maps Quick Scan, Hunter, Listen, SD Signals,
Weather and Settings; M13b maps Jammer and Tesla with explicit TX guard and
Stop. Verify each with
`tools/ui_emulator/.venv/Scripts/python.exe -u tests/test_emulator_subghz.py -v`
plus new `tests/test_tab5_cli_subghz.py` cases. Exit: every page's callbacks
are mapped, module absence is reported, and no passive command triggers TX.
Rollback: each substep's adapter independently; M13b depends on M13a.

#### M14 — NFC (tile 12)

Context: `main/screens/nfc_*_screen.c` owns read/list/detail/emulate and a
conditional module. Task: map tag generation, storage and explicit emulation
with consent. Verify:
`tools/ui_emulator/.venv/Scripts/python.exe -u tests/test_emulator_nfc.py -v`
and new `tests/test_tab5_cli_nfc.py`. Exit: no stale tag or automatic
emulation; all actions give an unavailable reason without module. Rollback:
tile-12 adapter.

#### M15 — WiFi Analyzer (tile 13)

Context: `main/main.c::show_wifi_analyzer_page` has a chart gesture that a
coordinate-free CLI cannot replay. Task: map row-based target selection,
trace/detail/guide. Verify:
`tools/ui_emulator/.venv/Scripts/python.exe -u tests/test_emulator_analyzer.py -v`
and new `tests/test_tab5_cli_analyzer.py`. Exit: the row action has equivalent
state to the chart choice and gesture-only controls are documented. Rollback:
tile-13 adapter.

#### M16 — WPA PSK Auditor (tile 32)

Context: `main/main.c::show_wpa_psk_auditor_page` runs local jobs against
selected evidence. Task: map targets, jobs, cancel/progress/result and
credential redaction. Verify:
`tools/ui_emulator/.venv/Scripts/python.exe -u tests/test_emulator_wpa_auditor.py -v`
and new `tests/test_tab5_cli_auditor.py`. Exit: job ID/status and result
source are stable and no password is logged. Rollback: tile-32 adapter.

#### M17 — Ad Hoc Portal & Karma (tile 34)

Context: `main/main.c::show_adhoc_portal_page` owns portal configuration,
Karma integration and network lifecycle. Task: map setup, Start/Stop, status,
reconnect and target/port ownership. Verify:
`tools/ui_emulator/.venv/Scripts/python.exe -u tests/test_emulator_portal_flows.py -v`
and new `tests/test_tab5_cli_adhoc.py`. Exit: no implicit active request, and
Stop after navigation addresses the original owner. Rollback: tile-34 adapter.

### M18 — Cross-tile integration and release evidence

Context: individual tile tests cannot prove queue ownership during rapid
navigation. Task: run cross-tab Start/Stop, stale rows, dialog, missing media,
reconnect and serial-log interleaving scenarios; audit all registrations;
build firmware; optionally smoke test the attached Tab5 on the current port.
Verification: all common commands, feature tests, firmware build, `git diff
--check`, reviewed diff and a USB transcript with no active RF. Exit: every
ledger row has a verified result or a specific blocker, docs state host vs
emulator vs build vs device evidence, and no secret leaks or unexplained CLI
success lines remain. Rollback: revert the integration-only changes while
keeping proven tile adapters.

## Plan mutation and discussion log

If a tile has more actions than fit a reviewable slice, split its step into
`Mxx.a/b` and record dependencies and coverage in the ledger. If a hardware
or JanOS prerequisite cannot be confirmed, mark only the affected action
blocked with the exact missing evidence and continue other actions/tiles.
Reorder only after documenting the reason and any changed dependencies. Do
not silently mark a tile complete or change an ID to fit an emulator test.

Open questions to resolve from source and tests, not by guessing: the exact
functional/decorative disposition of every registration, whether every
operation has a remote completion signal, and how to represent an outcome
when JanOS exposes only an attempted command. Record these here as each tile
is audited.
