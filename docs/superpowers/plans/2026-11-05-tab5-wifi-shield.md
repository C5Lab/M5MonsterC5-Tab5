# Tab5 JanOS Wi-Fi Shield V2 Implementation Plan

> **For agentic workers:** Execute inline in the current checkout on `development`. Track each checkbox, use strict red-green TDD, and do not commit, push, build firmware, or flash.

**Goal:** Add a dedicated Tab5 "Wi-Fi Shield" screen for JanOS Wi-Fi Shield V1/V2 with a strict bounded parser, a per-tab owned session model, LVGL UI driven only from the UI task, PSRAM-backed bounded stores, and full browser-emulator parity.

**Architecture:** A pure C11 parser (`wifi_shield_parser.c`) turns complete lines into typed records. A pure C11 session model (`wifi_shield_session.c`) owns the captured transport context, lifecycle state machine, outgoing command queue, and fixed-capacity stores, following the `pixie_dust_session` API shape (`init / feed / tick / take_command / write_result / snapshot`). A thin `main.c` worker task owns one tab's console, feeds bytes, and writes commands only through `transport_write_bytes_tab(owner.tab, owner.port, ...)`. An LVGL screen (`main/screens/wifi_shield_screen.c`) polls a sequence-numbered snapshot from an `lv_timer`; the worker never calls LVGL or `bsp_display_lock`. Shield state is independent of Deauth Detector V2, Trace, Defence, and Forensics; only the strict `[DETECTOR_DEFENCE]` grammar is reused for a separate response-telemetry detail.

**Tech Stack:** C11, ESP-IDF/FreeRTOS, LVGL, Node.js ESM, Python unittest, Playwright browser emulator (Wasm via Docker build).

**Contract sources (read-only, JanOS repo `projectZero/ESP32C5`):**
`docs/command-manual.md` (§`wifi_shield`), `docs/wifi-security-runtime.md`, `docs/janos-radio-lease.md`, `docs/superpowers/specs/2026-11-03-janos-wifi-shield-design.md`, producer encoder `main/wifi_shield_wire.c`, `main/wifi_shield_cli.c`, `main/wifi_shield.c` (`wifi_shield_command`, `publish_v2_report`, `publish_terminal`), `main/wifi_shield_journal_platform.c` (`00-LATEST.txt`), tests `tests/wifi_shield_wire_test.c`.

## Global Constraints

- Do not modify JanOS, Cardputer ADV, or generated emulator artifacts by hand.
- Do not reset, stash, commit, push, build firmware, or flash. Emulator Wasm build via Docker (`build.ps1`) is allowed.
- Never use `uart_send_command_for_tab()` for Shield: despite its name it writes to `current_tab` (`main/main.c:11056`).
- No automatic Shield start at boot or on AP selection; no persisted armed targets.
- Shield EVENT/ALERT never reaches Deauth V2/CSA history, Forensics, sounds, alarms, or CSV.
- Large stores live in PSRAM (`MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT`) with no internal-SRAM fallback (internal RAM budget is ~129 KiB).
- All code, tests, comments, and docs in English.
- Host/emulator/browser evidence is never described as firmware, UART, RF, SD, or active-protection proof.

---

## Phase 0 — Audit results and contract report (gate before editing)

### 0.1 Tab5 audit findings

| Area | Finding |
|---|---|
| Agent docs | No `AGENTS.md`/`CLAUDE.md` in Tab5; repo memory rules apply (no commit, no firmware build, verify with `compile_commands` flags, host C tests via `wsl.exe`). |
| Worktree | Branch `development`, clean at audit time. Re-check `git status` before Task 1 and preserve anything new. |
| Tabs | `tab_id_t { TAB_GROVE=0, TAB_USB=1, TAB_MBUS=2, TAB_INTERNAL=3 }` (`main.c:3627`). Shield is valid only on Grove/USB/MBus. |
| Ports | Grove and USB both map to `UART_NUM`; the tab disambiguates (USB goes to `usb_transport_write/read`). MBus uses `UART2_NUM`. Owner key must therefore be `(tab, port, link_generation)`, never port alone. |
| Send/read | `transport_write_bytes_tab(tab, port, ...)` / `transport_read_bytes_tab(...)` (`main.c:7973`). Writes of `scan_networks` bump `detector_scan_epoch[tab]` — reusable as a scan-freshness token. |
| Console ownership | Two mechanisms: `transport_console_mutex[tab]` + `usb_rx_exclusive` (Deauth Detector) and `wa_host_claim/release` (Pixie). `janos_console_occupied(tab)` reports either. |
| Link identity | USB: `sta_mac_usb_generation`. Grove/MBus: only `grove_detected` / `mbus_detected && uart2_initialized` booleans — **no reconnect generation**. Monster identity available: tab, transport name, port, `ctx->janos_version`. No hardware identity record exists. |
| Prior art | Deauth Detector binding (`deauth_detector_bound_*`, `main.c:51822`), `tests/detector_transport_binding_test.c`; Pixie session module (`main/pixie_dust_session.{c,h}`) is the cleanest pure-model template. |
| LVGL | Detector task calls `bsp_display_lock` from the UART task (pattern **not** to copy). Pixie uses mutex-protected model + `lv_timer` UI tick (pattern to copy). |
| Scan picker | Deauth Detector runs its own `scan_networks` on the bound tab and accepts indices only after `Scan results printed.` (`detector_watch_ack_scan/finish_scan`). |
| JanOS SD files | No generic remote file manager. Remote files are browsed through Compromised Data pages (`compromised_file_kind_t`, `list_dir` over UART + transfer). |
| PSRAM | `heap_caps_calloc(..., MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)` per tab context (`init_tab_context`, `subghz_host_alloc_state`). |
| Emulator | `tools/ui_emulator`: slices of real `main.c` (`slice-policy.json`, `slice-phase*.json`), adapters in `runtime/*.c`, JS device models in `model/*.mjs`, generated `generated/browser.c` + `manifest.json`. Regen: `inventory.py` → `control_contracts.py` (host venv) → `build.ps1` (Docker) → `verify_emulator_*`; `app_templates` keyed on `source_end_line`. |

### 0.2 Producer contract confirmed from `wifi_shield_wire.c`

- Line bound 512 bytes incl. CRLF (`WIFI_SHIELD_LINE_MAX`, V2 shares it). Targets max 64. Recommendations max 10 per BSSID.
- `ARMED MODE=<passive|active|protect-all> TARGETS=<n> CHANNELS=<c[,c...]> COVERAGE=<continuous|sampled>` + ` ACTIVE=deauth,pmkid PASSIVE=wps,sae,trust` only for protect-all.
- `TARGET N=<i>/<n> SSID="<escaped>" BSSID=<lower-hex mac> CH=<c>`; escapes `\"`, `\\`, `\xHH`; empty SSID is literally `<hidden>`. Emitted right after ARMED in selection order.
- EVENT vs ALERT is decided by severity (`info` → EVENT, `warn|alert` → ALERT). Fixed kind table: deauth/{deauth,disassoc,csa}=alert; wps/{enrollment_activity=info, retry_burst=warn, protocol_anomaly=alert}; sae/{authentication_activity=info, protocol_anomaly=alert}; trust/security_drift=alert; pmkid/sequence=info. `MESSAGE=` only for WPS (`unknown,M1..M8,ACK,NACK,DONE`).
- `STATUS` / `TERMINAL OUTCOME=<stopped|busy|invalid|timeout|queue_overflow|restore_failed|output_failed|no_mem>` share the field order `RUNNING MODE [ACTIVE PASSIVE] TARGETS CURRENT_CH COVERAGE DEAUTH WPS SAE TRUST ALERTS RX_DROPS EVENT_DROPS OUTPUT_FAILURES`.
- `CAMPAIGN` adds after the user-listed fields: `SAMPLED RX_DROPS EVENT_DROPS OUTPUT_FAILURES JOURNAL_DROPS`. THREAT is never `none` on the wire (producer rejects it).
- `AP_HEALTH` adds `SAMPLED RX_DROPS EVENT_DROPS JOURNAL_DROPS` before `RECOMMENDATIONS=<n>`.
- `RECOMMENDATION ... CONFIDENCE=<observed|limited>` (never `none`); action/evidence pairs are fixed (e.g. `disable_wps`↔`wps_advertised`).
- `LOG` and `STORAGE` share one shape; `STORAGE` only with `STATE=degraded`. `PATH` is `[A-Za-z0-9/._-]` or `-`. `TIME` is `monotonic[+ap_tsf][+gps]`.
- `00-LATEST.txt`: `JanOS Wi-Fi Shield - Latest Session\nSession: b<8hex>-s<n>\nSummary: <path>\nJSONL: <path>\n`.
- Start rejection publishes `TERMINAL OUTCOME=invalid|busy|no_mem` with `RUNNING=0`. CLI-level errors also print plain text (e.g. `--protect-all requires --only protected scan indices.`). Firmware without Shield answers `Unrecognized command`.
- `[DETECTOR_DEFENCE] ...` lines are emitted by Shield's Defence bridge.

### 0.3 Contract discrepancies — stop and decide before Task 1

| # | Requested by task | Producer reality | Proposed Tab5 handling (no invented fallback) |
|---|---|---|---|
| D1 | "PMKID/Events" counter | `STATUS` has no PMKID counter | **Decision needed.** Default: show "PMKID events seen by Tab5" counted from received `SOURCE=pmkid` lines, labelled client-side, never mixed with producer counters. |
| D2 | `report` completion / ACK-equivalent | `report` with no campaign and no AP health prints nothing (returns 1); no end marker. Completeness per BSSID is derivable only from `RECOMMENDATIONS=<n>` | Report request has a deadline; empty result is shown as "No report evidence received", never as "no threats". Partial recommendation sets are flagged incomplete. |
| D3 | Malformed command while running | Any parse error publishes `TERMINAL OUTCOME=invalid` (retained status) even while a session runs | `TERMINAL` is accepted as a session end only in `START_PENDING` (rejection) or `STOP_PENDING`/`UNCERTAIN` (stop result). Unsolicited `TERMINAL OUTCOME=invalid` while `RUNNING` → visible `UNCERTAIN(unsolicited_terminal)`; Tab5 only emits well-formed commands. |
| D4 | Quarantine visibility | No wire record for `SHIELD/QUARANTINED`; stop simply produces no TERMINAL | Missing TERMINAL after Stop deadline → `UNCERTAIN(stop_unconfirmed)`; Stop retry allowed on the same owner only. |
| D5 | Stop while idle | `wifi_shield stop` on an idle Shield may print nothing | Tab5 never sends Stop from `IDLE`; Stop is offered only for owned sessions. |
| D6 | Grove/MBus reconnect generation | Not available | Add `transport_link_generation[3]` atomics bumped on each detected→lost transition (USB keeps `sta_mac_usb_generation`). This is Tab5-only. |
| D7 | Open `/sdcard/lab/shield` "in existing file manager" | Files are on the **Monster** SD; Tab5 has no generic remote manager | Default: new `COMPROMISED_FILE_KIND_SHIELD` (remote `lab/shield`) in the existing Compromised Data page; latest pointer resolved by reading `00-LATEST.txt` through the existing transfer path. **Confirm.** |
| D8 | Late records of previous generation | Wire records carry no session id | Records after TERMINAL and before the next accepted ARMED are counted as quarantined and shown; never applied. |

Exit criterion for Phase 0: user confirms D1 and D7 (others are conservative defaults).

---

## Fixed capacities (all PSRAM, saturating `uint32_t` counters)

| Store | Capacity | Notes |
|---|---|---|
| Requested/confirmed targets | 64 | keyed by BSSID; ordinal kept for N/total |
| Event/alert ring | 128 | oldest overwritten, `events_overwritten` counter |
| Campaign per BSSID | 64 | latest snapshot + `session_peak` max-merge |
| Campaign transition log | 64 | chronological ring, local receive order |
| AP health per BSSID | 64 | full replacement on each record |
| Recommendations per BSSID | 10 | replacement set; incomplete if fewer than `RECOMMENDATIONS=n` arrive |
| Defence detail per BSSID | 64 | separate from campaign; observe cannot clear TX_OK/RELEASED |
| Line assembler | 512 + 1 | overflow discards until next LF and counts `oversized_lines` |
| Quarantined/unknown/malformed counters | scalar | visible on Storage/Events views |

One transactional allocation per session (`wifi_shield_store_alloc`) through an injected allocator hook; partial failure frees everything and reports `NO_MEMORY` without sending start. Memory is wiped (`memset`) and freed only from `IDLE`/`TERMINAL`; `UNCERTAIN` keeps it.

---

### Task 1: Strict line parser (pure C)

**Files:**
- Create: `main/wifi_shield_parser.h`, `main/wifi_shield_parser.c`
- Create: `tests/wifi_shield_parser_test.c`, `tests/test_wifi_shield_parser.py` (compiles with `-std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined`, gcc/cc or WSL fallback like `test_detector_forensics.py`)
- Optional contract cross-check: `tests/test_wifi_shield_producer_fixtures.py` compiles the read-only JanOS `wifi_shield_wire.c` when the sibling checkout exists, emits golden lines, and feeds them to the Tab5 parser (skipped, not failed, when absent).

**Interfaces:** `wifi_shield_parse_line(const char *line, size_t len, wifi_shield_record_t *out) -> wifi_shield_parse_result_t` (`OK`, `NOT_SHIELD`, `UNKNOWN_TYPE`, `MALFORMED`, `OVERSIZED`). Typed records for ARMED, TARGET, EVENT, ALERT, STATUS, TERMINAL, CAMPAIGN, AP_HEALTH, RECOMMENDATION, LOG, STORAGE.

- [ ] RED: tests for every record above using producer-exact lines; LF and CRLF; required field order; duplicate field; missing field; extra unknown field (reject for V1, reject for V2 known types); invalid/multicast/zero MAC; channel 0 / >196; numeric overflow (`> UINT32_MAX`, `> UINT64_MAX` for `*_US`, `BYTES`); EVENT/ALERT severity mismatch and kind/source mismatch; MESSAGE on non-WPS; ACTIVE/PASSIVE present on non-protect-all; CAMPAIGN `session_peak < threat`; `last_us < first_us`; AP_HEALTH RSSI ordering and jitter ordering; RECOMMENDATION wrong action/evidence pair and `CONFIDENCE=none`; LOG bad path chars, bad TIME token; STORAGE with non-degraded state; `[SHIELD/3] X` and `[SHIELD/2] FUTURE` → `UNKNOWN_TYPE`; marker embedded mid-line (`foo [SHIELD/1] ARMED`) → `NOT_SHIELD`.
- [ ] RED: TARGET SSID decoding — escaped quote/backslash/`\xHH`, `<hidden>` → hidden flag, 32-byte max, 33-byte reject, `\x0d\x0a` decoded as bytes and rendered safely (never splits a record), dangling `\`, bad hex, unterminated quote.
- [ ] Run `python -B tests/test_wifi_shield_parser.py -v` → show RED (missing symbols).
- [ ] GREEN: minimal parser using fixed token tables mirroring the producer; no heap; no `strtok`.
- [ ] Refactor with tests green; re-run.

### Task 2: Session model, lifecycle, and bounded stores (pure C)

**Files:**
- Create: `main/wifi_shield_session.h`, `main/wifi_shield_session.c`
- Create: `tests/wifi_shield_session_test.c`, `tests/test_wifi_shield_session.py`
- Modify: `main/CMakeLists.txt` (add both sources; no build run)

**Interfaces:**
- `wifi_shield_owner_t { int tab; int port; uint32_t link_generation; char transport[8]; char janos_version[16]; uint32_t scan_epoch; }`
- `wifi_shield_request_t { mode (PASSIVE|PROTECT_ALL); uint8_t count; uint8_t scan_index[64]; target {bssid, channel, ssid, security}[64]; bool active_confirmed; }`
- `wifi_shield_session_init(session, store_alloc_hooks)`, `_begin(session, owner, request, local_generation, now)`, `_feed(session, owner_tab, owner_port, link_gen, bytes, len, now)`, `_tick(session, now, link_available, current_link_gen)`, `_take_command(session, out, now)` (out carries owner tab/port/generation), `_write_result(...)`, `_request_stop/_request_status/_request_report/_request_log_status`, `_snapshot(session, wifi_shield_view_t *out)` with `seq`.
- States: `IDLE → START_PENDING → RUNNING → STOP_PENDING → TERMINAL`; side states `REJECTED`, `UNCERTAIN(reason)`. Target confirmation: `PENDING | CONFIRMED | UNCONFIRMED_BY_FIRMWARE | MISMATCH`.

- [ ] RED: begin refuses INTERNAL tab, empty selection, >64 targets, Protect All without `active_confirmed`, stale `scan_epoch`; exact command text `wifi_shield start --only 3 7` and `wifi_shield start --only 3 7 --protect-all`.
- [ ] RED: fragmented and coalesced byte input (1-byte chunks, multi-record chunk, CR-only noise, 600-byte line).
- [ ] RED: ARMED acceptance requires same owner, `START_PENDING`, MODE equal to requested, TARGETS equal to count, CHANNELS equal as a set to the requested channels, COVERAGE consistent with channel count, ACTIVE/PASSIVE iff protect-all; otherwise stays `START_PENDING` with `armed_rejected` visible, then times out to `UNCERTAIN(start_unconfirmed)`. No RUNNING before ARMED. Model stores reset only on accepted ARMED.
- [ ] RED: TARGET lines confirm by BSSID (N/total order kept); mismatch on BSSID/CH/total → `MISMATCH` (visible, not confirmed); no TARGET before the next non-TARGET record or 1500 ms → `UNCONFIRMED_BY_FIRMWARE` with text "Target identity unconfirmed by firmware" and local selection kept as requested-only.
- [ ] RED: start rejection paths: `TERMINAL OUTCOME=busy|invalid|no_mem RUNNING=0` in `START_PENDING` → `REJECTED`; CLI error text and exact `Unrecognized command` → `REJECTED(unsupported)`; silence → `UNCERTAIN(start_unconfirmed)`; never a legacy retry.
- [ ] RED: campaign upsert by BSSID, `session_peak` never decreases even if a later record reports a lower peak (keep max, flag `peak_regressed`), transition log appends only on threat/reason change, multi-target campaigns independent.
- [ ] RED: AP health replacement, recommendation replacement set and incomplete-set flag, count zero withdraws previous set.
- [ ] RED: LOG `active → degraded → finalized`, STORAGE async notice, `quota_reached`, `incomplete`; path and counters retained after Stop.
- [ ] RED: Stop: `RUNNING → STOP_PENDING`; `TERMINAL OUTCOME=stopped` → `TERMINAL` (keeps campaign, log path, health); deadline 8 s → `UNCERTAIN(stop_unconfirmed)` keeping everything; late valid TERMINAL from same owner/generation → `TERMINAL`; TERMINAL with non-`stopped` outcome shown verbatim; unsolicited TERMINAL in `RUNNING` → `UNCERTAIN(unsolicited_terminal)`.
- [ ] RED: link loss (`link_available=false` or generation change) → `UNCERTAIN(link_lost)`, no command emitted, nothing wiped; reconnect does not auto-clear; explicit `wifi_shield_session_reattach()` binds the new link generation on the same tab only and still requires TERMINAL to leave `UNCERTAIN`.
- [ ] RED: records after TERMINAL and before a new accepted ARMED increment `late_quarantined` and change nothing; records in `START_PENDING` other than ARMED/TERMINAL/rejection are quarantined.
- [ ] RED: unknown versioned types counted, ignored; malformed counted.
- [ ] RED: `[DETECTOR_DEFENCE]` feeds only the separate defence detail (reuse the production detector Defence grammar extracted from `main.c` into this test via the slice markers); `decision=observe` after TX_OK/RELEASED does not overwrite it; never alters campaign fields.
- [ ] RED: allocator hook — fail on Nth allocation → full rollback, zero leaks under ASan, `NO_MEMORY`; wipe on release; `UNCERTAIN` blocks release; capacities saturate (129th event overwrites, 65th BSSID rejected and counted).
- [ ] RED: secret hygiene — no WPS PIN/PSK/nonce/MIC fields exist in records or view; Defence decoy material never copied.
- [ ] Run → RED. GREEN minimal model. Refactor with green.

### Task 3: Production transport worker and ownership

**Files:**
- Modify: `main/main.c` (new marked region `// Wi-Fi Shield worker begin/end`; `transport_link_generation[3]` + bumps in Grove/MBus detection; Shield fields in `tab_context_t`)
- Create: `tests/wifi_shield_transport_test.c`, `tests/test_wifi_shield_transport.py` (slice-compiles the worker region with fake transports, modelled on `detector_transport_binding_test.c`)

**Design:** one `wifi_shield_session_t` per tab context (Grove, USB, MBus) so two sessions can run in parallel with different BSSIDs. The worker task claims `transport_console_mutex[owner.tab]` (and `usb_rx_exclusive` for USB) for the whole session, refusing start if `janos_console_occupied(tab)`, `scan_in_progress`, or WPS active. All writes go through `wifi_shield_send_owned(session, text)` → `transport_write_bytes_tab(owner.tab, owner.port, ...)` after verifying link availability and generation. Reads use `transport_read_bytes_tab(owner.tab, owner.port, ...)` only. Polling cadence while RUNNING: `status` every 2 s, `report` every 5 s, `log status` on request and once after TERMINAL.

- [ ] RED: start on A, set `current_tab=B`, status/report/stop bytes still land only on A's wire.
- [ ] RED: bytes delivered on B with Shield lines do not change A's session (B has its own or none).
- [ ] RED: A link loss → A `UNCERTAIN`, B unaffected, no Stop written anywhere.
- [ ] RED: A reconnect with new link generation: no automatic writes; reattach required; generations never mixed.
- [ ] RED: two parallel contexts (Grove + MBus) with different BSSIDs keep separate stores and commands.
- [ ] RED: short write → `write_failed` → `UNCERTAIN` (start) / Stop stays pending-uncertain.
- [ ] RED: worker region compiled against LVGL stubs that `abort()` when called → proves the worker never touches LVGL.
- [ ] GREEN: implement the region. Verify object compile per memory rule (compile `main.c` to object with `compile_commands.json` flags via `cmd.exe //c`, not `-fsyntax-only`), no full build.

### Task 4: Scan selection and setup

**Files:**
- Modify: `main/main.c` (Shield setup scan on the owned tab), `main/screens/wifi_shield_screen.c`
- Modify: `tests/wifi_shield_transport_test.c`

- [ ] RED: setup issues `scan_networks` on the chosen tab, accepts indices only after `Scan results printed.`, captures `detector_scan_epoch[tab]`; any later `scan_networks` on that tab invalidates selection before start.
- [ ] RED: rows show SSID (hidden rendered as `<hidden>`), BSSID, channel, security; multi-select up to 64.
- [ ] RED: Protect All requires the explicit confirmation dialog ("Active mode transmits bounded decoy frames. Use only on networks you own or are authorized to test.") and sends `--protect-all`; Passive sends no active flags; nothing starts on selection alone.
- [ ] GREEN.

### Task 5: LVGL screen (UI task only)

**Files:**
- Create: `main/screens/wifi_shield_screen.c`, `main/screens/wifi_shield_screen.h`, `main/screens/wifi_shield_host.h`
- Modify: `main/main.c` (tile "Wi-Fi Shield" for Grove/USB/MBus, `TO_WIFI_SHIELD` in tile order, `ctx->wifi_shield_page` in `hide_all_pages`), `main/tile_order.c`
- Create: `tests/wifi_shield_view_test.c` (pure formatting helpers: threat label/colour token, counters, coverage text, uncertainty banners)

**Layout:** header (title, `Grove · UART1 · JanOS x.y.z`, state chip, Passive/Protect All chip, coverage + current channel, Stop); views via segmented buttons: Setup (IDLE/REJECTED only), Overview, Campaign, AP Health, Storage, Events. A 200 ms `lv_timer` copies `wifi_shield_view_t` under the session mutex when `seq` changed and re-renders only dirty sections.

- [ ] RED (view helpers): threat None/Watch/Attack/Critical text; "Response telemetry" wording for Defence (never "attack blocked"); "Recommendations do not change router settings"; "Silence on sampled channels is not proof of absence"; uncertainty banners per reason; "BSSID is not attacker identity"; AP TSF never formatted as UTC; D1 PMKID label.
- [ ] Overview: big threat indicator, session peak + confidence, target SSID/BSSID/CH (confirmed vs requested), counters (Deauth, WPS, SAE, Trust, PMKID per D1, Alerts), RX/Event/Output/Journal drops, last alert, Defence detail.
- [ ] Campaign: ID, BSSID, active, current threat, peak, reason, sources (decoded mask), confidence, completed, bounded transition list.
- [ ] AP Health: beacons, seq gaps, jitter avg/max, RSSI min/avg/max, epoch/channel/CSA changes, continuity/timing confidence, recommendation list (action + evidence + confidence), incomplete-set marker.
- [ ] Storage: state, path, bytes, records, queue high-water, separate drop/failure domains, time source, "Refresh log status", after TERMINAL "Open Shield logs" (D7) and "Show latest session" using `00-LATEST.txt` (Summary and JSONL shown as separate files).
- [ ] Events: bounded list with source/severity/BSSID filters.
- [ ] Responsive check at 1280×720 and 720×1280 (rotation support exists).
- [ ] GREEN; object-compile check.

### Task 6: Isolation checkpoint (production)

**Files:** Create `tests/test_wifi_shield_isolation.py`

- [ ] RED/GREEN: compile detector model + forensic model slices together with the Shield session; feed a mixed stream (`[SHIELD/1] ALERT SOURCE=deauth ...`, `[DEAUTH_V2] ...`, `[DETECTOR_DEFENCE] ...`) to the Shield path and assert detector history, CSA list, forensic store, sound/alarm counters, and CSV buffer stay unchanged.
- [ ] Run Tasks 1–6 suites together; record output.

### Task 7: Emulator parity

**Files:**
- Create: `tools/ui_emulator/slice-phase6-wifi-shield.json`, `tools/ui_emulator/runtime/wifi_shield.c` (cooperative worker adapter like `runtime/pixie.c`), `tools/ui_emulator/model/shield.mjs` (deterministic JanOS-shaped stream; per-module state so a second tab/Monster is independent)
- Modify: `tools/ui_emulator/model/device.mjs`, `bridge.mjs`, `slice-policy.json`, inventory inputs as required by `inventory.py` / `control_contracts.py`
- Create: `tools/ui_emulator/tests/test_wifi_shield.mjs`, `tools/ui_emulator/tests/test_wifi_shield_browser.py`, `tests/verify_emulator_wifi_shield.py`

Scenarios: Passive start; Protect All start with confirmation; ARMED + TARGET; EVENT/ALERT; campaign watch → attack → critical with peak preserved; AP Health + recommendations; log active → degraded → finalized with `00-LATEST`; multi-target sampled coverage; old firmware without TARGET; Stop success; uncertain Stop; transport disconnect; second tab/Monster running its own session without taking over the first; unknown additive records.

- [ ] RED: node model tests and browser tests fail (screen/tile absent).
- [ ] Regenerate per repo workflow: `inventory.py` → `control_contracts.py` (venv) → `build.ps1 -Jobs 8` (Docker) → `verify_emulator_*`; never hand-edit `generated/` or `dist/`.
- [ ] GREEN: browser tests cover every production state, multi-target, Critical, recommendations, finalized/latest navigation, degraded storage, unknown records, responsive layout.
- [ ] Regression: existing detector/pixie/settings browser suites and slice/token/inventory gates stay green; no drift (`git diff --stat tools/ui_emulator/generated` explained by regeneration only).

### Task 8: Documentation

**Files:** Create `docs/wifi-shield.md`; update `tools/ui_emulator/README.md` (Shield demo section), `tests/README.md` (new host tests), `docs/Live_Emulator_TODO.md` if it tracks screens.

- [ ] Passive vs Protect All start and confirmation; exact UART contract (copied from 0.2 with producer source references); per-tab ownership and link generation; all views; target confirmation and old-firmware uncertainty; campaign/AP-health evidence boundaries (BSSID ≠ attacker, TSF ≠ UTC, recommendations are advisory); SD JSONL, summary, `00-LATEST.txt`; Stop uncertainty; D1–D8 decisions; explicit split between host/emulator proof and firmware/device/UART/RF/SD proof.

### Task 9: Final verification

- [ ] Focused: `python -B tests/test_wifi_shield_parser.py -v`, `test_wifi_shield_session.py`, `test_wifi_shield_transport.py`, `test_wifi_shield_isolation.py`, view test (all with ASan/UBSan; WSL gcc when Git Bash lacks a compiler).
- [ ] Full host: `python -B -m unittest discover -s tests -v` plus C harness runners listed in `tests/README.md`.
- [ ] Node: `node --test tools/ui_emulator/tests/*.mjs tests/*.mjs`.
- [ ] Browser: `tools/ui_emulator/.venv/Scripts/python.exe -u tools/ui_emulator/tests/test_wifi_shield_browser.py -v` and existing detector/pixie browser suites.
- [ ] Slice/contracts/runtime/source policy: `tests/test_emulator_slice.py`, `test_emulator_slice_tokens.py`, `validate_emulator_inventory.py`, `test_emulator_runtime_inventory.py`, `verify_emulator_feature_parity.py`, `verify_emulator_wifi_shield.py`.
- [ ] Object compile of touched production files with `compile_commands.json` flags (no firmware build).
- [ ] `git diff --check`; `git status` shows only intended files.
- [ ] Final report: changed files; RED→GREEN evidence; production results; emulator/browser results; transport ownership; PSRAM/internal SRAM; compatibility (V1-only firmware, no-Shield firmware); known limitations and unverified layers (firmware build, flash, physical UART timing, RF, SD, active-protection effectiveness).

## Execution record

_(fill in per task: command, RED output excerpt, GREEN output excerpt)_
