"""Browser acceptance for the replacement of the former V2 detector page.

Rebuild tools/ui_emulator/dist after editing main.c. A stale wasm image cannot
exercise the production parser and must not be reported as a passing test.
"""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
WASM = ROOT / "tools/ui_emulator/dist/emulator.wasm"
SOURCES = (
    ROOT / "main/main.c",
    ROOT / "tools/ui_emulator/runtime/application.c",
    ROOT / "tools/ui_emulator/runtime/detectors.c",
    ROOT / "tools/ui_emulator/runtime/queue2_system_story.c",
    ROOT / "tools/ui_emulator/model/bridge.mjs",
    ROOT / "tools/ui_emulator/model/device.mjs",
    ROOT / "tools/ui_emulator/web/queue2-system.mjs",
)


class DefenseBrowser(unittest.TestCase):
    def setUp(self):
        if not WASM.exists() or WASM.stat().st_mtime < max(p.stat().st_mtime for p in SOURCES):
            self.skipTest("Browser emulator is older than Defense sources; rebuild requires Docker Desktop")
        global browser_session, click_object, click_text, objects
        from emulator_browser import browser_session, click_object, click_text, objects

    @staticmethod
    def labels(page):
        return "\n".join(item["text"] for item in objects(page) if item["text"])

    @staticmethod
    def click_binding(page, name):
        matches = [item for item in objects(page) if name in item["binding"]]
        assert len(matches) == 1, name
        click_object(page, matches[0])

    def test_defense_arm_alert_stop_and_legacy_choice(self):
        with browser_session() as (browser, url):
            page = browser.new_page(viewport={"width": 1440, "height": 1100})
            try:
                page.goto(url)
                page.wait_for_function("globalThis.emulator?.measurements.frames > 2")
                page.evaluate("""() => {
                    globalThis.detectorWrites = [];
                    const write = emulator.device.detectorWrite.bind(emulator.device);
                    emulator.device.detectorWrite = (tab, command) => {
                        detectorWrites.push({tab, command});
                        return write(tab, command);
                    };
                }""")
                click_text(page, "Defence")
                self.assertNotIn("Save CSV", self.labels(page))
                self.assertNotIn("Clear", self.labels(page))
                self.click_binding(page, "deauth_start_btn")
                page.wait_for_function("detectorWrites.some(w => w.command === 'defense start')")
                page.wait_for_function("""() => {
                    emulator.module._emu_inspect();
                    return emulatorObjects.some(o => o.text === 'Defense passive observation');
                }""")
                page.wait_for_function("""() => {
                    emulator.module._emu_inspect();
                    return emulatorObjects.some(o => o.text.includes('Suspicion deauth/deauth_flood'));
                }""")
                self.assertGreater(page.evaluate(
                    "emulator.device.device.detectorStatus('grove').defenseRx"), 0)
                self.assertIn("Suspicion deauth/deauth_flood", self.labels(page))
                live = objects(page)
                activity = [o for o in live if "Recent Defence observations" in o["text"]]
                self.assertEqual(len(activity), 1)
                self.assertIn("ALERT deauth_flood", activity[0]["text"])
                self.assertLess(activity[0]["y"], page.locator("#display").evaluate("c => c.height"))
                self.assertTrue(any("Defence alerts 1" in o["text"] for o in live))
                self.assertFalse(any("CHANNEL / EVENT" in o["text"] for o in live))
                self.click_binding(page, "deauth_stop_btn")
                page.wait_for_function("detectorWrites.some(w => w.command === 'defense stop')")
                page.wait_for_function("""() => {
                    emulator.module._emu_inspect();
                    return emulatorObjects.some(o => o.text === 'Stopped');
                }""")
                click_text(page, "Defense (uncheck for legacy deauth)")
                self.assertIn("Save CSV", self.labels(page))
                self.assertIn("Clear", self.labels(page))
                self.click_binding(page, "deauth_start_btn")
                page.wait_for_function("detectorWrites.some(w => w.command === 'deauth_detector')")
            finally:
                page.close()

    def test_selected_fixture_requires_scan_and_explicit_active_confirmation(self):
        with browser_session() as (browser, url):
            page = browser.new_page(viewport={"width": 1440, "height": 1100})
            try:
                page.goto(url)
                page.wait_for_function("globalThis.emulator?.measurements.frames > 2")
                page.evaluate("""() => {
                    globalThis.detectorWrites = [];
                    const write = emulator.device.detectorWrite.bind(emulator.device);
                    emulator.device.detectorWrite = (tab, command) => {
                        detectorWrites.push({tab, command});
                        return write(tab, command);
                    };
                }""")
                click_text(page, "Defence")
                click_text(page, "Selected networks")
                page.wait_for_function("""() => {
                    emulator.module._emu_inspect();
                    return emulatorObjects.some(o =>
                        o.text === 'Scan complete; choose BSSID and press Start');
                }""")
                rows = [o for o in objects(page)
                        if "deauth_detector_render_networks.checkbox" in o["binding"]]
                self.assertGreater(len(rows), 0)
                click_object(page, {**rows[0], "width": 24})
                click_text(page, "Use selection")
                self.assertIn("Selection ready; press Start", self.labels(page))
                click_text(page, "Active decoy (selected AP only)")
                self.assertIn("Enable active decoy?", self.labels(page))
                click_text(page, "Enable active decoy")
                self.click_binding(page, "deauth_start_btn")
                page.wait_for_function("""() => detectorWrites.some(w =>
                    w.command === 'defense start --only 1 --active')""")
                page.wait_for_function("""() =>
                    emulator.device.device.detectorStatus('grove').defenseTxAccepted === 1""")
                self.assertIn("tx_accepted", self.labels(page))
                self.click_binding(page, "deauth_stop_btn")
                page.wait_for_function("detectorWrites.some(w => w.command === 'defense stop')")
                page.wait_for_function("""() => {
                    emulator.module._emu_inspect();
                    return emulatorObjects.some(o => o.text === 'Stopped') &&
                        emulatorObjects.some(o =>
                            emulator.module.UTF8ToString(emulator.module._emu_binding_id(o.id))
                                .includes('deauth_start_btn') && !(o.state & 0x80));
                }""")
                self.assertNotIn("Save CSV", self.labels(page))
                self.assertNotIn("Clear", self.labels(page))
                active_choice = [o for o in objects(page)
                                 if o["text"] == "Active decoy (selected AP only)"]
                self.assertEqual(len(active_choice), 1)
                self.assertFalse(active_choice[0]["state"] & 1)
                self.click_binding(page, "deauth_start_btn")
                page.wait_for_function("""() => detectorWrites.some(w =>
                    w.command === 'defense start' &&
                    detectorWrites.filter(v => v.command.startsWith('defense start')).length === 2)""")
                page.wait_for_function("""() => {
                    emulator.module._emu_inspect();
                    return emulatorObjects.some(o => o.text === 'Defense passive observation');
                }""")
                self.click_binding(page, "deauth_stop_btn")
                page.wait_for_function("detectorWrites.filter(w => w.command === 'defense stop').length === 2")
            finally:
                page.close()

    def test_all_networks_clears_active_choice_before_start(self):
        with browser_session() as (browser, url):
            page = browser.new_page(viewport={"width": 1440, "height": 1100})
            try:
                page.goto(url)
                page.wait_for_function("globalThis.emulator?.measurements.frames > 2")
                page.evaluate("""() => {
                    globalThis.detectorWrites = [];
                    const write = emulator.device.detectorWrite.bind(emulator.device);
                    emulator.device.detectorWrite = (tab, command) => {
                        detectorWrites.push(command);
                        return write(tab, command);
                    };
                }""")
                click_text(page, "Defence")
                click_text(page, "Selected networks")
                page.wait_for_function("""() => {
                    emulator.module._emu_inspect();
                    return emulatorObjects.some(o =>
                        o.text === 'Scan complete; choose BSSID and press Start');
                }""")
                rows = [o for o in objects(page)
                        if "deauth_detector_render_networks.checkbox" in o["binding"]]
                click_object(page, {**rows[0], "width": 24})
                click_text(page, "Use selection")
                click_text(page, "Active decoy (selected AP only)")
                click_text(page, "Enable active decoy")
                click_text(page, "All networks")
                active_choice = [o for o in objects(page)
                                 if o["text"] == "Active decoy (selected AP only)"]
                self.assertEqual(len(active_choice), 1)
                self.assertFalse(active_choice[0]["state"] & 1)
                self.click_binding(page, "deauth_start_btn")
                page.wait_for_function("detectorWrites.includes('defense start')")
                self.assertFalse(any("--active" in write for write in
                                     page.evaluate("detectorWrites")))
            finally:
                page.close()

    def test_remote_inactive_status_is_reported_in_gui(self):
        with browser_session() as (browser, url):
            page = browser.new_page(viewport={"width": 1440, "height": 1100})
            try:
                page.goto(url)
                page.wait_for_function("globalThis.emulator?.measurements.frames > 2")
                page.evaluate("""() => {
                    globalThis.detectorWrites = [];
                    const write = emulator.device.detectorWrite.bind(emulator.device);
                    emulator.device.detectorWrite = (tab, command) => {
                        detectorWrites.push(command);
                        return write(tab, command);
                    };
                    const read = emulator.device.detectorRead.bind(emulator.device);
                    emulator.device.detectorRead = tab => {
                        const line = read(tab);
                        return line?.startsWith('[DEFENSE] STATUS ')
                            ? line.replace('RUNNING=1', 'RUNNING=0') : line;
                    };
                }""")
                click_text(page, "Defence")
                self.click_binding(page, "deauth_start_btn")
                page.wait_for_function("detectorWrites.includes('defense start')")
                page.wait_for_function("emulator.device.device.detectorStatus('grove').defenseRunning")
                page.evaluate("""() => {
                    for (let i=0; i<130; i++) emulator.module._emu_tick(100);
                }""")
                page.wait_for_function("""() => {
                    emulator.module._emu_inspect();
                    return emulatorObjects.some(o => o.text.includes(
                        'JanOS reports Defense stopped (RUNNING=0)'));
                }""")
                self.assertGreaterEqual(page.evaluate(
                    "detectorWrites.filter(w => w === 'defense status').length"), 2)
            finally:
                page.close()

    def test_stop_retry_after_missing_ack_uses_bound_worker(self):
        with browser_session() as (browser, url):
            page = browser.new_page(viewport={"width": 1440, "height": 1100})
            try:
                page.goto(url)
                page.wait_for_function("globalThis.emulator?.measurements.frames > 2")
                page.evaluate("""() => {
                    globalThis.detectorWrites = [];
                    const write = emulator.device.detectorWrite.bind(emulator.device);
                    emulator.device.detectorWrite = (tab, command) => {
                        detectorWrites.push({tab, command});
                        return write(tab, command);
                    };
                }""")
                click_text(page, "Defence")
                self.click_binding(page, "deauth_start_btn")
                page.wait_for_function("detectorWrites.some(w => w.command === 'defense start')")
                page.wait_for_function("emulator.device.device.detectorStatus('grove').defenseRunning")
                page.evaluate("""() => {
                    const read = emulator.device.detectorRead.bind(emulator.device);
                    globalThis.originalDetectorRead = read;
                    emulator.device.detectorRead = tab => {
                        const line = read(tab);
                        return line?.startsWith('[DEFENSE] STOPPED') ? null : line;
                    };
                }""")
                self.click_binding(page, "deauth_stop_btn")
                page.wait_for_function("detectorWrites.filter(w => w.command === 'defense stop').length === 1")
                page.evaluate("""() => {
                    for (let i=0; i<80; i++) emulator.module._emu_tick(100);
                }""")
                page.wait_for_function("""() => {
                    emulator.module._emu_inspect();
                    return emulatorObjects.some(o => o.text.includes('No stop confirmation'));
                }""")
                page.evaluate("""() => {
                    emulator.device.detectorRead = originalDetectorRead;
                }""")
                self.click_binding(page, "deauth_stop_btn")
                page.wait_for_function("detectorWrites.filter(w => w.command === 'defense stop').length === 2")
                page.wait_for_function("""() => {
                    emulator.module._emu_inspect();
                    return emulatorObjects.some(o => o.text === 'Stopped');
                }""")
            finally:
                page.close()


if __name__ == "__main__":
    unittest.main()
