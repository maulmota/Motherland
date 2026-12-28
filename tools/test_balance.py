"""The two balance summaries must compose without private study metadata."""

import csv
import itertools
from pathlib import Path
import tempfile
import unittest

import critical_balance as pressure
import route_balance as routes


class BalanceTests(unittest.TestCase):
    def test_tier_output_is_valid_route_input(self):
        with tempfile.TemporaryDirectory() as tmp:
            tiers = Path(tmp) / "tiers.csv"
            study = Path(tmp) / "study.csv"
            with tiers.open("w", newline="") as f:
                writer = csv.writer(f)
                writer.writerow("run hero alt difficulty depth result items".split())
                for hero, kit, tier in itertools.product(pressure.HEROES, (0, 1), pressure.TIERS):
                    writer.writerow([24017, hero, kit, tier, 1, "clear", 3])
            with study.open("w", newline="") as f:
                writer = csv.writer(f)
                writer.writerow("run hero alt route depth result skipped liveTicks items".split())
                for hero, kit, route in itertools.product(pressure.HEROES, (0, 1), routes.SKIPS):
                    writer.writerow([24017, hero, kit, route, 1, "clear", routes.SKIPS[route], 600, 3])

            baseline = pressure.summarize([tiers], 1)
            self.assertEqual(routes.summarize([study], baseline)["starts"], 56)
            baseline["source"] = "test revision"
            self.assertEqual(routes.summarize([study], baseline)["source"], "test revision")
            # Comparing against the wrong control must still fail.
            baseline["tiers"][-1]["heroes"]["Mote"][0] = 0
            with self.assertRaisesRegex(ValueError, "Untargeted"):
                routes.summarize([study], baseline)


if __name__ == "__main__":
    unittest.main()
