"""Cheap checks for a fresh contributor checkout. No model or OS dependency."""

import json
from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class ContributorContext(unittest.TestCase):
    def test_entry_points_and_local_links(self):
        self.assertIn("@AGENTS.md", read("CLAUDE.md").splitlines())
        for page in ("AGENTS.md", "CLAUDE.md", "CONTRIBUTING.md", "docs/GameContext.md",
                     "tools/balance/README.md"):
            for path in re.findall(r"\]\(([^)#\s]+)", read(page)):
                if "://" not in path:
                    target = ((ROOT / page).parent / path).resolve()
                    self.assertTrue(target.is_relative_to(ROOT) and target.is_file(), (page, path))

    def test_context_and_title_menu_follow_source(self):
        version = re.search(r"project\(Motherland VERSION ([\d.]+)", read("CMakeLists.txt"))[1]
        menu = re.search(r'\{"([\d.]+)","', read("src/changelog.inl"))[1]
        self.assertEqual(version, menu)
        self.assertIn(version, read("docs/GameContext.md").splitlines()[2])
        self.assertIn(version, read("README.md"))

    def test_local_profiles_have_build_and_test_commands(self):
        presets = json.loads(read("CMakePresets.json"))
        names = {"desktop", "internet", "rules"}
        for field in ("configurePresets", "buildPresets", "testPresets"):
            self.assertTrue(names <= {p["name"] for p in presets[field]})
        config = {p["name"]: p["cacheVariables"] for p in presets["configurePresets"]}
        self.assertTrue(config["rules"]["MOTHERLAND_SERVER_ONLY"])
        self.assertFalse(config["desktop"]["MOTHERLAND_INTERNET"])
        self.assertTrue(config["internet"]["MOTHERLAND_INTERNET"])


if __name__ == "__main__":
    unittest.main()
