#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* MODEL */
/* LOGIC */

/* The scanned network catalogue remains a pointer, never a 64-row array in
 * the Tab5 context. Defense adds bounded counters and a last-observation line. */
_Static_assert(sizeof(((detector_watch_session_t *)0)->networks) == sizeof(void *),
               "network catalogue must be separately allocated");
_Static_assert(sizeof(detector_watch_session_t) < 1024,
               "detector session grew beyond the reviewed bounded budget");

static void init(detector_watch_session_t *session,
                 detector_watch_network_t networks[DETECTOR_WATCH_MAX])
{
    memset(session, 0, sizeof(*session));
    memset(networks, 0, DETECTOR_WATCH_MAX * sizeof(*networks));
    session->networks = networks;
    detector_watch_reset(session);
}

static void finish_scan(detector_watch_session_t *session, uint32_t generation)
{
    detector_watch_begin_scan(session, generation);
    assert(detector_watch_ack_scan(session,
        "Background scan started (min: 20 ms, max: 40 ms per channel)"));
    assert(detector_watch_add_network(session, 1, "Office", "00:11:22:33:44:55", 6));
    assert(detector_watch_add_network(session, 2, "Guest", "00:11:22:33:44:66", 11));
    assert(detector_watch_finish_scan(session, "Scan results printed."));
    assert(session->phase == DETECTOR_WATCH_READY && session->scan_complete);
}

static void test_defense_global_and_selected_command_gates(void)
{
    detector_watch_session_t session;
    detector_watch_network_t networks[DETECTOR_WATCH_MAX];
    char command[320];
    init(&session, networks);

    assert(detector_watch_build_defense_command(&session, false, 0, false,
                                                command, sizeof(command)));
    assert(strcmp(command, "defense start") == 0);
    assert(!detector_watch_build_defense_command(&session, false, 0, true,
                                                 command, sizeof(command)));
    assert(!detector_watch_build_defense_command(&session, true, 7, false,
                                                 command, sizeof(command)));
    finish_scan(&session, 7);
    assert(detector_watch_select(&session, 1, true));
    assert(detector_watch_select(&session, 2, true));
    assert(!detector_watch_build_defense_command(&session, true, 8, false,
                                                 command, sizeof(command)));
    assert(detector_watch_build_defense_command(&session, true, 7, false,
                                                command, sizeof(command)));
    assert(strcmp(command, "defense start --only 1 2") == 0);
    assert(detector_watch_build_defense_command(&session, true, 7, true,
                                                command, sizeof(command)));
    assert(strcmp(command, "defense start --only 1 2 --active") == 0);
    detector_watch_begin_scan(&session, 8);
    assert(!detector_watch_build_defense_command(&session, true, 8, true,
                                                 command, sizeof(command)));
}

static void test_legacy_deauth_watch_is_scoped_to_selected_bssid(void)
{
    detector_watch_session_t grove, mbus;
    detector_watch_network_t grove_networks[DETECTOR_WATCH_MAX];
    detector_watch_network_t mbus_networks[DETECTOR_WATCH_MAX];
    char command[320];
    init(&grove, grove_networks);
    init(&mbus, mbus_networks);
    finish_scan(&grove, 3);
    assert(detector_watch_select(&grove, 1, true));
    assert(detector_watch_build_command(&grove, true, 3, command, sizeof(command)));
    assert(strcmp(command, "deauth_detector --only 1") == 0);
    detector_watch_begin_start(&grove, true);
    detector_watch_status_line(&grove,
        "Deauth Detector started - monitoring selected channels for deauth frames...");
    assert(grove.phase == DETECTOR_WATCH_STARTING && !grove.running);
    detector_watch_status_line(&grove,
        "[DETECTOR_WATCH] count=1 ap=1/1 CH=6 BSSID=00:11:22:33:44:55 SSID=Office");
    assert(grove.phase == DETECTOR_WATCH_RUNNING && grove.running &&
           grove.watch_verified);
    assert(detector_watch_accept_event(&grove, "00:11:22:33:44:55"));
    assert(!detector_watch_accept_event(&grove, "00:11:22:33:44:66"));
    assert(!mbus.running && !detector_watch_accept_event(&mbus,
                                                          "00:11:22:33:44:55"));
}

static void test_legacy_stop_requires_global_ack(void)
{
    detector_watch_session_t session;
    detector_watch_network_t networks[DETECTOR_WATCH_MAX];
    init(&session, networks);
    assert(detector_watch_build_command(&session, false, 0,
                                        (char[64]){0}, 64));
    detector_watch_begin_start(&session, false);
    detector_watch_status_line(&session,
        "Deauth Detector started - scanning all channels for deauth frames...");
    assert(session.running);
    detector_watch_begin_stop(&session);
    detector_watch_status_line(&session, "Deauth Detector stopped.");
    assert(session.phase == DETECTOR_WATCH_STOPPING && session.remote_state_unknown);
    detector_watch_status_line(&session, "I JanOS: All operations stopped.");
    assert(session.phase == DETECTOR_WATCH_STOPPED && !session.running &&
           !session.remote_state_unknown);
}

int main(void)
{
    test_defense_global_and_selected_command_gates();
    test_legacy_deauth_watch_is_scoped_to_selected_bssid();
    test_legacy_stop_requires_global_ack();
    puts("detector watch command, selected BSSID and global stop assertions passed");
    return 0;
}
