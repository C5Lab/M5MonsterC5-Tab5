"""Browser terminal parity smoke test for the native LVGL emulator slice."""

import re
import unittest

from emulator_browser import browser_session, objects


class Tab5CliBrowser(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.session = browser_session()
        cls.browser, cls.url = cls.session.__enter__()

    @classmethod
    def tearDownClass(cls):
        cls.session.__exit__(None, None, None)

    def setUp(self):
        self.context = self.browser.new_context(viewport={"width": 1440, "height": 1000})
        self.addCleanup(self.context.close)
        self.page = self.context.new_page()
        self.errors = []
        self.page.on("pageerror", lambda error: self.errors.append(str(error)))
        self.page.goto(self.url)
        self.page.wait_for_function("globalThis.emulator?.measurements.frames > 2")
        self.page.locator(".cli-panel summary").click()

    def tearDown(self):
        self.assertEqual(self.errors, [])
        self.assertEqual(self.page.evaluate("globalThis.emulatorModelErrors"), [])

    def command(self, line):
        before = self.page.locator("#cli-output").inner_text()
        self.page.locator("#cli-input").fill(line)
        self.page.locator("#cli-form button").click()
        after = self.page.locator("#cli-output").inner_text()
        self.assertTrue(after.startswith(before), (line, before, after))
        return after[len(before):]

    def test_settings_navigation_and_local_value(self):
        self.assertIn("tab5 tabs", self.command("tab5 help"))
        self.assertIn("selected INTERNAL", self.command("tab5 use internal"))
        self.assertIn("TILE=33 AVAILABLE=1 NAME=Settings", self.command("tab5 tiles"))
        self.assertIn("tile action dispatched", self.command("tab5 open 33"))
        self.assertTrue(any("Screen\nBrightness" in item["text"] for item in objects(self.page)))
        controls = self.command("tab5 controls")
        tile = re.search(r"(\d+:\d+) TYPE=button ENABLED=1 LABEL=Screen Brightness", controls)
        self.assertIsNotNone(tile, controls)
        self.assertIn("ACTION dispatched", self.command(f"tab5 click {tile.group(1)}"))
        controls = self.command("tab5 controls")
        slider = re.search(r"(\d+:\d+) TYPE=slider ENABLED=1", controls)
        self.assertIsNotNone(slider, controls)
        handle = slider.group(1)
        self.assertIn("CONTROL TYPE=slider", self.command(f"tab5 describe {handle}"))
        value = re.search(r"VALUE TYPE=slider DATA=(\d+)", self.command(f"tab5 get {handle}"))
        self.assertIsNotNone(value)
        self.assertIn("SET dispatched", self.command(f"tab5 set {handle} {value.group(1)}"))
        self.assertIn("ERROR stale control", self.command(f"tab5 get {handle}"))
        self.assertIn("back dispatched", self.command("tab5 back"))

    def test_unavailable_transport_and_bad_handle(self):
        self.assertIn("USB unavailable", self.command("tab5 use usb"))
        self.assertIn("ERROR stale control", self.command("tab5 get 999:1"))

    def test_password_field_is_redacted_and_rejected(self):
        self.command("tab5 use internal")
        self.command("tab5 open 33")
        settings = self.command("tab5 controls")
        ota = re.search(r"(\d+:\d+) TYPE=button ENABLED=1 LABEL=Monster OTA", settings)
        self.assertIsNotNone(ota, settings)
        self.command(f"tab5 click {ota.group(1)}")
        controls = self.command("tab5 controls")
        password = re.search(r"(\d+:\d+) TYPE=text ENABLED=1 LABEL=password", controls)
        self.assertIsNotNone(password, controls)
        handle = password.group(1)
        self.assertIn("DATA=<secret>", self.command(f"tab5 get {handle}"))
        self.assertIn("requires no-echo input", self.command(f"tab5 set {handle} example-value"))
        self.assertNotIn("example-value", self.page.locator("#cli-output").inner_text())
        self.assertIn("SECRET_INPUT", self.command(f"tab5 secret {handle}"))
        self.page.locator("#cli-secret-input").fill("example-value")
        self.page.locator("#cli-secret-form button[type=submit]").click()
        transcript = self.page.locator("#cli-output").inner_text()
        self.assertIn("SET dispatched", transcript)
        self.assertIn("DATA=<secret>", transcript)
        self.assertNotIn("example-value", transcript)

    def test_scan_setup_rejects_out_of_range_without_changing_value(self):
        self.command("tab5 use internal")
        self.command("tab5 open 33")
        settings = self.command("tab5 controls")
        setup = re.search(r"(\d+:\d+) TYPE=button ENABLED=1 LABEL=Scan Setup", settings)
        self.assertIsNotNone(setup, settings)
        self.command(f"tab5 click {setup.group(1)}")
        controls = self.command("tab5 controls")
        spinbox = re.search(r"(\d+:\d+) TYPE=spinbox ENABLED=1", controls)
        self.assertIsNotNone(spinbox, controls)
        handle = spinbox.group(1)
        before = self.command(f"tab5 get {handle}")
        self.assertRegex(before, r"VALUE TYPE=spinbox DATA=\d+ RANGE=\d+\.\.\d+")
        self.assertIn("ERROR invalid value", self.command(f"tab5 set {handle} 2147483647"))
        self.assertEqual(self.command(f"tab5 get {handle}"), before)

    def test_all_top_level_tiles_open_in_offline_emulator(self):
        # Discovery and navigation only. No simulated Start button is pressed.
        for tab, ids in ((2, range(1, 14)), (3, range(32, 35))):
            for tile_id in ids:
                self.page.evaluate("(tab)=>emulator.module._emu_show(0,tab)", tab)
                self.page.evaluate("for(let i=0;i<5;i++)emulator.module._emu_tick(100)")
                opened = self.command(f"tab5 open {tile_id}")
                self.assertIn("tile action dispatched", opened, (tab, tile_id, opened))
                listing = self.command("tab5 controls")
                match = re.search(r"COUNT=(\d+) TRUNCATED=(\d+)", listing)
                self.assertIsNotNone(match, (tab, tile_id, listing))
                self.assertGreater(int(match.group(1)), 0, (tab, tile_id, listing))
                self.assertEqual(match.group(2), "0", (tab, tile_id, listing))


if __name__ == "__main__":
    unittest.main()
