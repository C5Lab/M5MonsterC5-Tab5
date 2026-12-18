"""Regression contract for hardware-accelerated 270-degree display rotation."""

from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "components" / "espressif__esp_lvgl_port" / "src" /
          "lvgl9" / "esp_lvgl_port_disp.c").read_text(encoding="utf-8")


class Rotation270PpaContractTests(unittest.TestCase):
    def test_270_degree_flush_uses_ppa_instead_of_cpu_rotation(self):
        branch = re.search(
            r"else if \(disp_ctx->current_rotation == LV_DISPLAY_ROTATION_270\) \{"
            r"(?P<body>.*?)\n\s*\}",
            SOURCE,
            re.DOTALL,
        )
        self.assertIsNotNone(branch)
        body = branch.group("body")
        self.assertIn("rotate_copy_pixel", body)
        self.assertRegex(body, r"offsety2 - offsety1 \+ 1,\s*90\s*\);")
        self.assertNotIn("lv_draw_sw_rotate", body)


if __name__ == "__main__":
    unittest.main()
