"""Check an INSANE III call and salvage experiment against a pressure run."""
import argparse
import csv
import itertools
import json
import statistics
from pathlib import Path

from critical_balance import HEROES

SKIPS = {"Any": 0, "Hunt": 0, "Tempo": 0, "Brawl": 0, "Rush": 4, "One": 3, "Two": 2}


def summarize(paths, baseline):
    depth = baseline["depth"]
    runs = {}
    for path in paths:
        with path.open(encoding="utf-8", newline="") as f:
            for r in csv.DictReader(f):
                key = int(r["run"]), r["hero"], int(r["alt"]), r["route"]
                ds = runs.setdefault(key, {})
                d = int(r["depth"])
                if d in ds or d < 1 or d > depth or r["result"] not in ("clear", "defeat"):
                    raise ValueError(f"Invalid outcome {key} D{d}")
                if r["result"] == "clear" and int(r["skipped"]) != SKIPS[r["route"]]:
                    raise ValueError(f"Unexpected number of sectors bypassed {key} D{d}")
                ds[d] = r
    expected = set(itertools.product(baseline["seeds"], HEROES, (0, 1), SKIPS))
    if set(runs) != expected:
        raise ValueError(f"Expected {len(expected)} starts, got {len(runs)}")
    for key, ds in runs.items():
        if (set(ds) != set(range(1, len(ds)+1))
            or any(ds[d]["result"] != "clear" for d in range(1, len(ds)))
            or (len(ds) < depth and ds[len(ds)]["result"] == "clear")):
            raise ValueError(f"Missing or inconsistent outcome {key}")
    result = dict(seeds=baseline["seeds"], depth=depth,
                  starts=len(runs), attempts=sum(map(len, runs.values())), difficulty="INSANE III",
                  driver="route_study", routes=[])
    if "source" in baseline:
        result["source"] = baseline["source"]
    for route in SKIPS:
        sub = {key: v for key, v in runs.items() if key[3] == route}
        def clears(group):
            return [sum(d in x and x[d]["result"] == "clear" for x in group) for d in range(1, depth+1)]
        heroes = {h: clears([v for k, v in sub.items() if k[1] == h]) for h in HEROES}
        winners = [r[1] for r in sub.values() if r[1]["result"] == "clear"]
        result["routes"].append(dict(name=route, starts=len(sub), skipped=SKIPS[route],
                                     clears=clears(list(sub.values())), heroes=heroes,
                                     medianSecondsD1=round(statistics.median(int(x["liveTicks"]) for x in winners)/60, 1) if winners else None,
                                     medianItemsD1=statistics.median(int(x["items"]) for x in winners) if winners else None))
    standard = next(t for t in baseline["tiers"] if t["name"] == result["difficulty"])
    if result["routes"][0]["heroes"] != standard["heroes"]:
        raise ValueError("Untargeted results differ from pressure runs")
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path, help="Output from critical_balance.py")
    parser.add_argument("files", nargs="+", type=Path)
    args = parser.parse_args()
    print(json.dumps(summarize(args.files, json.loads(args.baseline.read_text(encoding="utf-8"))), indent=2))
