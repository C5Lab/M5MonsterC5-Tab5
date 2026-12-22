# Defense page on Tab5

The **Defence** tile opens the former Deauth Detector V2 page, which now starts
in **Defense** mode. **All
networks** sends `defense start` without requiring a scan. **Selected
networks** performs a fresh `scan_networks`, then sends `defense start --only
<indices>` for the checked rows. Start is confirmed only by a matching
`[DEFENSE] ARMED TARGETS=... ONLY=... ACTIVE=...` line. The selected indices are
one-based JanOS scan indices, not UI row positions.

The **Active decoy** checkbox is available only after choosing an AP from a
completed scan and confirming the warning. It adds `--active` to the selected
start command. This enables JanOS's gated synthetic PMKID-M1 attempt; it does
not cause a transmission on its own. The UI shows `ACTION OUTCOME=tx_accepted`
as acceptance by the driver API, with RF delivery unverified. An evil twin
alert never triggers an action.

The page parses flat `[DEFENSE] ALERT` and `EVENT` records and `STATUS` values.
It shows recognized alerts as **suspicions**, unknown types as observations,
and each event as an observation. For absence-based events it shows
`LISTEN_MS` and `RX_DROPS` supplied by JanOS. Status also shows the seven
source ALERT/EVENT pairs and TX API counters. `defense status` is queried
while running. The session stops with `defense stop` and waits for
`[DEFENSE] STOPPED OUTCOME=stopped`. Busy, invalid input,
stop timeout and missing support in older firmware are shown as errors; the
client does not retry a removed command.

Unchecking **Defense** selects the separate old `deauth_detector` function.
The old function retains its own output and global stop behavior. Trace,
Defence and Forensics from the removed V2 contract are unavailable in the new
Defense session. The page has not been tested with a physical Tab5 UART in
this migration.

## Browser emulator implementation notes

The visible main-menu tile and page title are **Defence**. Their existing
internal action key remains `Deauth Detector`, so saved tool order and route
identities retain their original meaning. The checkbox says **Defense** to
match the `defense` JanOS command family. The old `deauth_detector` command
remains an explicit separate choice on the same page.

The emulator has its own Tab5 context initializer in
`tools/ui_emulator/runtime/application.c`; it must enable the same default
Defense mode as firmware `main.c`. Its UART adapter routes `defense` commands
to the offline device model. The adapter feeds synthetic `[DEFENSE]` lines
through the retained Tab5 C parser, including `ARMED`, status, alerts, events,
and the selected-only active-decoy API outcome. The example BSSID is a fixed
simulator fixture, not evidence about a nearby AP. The S07 guide advances on
a visible deauth-flood suspicion from the current run.

After changing `main.c`, refresh the emulator source inventory, control
contracts and slice-policy source hash before rebuilding WebAssembly. The
local Playwright test checks both an all-network session and the fresh-scan,
selected-AP active path. Pages deployment still requires the repository's
existing publishing workflow; the local build does not update the live site.

## Stop retry and serial diagnostics (22 December 2026)

The physical Tab5 log showed a FreeRTOS `xTaskPriorityDisinherit` assertion in
`deauth_detector_poll` after a repeated `defense stop` and a newly started
monitor task. In the previous retry path, the UI task claimed the transport
console mutex and the new monitor task later released it. A FreeRTOS mutex
must be released by its owning task. The retry now only prepares a bound Stop
request in the UI task. The monitor task claims the console, sends Stop, waits
for `[DEFENSE] STOPPED`, and releases the mutex itself. A pending Stop also
survives selected-scan generation invalidation. Repeated Stop while a retry
task is active cannot start another worker. This explains the observed assert;
the corrected path still needs a physical repeated-click test.

At INFO level on the Tab5 serial console, Defense now logs non-status JanOS
`[DEFENSE]` responses (ARMED, ALERT, EVENT, ACTION, STOPPED and REJECTED),
phase changes, Stop retry and timeout, worker start/exit and local errors.
Each received STATUS produces a summary of RX, filtered frames, RX drops,
alerts, events, channel count/current channel, channel dwell, tune/output
failures, TX API counts, seven source ALERT/EVENT pairs and SAE rates. The
repetitive `defense status` transmit line moved to DEBUG; polling still occurs
every five seconds. These are UART observations
and driver API counters, not RF delivery or attack attribution.

The host C regression extracts the production retry function and verifies
that the UI task neither claims nor releases the console, including a repeated
click. The browser regression drops the first STOPPED acknowledgement, lets
the timeout expire and checks that a second bound Stop completes. Neither
test can prove that the FreeRTOS assertion is gone on a physical Tab5.

## Tab5 flash follow-up (22 December 2026)

The user's VS Code ESP-IDF Flash task targeted COM18 at the default 460800
baud. The first two attempts lost contact during the application write at
about 5% and 9%; the bootloader had been written and verified. The error was
`StopIteration` in esptool's serial read followed by `The chip stopped
responding`. COM18 was still visible afterward as Espressif USB serial/JTAG
(VID:PID 303A:1001). The locally built `build/M5MonsterC5-Tab5.bin` is
3,681,856 bytes (SHA-256
`2C7AC2A1C8D676EAB5659FD06E0881971188A9FE5FE280057ED144435ED33864`);
esptool reported a valid ESP32-P4 checksum and validation hash. Its bootloader
image and partition table also passed offline inspection. This is a different
local build from the earlier Docker artifact (3,672,992 bytes), so the latter
must not be identified as the image used in the VS Code flash attempts.

The ignored workspace `.vscode/settings.json` was changed to set
`idf.flashBaudRate` to `115200` and to make both saved port settings COM18.
No assistant flash or erase was performed. The user then reported a successful
flash after switching off an active Wi-Fi function. The exact Wi-Fi function
and baud rate of that successful attempt have not yet been confirmed. Since
both the Wi-Fi state and workspace baud setting changed, these observations
do not isolate the cause of the serial drop. A successful flash also does not
yet confirm the Stop retry fix or runtime logs on the physical Tab5.

## Open for discussion

- Confirm the final user-facing spelling across the tile (**Defence**),
  checkbox (**Defense**) and protocol (`defense`). The implementation keeps
  the protocol spelling required by JanOS.
- Check the new page with a physical Tab5 and the matching JanOS firmware;
  the browser and host results establish only the offline contract.
- After flashing a reviewed Tab5 build, repeat Stop/Start/All networks clicks
  while capturing both Tab5 and JanOS serial output. Confirm that each Stop
  retry either receives STOPPED or reports a timeout, without a reboot. The
  supplied panic log alone cannot prove whether any separate race remains.
- Clarify which Wi-Fi function was disabled for the successful flash, the
  actual baud rate shown in that flash log, and the boot log of the flashed
  image before assigning a hardware or firmware cause to the earlier USB drop.

## Live Defense status discrepancy (22 December 2026)

In the user's own-network test, Tab5 received `[DEFENSE] ARMED TARGETS=1
ONLY=1 ACTIVE=1`. Its subsequent five-second summaries from about 45 to 171
seconds showed `remote_run=0`, `RX=0`, `CHANNELS=0`, `CH=0`, and no source
alerts/events. A WiFit3 screenshot showed its own deauth/CSA activity on channel
2, but did not prove that the ESP32-C5 received those frames or that scan index
7 referred to that AP. Tab5 had no raw JanOS status line or C5 boot log in the
supplied capture. The cause of the inactive status remains unconfirmed.

The Tab5 parser previously left the local phase as Running after a STATUS
reporting `RUNNING=0`. It now requires two consecutive valid inactive STATUS
responses before showing a clear JanOS-stopped error and ending local polling.
A single zero response displays a warning; `RUNNING=1` clears it. Serial INFO
marks whether `RUNNING` and `STOPPING` parsed successfully, and a raw STATUS is
logged on an inactive or malformed response. This fixes the misleading UI state;
it does not cause JanOS to capture frames or establish the reason for stopping.

The subsequent direct COM9 check first returned a genuine idle STATUS. Then
`defense start` without `--only` or `--active` returned `ARMED TARGETS=0
ONLY=0 ACTIVE=0` and immediately panicked with `Stack protection fault` in
JanOS task `wifi_security`, followed by a reboot. The local JanOS ELF maps the
panic PC to `defense_core_observe`; its 5,136-byte stack frame exceeds the
5,120-byte worker stack even before caller frames. JanOS source now allocates
16,384 bytes for that task from PSRAM. The exact earlier selected-AP run was
not captured on COM9, so its reboot timeline is inferred from this separate
reproduction. This was the state before the corrected JanOS image was flashed.
No RF transmission was requested by the COM9 test.

## Direct JanOS retest on the owner's AP (22 December 2026)

With the user's approval, the corrected JanOS application was built using
ESP-IDF 6.0.1 and written to ota_0 through COM9 after `download`. Esptool
verified the image hash; after a physical reset JanOS 1.7.7 booted from ota_0.
A fresh `scan_networks` listed `TP-Link_0E90`, BSSID
`B0:BE:76:70:0E:90`, channel 2, at index 6. Index 7 belonged to a different
AP in this scan; the prior Tab5 scan order is unknown. The direct command
`defense start --only 6` was passive (`ACTIVE=0`). JanOS reported a running
session, channel 2 and received frames without rebooting.

During the user's WiFit3 trial on this AP, JanOS emitted repeated
`deauth_flood` alerts for the selected BSSID. Consecutive status samples
reported `RX=11161, DEAUTH=7/0`, then `RX=14168, DEAUTH=10/0`, then
`RX=22971, DEAUTH=18/0`; each had `RUNNING=1`, `RX_DROPS=0` and all TX API
counters at zero. CSA events also appeared, including `csa_unverified` for
channel 1 with `LISTEN_MS=0`. This is evidence that the physical C5 received
and classified traffic on the selected AP, without identifying its sender or
confirming a channel move. It does not yet test the Tab5 GUI through UART.

The current Tab5 source, including the inactive-status UI fix, built with
ESP-IDF 5.4.1 (1951 targets; `build/M5MonsterC5-Tab5.bin`, 3,682,432 bytes,
SHA-256 `6F8BF3F5D2D79DE929B131044361AE0289DFD25F740BA3619D6A35BA986E0358`).
The four pre-existing `binaries-esp32p4` exports were restored byte-for-byte
after the build's automatic export. Host UART contract tests passed 2/2.
This new Tab5 build has not been flashed or tested on the physical Tab5.

## Defence activity panel and USB CLI (22 December 2026)

The Defence page now shows a dedicated activity card immediately below the
mode controls. It displays the current alert, event, RX and RX-drop totals and
the six most recent valid `[DEFENSE] ALERT`/`EVENT` records (type, BSSID and
channel). The old deauth table and Forensics panel are hidden while Defence is
selected; they remain available in the separate legacy deauth mode. A new
session clears the activity history. This makes the running Defence view useful
when JanOS reports alerts but has no legacy deauth rows to populate.

The Tab5 USB Serial/JTAG console now accepts `defense` commands. They are
parsed on the console task and queued for execution on the LVGL thread, so
touch and CLI share the page, scan generation, selected-network state, UART
mutex and start/stop logic. The console does not forward arbitrary JanOS
commands. The general GUI command set is in [tab5-cli.md](tab5-cli.md).
Available Defence commands are:

```text
defense help
defense use mbus|grove|usb
defense open
defense scan
defense networks
defense status
defense start all
defense start --only <current scan index> [--active]
defense stop
```

`defense start all` is passive and does not require a scan. A selected start
requires an index from a completed, current scan. `--active` is explicit and
requires a selected AP under the operator's control. The Tab5 console starts
on the USB Serial/JTAG port at 115200 baud and uses the `tab5>` prompt. Its
`status` is the Tab5's current view of JanOS, not a direct C5 console query.
On the tested COM18 setup, use
`python -m serial.tools.miniterm COM18 115200 --raw --rts 0 --dtr 0` to keep
the monitor's control lines inactive; the default connection cycle rebooted
the Tab5 even with Defence stopped (see the monitor observation below).

Host verification: the new CLI parser test passed; the UART contract tests
passed 2/2; the Defence browser tests passed 4/4; Phase 4 detector browser
tests passed 6/6; Node emulator tests passed 9/9; coverage audit passed. The
ESP-IDF 5.4.1 Tab5 build completed. The app image in
`build/M5MonsterC5-Tab5.bin` is 3,702,944 bytes, SHA-256
`7891E24AB21C52DB73FA2A6C6002D74D74A23E80246500507C6A209E1CFD5F7B`.
The four pre-existing `binaries-esp32p4` exports were restored after CMake's
automatic copy.

The application alone was flashed to the physical Tab5 on COM18 at offset
`0x10000`, 115200 baud. Esptool reported `Hash of data verified`; the
partition table, bootloader and NVS were not rewritten. The first attempt
failed because an ESP-IDF monitor still owned COM18. After closing those four
monitor processes, the retry completed. On the flashed Tab5, `defense help`,
`status`, `open`, `scan` and `networks` worked. A fresh scan listed the owner's
`TP-Link_0E90` as index 11, BSSID `B0:BE:76:70:0E:90`, channel 2. A passive
`defense start --only 11` returned `ARMED TARGETS=1 ONLY=1 ACTIVE=0`, then
reported RX 505, 1070 and 1577, two `deauth_flood` alerts for that BSSID,
zero RX drops and zero TX API calls. `defense stop` returned `STOPPED
OUTCOME=stopped`. This checks the Tab5-to-JanOS command path and Tab5 serial
state on hardware. Browser tests check the activity card's rendered content;
its physical pixels were not independently inspected.

The subsequent passive `defense start all` also armed successfully without a
fresh scan, but the currently flashed JanOS emitted 36 `trust_drift` alerts
while hopping. One alert reported the owner's CH2 AP as seen on CH3. The
session was stopped cleanly. JanOS code used the receiver's channel in the
trust profile; a source fix now uses the AP's advertised DS/HT primary channel
or marks it unknown. The corrected C5 firmware still needs a device retest
after it is built and flashed. These `trust_drift` records are observations,
not confirmation of any attack.

A further physical Tab5 CLI regression check used only passive sessions. A
fresh scan again placed the owner's AP at index 11. One selected run was
stopped with two `defense stop` commands queued closely together; JanOS
returned `STOPPED OUTCOME=stopped` and Tab5 reported phase stopped with known
remote state. A second selected run was immediately followed by Stop, and a
scan-free `start all` was also immediately followed by Stop. Both returned
ARMED and then STOPPED without a panic in the captured serial output. This
exercises the queue and Stop ownership path, but does not replace a prolonged
touchscreen stress test. The COM18 console was closed after the trial.

## JanOS trust-channel retest on the physical C5

The corrected JanOS application was subsequently flashed to the attached
ESP32-C5 through COM9 after `download`. Esptool verified the application hash;
the bootloader, partition table and NVS were not rewritten. An esptool watchdog
reset started JanOS (`BOARD READY`), and its console answered `defense status`.
In a passive, unfiltered `defense start` lasting more than 30 seconds, JanOS
reported 736 received frames, 18 RX drops, 42 hop channels, zero trust alerts
and zero TX API calls. The old image had emitted 36 `trust_drift` alerts in
roughly 10 seconds in the same mode. A fresh scan put the owner's AP at index
12; passive `defense start --only 12` ran on channel 2 and stopped cleanly.
This verifies the C5 fix on hardware for this observation window, with the RX
drops and longer-term behaviour still open. The Tab5 was not reconnected to
USB for a second end-to-end MBus check after this C5 flash.

## End-to-end retest with corrected JanOS and Tab5 CLI

The operator reconnected the flashed Tab5 to COM18 while the corrected JanOS
remained attached over MBus. Tab5 detected JanOS 1.7.7. `defense help` and
`defense status` worked through the new USB CLI. `defense open` displayed the
Defence page. Passive `defense start all` received `ARMED TARGETS=0 ONLY=0
ACTIVE=0`; after more than 30 seconds the Tab5 CLI reported a running remote
session, RX 637, zero RX drops, 42 hop channels, `trust=0/0`, zero alerts and
zero TX API calls. Stop received `STOPPED OUTCOME=stopped`, with the local task
exiting at `remote_unknown=0`. A fresh Tab5 scan listed the owner's
`TP-Link_0E90`, BSSID `B0:BE:76:70:0E:90`, channel 2 at index 6. Passive
`defense start --only 6` received ARMED and reported RX 455, FILTERED 353,
zero drops, one channel and `CH=2` while running. Stop again received STOPPED;
the final CLI status showed phase stopped, RX 672, FILTERED 513, zero drops,
and zero TX API calls. No deauth stimulus was generated in this retest.

This test revealed that `defense status` retained the earlier `Session armed`
message in its `latest` field after a confirmed Stop, although the phase was
correct. `main/main.c` now writes `JanOS confirmed Defense stopped` on a
normal STOPPED response and the actual outcome on an abnormal one. The UART
contract host test asserts the Stop label. The updated Tab5 application was
built with ESP-IDF 5.4.1 and flashed app-only to COM18 at `0x10000`; esptool
verified the hash. The image is 3,703,072 bytes, SHA-256
`96145CE739C194C9600EF8472B9876179A205376321DDDF69A1BDAB441C8D0D0`.
On the physical Tab5, a second passive all-channel Start/Stop then showed
`phase=stopped` and `latest: JanOS confirmed Defense stopped`, with RX 236,
zero drops, 42 channels and zero TX API calls. COM18 was released afterward.

The local Pages emulator was refreshed from the reviewed production source:
541 control templates, 891 retained functions and 205 explicit boundaries.
Its Docker/WASM build passed, followed by 2/2 UART contract tests, 9/9 Node
tests, 4/4 Defence browser tests, 6/6 Phase 4 browser tests and the coverage
audit (492 covered controls, 10/10 Back routes). These are offline checks; the
physical Tab5 screen pixels were not independently captured. The emulator was
not published to Pages in this task.

## Passive own-AP deauth stimulus with WiFit3, 22 December 2026

With the corrected JanOS on the Monster and the updated Tab5 application,
the Tab5 USB CLI scanned the owner's `TP-Link_0E90` (`B0:BE:76:70:0E:90`,
channel 2) at index **10** of that particular scan. The operator started
`defense start --only 10` without `--active`. JanOS returned `ARMED
TARGETS=1 ONLY=1 ACTIVE=0`, and Tab5 entered the running phase with
`remote_unknown=0`. The owner then ran WiFit3 against this own AP and reported
that WiFit3 stopped after capturing a handshake. That is a user-reported
WiFit3 outcome; Defence did not report a handshake capture.

During the stimulus, Tab5 received two `[DEFENSE] ALERT SOURCE=deauth
TYPE=deauth_flood BSSID=B0:BE:76:70:0E:90 CH=2 SEVERITY=alert` records and
played the alarm. The last running CLI status showed RX 4869, FILTERED 2819,
zero RX drops, two alerts, zero events, one monitored channel, `deauth=2/0`,
and `TX API=0/0/0`. The other source counts were zero. These observations
confirm the selected AP's deauth flood detection path in this session; the
serial records alone do not identify the transmitter of every frame or prove
an effect on clients.

`defense stop` received `STOPPED OUTCOME=stopped`; the local phase became
stopped and the session task exited with `remote_unknown=0`. The final CLI
status showed RX 5098, FILTERED 2990, zero drops, two alerts, zero events,
one channel, zero TX API calls, and `latest: JanOS confirmed Defense stopped`.
The COM18 monitor was closed. This was a passive Defence session; WiFit3 was
the separately operated stimulus on the owner's AP. The physical screen
pixels were not independently inspected, and the longer touchscreen
Stop/Start stress test remains open.

## Active decoy trials on the owner's AP, 22 December 2026

The operator ran two more Tab5-to-JanOS trials against `TP-Link_0E90`, BSSID
`B0:BE:76:70:0E:90`, channel 2. A fresh scan put this AP at index 11 in the
first trial and index 6 after a Tab5 reboot; indices must never be reused
across scans. The Tab5 CLI sent `defense start --only <index> --active` each
time, and JanOS confirmed `ARMED TARGETS=1 ONLY=1 ACTIVE=1`. The Defence page
was opened before the second trial. The owner separately ran WiFit3's
AutoDeauth against this own AP.

In the first trial, the owner's WiFit3 log reports AutoDeauth at 19:17:19 and
a complete handshake at 19:17:39 (20 seconds). The last running Tab5 status
showed RX 9371, FILTERED 5665, zero drops, two `deauth_flood` alerts, zero
events and `TX API=0/0/0`. After JanOS confirmed `STOPPED OUTCOME=stopped`,
the final status showed RX 9566, FILTERED 5802, zero drops, two alerts and
zero TX API calls. The user-provided M1 example was marked `PMKID✗` by
WiFit3.

In the second trial, the owner's WiFit3 log reports AutoDeauth at 19:20:48
and a complete handshake at 19:21:09 (21 seconds). JanOS again produced two
`deauth_flood` alerts for the selected AP, with no ACTION record. After the
confirmed Stop, Tab5 showed `phase=stopped`, `remote_unknown=0`, RX 6309,
FILTERED 3170, zero drops, two alerts, zero events, `deauth=2/0`,
`pmkid=0/0`, and `TX API=0/0/0`. The shown WiFit3 M1 records had `PMKID✗`.
`pmkid=0/0` counts JanOS alerts/events, not every observed M1. The displayed
WiFit3 deauth actions were about 6–7 seconds apart, while the D09 decoy gate
requires three observed deauth frames spaced 1–5 seconds apart and a
correlated PMKID/M1 within five seconds. The WiFit3 log does not contain all
frames observed by JanOS, so it cannot identify the precise failed gate.

Both sessions were actively armed, but neither attempted a decoy TX through
the driver API. These data do not show that `--active` made WiFit3 capture a
handshake faster; the previous passive trial lacks comparable timing. The
handshake result belongs to WiFit3, not to the Defence detector. A follow-up
could expose the internal cadence and M1 gate state in bounded status
telemetry before attributing why the decoy stayed idle.

## COM18 monitor reset observation

After the first active trial, `defense stop` was confirmed and the detector
task exited without a panic. Closing and reopening the default
`python -m serial.tools.miniterm COM18 115200 --raw` monitor was followed by
a fresh Tab5 boot. The same default monitor cycle reproduced a full boot
while Defence was stopped: the log was at about 62 seconds before closing
and restarted near 3 seconds after reopening. A cycle using inactive control
lines, `python -m serial.tools.miniterm COM18 115200 --raw --rts 0 --dtr 0`,
kept the log clock increasing from 22 to 32 seconds without a reboot. On
this setup, the default control-line state during the monitor connection
cycle explains the observed restart better than the Defence Stop command.
The test did not isolate whether closing or reopening the default port was
the trigger. The last monitor was closed with RTS/DTR inactive, leaving
COM18 free. No code change, firmware rebuild, or flash was needed for this
monitor test.

## Combined own-AP PMKID and AutoDeauth trial, 22 December 2026

The operator opened the Defence page and made a fresh MBus scan. The owner's
`TP-Link_0E90` (`B0:BE:76:70:0E:90`, channel 2) was index 1 of 49 networks
in this scan. Tab5 sent `defense start --only 1 --active`; JanOS confirmed
`ARMED TARGETS=1 ONLY=1 ACTIVE=1`, and the CLI showed a running selected
session with known remote state. The COM18 monitor used `--rts 0 --dtr 0` and
did not reboot the Tab5 on opening.

The owner first ran a WiFit3 PMKID harvest. Its 19:47:09 log reported an
authentication and association followed by `No PMKID in M1` for that
attempt. The owner then started WiFit3 AutoDeauth at 19:47:29; WiFit3 reported
M1 frames marked `PMKID✗` and a complete four-way handshake at 19:47:46,
17 seconds after AutoDeauth began. These are WiFit3 results, not captures by
Defence.

Across the combined session, Tab5 received three `deauth_flood` alerts for
the selected BSSID and played the alarm. No PMKID ALERT/EVENT or ACTION was
reported. The confirmed Stop left `phase=stopped`, `remote_unknown=0`, RX
6778, FILTERED 5041, zero RX drops, three alerts, zero events,
`deauth=3/0`, `pmkid=0/0`, one channel and `TX API=0/0/0`. The PMKID source
pair counts alerts/events, not every M1 observed. The Tab5 and WiFit3 logs
were not synchronized tightly enough to assign each deauth alert to the
PMKID or AutoDeauth phase, or identify its transmitter. The 17-second
WiFit3 capture does not show acceleration from Defence because the decoy
never attempted driver TX. `STOPPED OUTCOME=stopped` was received, the task
exited without a panic, and COM18 was released with RTS/DTR inactive.

## Defence controls after Stop, 22 December 2026

The operator reported that Start, Stop, Save CSV and Clear appeared gray after
stopping an active selected-AP session. The pre-fix Tab5 CLI confirmed the
inconsistent local state: `phase=stopped defense=1 active=1 selected=0
scan_complete=0 remote_unknown=0`. `detector_watch_stop()` had invalidated the
selected BSSID, while the UI still held Selected networks and Active decoy.
That combination disabled Start; Active decoy also blocked All networks.

On a confirmed `[DEFENSE] STOPPED OUTCOME=stopped`, Tab5 now clears the selected
mode and active choice, including the corresponding session flags. A Stop
before the start command was sent follows the same local reset. This does not
run for an unconfirmed remote Stop: Stop retry and remote-state uncertainty
remain available. The next Start is passive on all channels; selecting an AP
again requires a fresh scan, and active decoy again requires explicit
confirmation. Switching to All networks before a start also clears an active
choice. Alert counters and the bounded recent observations remain visible
after Stop until the next session starts.

Save CSV, Clear and the storage message are legacy grouped-deauth controls.
The Defence view hides them; the legacy mode shows them again. Defence retains
only six recent alert/event summaries, so exporting those as a complete CSV
would misrepresent the session. A complete Defence export needs a separately
specified record store and format. The CLI `defense status` now reports the
actual LVGL control states (`start`, `stop`, `all`, `selected`, `save`, `clear`)
to make this failure diagnosable over USB.

The updated source passed the host UART contract (2/2), watch/transport tests
(2/2), offline Defence model tests (3/3), Chromium Defence tests (5/5), Phase 4
detector browser tests (6/6), and emulator coverage audit (15/15). The local
WASM was rebuilt from the current `main.c`. ESP-IDF 5.4.1 built the final
ESP32-P4 app (`3,703,552` bytes, SHA-256
`CF07085DD77248E4CB2AA9D1C600354113E14FE7599BF27F811BB82B9F5FECD5`);
the merged export is SHA-256
`DF9836FCB6074C42E6DFCED634E5AF18F65C3A04411256EC81A980BFA9628B71`.
The first build attempt failed before compilation because `export.ps1` chose
an absent Python 3.12 environment. Pointing `IDF_PYTHON_ENV_PATH` at the
installed 5.4/Python 3.11 environment resolved it.

The final app, bootloader and partition table were flashed on the confirmed
ESP32-P4 at COM18; esptool verified all three hashes. With RTS/DTR inactive,
the Tab5 opened the MBus Defence page. A passive Start received
`ARMED TARGETS=0 ONLY=0 ACTIVE=0`; Stop received `STOPPED OUTCOME=stopped`,
and the monitor task exited without a panic. During the session the device's
LVGL objects reported `UI start=disabled stop=enabled all=disabled
selected=disabled save=hidden clear=hidden`. After Stop they reported
`UI start=enabled stop=disabled all=enabled selected=enabled save=hidden
clear=hidden`, with `active=0`, `remote_unknown=0`, and `TX_API=0/0/0`.
The previous app was also exercised through two passive Start/Stop cycles
before the final UI-state diagnostic was added. These checks do not replace
visual inspection or repeated physical touchscreen input. An active selected
session was not rerun after this fix; the host and browser regression cover
its transition to the safe passive restart state.
