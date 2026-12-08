"""Regression guard for Android startup request-code routing (no game files needed)."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
JAVA = ROOT / "android/app/src/main/java/com/dsrnative/app"

class StartupImportPolicyTest(unittest.TestCase):
    def test_request_codes_are_unique(self):
        names = ["GameActivity", "SettingsMenu", "KeepAliveService", "ReforgedUpdater"]
        seen = {}
        for name in names:
            source = (JAVA / (name + ".java")).read_text(encoding="utf-8")
            matches = re.findall(r"\b(REQ_[A-Z_]+)\s*=\s*(\d+)", source)
            self.assertTrue(matches, name)
            for symbol, number in matches:
                self.assertNotIn(number, seen, f"{name}.{symbol} conflicts with {seen.get(number)}")
                seen[number] = f"{name}.{symbol}"
        self.assertGreaterEqual(len(seen), 11)

    def test_startup_results_are_dispatched_first(self):
        source = (JAVA / "GameActivity.java").read_text(encoding="utf-8")
        start = source.index("protected void onActivityResult(")
        end = source.index("// ---- dialogs over", start)
        dispatch = source[start:end]
        delegate = dispatch.index("SettingsMenu.onActivityResult(")
        for symbol in ("REQ_GAME_PACKAGE", "REQ_KEYS", "REQ_GAME_FOLDER"):
            self.assertLess(dispatch.index("requestCode " + ("!= " if symbol == "REQ_GAME_FOLDER" else "== ") + symbol), delegate)

if __name__ == "__main__":
    unittest.main()
