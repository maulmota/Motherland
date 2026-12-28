"""Read local Motherland district records. Python 3.9+, standard library only.

The recent view includes unfinished attempts. Balance summaries use only
complete observations of clears and defeats, grouped at the depth played.
"""

import argparse
from collections import Counter, defaultdict
from datetime import datetime
import json
import os
from pathlib import Path
import re
import stat
import sys


FILENAME = re.compile(r"run-([0-9a-f]{32})-d([0-9]{1,6})\.json")
MAX_BYTES = 128 * 1024
MODES = {"solo": "solo", "coop": "human co-op", "bots": "one human + bots", "mixed": "co-op + bots"}
GROUP = ("build", "compat", "mode", "difficulty", "depth")
OUTCOMES = ("cleared", "defeat", "abandoned", "restarted", "disconnected", "in_progress", "exit")
KINDS = ("street", "sweep", "survival", "bounty", "boss")
HP = ("hpIn", "hpOut", "maxHp", "lostHp", "gainedHp")
OBSERVED = ("minHp", "lastHit", "lastElement", "itemsIn", "itemsOut", "threat")
GEAR = ("entryItems", "runTicks", "skippedSectors", "roadTicks", "roadKills", "roadPeak")
COUNTS = ("ticks", "kills", "teamKills", "peak", "humans", "bots", "lowTicks", "heals",
          "downs", "revives", "hitsTaken", "swings", "dashes", "casts", "ultimates",
          "sparks", "firebursts", "rifts")


def default_directory():
    """Match the game's per-user data roots without creating a profile."""
    if sys.platform == "win32":
        root = Path(os.environ["LOCALAPPDATA"])
    elif sys.platform == "darwin":
        root = Path(os.environ["HOME"]) / "Library" / "Application Support"
    elif os.environ.get("XDG_DATA_HOME"):
        root = Path(os.environ["XDG_DATA_HOME"])
    else:
        root = Path(os.environ["HOME"]) / ".local" / "share"
    if not root.is_absolute():
        raise ValueError
    return root / "Motherland" / "RunHistory"


def require(condition):
    if not condition:
        raise ValueError


def unique_object(pairs):
    obj = dict(pairs)
    require(len(obj) == len(pairs))
    return obj


def reject_constant(value):
    # The default decoder also accepts NaN and +/-Infinity outside JSON.
    raise ValueError


def integer(value, minimum=0, maximum=2**32 - 1):
    require(type(value) is int and minimum <= value <= maximum)


def label(value):
    # Only short in-game names may cross into a report. Never echo a path,
    # raw JSON, an exception, or extra fields from a newer producer.
    require(isinstance(value, str) and re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9 ._+'-]{0,63}", value))


def validate_hand(hand):
    integer(hand["sector"], 1, 5)
    offers, pick = hand["offers"], hand["picked"]
    require(isinstance(offers, list) and len(offers) == 3)
    for card in offers:
        label(card)
        # Several capped slots can all be displayed as Salvage.
        require(card == "Salvage" or offers.count(card) == 1)
    require(type(hand["redrawn"]) is bool and type(hand.get("automatic", False)) is bool)
    integer(hand["rank"])
    require(pick == "" or pick in offers)
    require(not hand["redrawn"] or not pick)
    require((hand["rank"] == 0) == (pick in ("", "Salvage")))
    if "offerRanks" in hand:
        ranks = hand["offerRanks"]
        require(isinstance(ranks, list) and len(ranks) == len(offers))
        for card, rank in zip(offers, ranks):
            integer(rank)
            require((rank == 0) == (card == "Salvage"))
            if card == pick:
                require(rank == hand["rank"])


def validate(row, name):
    require(row["run"] == name[1] and row["depth"] == int(name[2]))
    integer(row["depth"], 1, 999999)
    require(len(row["startedUTC"]) == 20)
    datetime.strptime(row["startedUTC"], "%Y-%m-%dT%H:%M:%SZ")
    require(re.fullmatch(r"[0-9a-fA-F]{8}", row["compat"]))
    for key in ("build", "difficulty", "district", "hero", "weapon", "risk", "mutation"):
        label(row[key])
    require(row["role"] in ("solo", "host", "guest") and row["outcome"] in OUTCOMES)
    for key in ("partial", "altMobility", "altUltimate", "siege", "fused"):
        require(type(row[key]) is bool)
    for key in ("ticks", "kills", "teamKills", "seed", "runSeed", "resumes", "scrap"):
        integer(row[key])
    integer(row["reactor"], 0, 3)
    # Independent maxima can be reached at different times.
    integer(row["humans"], 1, 4)
    integer(row["bots"], 0, 3)
    require(isinstance(row["ranks"], dict))
    for card, rank in row["ranks"].items():
        label(card)
        integer(rank, 1)

    if "items" in row:
        require(isinstance(row["items"], dict) and len(row["items"]) <= 24)
        for name, copies in row["items"].items():
            label(name)
            integer(copies, 1, 65535)
        for field in GEAR:
            integer(row[field])
        integer(row["skippedSectors"], 0, 4)
        require(row.get("lootFocus", "Any") in ("Any", "Hunt", "Tempo", "Brawl"))
        require(type(row["roadDefeat"]) is bool)
        require(not row["roadDefeat"] or row["outcome"] == "defeat")
    require(isinstance(row["segments"], list) and isinstance(row["drafts"], list))
    completed = set()
    for s in row["segments"]:
        integer(s["sector"], 1, 5)
        require(s["kind"] in KINDS and s["result"] in ("cleared", "defeat", "incomplete", "skipped"))
        if s["boss"] != "":
            label(s["boss"])
        if s["result"] != "incomplete":
            key = s["sector"], s["kind"]
            require(key not in completed)
            completed.add(key)
        if s["result"] == "defeat":
            require(row["outcome"] == "defeat")
        for key in COUNTS:
            integer(s[key])
        for key in ("itemsIn", "itemsOut", "threat"):
            if key in s:
                integer(s[key])
        for key in (*HP, "avgPingMs", "peakPingMs", "minHp", "lastHit"):
            if key in ("minHp", "lastHit") and key not in s:
                continue
            require(type(s[key]) in (int, float) and 0 <= s[key] < 2**32)
        require(s.get("lastElement", "") in ("", "Arc", "Fire", "Corruption"))
        require(s["lowTicks"] <= s["ticks"] and s["humans"] <= row["humans"]
                and s["bots"] <= row["bots"])
    for hand in row["drafts"]:
        validate_hand(hand)


def mode(row):
    if row["bots"]:
        return "mixed" if row["humans"] > 1 else "bots"
    return "coop" if row["humans"] > 1 else "solo"


def exclusion(row):
    if row["outcome"] not in ("cleared", "defeat"):
        return row["outcome"]
    if row["partial"] or row["resumes"]:
        return "partial"
    return None


def linked(info):
    # Also reject Windows junctions and other reparse points.
    attrs = getattr(info, "st_file_attributes", 0)
    return stat.S_ISLNK(info.st_mode) or attrs & stat.FILE_ATTRIBUTE_REPARSE_POINT


def read_record(path, directory_fd):
    # DirEntry.stat can omit the file ID and link count on Windows.
    info = os.stat(path, dir_fd=directory_fd, follow_symlinks=False)
    if linked(info) or not stat.S_ISREG(info.st_mode) or info.st_nlink != 1:
        return None
    require(info.st_size <= MAX_BYTES)
    flags = os.O_RDONLY | (os.O_BINARY if os.name == "nt" else os.O_NOFOLLOW | os.O_NONBLOCK)
    with os.fdopen(os.open(path, flags, dir_fd=directory_fd), "rb") as stream:
        opened = os.fstat(stream.fileno())
        if not os.path.samestat(info, opened) or opened.st_nlink != 1:
            return None
        data = stream.read(MAX_BYTES + 1)
    require(len(data) <= MAX_BYTES)
    row = json.loads(data.decode("utf-8"), object_pairs_hook=unique_object, parse_constant=reject_constant)
    require(isinstance(row, dict))
    return row


def load(directory):
    directory = Path(os.path.abspath(directory))
    if not directory.name:
        raise NotADirectoryError
    if os.name == "nt":
        require(re.fullmatch("[a-zA-Z]:", directory.drive))
        for parent in (*reversed(directory.parents), directory):
            if linked(parent.lstat()):
                raise NotADirectoryError
        return load_files(directory, None)

    # Pin the directory while reading. A concurrent rename cannot redirect
    # a record lookup. macOS exposes its temporary roots via system links.
    parts = directory.parts[1:]
    if sys.platform == "darwin" and parts[0] in ("tmp", "var"):
        parts = ("private", *parts)
    flags = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW
    fd = os.open("/", flags)
    try:
        for part in parts:
            parent = fd
            fd = os.open(part, flags, dir_fd=parent)
            os.close(parent)
        return load_files(directory, fd)
    finally:
        os.close(fd)


def load_files(directory, fd):
    records, skipped = {}, Counter()
    # Prefer the ordinary unpadded name over copies with leading zeroes.
    names = os.listdir(fd if fd is not None else directory)
    for filename in sorted(names, key=lambda name: (len(name), name)):
        name = FILENAME.fullmatch(filename)
        if not name:
            continue
        try:
            row = read_record(filename if fd is not None else directory / filename, fd)
            if row is None:
                skipped["unsafe"] += 1
                continue
            integer(row["schema"], 1)
            if row["schema"] != 1:
                skipped["futureSchema"] += 1
                continue
            if row["source"] != "human":
                skipped["nonHuman"] += 1
                continue
            validate(row, name)
        except OSError:
            skipped["unreadable"] += 1
            continue
        except (ValueError, TypeError, KeyError, RecursionError, OverflowError):
            skipped["malformed"] += 1
            continue
        key = row["run"], row["depth"]
        if key in records:
            skipped["duplicate"] += 1
            continue
        row["compat"] = row["compat"].lower()
        row["mode"] = mode(row)
        row["excluded"] = exclusion(row)
        records[key] = row
    return list(records.values()), skipped


def counts(rows):
    excluded = Counter(r["excluded"] for r in rows if r["excluded"])
    return dict(runs=len({r["run"] for r in rows}), starts=sum(r["depth"] == 1 for r in rows),
                districts=len(rows), cleanDistricts=len(rows) - sum(excluded.values()), excluded=excluded)


def group_summary(key, rows):
    clean = [r for r in rows if not r["excluded"]]
    result = dict(zip(GROUP, key))
    result.update(counts(rows))
    result.update(cleared=sum(r["outcome"] == "cleared" for r in clean),
                  defeats=sum(r["outcome"] == "defeat" for r in clean))
    encounters = defaultdict(list)
    cards = defaultdict(Counter)
    redraws = automatic = unobserved = 0
    for row in clean:
        for s in row["segments"]:
            if s["result"] in ("defeat", "cleared"):
                encounters[s["sector"], s["kind"], s["boss"]].append(s)
        seen = set()
        for hand in row["drafts"]:
            if hand.get("automatic"):
                automatic += 1
                continue
            if not hand["picked"] and not hand["redrawn"]:
                unobserved += 1
                continue
            redraws += hand["redrawn"]
            # A rejected hand was still offered. Carried ranks aren't picks.
            for i, card in enumerate(hand["offers"]):
                if card == "Salvage" and hand["offers"].index(card) != i:
                    continue
                cards[card]["offered"] += 1
                if "offerRanks" in hand:
                    cards[card]["rankUpOffers"] += hand["offerRanks"][i] > 1
                else:
                    cards[card]["unknownRanks"] += 1
                seen.add(card)
            if hand["picked"]:
                cards[hand["picked"]]["picked"] += 1
                cards[hand["picked"]]["rankUps"] += hand["rank"] > 1
        for card in seen:
            cards[card]["runs"] += 1

    # Review flags describe repeated observations in this group only. A
    # handful of runs with repeated offers cannot trigger a card flag.
    sectors = []
    for (sector, kind, boss), parts in sorted(encounters.items()):
        item = dict(sector=sector, kind=kind, boss=boss, attempts=len(parts),
                    defeats=sum(s["result"] == "defeat" for s in parts))
        for field in ("ticks", "lowTicks", "lostHp", "gainedHp", "heals", "downs"):
            item[field] = sum(s[field] for s in parts)
        if len(parts) >= 12 and 2 * item["defeats"] >= len(parts):
            item["review"] = "frequent defeats"
        sectors.append(item)
    picks = []
    for card, c in sorted(cards.items()):
        item = dict(card=card, offered=c["offered"], picked=c["picked"], rankUps=c["rankUps"],
                    rankUpOffers=None if c["unknownRanks"] else c["rankUpOffers"], runs=c["runs"])
        if card != "Salvage" and c["runs"] >= 12 and c["offered"] >= 20:
            if c["picked"] * 10 <= c["offered"]:
                item["review"] = "rarely picked"
            elif c["picked"] * 4 >= c["offered"] * 3:
                item["review"] = "frequently picked"
        picks.append(item)
    # An item at extraction may have dropped during the killing blow.
    # Count ownership only. It cannot be credited for the player's survival.
    with_items = [r for r in clean if "items" in r]
    if with_items:
        result["salvage"] = dict(
            samples=len(with_items),
            earlyCalls=sum(r["skippedSectors"] > 0 for r in with_items),
            roadDefeats=sum(r["roadDefeat"] for r in with_items),
            roadKills=sum(r["roadKills"] for r in with_items),
            earned=sum(max(0, sum(r["items"].values()) - r["entryItems"]) for r in with_items))
    result.update(sectors=sectors, cards=picks, redraws=redraws, automatic=automatic, unobserved=unobserved)
    return result


def recent_district(row):
    # Project known game fields. Run identifiers and UTC times are used
    # internally for grouping and ordering only.
    fields = (*GROUP, "district", "seed", "role", "humans", "bots", "hero", "weapon",
              "altMobility", "altUltimate", "ticks", "kills", "teamKills", "outcome",
              "partial", "resumes", "excluded", "siege", "reactor", "risk", "mutation",
              "fused", "scrap", "ranks")
    detail = {key: row[key] for key in fields}
    if "items" in row:
        detail.update({k: row[k] for k in (*GEAR, "items", "roadDefeat")})
        if "lootFocus" in row:
            detail["lootFocus"] = row["lootFocus"]
    detail["segments"] = [{k: s[k] for k in ("sector", "kind", "boss", "result", *HP, *COUNTS, *OBSERVED) if k in s}
                          for s in row["segments"]]
    detail["failedEncounter"] = next((encounter(s) for s in row["segments"] if s["result"] == "defeat"), None)
    if detail.get("roadDefeat"):
        detail["failedEncounter"] = "Road patrol"
    detail["drafts"] = [{k: h[k] for k in ("sector", "offers", "picked", "rank", "redrawn",
                                           "automatic", "offerRanks") if k in h}
                        for h in row["drafts"]]
    return detail


def summary(rows, skipped, recent=1, **filters):
    rows = [r for r in rows if all(v is None or str(r[k]).casefold() == str(v).casefold()
                                   for k, v in filters.items())]
    report = counts(rows)
    report.update(skipped=skipped, recent=[])
    groups, runs = defaultdict(list), defaultdict(list)
    for row in rows:
        groups[tuple(row[k] for k in GROUP)].append(row)
        runs[row["run"]].append(row)
    order = {name: i for i, name in enumerate(MODES)}
    keys = sorted(groups, key=lambda k: (k[0], k[1], order[k[2]], k[3], k[4]))
    report["groups"] = [group_summary(key, groups[key]) for key in keys]
    newest = sorted(runs, key=lambda run: (max(r["startedUTC"] for r in runs[run]), run), reverse=True)
    for run in newest[:recent]:
        districts = sorted(runs[run], key=lambda r: r["depth"])
        report["recent"].append(dict(runSeed=districts[0]["runSeed"],
                                     districts=[recent_district(r) for r in districts]))
    return report


def encounter(s):
    return f"S{s['sector']} {s['kind']}" + (f" {s['boss']}" if s["boss"] else "")


def duration(ticks):
    return f"{ticks / 60:.2f}s" if 0 < ticks < 60 else f"{ticks / 60:.1f}s"


def low_time(s):
    if not s["ticks"]:
        return "low HP n/a"
    fraction = f"{duration(s['lowTicks'])}/{duration(s['ticks'])}"
    return f"low HP {fraction} ({100 * s['lowTicks'] / s['ticks']:.1f}%)"


def context(r):
    return f"{r['build']}/{r['compat']}  {MODES[r['mode']]}  {r['difficulty']} D{r['depth']}"


def choice(hand):
    card = hand["picked"] or ("redraw" if hand["redrawn"] else "unobserved")
    rank = f" r{hand['rank']}" if hand["rank"] else ""
    auto = " (automatic)" if hand.get("automatic") else ""
    return f"S{hand['sector']} {card}{rank}{auto}"


def show_district(r):
    note = " (excluded)" if r["excluded"] else ""
    if r["partial"] or r["resumes"]:
        note = " (partial, excluded)"
    print(f"  {context(r)}  {r['district']}  {r['hero']} / {r['weapon']}  {r['outcome']}{note}")
    parts = r["segments"]
    if "items" in r:
        found = ", ".join(f"{item} x{n}" for item, n in sorted(r["items"].items())) or "none"
        print(f"    Run clock {duration(r['runTicks'])}  skipped sectors {r['skippedSectors']}"
              f"  road {duration(r['roadTicks'])} / {r['roadKills']} team kills")
        focus = f"   Focus {r['lootFocus']}" if "lootFocus" in r else ""
        print(f"    Items {r['entryItems']} -> {sum(r['items'].values())}{focus}  {found}")
    if r["outcome"] == "defeat":
        print(f"    Failed encounter  {r['failedEncounter'] or 'unrecorded'}")
    picks = [choice(h) for h in r["drafts"]]
    print("    Picks  " + (", ".join(picks) or "none recorded"))
    sparks, bursts, rifts = (sum(s[k] for s in parts) for k in ("sparks", "firebursts", "rifts"))
    print(f"    Reactor {r['reactor']} (spark hops {sparks}, firebursts {bursts}, rifts {rifts})"
          f"  {r['mutation']}  risk {r['risk']}  {duration(r['ticks'])}"
          f"  kills {r['kills']} personal, {r['teamKills']} team")
    for s in parts:
        minimum = f" (min {s['minHp']:g})" if "minHp" in s else ""
        print(f"    {encounter(s)} {s['result']}  HP {s['hpIn']:g}->{s['hpOut']:g}/{s['maxHp']:g}"
              f"{minimum}  -{s['lostHp']:g} +{s['gainedHp']:g}  {low_time(s)}  medkits {s['heals']}"
              f"  downs {s['downs']}  peak {s['peak']}")
        if s["result"] == "defeat" and s.get("lastHit"):
            print(f"      Last observed hit  {s['lastHit']:g} {s.get('lastElement', '')}".rstrip())


def show_cards(group):
    if group["automatic"] or group["unobserved"]:
        print(f"    Omitted hands  {group['automatic']} automatic, {group['unobserved']} unobserved")
    if not group["cards"]:
        return
    print(f"    Picked/offered (includes rejected hands, redraws {group['redraws']})")
    line = ""
    for card in group["cards"]:
        text = f"{card['card']} {card['picked']}/{card['offered']}"
        if card["rankUps"] or card["rankUpOffers"]:
            denominator = f"/{card['rankUpOffers']}" if card["rankUpOffers"] else ""
            text += f" (rank-ups {card['rankUps']}{denominator})"
        if "review" in card:
            text += f" [Review {card['review']}]"
        if line and len(line) + len(text) > 90:
            print("      " + line)
            line = ""
        line += (", " if line else "") + text
    print("      " + line)


def show(report):
    print(f"Distinct runs {report['runs']}  Starts at D1 {report['starts']}  Districts {report['districts']}"
          f"  Clean districts {report['cleanDistricts']}")
    for section in ("excluded", "skipped"):
        if report[section]:
            print(section.capitalize() + "  " + ", ".join(f"{k} {v}" for k, v in sorted(report[section].items())))
    if not report["groups"]:
        print("No matching district records.")
        return
    print("Clean districts ended in a clear or defeat without partial play or resumes.")
    for run in report["recent"]:
        print(f"\nRecent run, seed {run['runSeed']}")
        for district in run["districts"]:
            show_district(district)
    print("\nBy district (clean only). Low HP = alive below 25% / active time. HP changes are observed totals.")
    for group in report["groups"]:
        total = group["cleanDistricts"]
        fraction = f"{group['cleared']}/{total} cleared" if total else "no clean results"
        print(f"  {context(group)}  {fraction}  ({total}/{group['districts']} clean)")
        for s in group["sectors"]:
            flag = f"  [Review {s['review']}]" if "review" in s else ""
            print(f"    {encounter(s)}  losses {s['defeats']}/{s['attempts']}  {low_time(s)}"
                  f"  HP -{s['lostHp']:g} +{s['gainedHp']:g}  medkits {s['heals']}  downs {s['downs']}{flag}")
        show_cards(group)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dir", type=Path, help="read only this directory instead of the local RunHistory")
    parser.add_argument("--json", action="store_true", help="write a machine-readable summary to stdout")
    parser.add_argument("--recent", type=int, default=1, metavar="N",
                        help="show N newest matching runs (default 1, 0 for summaries only)")
    parser.add_argument("--mode", choices=MODES, help="bots = one human with bots, mixed = co-op with bots")
    for field in ("build", "compat", "difficulty", "hero", "weapon", "district"):
        parser.add_argument("--" + field, help=f"match {field} exactly, ignoring case")
    parser.add_argument("--depth", type=int, help="only this district depth")
    args = parser.parse_args(argv)
    if args.recent < 0 or args.depth is not None and not 1 <= args.depth <= 999999:
        parser.error("Use --recent >= 0 and --depth between 1 and 999999.")
    try:
        rows, skipped = load(args.dir if args.dir is not None else default_directory())
    except FileNotFoundError:
        if args.dir is not None:
            parser.error("The specified directory does not exist.")
        rows, skipped = [], {}
    except (KeyError, OSError, ValueError):
        parser.error("Cannot read history. Use --dir with an accessible, non-linked directory.")
    filters = {k: vars(args)[k] for k in (*GROUP, "hero", "weapon", "district")}
    report = summary(rows, skipped, args.recent, **filters)
    if args.json:
        print(json.dumps(report, indent=2, sort_keys=True, allow_nan=False))
    else:
        show(report)


if __name__ == "__main__":
    main()
