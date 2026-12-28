"""Synthetic RunHistory tests. No local profile, game process or network needed."""

from contextlib import redirect_stderr, redirect_stdout
import importlib.util
import io
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch


spec = importlib.util.spec_from_file_location("history", Path(__file__).with_name("run_history.py"))
history = importlib.util.module_from_spec(spec)
spec.loader.exec_module(history)


def segment(**changes):
    data = dict(sector=1, kind="street", boss="", result="cleared", ticks=1500, kills=33,
                teamKills=33, peak=45, humans=1, bots=0, hpIn=100, hpOut=42, maxHp=100,
                lowTicks=120, lostHp=80, gainedHp=22, heals=1, downs=0, revives=0, hitsTaken=3,
                swings=10, dashes=4, casts=2, ultimates=1, sparks=1, firebursts=0, rifts=0,
                avgPingMs=0, peakPingMs=0)
    data.update(changes)
    return data


def hand(**changes):
    data = dict(sector=1, offers=["Rivet", "Teeth", "Echo"], picked="Rivet", rank=2, redrawn=False)
    data.update(changes)
    return data


def record(number=1, **changes):
    data = dict(schema=1, run=f"{number:032x}", build="0.6.4", compat="c3deead7",
                startedUTC="2026-12-28T03:24:00Z", source="human", role="solo",
                humans=1, bots=0, resumes=0, partial=False, depth=1, seed=24017, runSeed=24017,
                district="Ashfall", difficulty="INSANE", hero="Rook", weapon="Bulwark",
                altMobility=False, altUltimate=False, outcome="defeat", siege=False, ticks=7800,
                kills=144, teamKills=144, ranks={"Rivet": 2}, reactor=1, risk="None",
                mutation="Scissor", fused=False, scrap=0, segments=[segment()], drafts=[hand()])
    data.update(changes)
    return data


def filename(row):
    return f"run-{row['run']}-d{row['depth']}.json"


class History(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.folder = self.root / "RunHistory"
        self.folder.mkdir()

    def put(self, row, name=None):
        path = self.folder / (name or filename(row))
        path.write_text(json.dumps(row), encoding="utf-8")
        return path

    def cli(self, *options):
        out = io.StringIO()
        with redirect_stdout(out):
            history.main(["--dir", str(self.folder), *options])
        return out.getvalue()

    def report(self, *options):
        return json.loads(self.cli("--json", *options))

    def test_clock_and_salvage(self):
        self.put(record(build="0.6.5", hero="Mote", difficulty="INSANE III", runTicks=8900,
                        entryItems=2, lootFocus="Tempo", items={"Razor Foil": 5, "Spare Husk": 1}, skippedSectors=4,
                        roadTicks=99, roadKills=8, roadDefeat=False, roadPeak=7,
                        segments=[segment(result="skipped", itemsIn=2, itemsOut=5, threat=2),
                                  segment(kind="boss", sector=5, result="defeat")]))
        report = self.report()
        self.assertEqual(report["recent"][0]["districts"][0]["items"]["Razor Foil"], 5)
        self.assertEqual(len(report["groups"][0]["sectors"]), 1)
        self.assertEqual(report["groups"][0]["salvage"]["earned"], 4)
        self.assertEqual(report["groups"][0]["salvage"]["earlyCalls"], 1)
        self.assertIn("Spare Husk x1", self.cli())
        self.assertIn("Focus Tempo", self.cli())
        self.put(record(2, items={"bad/field": 3}))
        self.assertEqual(self.report()["skipped"]["malformed"], 1)

    def test_default_roots_and_missing_profile_are_read_only(self):
        env = {"HOME": str(self.root), "LOCALAPPDATA": str(self.root / "local"),
               "XDG_DATA_HOME": str(self.root / "xdg")}
        for platform, subdir in (("win32", "local"), ("darwin", "Library/Application Support"),
                                 ("linux", "xdg"), ("linux", ".local/share")):
            if subdir == ".local/share":
                env.pop("XDG_DATA_HOME")
            with self.subTest(subdir=subdir), patch.object(sys, "platform", platform), \
                    patch.dict(os.environ, env, clear=True), redirect_stdout(io.StringIO()) as out:
                directory = self.root / subdir / "Motherland" / "RunHistory"
                self.assertEqual(history.default_directory(), directory)
                history.main(["--json"])
                self.assertEqual(json.loads(out.getvalue())["runs"], 0)
                self.assertFalse(directory.parent.exists())

    def test_default_reads_only_the_synthetic_profile(self):
        with patch.dict(os.environ, {"HOME": str(self.root)}, clear=True), patch.object(sys, "platform", "linux"):
            self.folder = history.default_directory()
            self.folder.mkdir(parents=True)
            path = self.put(record())
            before = path.read_bytes(), path.stat().st_mtime_ns
            with redirect_stdout(io.StringIO()) as out:
                history.main(["--json"])
            self.assertEqual(json.loads(out.getvalue())["districts"], 1)
            self.assertEqual(list(self.folder.iterdir()), [path])
            self.assertEqual((path.read_bytes(), path.stat().st_mtime_ns), before)

    def test_runs_districts_recency_and_filters(self):
        self.put(record(1, depth=2, seed=96, district="Glass Reach", startedUTC="2026-12-28T04:00:00Z"))
        self.put(record(1, outcome="cleared"))
        self.put(record(2, hero="Sable", weapon="Ambush", startedUTC="2026-12-28T03:50:00Z"))
        report = self.report()
        self.assertEqual((report["runs"], report["starts"], report["districts"]), (2, 2, 3))
        self.assertEqual(len(report["recent"]), 1)
        first = report["recent"][0]
        self.assertEqual([r["depth"] for r in first["districts"]], [1, 2])
        self.assertEqual(len(self.report("--recent", "5")["recent"]), 2)
        deep = self.report("--depth", "2", "--hero", "rook", "--weapon", "bulwark", "--recent", "0",
                           "--district", "GLASS REACH", "--difficulty", "insane", "--mode", "solo",
                           "--compat", "C3DEEAD7", "--build", "0.6.4")
        self.assertEqual((deep["runs"], deep["starts"], deep["districts"], deep["recent"]), (1, 0, 1, []))
        self.assertEqual(self.report("--build", "0.6.3")["groups"], [])

    def test_do_not_pool_patches_modes_tiers_or_depths(self):
        cases = [dict(), dict(role="host"), dict(role="guest", humans=2), dict(role="host", humans=3),
                 dict(bots=2), dict(humans=2, bots=1, role="host"), dict(compat="ffff1234"),
                 dict(build="0.6.5"), dict(difficulty="Story"), dict(depth=2)]
        for i, values in enumerate(cases):
            self.put(record(i, **values))
        self.put(record(100, source="pilot"))
        self.put(record(101, source="bot"))
        report = self.report()
        self.assertEqual(report["skipped"], {"nonHuman": 2})
        self.assertEqual(len(report["groups"]), 8)
        for mode, count in (("solo", 6), ("coop", 2), ("bots", 1), ("mixed", 1)):
            self.assertEqual(self.report("--mode", mode)["districts"], count)
        self.assertEqual(self.report("--mode", "coop")["groups"][0]["defeats"], 2)

    def test_only_finished_uninterrupted_districts_supply_balance_stats(self):
        self.put(record(1, outcome="cleared"))
        self.put(record(2, outcome="defeat"))
        exits = ("in_progress", "disconnected", "abandoned", "restarted", "exit")
        for i, outcome in enumerate(exits, 3):
            self.put(record(i, outcome=outcome))
        self.put(record(8, outcome="cleared", partial=True))
        self.put(record(9, resumes=1))
        report = self.report()
        self.assertEqual(report["excluded"], dict.fromkeys(exits, 1) | {"partial": 2})
        group, = report["groups"]
        self.assertEqual((group["districts"], group["cleanDistricts"], group["cleared"], group["defeats"]),
                         (9, 2, 1, 1))
        self.assertEqual(group["sectors"][0]["heals"], 2)
        self.assertEqual(sum(card["picked"] for card in group["cards"]), 2)
        self.assertIn("1/2 cleared", self.cli())

    def test_no_clean_rates_or_fake_failures(self):
        self.put(record(1, partial=True))
        self.put(record(2, outcome="in_progress", segments=[segment(result="incomplete")]))
        group, = self.report()["groups"]
        self.assertEqual((group["cleanDistricts"], group["sectors"], group["cards"]), (0, [], []))
        text = self.cli("--recent", "2")
        self.assertIn("no clean results", text)
        self.assertIn("unrecorded", text)
        self.assertEqual(text.count("Failed encounter"), 1)
        self.assertNotIn("0/0", text)

    def test_encounter_losses_and_low_time_use_observed_denominators(self):
        boss = segment(sector=5, kind="boss", boss="THE OBELISK", result="defeat", hpOut=0, downs=1,
                       minHp=0, lastHit=23.5, lastElement="Fire")
        self.put(record(1, segments=[segment(), segment(sector=2, kind="bounty"), boss]))
        self.put(record(2, outcome="cleared", segments=[
            segment(ticks=300, lowTicks=60, lostHp=10.5, gainedHp=0, heals=0),
            segment(sector=2, kind="street", ticks=0, lowTicks=0),
            segment(sector=3, result="incomplete"),
            segment(sector=5, kind="boss", boss="CHOIR OF RUST")]))
        group, = self.report()["groups"]
        parts = {(s["sector"], s["kind"], s["boss"]): s for s in group["sectors"]}
        self.assertEqual(len(parts), 5)
        first = parts[1, "street", ""]
        self.assertEqual((first["attempts"], first["defeats"], first["lostHp"], first["heals"]), (2, 0, 90.5, 1))
        self.assertEqual((first["lowTicks"], first["ticks"]), (180, 1800))
        self.assertEqual(parts[5, "boss", "THE OBELISK"]["defeats"], 1)
        districts = [run["districts"][0] for run in self.report("--recent", "2")["recent"]]
        self.assertCountEqual([d["failedEncounter"] for d in districts], ["S5 boss THE OBELISK", None])
        text = self.cli("--recent", "2")
        for phrase in ("Failed encounter", "S5 boss THE OBELISK", "HP 100->42/100", "Rivet r2", "Reactor 1",
                       "Last observed hit  23.5 Fire", "peak 45", "losses 1/1", "3.0s/30.0s (10.0%)",
                       "low HP n/a", "medkits 1"):
            self.assertIn(phrase, text)
        self.assertNotIn("Review", text)

    def test_drafts_measure_actual_exposure_and_rank_ups(self):
        self.put(record(drafts=[
            hand(redrawn=True, picked="", rank=0),
            hand(offers=["Longwave", "Slipmine", "Carapace"], picked="Longwave", rank=1),
            hand(sector=2)], ranks={"Longwave": 1, "Rivet": 2, "Adrenaline": 3}))
        group, = self.report()["groups"]
        cards = {c["card"]: c for c in group["cards"]}
        self.assertEqual(group["redraws"], 1)
        self.assertNotIn("Adrenaline", cards)
        self.assertEqual([cards["Rivet"][k] for k in ("offered", "picked", "rankUps", "runs")], [2, 1, 1, 1])
        self.assertEqual(cards["Echo"]["picked"], 0)
        self.assertEqual(cards["Longwave"]["rankUps"], 0)
        self.assertIsNone(cards["Rivet"]["rankUpOffers"])
        self.assertIn("Rivet 1/2", self.cli())

    def test_extended_drafts_include_salvage_and_omit_timeouts_and_unobserved_picks(self):
        self.put(record(humans=2, role="host", drafts=[
            hand(offerRanks=[2, 1, 2]), hand(sector=2, offerRanks=[3, 2, 1], picked="Echo", rank=1),
            hand(sector=3, automatic=True), hand(sector=4, picked="", rank=0),
            hand(offers=["Salvage"] * 3, offerRanks=[0, 0, 0], picked="Salvage", rank=0)]))
        group, = self.report()["groups"]
        self.assertEqual((group["automatic"], group["unobserved"]), (1, 1))
        cards = {c["card"]: c for c in group["cards"]}
        self.assertEqual([cards["Rivet"][k] for k in ("offered", "picked", "rankUps", "rankUpOffers")],
                         [2, 1, 1, 2])
        self.assertEqual((cards["Salvage"]["picked"], cards["Salvage"]["offered"]), (1, 1))
        self.assertIn("automatic", self.cli())

    def test_review_flags_require_repeated_observations_in_one_group(self):
        for i in range(24):
            self.put(record(i, segments=[segment(result="defeat")], drafts=[hand(), hand(sector=2, rank=3)],
                            difficulty="INSANE" if i < 11 else "Story"))
        groups = {g["difficulty"]: g for g in self.report()["groups"]}
        self.assertNotIn("review", json.dumps(groups["INSANE"]))
        enough = groups["Story"]
        self.assertIn("review", enough["sectors"][0])
        self.assertEqual({c["review"] for c in enough["cards"]}, {"rarely picked", "frequently picked"})

    def test_no_review_flags_for_ordinary_fractions_or_sparse_offers(self):
        for i in range(24):
            offers = ["Rivet", "Echo", f"Distinct {i}"]
            self.put(record(i, segments=[segment(result="defeat" if i < 5 else "cleared")],
                            drafts=[hand(offers=offers, picked=offers[i % 2])]))
        group, = self.report()["groups"]
        self.assertNotIn("review", json.dumps(group))
        self.assertNotIn("Review", self.cli())

    def test_malformed_truncated_duplicate_and_future_records(self):
        row = record(1)
        self.put({**row, "outcome": "cleared"}, filename(row).replace("d1.", "d000001."))
        self.put(row)
        self.put({"schema": 2}, filename(record(2)))
        self.put(record(3), filename(record(4)))
        self.put(record(5, depth=2), filename(record(5)))
        invalid = (b'{"schema":1,', b"\xff", b"[]", b'{"schema":2,"schema":3}',
                   b"x" * (history.MAX_BYTES + 1), b"[" * 1500 + b"]" * 1500)
        for i, payload in enumerate(invalid, 10):
            (self.folder / filename(record(i))).write_bytes(payload)
        broken = [dict(schema=True), dict(depth=True), dict(humans=0), dict(bots=False), dict(segments={}),
                  dict(role="pilot"), dict(startedUTC="yesterday"), dict(compat=""), dict(outcome="mystery"),
                  dict(partial=0), dict(hero="a\nb"), dict(resumes=-1), dict(ranks={"Rivet": False}),
                  dict(segments=[segment(lowTicks=1501)]), dict(segments=[segment(lostHp=float("nan"))]),
                  dict(segments=[segment(bots=1)]), dict(segments=[segment(kind="")]),
                  dict(segments=[segment()] * 12), dict(segments=[segment(lastElement="unexpected")]),
                  dict(drafts=[hand(automatic=1)]), dict(drafts=[hand(offerRanks=[1, 1, 1])]),
                  dict(drafts=[hand(picked="unknown")]), dict(drafts=[hand(redrawn=True)]),
                  dict(drafts=[hand(offers=["Rivet"] * 3)]), dict(drafts=[hand(offerRanks=[1])])]
        for i, changes in enumerate(broken, 20):
            self.put(record(i, **changes), filename(record(i)))
        report = self.report()
        self.assertEqual(report["skipped"], {"malformed": 2 + len(invalid) + len(broken),
                                             "duplicate": 1, "futureSchema": 1})
        self.assertEqual((report["districts"], report["groups"][0]["defeats"]), (1, 1))

    def test_only_exact_local_regular_names_and_no_private_fields(self):
        marker = "private@example.test"
        row = record(1, extra=marker, segments=[segment(note=marker)], drafts=[hand(ticket=marker)])
        self.put(row)
        for name in ("profile.json", "run-abc-d1.json", filename(record(2)).upper(), filename(record(3)) + ".tmp",
                     filename(record(4, depth=1000000)), "subdir"):
            self.put(row, name)
        nested = self.folder / filename(record(7))
        nested.mkdir()
        (nested / filename(record(8))).write_text(json.dumps(record(8)), encoding="utf-8")
        with patch.object(history.os, "open", wraps=os.open) as opened:
            output = self.cli("--json")
            opened_files = [Path(call.args[0]).name for call in opened.call_args_list
                            if not call.args[1] & getattr(os, "O_DIRECTORY", 0)]
            self.assertEqual(opened_files, [filename(row)])
        self.assertEqual(json.loads(output)["districts"], 1)
        for value in (marker, row["run"], row["startedUTC"], str(self.root)):
            self.assertNotIn(value, output + self.cli())

    def test_skip_matching_symlinks_and_reject_linked_directory(self):
        outside = self.root / "other.json"
        outside.write_text(json.dumps(record()), encoding="utf-8")
        linked = self.root / "link"
        try:
            (self.folder / filename(record())).symlink_to(outside)
            (self.folder / "nested").mkdir()
            linked.symlink_to(self.folder, target_is_directory=True)
        except (OSError, NotImplementedError):
            self.skipTest("This account cannot create symlinks")
        with patch.object(history.os, "open", wraps=os.open) as opened:
            report = self.report()
            self.assertEqual((report["districts"], report["skipped"]), (0, {"unsafe": 1}))
            self.assertFalse(any(str(call.args[0]).endswith(".json") for call in opened.call_args_list))
            with self.assertRaises(OSError):
                history.load(linked)
            with self.assertRaises(OSError):
                history.load(linked / "nested")

    def test_skip_hard_links_and_special_entries(self):
        outside = self.root / "outside"
        outside.write_text(json.dumps(record()), encoding="utf-8")
        try:
            os.link(outside, self.folder / filename(record()))
        except OSError:
            self.skipTest("Hard links unavailable")
        if hasattr(os, "mkfifo"):
            os.mkfifo(self.folder / filename(record(2)))
        report = self.report()
        self.assertEqual(report["districts"], 0)
        self.assertEqual(report["skipped"]["unsafe"], 1 + hasattr(os, "mkfifo"))

    def test_unreadable_record_does_not_discard_other_files_or_leak_errors(self):
        self.put(record())
        self.put(record(2))
        with patch.object(history, "read_record", side_effect=[PermissionError("private details"), record(2)]):
            output = self.cli("--json")
        self.assertNotIn("private details", output)
        report = json.loads(output)
        self.assertEqual((report["skipped"], report["districts"]), ({"unreadable": 1}, 1))

    def test_invalid_cli_values_and_missing_custom_root(self):
        for options in (("--depth", "0"), ("--recent", "-1"), ("--dir", str(self.root / "missing"))):
            with self.subTest(options=options), redirect_stderr(io.StringIO()) as error, self.assertRaises(SystemExit):
                self.cli(*options)
            self.assertNotIn(str(self.root), error.getvalue())


if __name__ == "__main__":
    unittest.main()
