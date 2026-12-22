"""Compile the Tab5 production Defense command/parser path with host UI stubs."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

SOURCE = Path(__file__).resolve().parents[1] / "main/main.c"


def extract(name):
    source = SOURCE.read_text(encoding="utf-8")
    match = re.search(rf"(?ms)^static (?:bool |void |const char \*){name}\([^\n]*\n(?:[^\n]*\n)*?^\}}", source)
    if not match:
        raise AssertionError(f"Production function missing: {name}")
    return match.group()


HOST_PREFIX = r'''
#include <stdbool.h>
#include <ctype.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define DETECTOR_WATCH_MAX 64
typedef enum { DETECTOR_WATCH_STOPPED, DETECTOR_WATCH_READY,
    DETECTOR_WATCH_STARTING, DETECTOR_WATCH_RUNNING, DETECTOR_WATCH_STOPPING,
    DETECTOR_WATCH_ERROR } detector_watch_phase_t;
typedef struct { int index; char bssid[18]; bool selected; } detector_watch_network_t;
typedef struct {
    detector_watch_phase_t phase;
    detector_watch_network_t *networks;
    int count, selected_count;
    uint32_t scan_generation;
    bool scan_complete, legacy_retry_pending, selected_mode, running, remote_state_unknown,
         watch_verified, defense_mode, defense_active;
    unsigned defense_alerts, defense_events, defense_rx, defense_filtered,
      defense_rx_drops, defense_channels, defense_tx_attempts,
      defense_tx_accepted, defense_tx_failed;
    unsigned defense_source_alerts[7], defense_source_events[7];
    char defense_last[160], error[128];
} detector_watch_session_t;
typedef struct {
    detector_watch_session_t detector_watch;
    bool deauth_detector_task_active, deauth_detector_stop_requested,
         deauth_detector_running, deauth_detector_selected_mode,
         deauth_detector_pmkid_enabled;
    int64_t deauth_detector_phase_started_us;
    uint8_t defense_inactive_statuses;
    uint8_t defense_recent_count;
    char defense_recent[6][112];
} tab_context_t;
static const char *detector_watch_status_payload(const char *line) { return line; }
static bool detector_watch_mac_valid(const char *mac) {
    if (!mac || strlen(mac) != 17) return false;
    for (int i=0;i<17;i++) if (i%3==2 ? mac[i]!=':' : !isxdigit((unsigned char)mac[i])) return false;
    return true;
}
static void detector_watch_stop(detector_watch_session_t *session) {
    session->phase=DETECTOR_WATCH_STOPPED; session->running=false;
    session->remote_state_unknown=false;
}
static void deauth_detector_render_status(tab_context_t *ctx) { (void)ctx; }
static void bsp_display_lock(int timeout) { (void)timeout; }
static void bsp_display_unlock(void) {}
#define ALERT_TONE_ALARM 1
static void alert_chime_play(int tone) { (void)tone; }
static int64_t esp_timer_get_time(void) { return 1000000; }
static bool deauth_detector_send_bound(tab_context_t *ctx, const char *command) {
    (void)ctx; return strcmp(command, "defense stop") == 0;
}
'''

HOST_MAIN = r'''
#include <assert.h>
int main(void) {
    detector_watch_network_t networks[2] = {{.index=1,.selected=true}, {.index=2,.selected=true}};
    detector_watch_session_t model = {.phase=DETECTOR_WATCH_READY,
        .networks=networks,.count=2,.selected_count=2,.scan_complete=true,
        .scan_generation=7};
    char command[128];
    assert(detector_watch_build_defense_command(&model, false, 7, false,
        command, sizeof(command)));
    assert(strcmp(command, "defense start")==0);
    assert(!detector_watch_build_defense_command(&model, false, 7, true,
        command, sizeof(command)));
    assert(detector_watch_build_defense_command(&model, true, 7, true,
        command, sizeof(command)));
    assert(strcmp(command, "defense start --only 1 2 --active")==0);
    assert(!detector_watch_build_defense_command(&model, true, 8, false,
        command, sizeof(command)));
    tab_context_t ctx = {0};
    ctx.detector_watch.phase=DETECTOR_WATCH_STARTING;
    ctx.detector_watch.defense_mode=true;
    ctx.deauth_detector_task_active=true;
    deauth_detector_process_defense_line(&ctx,
        "[DEFENSE] ARMED TARGETS=0 ONLY=0 ACTIVE=1");
    assert(ctx.detector_watch.phase==DETECTOR_WATCH_ERROR && ctx.deauth_detector_stop_requested);
    ctx.detector_watch.selected_mode=true;
    ctx.detector_watch.defense_active=true;
    ctx.deauth_detector_selected_mode=true;
    ctx.deauth_detector_pmkid_enabled=true;
    deauth_detector_process_defense_line(&ctx,"[DEFENSE] STOPPED OUTCOME=stopped");
    assert(!ctx.detector_watch.remote_state_unknown);
    assert(!ctx.detector_watch.selected_mode && !ctx.detector_watch.defense_active);
    assert(!ctx.deauth_detector_selected_mode && !ctx.deauth_detector_pmkid_enabled);
    ctx.detector_watch.phase=DETECTOR_WATCH_STARTING;
    ctx.deauth_detector_stop_requested=false;
    ctx.deauth_detector_task_active=true;
    deauth_detector_process_defense_line(&ctx,
        "[DEFENSE] ARMED TARGETS=0 ONLY=0 ACTIVE=0");
    assert(ctx.detector_watch.phase==DETECTOR_WATCH_RUNNING);
    deauth_detector_process_defense_line(&ctx,
        "[DEFENSE] ALERT SOURCE=twin TYPE=evil_twin_suspect BSSID=02:11:22:33:44:55 CH=6 SEVERITY=warn");
    assert(ctx.detector_watch.defense_alerts==1);
    assert(ctx.defense_recent_count==1 &&
           strstr(ctx.defense_recent[0], "ALERT evil_twin_suspect")!=NULL);
    assert(strstr(ctx.detector_watch.defense_last,"Suspicion twin/evil_twin_suspect"));
    deauth_detector_process_defense_line(&ctx,
        "[DEFENSE] EVENT SOURCE=csa TYPE=csa_target_seen BSSID=02:11:22:33:44:55 CH=11 SEVERITY=info LISTEN_MS=310 RX_DROPS=0");
    assert(ctx.detector_watch.defense_events==1);
    assert(strstr(ctx.detector_watch.defense_last,"listen=310ms drops=0"));
    assert(ctx.defense_recent_count==2 &&
           strstr(ctx.defense_recent[0], "EVENT csa_target_seen")!=NULL);
    deauth_detector_process_defense_line(&ctx,
        "[DEFENSE] STATUS RUNNING=1 STOPPING=0 RX=18 FILTERED=1 RX_DROPS=2 CHANNELS=11 TX_ATTEMPTS=1 TX_ACCEPTED=1 TX_FAILED=0");
    assert(ctx.detector_watch.defense_rx==18 && ctx.detector_watch.defense_rx_drops==2);
    deauth_detector_process_defense_line(&ctx,
        "[DEFENSE] STATUS RUNNING=1 STOPPING=0 TWIN=2/3 PMKID=4/5");
    assert(ctx.detector_watch.defense_source_alerts[5]==2 &&
           ctx.detector_watch.defense_source_events[6]==5);
    deauth_detector_process_defense_line(&ctx,
        "[DEFENSE] ACTION TYPE=decoy_pmkid_m1 BSSID=02:11:22:33:44:55 CH=6 OUTCOME=tx_accepted");
    assert(strstr(ctx.detector_watch.defense_last,"Observation csa")); /* passive never claims TX */
    for (int i=0;i<7;i++)
        deauth_detector_process_defense_line(&ctx,
            "[DEFENSE] ALERT SOURCE=deauth TYPE=deauth_flood BSSID=02:11:22:33:44:55 CH=6 SEVERITY=alert");
    assert(ctx.defense_recent_count==6 &&
           strstr(ctx.defense_recent[0], "ALERT deauth_flood")!=NULL);
    deauth_detector_process_defense_line(&ctx,
        "[DEFENSE] STATUS RUNNING=? STOPPING=0 RX=0");
    assert(ctx.detector_watch.phase==DETECTOR_WATCH_RUNNING &&
           ctx.defense_inactive_statuses==0);
    deauth_detector_process_defense_line(&ctx,
        "[DEFENSE] STATUS RUNNING=0 STOPPING=0 RX=0 CHANNELS=0 CH=0");
    assert(ctx.detector_watch.phase==DETECTOR_WATCH_RUNNING &&
           ctx.defense_inactive_statuses==1 &&
           strstr(ctx.detector_watch.defense_last,"checking again"));
    deauth_detector_process_defense_line(&ctx,
        "[DEFENSE] STATUS RUNNING=1 STOPPING=0 RX=18 CHANNELS=1 CH=6");
    assert(ctx.detector_watch.phase==DETECTOR_WATCH_RUNNING &&
           ctx.defense_inactive_statuses==0 &&
           strstr(ctx.detector_watch.defense_last,"confirms Defense running"));
    deauth_detector_process_defense_line(&ctx,
        "[DEFENSE] STATUS RUNNING=0 STOPPING=0 RX=0 CHANNELS=0 CH=0");
    deauth_detector_process_defense_line(&ctx,
        "[DEFENSE] STATUS RUNNING=0 STOPPING=0 RX=0 CHANNELS=0 CH=0");
    assert(ctx.detector_watch.phase==DETECTOR_WATCH_ERROR &&
           !ctx.detector_watch.running && !ctx.deauth_detector_task_active &&
           !ctx.detector_watch.remote_state_unknown &&
           strstr(ctx.detector_watch.error,"RUNNING=0"));
    deauth_detector_process_defense_line(&ctx,"[DEFENSE] STOPPED OUTCOME=stopped");
    assert(ctx.detector_watch.phase==DETECTOR_WATCH_STOPPED);
    assert(strstr(ctx.detector_watch.defense_last,"confirmed Defense stopped"));
    ctx.detector_watch.phase=DETECTOR_WATCH_STARTING;
    ctx.detector_watch.selected_mode=true;
    ctx.detector_watch.selected_count=1;
    ctx.detector_watch.defense_active=true;
    ctx.deauth_detector_task_active=true;
    deauth_detector_process_defense_line(&ctx,"[DEFENSE] ARMED TARGETS=1 ONLY=1 ACTIVE=1");
    assert(ctx.detector_watch.phase==DETECTOR_WATCH_RUNNING);
    deauth_detector_process_defense_line(&ctx,
        "[DEFENSE] ACTION TYPE=decoy_pmkid_m1 BSSID=02:11:22:33:44:55 CH=6 OUTCOME=tx_accepted");
    assert(strstr(ctx.detector_watch.defense_last,"driver API; RF unverified"));
    ctx.detector_watch.phase=DETECTOR_WATCH_STARTING;
    deauth_detector_process_defense_line(&ctx,"[DEFENSE] REJECTED OUTCOME=busy");
    assert(ctx.detector_watch.phase==DETECTOR_WATCH_ERROR && !ctx.deauth_detector_task_active);
    ctx.detector_watch.phase=DETECTOR_WATCH_STARTING;
    deauth_detector_process_defense_line(&ctx,"Unrecognized command: defense");
    assert(strstr(ctx.detector_watch.error,"does not support defense"));
    puts("Tab5 Defense UART contract PASS");
    return 0;
}
'''

RETRY_HARNESS = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define ESP_LOGW(...) ((void)0)
typedef void *TaskHandle_t;
typedef struct { bool defense_mode, remote_state_unknown, selected_mode,
    defense_active; int phase; } detector_watch_session_t;
typedef struct {
    detector_watch_session_t detector_watch;
    bool deauth_detector_scan_active, deauth_detector_scan_sent,
         deauth_detector_task_active, deauth_detector_stop_requested,
         deauth_detector_start_sent, deauth_detector_link_lost,
         deauth_detector_selected_mode, deauth_detector_pmkid_enabled;
    TaskHandle_t deauth_detector_task;
    int64_t deauth_detector_phase_started_us;
    char deauth_detector_command[320];
} tab_context_t;
static int created, claimed, released, sent;
static int64_t esp_timer_get_time(void) { return 1000000; }
static bool deauth_detector_bound_transport_available(tab_context_t *ctx)
{ (void)ctx; return true; }
static bool deauth_detector_claim_console(tab_context_t *ctx)
{ (void)ctx; claimed++; return true; }
static void deauth_detector_release_console(tab_context_t *ctx)
{ (void)ctx; released++; }
static bool deauth_detector_send_bound(tab_context_t *ctx, const char *command)
{ (void)ctx; (void)command; sent++; return true; }
static void deauth_detector_set_error(tab_context_t *ctx, const char *message)
{ (void)ctx; (void)message; }
static void deauth_detector_render_status(tab_context_t *ctx) { (void)ctx; }
static void detector_watch_begin_stop(detector_watch_session_t *watch)
{ watch->phase=1; }
static void detector_watch_stop(detector_watch_session_t *watch)
{ watch->phase=2; }
static void deauth_detector_task(void *arg) { (void)arg; }
#define pdPASS 1
static int xTaskCreate(void (*fn)(void *), const char *name, unsigned stack,
                       void *arg, unsigned priority, TaskHandle_t *handle)
{
    (void)fn; (void)name; (void)stack; (void)arg; (void)priority;
    created++; *handle=(void *)1; return pdPASS;
}
/* PRODUCTION */
int main(void)
{
    tab_context_t ctx={0};
    ctx.detector_watch.defense_mode=true;
    ctx.detector_watch.remote_state_unknown=true;
    ctx.deauth_detector_link_lost=true;
    deauth_detector_request_stop(&ctx);
    assert(created==1 && claimed==0 && released==0 && sent==0);
    assert(ctx.deauth_detector_task_active && ctx.deauth_detector_stop_requested);
    assert(!ctx.deauth_detector_start_sent && !ctx.deauth_detector_link_lost);
    assert(ctx.detector_watch.phase==1);
    assert(strcmp(ctx.deauth_detector_command,"defense stop")==0);
    deauth_detector_request_stop(&ctx); /* repeated click must not send or spawn */
    assert(created==1 && claimed==0 && released==0 && sent==0);
    ctx.deauth_detector_task_active=false;
    ctx.deauth_detector_task=NULL;
    ctx.detector_watch.defense_mode=false;
    deauth_detector_request_stop(&ctx);
    assert(created==2 && claimed==0 && released==0 && sent==0);
    assert(strcmp(ctx.deauth_detector_command,"stop")==0);
    ctx.detector_watch.selected_mode=true;
    ctx.detector_watch.defense_active=true;
    ctx.deauth_detector_selected_mode=true;
    ctx.deauth_detector_pmkid_enabled=true;
    ctx.deauth_detector_task_active=true;
    ctx.deauth_detector_stop_requested=false;
    deauth_detector_request_stop(&ctx); /* cancelled before Start was transmitted */
    assert(ctx.detector_watch.phase==2);
    assert(!ctx.detector_watch.selected_mode && !ctx.detector_watch.defense_active);
    assert(!ctx.deauth_detector_selected_mode && !ctx.deauth_detector_pmkid_enabled);
    puts("Tab5 Stop retry ownership PASS");
    return 0;
}
'''


class DefenseUartContract(unittest.TestCase):
    def test_stop_retry_schedules_uart_on_owning_worker(self):
        if os.name == "nt":
            native = str(Path(__file__).resolve())
            path = "/mnt/" + native[0].lower() + "/" + native[3:].replace("\\", "/")
            result = subprocess.run(["wsl", "--exec", "python3", path,
                                     "DefenseUartContract.test_stop_retry_schedules_uart_on_owning_worker"],
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            return
        self.assertIsNotNone(shutil.which("cc"), "C compiler required")
        code = RETRY_HARNESS.replace("/* PRODUCTION */", "\n".join(extract(name) for name in (
            "deauth_detector_stop_command", "deauth_detector_prepare_stop_retry",
            "deauth_detector_clear_stopped_selection", "deauth_detector_request_stop")))
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "retry.c"
            executable = Path(directory) / "retry"
            source.write_text(code, encoding="utf-8")
            subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                            "-Wno-unused-function", str(source), "-o", str(executable)], check=True)
            output = subprocess.run([str(executable)], capture_output=True, text=True)
            self.assertEqual(output.returncode, 0, output.stderr)
            self.assertIn("Tab5 Stop retry ownership PASS", output.stdout)

    def test_production_parser_and_commands(self):
        if os.name == "nt":
            native = str(Path(__file__).resolve())
            path = "/mnt/" + native[0].lower() + "/" + native[3:].replace("\\", "/")
            result = subprocess.run(["wsl", "--exec", "python3", path,
                                     "DefenseUartContract.test_production_parser_and_commands"],
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            return
        self.assertIsNotNone(shutil.which("cc"), "C compiler required")
        code = HOST_PREFIX + "\n".join(extract(name) for name in (
            "detector_watch_build_named_command", "detector_watch_build_defense_command",
            "defense_uart_field", "defense_uart_number", "defense_uart_pair",
            "defense_uart_suspicion_type", "defense_uart_source_known",
            "deauth_detector_clear_stopped_selection",
            "deauth_detector_process_defense_line")) + HOST_MAIN
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "contract.c"
            executable = Path(directory) / "contract"
            source.write_text(code, encoding="utf-8")
            subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                            "-Wno-format-truncation", str(source), "-o", str(executable)], check=True)
            output = subprocess.run([str(executable)], capture_output=True, text=True)
            self.assertEqual(output.returncode, 0, output.stderr)
            self.assertIn("Tab5 Defense UART contract PASS", output.stdout)


if __name__ == "__main__":
    unittest.main()
