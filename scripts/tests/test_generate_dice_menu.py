"""The built-in menu and its saved keys come from the committed manifest."""
import json
from pathlib import Path
import shutil
import sys
import tempfile
import unittest
from unittest import mock

from scripts import generate_dice_menu as menu_cli
from scripts.generate_dice_menu import generate

ROOT = Path(__file__).resolve().parents[2]


class DiceMenuTest(unittest.TestCase):
    def test_generated_files_match_menu_and_migration(self):
        with mock.patch.object(sys, "argv", ["generate_dice_menu.py", "--check"]):
            menu_cli.main()

    def test_cli_generates_checks_and_rejects_a_stale_file(self):
        with tempfile.TemporaryDirectory() as folder:
            sandbox = Path(folder)
            source = sandbox / "lib/core/src"
            source.mkdir(parents=True)
            (sandbox / "data").mkdir()
            for name in ("dice-menu.json", "dice-legacy-selection.json"):
                shutil.copyfile(ROOT / "data" / name, sandbox / "data" / name)
            with mock.patch.object(menu_cli, "ROOT", sandbox):
                with mock.patch.object(sys, "argv", ["generate_dice_menu.py"]):
                    menu_cli.main()
                with mock.patch.object(sys, "argv", ["generate_dice_menu.py", "--check"]):
                    menu_cli.main()
                    target = source / "dice_menu.h"
                    target.write_text("stale")
                    with self.assertRaisesRegex(SystemExit, "needs to be regenerated"):
                        menu_cli.main()
                    target.unlink()
                    with self.assertRaisesRegex(SystemExit, "needs to be regenerated"):
                        menu_cli.main()

    def test_reordering_groups_and_styles_preserves_style_ids(self):
        menu = json.loads((ROOT / "data/dice-menu.json").read_text())
        legacy = json.loads((ROOT / "data/dice-legacy-selection.json").read_text())
        reordered = {group: list(reversed(styles)) for group, styles in reversed(list(menu.items()))}
        header = generate(menu, legacy)["dice_menu.h"]
        reordered_header = generate(reordered, legacy)["dice_menu.h"]
        self.assertEqual(set(header.splitlines()), set(reordered_header.splitlines()))
        self.assertIn("Style2StepGarage = 0xee19", header)

    def test_ambiguous_style_names_are_refused(self):
        with self.assertRaisesRegex(ValueError, "duplicate saved selection key"):
            generate({"Example": ["One"], "Another": ["One"]}, {})

    def test_id_collisions_and_zero_are_refused(self):
        with mock.patch.object(menu_cli.binascii, "crc_hqx", return_value=1):
            with self.assertRaisesRegex(ValueError, "duplicate saved selection key"):
                generate({"Example": ["One", "Two"]}, {})
        with mock.patch.object(menu_cli.binascii, "crc_hqx", return_value=0):
            with self.assertRaisesRegex(ValueError, "duplicate saved selection key"):
                generate({"Example": ["One"]}, {})


if __name__ == "__main__":
    unittest.main()
