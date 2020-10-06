#!/usr/bin/env python3
"""Validate an Apex Terrain run against a trusted Git revision and actual replay."""
import argparse
import collections
import csv
import hashlib
import json
import math
import os
import pathlib
import statistics
import subprocess
import sys

INPUT_PREFIXES = ("Makefile", "src/", "include/", "assets/", "tests/", "tools/", "docs/EXPERIMENT_PLAN.md")
FLEET = ("mica-s2", "lumen-r", "garnet-4", "tarn-gt", "fallow-160", "scoria-x", "ibis-12", "vektor-v")
COURSES = ("saltglass", "brine", "rustwell", "switchyard", "larchgate", "mossline",
           "oxide", "foundry", "cairn", "scree", "ashfall", "cinder")
TERMINAL = {"FINISHED", "ELIMINATED", "DQ", "DNF"}


def check(condition, message):
    if not condition:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def git(repo, *args):
    return subprocess.check_output(["git", "-C", str(repo), *args])


def trusted_inputs(repo, ref):
    names = git(repo, "ls-tree", "-r", "--name-only", ref).decode().splitlines()
    return {name: digest(git(repo, "show", f"{ref}:{name}"))
            for name in names if name.startswith(INPUT_PREFIXES)}


def manifest(directory):
    return {str(p.relative_to(directory)): {"sha256": digest(p.read_bytes()), "bytes": p.stat().st_size}
            for p in sorted(directory.rglob("*")) if p.is_file() and p.name != "MANIFEST.json"}


def load_csv(path):
    check(path.is_file() and 0 < path.stat().st_size < 20_000_000, f"missing or invalid raw table {path.name}")
    with path.open(newline="") as stream:
        rows = list(csv.DictReader(stream))
    check(rows and all(None not in row and None not in row.values() for row in rows), f"malformed table {path.name}")
    return rows


def percent(values, fraction):
    values = sorted(values)
    return values[max(0, math.ceil(len(values)*fraction)-1)]


def check_telemetry(path):
    items = load_csv(path)
    prior_tick = 0
    last_sector = 0
    abs_count = 0
    max_ratio = 0
    max_load = 0
    track, car = items[0]["track"], items[0]["car"]
    for row in items:
        tick = int(row["tick"])
        sector = int(row["gate"]) + (6 if int(row["lap"]) and int(row["gate"]) < 6 else 0)
        check(prior_tick < tick and tick-prior_tick <= 6, f"missing/repeated tick in {path.name}")
        check(row["track"] == track and row["car"] == car, "mixed session identity in wheel samples")
        check(0 <= sector-last_sector <= 1, "telemetry skips or reverses an ordered sector")
        check(abs(float(row["t"])-(tick/120-3))<1e-6, "telemetry clock differs from the tick count")
        check(math.isclose(float(row["speed"]), math.hypot(*(float(row[k]) for k in ("vx", "vy", "vz"))),
                           abs_tol=1e-7, rel_tol=1e-8), "telemetry speed differs from velocity")
        last_sector, prior_tick = sector, tick
        for wheel in range(4):
            load, grip, fx, fy, slip, temperature = (
                float(row[f"{field}_{wheel}"]) for field in ("load", "grip", "fx", "fy", "slip", "temp"))
            check(all(math.isfinite(x) for x in (load, grip, fx, fy, slip, temperature)), "nonfinite tire response")
            check(load >= 0 and 0 <= grip <= 2 and abs(slip) <= 3 and 10 <= temperature <= 145,
                  "tire state outside physical envelope")
            cap = load * grip * max(.22, min(3.6, load/3200))**-.085
            check(math.hypot(fx, fy) <= cap+2e-5, "tire force exceeds combined traction capacity")
            abs_count += int(row[f"abs_{wheel}"])
            if cap > 0:
                max_ratio = max(max_ratio, math.hypot(fx, fy)/cap)
            max_load = max(max_load, load)
    check(items[-1]["outcome"] == "FINISHED" and int(items[-1]["gate"]) == 6, "telemetry lacks clean terminal sector")
    return items[-1], {"abs_samples": abs_count, "max_load_n": max_load, "peak_capacity_fraction": max_ratio}


def check_replay(exe, path, row, env):
    completed = subprocess.run([str(exe), "verify-replay", str(path)], text=True,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env, timeout=35)
    check(completed.returncode == 0, completed.stderr.strip() or "physical replay rejected")
    fields = completed.stdout.strip().split(",")
    check(len(fields) == 12 and fields[0] == row["track"] and fields[1] == row["car"]
          and fields[2] == row["outcome"] and int(fields[4]) == 6 and int(fields[-1]) == int(row["tick"]),
          "replay terminal state differs from telemetry")
    check(abs(float(fields[3])-float(fields[6])-float(row["t"])) <= 1/120+1e-6, "terminal telemetry conflicts with replay time")
    return float(fields[3])


def check_pairs(path, expected):
    groups = collections.defaultdict(dict)
    for item in load_csv(path):
        key, arm = int(item["pair"]), item["arm"]
        check(arm in ("fixed", "planner") and arm not in groups[key], "duplicate or unknown paired arm")
        check(item["outcome"] in TERMINAL and int(item["ticks"]) > 360, "nonterminal or empty pair observation")
        groups[key][arm] = item
    check(set(groups) == set(range(expected)), "paired workload is not complete")
    effects, completed = [], 0
    for key, pair in groups.items():
        check(len(pair) == 2, "paired trial missing arm")
        a, b = pair["fixed"], pair["planner"]
        for field in ("seed", "wetness", "track", "car"):
            check(a[field] == b[field], f"paired arms disagree on {field}")
        check(int(a["seed"]) == key+100 and a["track"] == COURSES[key%12]
              and a["car"] == FLEET[(key//12)%8] and float(a["wetness"]) == (key%9)*.125, "paired input drift")
        completed += b["outcome"] == "FINISHED"
        if a["outcome"] == b["outcome"] == "FINISHED":
            baseline = float(a["time"])
            check(baseline > 0, "invalid paired baseline time")
            effects.append((baseline-float(b["time"]))/baseline)
    return {"planner_finishes": completed, "pairs": expected, "joint_finishes": len(effects),
            "median_improvement": statistics.median(effects) if effects else 0}


def check_races(path, expected):
    sessions = collections.defaultdict(list)
    for row in load_csv(path):
        key = int(row["race"])
        check(row["track"] == COURSES[key%12] and int(row["seed"]) == key+701
              and float(row["wetness"]) == (key%5)*.25 and int(row["ticks"]) > 360, "race input drift")
        check(row["outcome"] in TERMINAL, "nonterminal race observation")
        sessions[key].append(row)
    check(set(sessions) == set(range(expected)), "race workload is not complete")
    finishes = count = 0
    clean_courses = set()
    distribution = collections.Counter()
    for key, rows in sessions.items():
        expected_entrants = 4 if key//12%5 != 4 else (1,4,5,4,5,4,6,5,5,1,4,5)[key%12]
        check(sorted(int(r["entrant"]) for r in rows) == list(range(expected_entrants)), "incomplete grid")
        check(len({(r["ticks"], r["state"]) for r in rows}) == 1, "entrant records disagree on session state")
        for row in rows:
            if int(row["format"]) != 8:
                count += 1
                if row["outcome"] == "FINISHED":
                    finishes += 1
                    check(int(row["sectors"]) == (12 if row["format"] == "7" else 6), "finish has wrong sector count")
            if row["outcome"] == "FINISHED" and row["format"] in ("2", "3") and float(row["penalty"]) == 0:
                clean_courses.add(row["track"])
            distribution[row["outcome"]] += 1
    return {"sessions": expected, "finishers": finishes, "non_elimination_entrants": count,
            "clean_standard_courses": len(clean_courses), "outcomes": dict(distribution)}


def verify(directory, repo, ref, exe):
    check(len(ref) == 40 and all(c in "0123456789abcdef" for c in ref), "expected an immutable Git revision")
    ref = git(repo, "rev-parse", ref).decode().strip()
    source = json.loads((directory/"SOURCE_INPUTS.json").read_text())
    check(source["commit"] == ref and source["inputs"] == trusted_inputs(repo, ref), "trusted source manifest mismatch")
    check(json.loads((directory/"MANIFEST.json").read_text()) == manifest(directory), "artifact checksum or inventory mismatch")
    run = json.loads((directory/"ENVIRONMENT.json").read_text())
    check(run["profile"] in ("diagnostic", "full"), "unknown workload profile")
    commands = [json.loads(line) for line in (directory/"COMMANDS.jsonl").read_text().splitlines()]
    check(commands and all(c["exit"] == 0 for c in commands if c["required"]), "required command failed")
    for name in ("physics", "test", "cook", "campaign", "profiles", "walkthrough", "pairs", "races", "ticks", "soak"):
        check(sum(c["name"] == name and c["exit"] == 0 for c in commands) == 1, f"missing required execution {name}")
    if "assets/reference/tire-synthetic.csv" in source["inputs"]:
        check(sum(c["name"] == "tire-fit" and c["exit"] == 0 for c in commands) == 1,"missing fitted tire comparison")
        fit = json.loads((directory/"tire-fit.log").read_text())
        check(fit["fit"] == 10 and fit["holdout"] == 6 and 0 < fit["holdout_rmse"] < .015
              and fit["brush_holdout_rmse"]>fit["holdout_rmse"],"fitted tire synthetic comparison failed")
    full = run["profile"] == "full"
    check(sum(line.startswith("PASS ") for line in (directory/"physics.log").read_text().splitlines()) >= 24,
          "not enough numerical observations")
    courses = load_csv(directory/"cooked"/"courses.csv")
    check({r["id"] for r in courses} == set(COURSES) and len({r["environment"] for r in courses}) == 6
          and len(courses) == len(COURSES) and all(float(r["length_m"]) > 240 for r in courses), "invalid course inventory")
    career = load_csv(directory/"campaign"/"campaign.csv")
    check([int(r["unlocked_rounds"]) for r in career] == list(range(1, 13))
          and [r["track"] for r in career] == list(COURSES) and all(int(r["medal"]) > 0 for r in career),
          "campaign progression incomplete")
    env = dict(os.environ, APEX_ASSETS=str(exe.parent.parent/"assets"))
    walk = {}
    expected_telemetry = [directory/"profiles"/(name+".csv") for name in FLEET]
    expected_telemetry += [directory/"walkthrough"/f"oxide-{arm}.csv" for arm in ("assisted", "unassisted")]
    expected_telemetry += [directory/"campaign"/"campaign-wet.csv"]
    visual = {}
    for viewport in ("normal", "constrained"):
        display = directory/"gpu"/viewport
        if not display.is_dir():
            continue
        for image in ("00-menu.png","01-wet-grid.png","02-telemetry.png","03-finish.png"):
            raw = (display/image).read_bytes()
            check(raw.startswith(b"\x89PNG\r\n\x1a\n") and len(raw)>20000, "invalid GPU frame capture")
        expected_telemetry.append(display/"rendered-session.csv")
        frames = [float(r["ms"]) for r in load_csv(display/"frames.csv") if r["mode"] == "real-time"]
        check(len(frames)>=330 and all(math.isfinite(n) and n>0 for n in frames), "insufficient frame observations")
        visual[viewport] = {"frames": len(frames), "p50_ms": percent(frames,.50), "p99_ms": percent(frames,.99),
                            "max_ms": max(frames)}
    for path in expected_telemetry:
        row, metrics = check_telemetry(path)
        replay = path.with_suffix(".replay")
        metrics["finish_seconds"] = check_replay(exe, replay, row, env)
        if path.parent.name == "walkthrough":
            walk[path.stem] = metrics
    check(walk["oxide-assisted"]["abs_samples"] > 0 and walk["oxide-unassisted"]["abs_samples"] == 0,
          "assisted and unassisted telemetry lack the expected ABS difference")
    pairs = check_pairs(directory/"paired"/"paired.csv", 200 if full else 12)
    races = check_races(directory/"races"/"races.csv", 300 if full else 12)
    tick_rows = load_csv(directory/"bench"/"ticks.csv")
    tick_ns = [int(r["ns"]) for r in tick_rows]
    check(len(tick_ns) == 21240 and all(int(r["cars"]) == 12 and int(r["tick"]) == i+361
                                      and n>0 for i,(r,n) in enumerate(zip(tick_rows,tick_ns))), "invalid tick benchmark trace")
    check(percent(tick_ns,.99)<6250000, "12-car tick misses declared headroom budget")
    soak = load_csv(directory/"soak"/"soak.csv")
    target = (7200 if full else 120)*120
    check(all(int(r["segment"])==i and int(r["target"])==target and int(r["ticks"])>0 for i,r in enumerate(soak))
          and sum(int(r["ticks"]) for r in soak)==target, "soak did not reach declared useful work")
    if full:
        check(pairs["planner_finishes"]>=196 and pairs["median_improvement"]>=.05 and
              races["finishers"]/races["non_elimination_entrants"]>=.97 and races["clean_standard_courses"]==12,
              f"AI workload misses preregistered criteria: {pairs}, {races}")
    return {"profile":run["profile"],"pairs":pairs,"races":races,"walkthrough":walk,
            "soak_ticks":target,"tick_p50_ms":percent(tick_ns,.50)/1e6,"tick_p99_ms":percent(tick_ns,.99)/1e6,
            "tick_max_ms":max(tick_ns)/1e6,"native":visual}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("evidence", type=pathlib.Path)
    parser.add_argument("--repo", type=pathlib.Path, required=True)
    parser.add_argument("--expected", required=True)
    parser.add_argument("--engine", type=pathlib.Path, required=True)
    args = parser.parse_args()
    try:
        print(json.dumps(verify(args.evidence.resolve(), args.repo.resolve(), args.expected, args.engine.resolve())))
    except (ValueError, KeyError, OSError, subprocess.SubprocessError) as error:
        print(f"reject: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
