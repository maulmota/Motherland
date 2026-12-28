"""Summarize a complete solo Motherland pressure matrix without user run data.

Usage: python tools/critical_balance.py path-to-csv [more-csvs ...]
Every seed must have one run for every diver, kit and difficulty.
"""
import argparse
import csv
import itertools
import json
import statistics
from pathlib import Path


HEROES = ("Vesper", "Rook", "Sable", "Mote")
TIERS = ("Story", "Standard", "Onslaught", "Cataclysm", "INSANE", "INSANE II", "INSANE III")


def summarize(paths, depth):
    runs = {}
    for path in paths:
        with path.open(encoding="utf-8", newline="") as f:
            for r in csv.DictReader(f):
                key = int(r["run"]), r["hero"], int(r["alt"]), r["difficulty"]
                row = runs.setdefault(key, {})
                d = int(r["depth"])
                if d in row or d < 1 or d > depth or r["result"] not in ("clear", "defeat", "timeout"):
                    raise ValueError(f"Duplicate or invalid district {key} D{d}")
                row[d] = r
    seeds = sorted({seed for seed, *_ in runs})
    expected = set(itertools.product(seeds, HEROES, (0, 1), TIERS))
    if not seeds or set(runs) != expected:
        raise ValueError(f"Incomplete test matrix. Expected {len(expected)} starts, got {len(runs)}")
    for key, run in runs.items():
        if (set(run) != set(range(1, len(run)+1))
            or any(run[d]["result"] != "clear" for d in range(1, len(run)))
            or (len(run) < depth and run[len(run)]["result"] == "clear")):
            raise ValueError(f"Truncated or inconsistent expedition {key}")

    def clears(group):
        return [sum(d in r and r[d]["result"] == "clear" for r in group) for d in range(1, depth+1)]

    rows = [r for run in runs.values() for r in run.values()]
    result = dict(seeds=seeds, depth=depth, starts=len(runs), attempts=len(rows),
                  timeouts=sum(r["result"] == "timeout" for r in rows),
                  peakItems=max(int(r["items"]) for r in rows), tiers=[])
    for tier in TIERS:
        group = [run for k, run in runs.items() if k[3] == tier]
        heroes = {h: clears([v for k, v in runs.items() if k[1] == h and k[3] == tier]) for h in HEROES}
        gear = [int(r[depth]["items"]) for r in group if depth in r]
        result["tiers"].append(dict(name=tier, starts=len(group), clears=clears(group),
                                     heroes=heroes, reachedLast=len(gear),
                                     medianItems=statistics.median(gear) if gear else None))
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", nargs="+", type=Path)
    parser.add_argument("--depth", type=int, default=7)
    args = parser.parse_args()
    print(json.dumps(summarize(args.files, args.depth), indent=2))
