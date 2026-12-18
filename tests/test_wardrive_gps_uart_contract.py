"""Static regression checks for the Tab5 <-> JanOS Wardrive GPS contract."""

from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "main" / "main.c").read_text(encoding="utf-8")


class WardriveGpsUartContractTests(unittest.TestCase):
    def test_direct_rf_cap_is_distinct_from_external_cap_feed(self):
        self.assertIn('"m5\\natgm\\nexternal/tab5\\ncap\\nrf_cap"', SOURCE)
        self.assertIn('case 3: return "cap";', SOURCE)
        self.assertIn('case 4: return "rf_cap";', SOURCE)
        self.assertIn('strstr(resp, "RFCap")', SOURCE)

    def test_debug_and_wardrive_emit_filtered_gps_rx_diagnostics(self):
        self.assertIn('[%s][GPS DEBUG RX] %s', SOURCE)
        self.assertIn('[%s][WARDRIVE RX] %s', SOURCE)
        self.assertIn('[%s][GPS CONFIG RX]', SOURCE)
        self.assertIn('if (strstr(line, "GGA") != NULL) return true;', SOURCE)
        self.assertIn("if (strchr(line, '$') != NULL) return false;", SOURCE)

    def test_rejected_start_does_not_leave_waiting_overlay_active(self):
        self.assertIn('strstr(line, "Cannot start wardrive promisc")', SOURCE)
        self.assertIn('strstr(line, "Failed to initialize GPS UART")', SOURCE)
        self.assertIn('"Wardrive start failed: %.160s"', SOURCE)
        self.assertIn('ctx->wardrive_monitoring = false;', SOURCE)

    def test_wardrive_waits_for_gps_debug_reader_to_exit(self):
        self.assertIn('if (ctx->wardrive_gps_debug_running || ctx->wardrive_gps_debug_task)', SOURCE)
        self.assertIn('Wait for GPS Debug to stop before starting Wardrive', SOURCE)


if __name__ == "__main__":
    unittest.main()
