"""Browser terminal parity smoke test for the native LVGL emulator slice."""

import re
import unittest

from emulator_browser import browser_session, objects, click_text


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
        self.assertIn("PATH=settings KIND=tile", self.command("tab5 catalog"))
        self.assertIn("KIND=tile ID=33", self.command("tab5 describe settings"))
        self.assertIn("KIND=route", self.command("tab5 describe settings.brightness.open"))
        self.assertIn("tile action dispatched", self.command("tab5 open settings"))
        self.assertTrue(any("Screen\nBrightness" in item["text"] for item in objects(self.page)))
        controls = self.command("tab5 controls")
        tile = re.search(r"(\d+:\d+) TYPE=button ENABLED=1 LABEL=Screen Brightness", controls)
        self.assertIsNotNone(tile, controls)
        self.assertIn("raw mutation unavailable", self.command(f"tab5 click {tile.group(1)}"))
        self.assertIn("local-gui-opened", self.command("tab5 run settings.brightness.open"))
        controls = self.command("tab5 controls")
        slider = re.search(r"(\d+:\d+) TYPE=slider ENABLED=1", controls)
        self.assertIsNotNone(slider, controls)
        handle = slider.group(1)
        self.assertIn("CONTROL TYPE=slider", self.command(f"tab5 describe {handle}"))
        value = re.search(r"VALUE TYPE=slider DATA=(\d+)", self.command(f"tab5 get {handle}"))
        self.assertIsNotNone(value)
        self.assertIn("raw mutation unavailable", self.command(f"tab5 set {handle} {value.group(1)}"))
        self.assertIn("REASON=invalid-value", self.command("tab5 set settings.brightness 101"))
        self.assertIn("local-gui-updated", self.command(f"tab5 set settings.brightness {value.group(1)}"))
        self.assertIn(f"VALUE={value.group(1)}", self.command("tab5 get settings.brightness"))
        self.assertIn("ERROR stale control", self.command(f"tab5 get {handle}"))
        self.assertIn("back dispatched", self.command("tab5 back"))

    def test_timeout_and_lock_values_use_named_popup_controls(self):
        for path, route, invalid in (("settings.screen-timeout", "screen-timeout", "5"),
                                     ("settings.screen-lock", "screen-lock", "2"),
                                     ("settings.screen-lock.auto", "screen-lock", "2"),
                                     ("settings.rotation", "rotation", "4")):
            self.page.reload()
            self.page.wait_for_function("globalThis.emulator?.measurements.frames > 2")
            self.page.locator(".cli-panel summary").click()
            self.command("tab5 use internal")
            self.command("tab5 open settings")
            before = re.search(r"VALUE=(\d+)", self.command(f"tab5 get {path}"))
            self.assertIsNotNone(before)
            self.assertIn("local-gui-opened", self.command(f"tab5 run settings.{route}.open"))
            alternative = "1" if before.group(1) == "0" else "0"
            self.assertIn("local-gui-updated", self.command(f"tab5 set {path} {alternative}"))
            self.assertIn(f"VALUE={alternative}", self.command(f"tab5 get {path}"))
            self.assertIn("local-gui-updated", self.command(f"tab5 set {path} {before.group(1)}"))
            self.assertIn(f"VALUE={before.group(1)}", self.command(f"tab5 get {path}"))
            self.assertIn("ERROR", self.command(f"tab5 set {path} {invalid}"))
            self.assertIn(f"VALUE={before.group(1)}", self.command(f"tab5 get {path}"))

    def test_theme_values_use_named_popup_controls(self):
        for path, invalid in (("settings.theme.dark", "2"),
                              ("settings.theme.dashboard", "2"),
                              ("settings.theme.boot-sound", "4"),
                              ("settings.theme.alert-sound", "2")):
            self.page.reload()
            self.page.wait_for_function("globalThis.emulator?.measurements.frames > 2")
            self.page.locator(".cli-panel summary").click()
            self.command("tab5 use internal")
            self.command("tab5 open settings")
            before = re.search(r"VALUE=(\d+)", self.command(f"tab5 get {path}"))
            self.assertIsNotNone(before)
            self.assertIn("local-gui-opened", self.command("tab5 run settings.theme.open"))
            alternative = "1" if before.group(1) == "0" else "0"
            self.assertIn("local-gui-updated", self.command(f"tab5 set {path} {alternative}"))
            self.assertIn(f"VALUE={alternative}", self.command(f"tab5 get {path}"))
            if path == "settings.theme.dark":
                self.assertIn("local-gui-opened", self.command("tab5 run settings.theme.open"))
            self.assertIn("local-gui-updated", self.command(f"tab5 set {path} {before.group(1)}"))
            self.assertIn(f"VALUE={before.group(1)}", self.command(f"tab5 get {path}"))
            self.assertIn("ERROR", self.command(f"tab5 set {path} {invalid}"))

    def test_unavailable_transport_and_bad_handle(self):
        self.assertIn("USB unavailable", self.command("tab5 use usb"))
        self.assertIn("ERROR stale control", self.command("tab5 get 999:1"))

    def test_all_settings_subtiles_have_named_routes(self):
        routes = ["tool-order", "scan-setup", "wifi-mac", "red-team",
                  "screen-timeout", "brightness", "rotation", "theme",
                  "time", "screen-lock", "ota", "sd-admin", "transfer-speed"]
        for route in routes:
            self.page.reload()
            self.page.wait_for_function("globalThis.emulator?.measurements.frames > 2")
            self.page.locator(".cli-panel summary").click()
            self.command("tab5 use internal")
            self.command("tab5 open settings")
            self.assertIn("KIND=route", self.command(f"tab5 describe settings.{route}.open"))
            result = self.command(f"tab5 run settings.{route}.open")
            self.assertIn("local-gui-opened", result, (route, result))

    def test_global_wifi_and_compromised_routes_do_not_start_actions(self):
        groups = [
            ("global-wifi", ["blackout", "handshaker", "portal", "snifferdog",
                             "beacon-spam", "gitm"]),
            ("compromised-data", ["evil-twin-passwords", "portal-data",
                                  "handshakes", "espshark", "wardrive-files"]),
        ]
        for owner, routes in groups:
            for route in routes:
                self.page.reload()
                self.page.wait_for_function("globalThis.emulator?.measurements.frames > 2")
                self.page.locator(".cli-panel summary").click()
                self.page.evaluate("emulator.module._emu_show(0,2)")
                self.assertIn("tile action dispatched", self.command(f"tab5 open {owner}"))
                self.assertIn("KIND=route", self.command(f"tab5 describe {owner}.{route}.open"))
                result = self.command(f"tab5 run {owner}.{route}.open")
                self.assertIn("local-gui-dispatched", result, (owner, route, result))
                self.assertIsNone(self.page.evaluate("emulator.device.snapshot(2).active"))
        self.page.reload()
        self.page.wait_for_function("globalThis.emulator?.measurements.frames > 2")
        self.page.locator(".cli-panel summary").click()
        self.page.evaluate("emulator.module._emu_show(0,2)")
        self.command("tab5 open global-wifi")
        self.assertIn("KIND=route", self.command("tab5 describe global-wifi.beacon-spam.ssids.open"))
        self.assertIn("local-gui-dispatched", self.command("tab5 run global-wifi.beacon-spam.open"))
        self.assertIn("local-gui-dispatched", self.command("tab5 run global-wifi.beacon-spam.ssids.open"))
        self.assertIn("unknown-semantic-action", self.command("tab5 run global-wifi.beacon-spam.start"))
        self.assertIsNone(self.page.evaluate("emulator.device.snapshot(2).active"))

    def test_bluetooth_nested_routes_require_explicit_operation_contract(self):
        self.page.evaluate("emulator.module._emu_show(0,2)")
        self.assertIn("tile action dispatched", self.command("tab5 open bluetooth"))
        for path in ("bluetooth.airtag.open", "bluetooth.scan.open",
                     "bluetooth.jammer.open"):
            self.assertIn("unknown-semantic-action", self.command(f"tab5 run {path}"))

    def test_password_field_is_redacted_and_rejected(self):
        self.command("tab5 use internal")
        self.command("tab5 open 33")
        settings = self.command("tab5 controls")
        ota = re.search(r"(\d+:\d+) TYPE=button ENABLED=1 LABEL=Monster OTA", settings)
        self.assertIsNotNone(ota, settings)
        self.assertIn("raw mutation unavailable", self.command(f"tab5 click {ota.group(1)}"))
        click_text(self.page, "Monster\nOTA", contains=True)
        controls = self.command("tab5 controls")
        password = re.search(r"(\d+:\d+) TYPE=text ENABLED=1 LABEL=password", controls)
        self.assertIsNotNone(password, controls)
        handle = password.group(1)
        self.assertIn("DATA=<secret>", self.command(f"tab5 get {handle}"))
        self.assertIn("raw mutation unavailable", self.command(f"tab5 set {handle} example-value"))
        self.assertNotIn("example-value", self.page.locator("#cli-output").inner_text())
        self.assertIn("raw mutation unavailable", self.command(f"tab5 secret {handle}"))
        transcript = self.page.locator("#cli-output").inner_text()
        self.assertIn("DATA=<secret>", transcript)
        self.assertNotIn("example-value", transcript)

    def test_scan_setup_rejects_raw_mutation_without_changing_value(self):
        self.command("tab5 use internal")
        self.command("tab5 open 33")
        settings = self.command("tab5 controls")
        setup = re.search(r"(\d+:\d+) TYPE=button ENABLED=1 LABEL=Scan Setup", settings)
        self.assertIsNotNone(setup, settings)
        self.assertIn("raw mutation unavailable", self.command(f"tab5 click {setup.group(1)}"))
        click_text(self.page, "Scan\nSetup", contains=True)
        controls = self.command("tab5 controls")
        spinbox = re.search(r"(\d+:\d+) TYPE=spinbox ENABLED=1", controls)
        self.assertIsNotNone(spinbox, controls)
        handle = spinbox.group(1)
        before = self.command(f"tab5 get {handle}")
        self.assertRegex(before, r"VALUE TYPE=spinbox DATA=\d+ RANGE=\d+\.\.\d+")
        self.assertIn("raw mutation unavailable", self.command(f"tab5 set {handle} 2147483647"))
        self.assertEqual(self.command(f"tab5 get {handle}"), before)

    def test_all_top_level_tiles_open_in_offline_emulator(self):
        # Discovery and navigation only. No simulated Start button is pressed.
        catalog = self.command("tab5 catalog")
        paths = {int(tile_id): path for path, tile_id in
                 re.findall(r"PATH=([a-z0-9.-]+) KIND=tile ID=(\d+)", catalog)}
        for tab, ids in ((2, range(1, 14)), (3, range(32, 35))):
            for tile_id in ids:
                self.page.reload()
                self.page.wait_for_function("globalThis.emulator?.measurements.frames > 2")
                self.page.locator(".cli-panel summary").click()
                self.assertIn(tile_id, paths)
                self.assertIn(f"KIND=tile ID={tile_id}",
                              self.command(f"tab5 describe {paths[tile_id]}"))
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
