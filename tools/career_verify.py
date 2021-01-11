#!/usr/bin/env python3
"""Reconcile the championship evidence against the committed engine and course sources."""

import argparse
import collections
import csv
import json
import math
import os
import pathlib
import shlex
import statistics
import subprocess
import sys
import tempfile

from run_evidence import clean_archive
from verify import COURSES, FLEET, check, git, manifest, trusted_inputs

OUTCOMES = ("RUNNING", "FINISHED", "ELIMINATED", "DNF", "DQ")
EXPECTED_WITNESSES = (0, 1)
EXPECTED_RACES = 600
EXPECTED_EVENT_COUNT = 36
EXPECTED_COURSE_COUNT = 24
EXPECTED_FLEET_COUNT = 12
TICK_HZ = 120


def table(path, delimiter="\t", empty=False):
    check(path.is_file() and path.stat().st_size < 32_000_000, f"missing or oversized table {path.name}")
    with path.open(newline="") as stream:
        rows = list(csv.DictReader(stream, delimiter=delimiter))
    check((rows or empty) and all(None not in r and None not in r.values() for r in rows), f"bad table {path.name}")
    return rows


def same(value, expected, note):
    check(math.isclose(float(value), float(expected), rel_tol=3e-9, abs_tol=3e-8), note)


def tool(engine, assets, *args):
    invoked = subprocess.run([engine, *args], env=dict(os.environ, APEX_ASSETS=str(assets)),
                             capture_output=True, text=True, timeout=45, check=False)
    check(invoked.returncode == 0, f"replay or engine rejected {args[0]}: {invoked.stderr.strip()}")
    return invoked.stdout


def course_geometry(path):
    with path.open() as stream:
        header = shlex.split(next(stream))
        nodes = [line.split() for line in stream if line.strip()]
    return header[2], header[5], [tuple(map(float, node[1:4])) for node in nodes]


def geometry_shape(topology, points):
    # Translate/rotate/scale invariance through pairwise distances. Reflection and reverse
    # order have the same distance multiset. Rounded ratios catch relabelled routes.
    distances = sorted(math.dist(a, b) for i, a in enumerate(points) for b in points[i+1:])
    return topology, tuple(round(d/distances[-1], 4) for d in distances)


def check_content(root, engine, assets):
    audit = root/"catalog"
    with tempfile.TemporaryDirectory(prefix="catalog-", dir=root.parent) as directory:
        current = pathlib.Path(directory)
        tool(engine, assets, "career-audit", current)
        for filename in ("catalog.tsv", "fleet.tsv"):
            check((current/filename).read_bytes() == (audit/filename).read_bytes(), "catalog differs from trusted source")
    slots = table(audit/"catalog.tsv")
    fleet = table(audit/"fleet.tsv")
    check(len(slots) == EXPECTED_EVENT_COUNT and {int(x["round"]) for x in slots} == set(range(1,37)), "event coverage")
    check(len({x["title"] for x in slots}) == 36 and
          set(collections.Counter(x["tier"] for x in slots).values()) == {6}, "event tier or title duplication")
    check(tuple(x["track"] for x in slots if x["preview"] == "1") == COURSES, "original course identities missing")
    ids = [x["id"] for x in fleet]
    fields = tuple(key for key in fleet[0] if key not in ("index", "id"))
    check(tuple(ids[:8]) == FLEET and len(set(ids)) == EXPECTED_FLEET_COUNT and
          len({tuple(x[k] for k in fields) for x in fleet}) == EXPECTED_FLEET_COUNT, "fleet setup duplication")
    authored = sorted((assets/"tracks").glob("*.course"))
    cooked = sorted((root/"cooked").glob("*.course"))
    check([course_geometry(p)[0] for p in authored] == list(COURSES)+
          [course_geometry(p)[0] for p in authored[12:]], "preview track order changed")
    check(len(authored) == len(cooked) == EXPECTED_COURSE_COUNT, "course count")
    shapes = set()
    for p in cooked:
        identity, topology, points = course_geometry(p)
        check(identity == p.stem, "duplicated course identity")
        shape = geometry_shape(topology, points)
        check(shape not in shapes, "duplicated course geometry")
        shapes.add(shape)
    source_geometry = {course_geometry(p)[0]: course_geometry(p)[1:] for p in authored}
    for p in cooked:
        identity, topology, points = course_geometry(p)
        check(source_geometry.get(identity) == (topology, points), "course geometry differs from trusted source")
        gates = table(root/"cooked"/f"{identity}-timing.csv", ",")
        check([int(row["sector"]) for row in gates] == list(range(1,7)) and
              sorted(float(row["distance_m"]) for row in gates) == [float(row["distance_m"]) for row in gates],
              "cooked sector order")
    tests = table(root/"courses"/"course-check.tsv")
    check(len(tests) == 36 and {x["track"] for x in tests if x["subject"] == "course"} == {x["track"] for x in slots} and
          {x["car"] for x in tests if x["subject"] == "fleet"} == set(ids) and
          all(x["outcome"] == "FINISHED" and x["sectors"] == "6" for x in tests), "course or fleet completion")
    return slots, fleet


def read_input(path):
    check(path.is_file() and path.stat().st_size < 8*1024*1024, f"missing or oversized replay {path.name}")
    lines = path.read_text().splitlines()
    version = int(lines[0].split()[1])
    check(version in (2,3) and lines[0].startswith("APEX_REPLAY "), "unsupported replay source")
    slabel, *fields = lines[1].split()
    keys = ("track","car","format","laps","entrants","wet","skill","seed","baseline","grid")
    check(slabel == "session" and len(fields)==len(keys), "malformed replay input")
    session = dict(zip(keys,fields))
    conditions = lines[2].split()[1:] if version == 3 else ("0", "-1", "0", "0")
    _, *tune = lines[2+(version==3)].split()
    _, *initial = lines[3+(version==3)].split()
    _, *result = lines[4+(version==3)].split()
    return session, conditions, tune, initial, result, lines[5+(version==3):]


def replay(engine, assets, path, expected_course=None):
    session, conditions, tune, initial, claim, controls = read_input(path)
    check(expected_course is None or session["track"] == expected_course, "career replay input mismatch")
    trace = tool(engine, assets, "audit-replay", path)
    entrants, timings, laps = {}, collections.defaultdict(list), collections.defaultdict(list)
    gates = collections.defaultdict(list)
    for line in trace.splitlines():
        kind, *parts = line.split("\t")
        if kind == "state":
            digest, ticks = parts
        elif kind == "entrant":
            i, outcome, time, delay, penalty, completed_laps, service, fuel, damage, temp, wear, contacts, *sectors = parts
            entrants[int(i)] = (outcome, float(time), float(delay), float(penalty), int(completed_laps),
                                 int(service), float(fuel), float(damage), float(temp), float(wear), int(contacts))
            timings[int(i)] = [float(t) for t in sectors]
        elif kind == "motion":
            motion = list(map(float, parts))
        elif kind == "lap":
            laps[int(parts[0])].append(float(parts[1]))
        else:
            check(kind == "gate", "unrecognized timing trace")
            i, number, tick = map(int, parts[:3])
            sector, ax, ay, az, bx, by, bz, gx, gy, gz, tx, tz, width = map(float, parts[3:])
            a = (ax-gx)*tx+(az-gz)*tz
            b = (bx-gx)*tx+(bz-gz)*tz
            check(a < 0 <= b and b-a >= 1e-9 and number == len(gates[i])+1, "invalid swept gate order")
            fraction = -a/(b-a)
            off = (ax+fraction*(bx-ax)-gx)*tz-(az+fraction*(bz-az)-gz)*tx
            height = ay+fraction*(by-ay)-gy
            check(abs(off) <= width+1e-8 and abs(height) <= 5+1e-8, "swept gate left legal aperture")
            gates[i].append((tick/TICK_HZ-3-(1-fraction)/TICK_HZ, sector))
    check(digest == claim[4] and int(ticks) == int(claim[5]) == len(controls), "state or input tick mismatch")
    check(set(entrants) == set(range(int(session["entrants"]))), "entrant count mismatch")
    for i, data in entrants.items():
        outcome, time, delay, penalty, completed_laps, service, fuel, damage, temp, wear, _ = data
        check(outcome in OUTCOMES and 0 <= fuel and 0 <= damage <= 1 and 10 <= temp <= 145 and 0 <= wear <= 1,
              "impossible tire or vehicle state")
        check(len(gates[i]) == len(timings[i]) and len(laps[i]) == completed_laps, "missing timing event")
        elapsed = 0
        for (absolute, swept_sector), sector in zip(gates[i], timings[i]):
            check(sector > 0, "nonpositive sector duration")
            elapsed += sector
            same(swept_sector, sector, "swept sector time claim")
            same(elapsed, absolute-delay, "sector clock does not match geometry")
        for lap, start in zip(laps[i], range(0, completed_laps*6, 6)):
            same(lap, math.fsum(timings[i][start:start+6]), "lap time does not reconcile with sectors")
        if outcome == "FINISHED" and int(session["format"]) != 8:
            same(time, elapsed+penalty, "finish time does not reconcile with sectors and penalties")
            check(completed_laps == int(session["laps"]) and len(timings[i]) == completed_laps*6 and
                  (int(session["format"]) != 7 or service), "invalid finish, lap count or pit requirement")
    finished = [data for data in entrants.values() if data[0] == "FINISHED"]
    score = lambda d: d[1]+(d[2] if conditions[0] == "2" else 0)
    check(finished == sorted(finished,key=score), "race order does not reconcile with timing")
    return session, conditions, tune, initial, digest, controls, entrants, timings, motion


def verify_career(root, slots, fleet, engine, assets, witness):
    folder = root/f"witness-{witness}"
    rows = iter(table(folder/"progress.tsv"))
    actions = table(folder/"garage.tsv", empty=True)
    action_names = ["repair","refuel","gravel","rain"] if witness else []
    check([x["action"] for x in actions] == action_names, "missing garage recovery path")
    for row in actions:
        check(0 <= float(row["damage"]) <= 1 and 0 <= float(row["fuel"]) and 0 <= int(row["credits"]) <= 10000,
              "invalid garage state")
    balances = {x["id"]: (float(x["tank"]), 0.) for x in fleet}
    credits, points, cleared, races = 150, 0, 0, 0
    grid = None
    for event in slots:
        r = int(event["round"])
        expected_sessions = ["qualifying"]
        if witness and r == 3:
            expected_sessions.append("retry")
        expected_sessions.extend(f"heat-{i+1}" for i in range(int(event["heats"])))
        series = collections.defaultdict(lambda: [0, 0.])
        for name in expected_sessions:
            row = next(rows, None)
            check(row is not None and int(row["round"]) == r and row["session"] == name,
                  "missing or out-of-order career session")
            path = folder/f"{r}-{name}.replay"
            check(10 <= float(row["tire_c"]) <= 145 and 0 <= float(row["wear"]) <= 1, "impossible tire state")
            session, conditions, tune, initial, digest, controls, order, sectors, _ = replay(engine, assets, path, event["track"])
            player = order[0]
            outcome,time,_,penalty,_,serviced,fuel,damage,temp,wear,_ = player
            car = fleet[int(session["car"])]["id"]
            check(row["car"] == car and session["track"] == event["track"] and conditions[3] == "1" and row["state"] == digest,
                  "career replay input mismatch")
            for key, value in (("time",time),("sectors",len(sectors[0])),("penalty",penalty),("serviced",serviced),
                               ("tire_c",temp),("wear",wear)):
                same(row[key], value, f"career replay differs from {key} claim")
            same(session["skill"], .48 if witness else .57, "unexpected skill condition")
            check(row["outcome"] == outcome and int(session["baseline"]) == 0, "unexpected outcome or baseline planner")
            medal, heat = 0, 0
            wetness = float(event["wetness"])
            if name == "qualifying":
                target = float(event["target"])*.75 if event["format"]=="8" else float(event["target"])/int(event["laps"])
                check(outcome == "FINISHED" and time <= target*1.4 and [session[k] for k in ("format","laps","entrants")] == ["1","1","1"] and
                      int(session["grid"]) == 0 and list(conditions[:2]) == ["0","-1"],
                      "invalid qualifying outcome")
                grid = max(0,min(int(event["grid"])-1,int((time/target-.58)*10)))
                same(initial[0], -1, "qualifying uses persistent fuel")
                same(initial[1], 0, "qualifying uses persistent damage")
                offset = 0
            else:
                offset = int(name[-1])-1 if name.startswith("heat-") else 0
                wetness = min(1,wetness+offset*.08)
                tail = float(event["final_wetness"])
                expected_tail = min(1,tail+offset*.08) if tail>=0 else -1
                check([session[k] for k in ("format","laps","entrants")] == [event[k] for k in ("format","laps","grid")] and
                      int(session["grid"]) == grid and conditions[0] == event["start"] and conditions[2] == event["night"],
                      "session rules differ from championship source")
                same(conditions[1], expected_tail, "weather transition differs from championship source")
                same(initial[0], balances[car][0], "career fuel continuity")
                same(initial[1], balances[car][1], "career damage continuity")
                balances[car] = fuel, damage
                if name == "retry":
                    recoveries=sum(bool(int(c.split()[3]) & 8) for c in controls)
                    check(outcome == "DNF" and penalty == 30 and recoveries >= 6,
                          "missing penalty and retry path")
                elif name.startswith("heat-"):
                    races += 1
                    check(outcome == "FINISHED" or outcome == "ELIMINATED" and event["format"] == "8" and sectors[0],
                          "invalid event clearance")
                    if witness and r==15:
                        check(tune[0]=="2" and [a["compound"] for a in actions[2:]] == ["1","2"],
                              "missing rain tire change")
                    for place, (i,data) in enumerate(order.items()):
                        if data[0] == "FINISHED":
                            series[i][0] += len(order)-place
                        series[i][1] += data[1] if data[0] == "FINISHED" else 2600
                    heat = offset+1
                    if heat == int(event["heats"]):
                        heat = 0
                        cleared += 1
                        result = (series[0][0], -series[0][1])
                        first = not any((value[0],-value[1])>result for value in series.values()) if offset else next(iter(order)) == 0
                        medal = 1
                        if outcome=="FINISHED" and series[0][1]/int(event["heats"]) <= float(event["target"]):
                            medal = 3 if first else 2
                        points += medal
                        credits += 35*medal
            same(session["wet"], wetness, "weather differs from championship source")
            check(int(session["seed"]) == r*11+offset,"career seed differs from source")
            check(int(row["medal"]) == medal and int(row["credits"]) == credits and int(row["points"]) == points and
                  int(row["cleared"]) == cleared and int(row["heat"]) == heat,"invalid championship award or progression")
            if name == "retry":
                tank = float(next(x["tank"] for x in fleet if x["id"]==car))
                repaired, filled = actions[:2]
                credits -= math.ceil(damage*180)
                check(int(repaired["credits"]) == credits and float(repaired["damage"]) == 0,"repair charge does not reconcile")
                credits -= math.ceil((tank-fuel)*.8)
                check(int(filled["credits"]) == credits and float(filled["fuel"]) == tank,"fuel charge does not reconcile")
                balances[car] = tank,0
    check(next(rows,None) is None and cleared == EXPECTED_EVENT_COUNT, "final progression or evidence denominator")
    check({p.name for p in folder.glob("*.replay")} == {f'{r["round"]}-{r["session"]}.replay' for r in table(folder/"progress.tsv")},
          "extra or missing replay entries")
    return {"clearances":cleared,"race_witnesses":races,"points":points}


def verify_ai(root, slots, fleet, engine, assets):
    directory = root/"ai"
    runs = collections.defaultdict(list)
    for shard in range(6):
        for row in table(directory/f"ai-{shard}.tsv"):
            i = int(row["race"])
            check(i//100 == shard, "held-out race outside its shard")
            runs[i].append(row)
    check(sorted(runs) == list(range(EXPECTED_RACES)), "held-out race denominator")
    finish_rates, contacts, times = [], [], []
    entrants, finishes, failures = 0, 0, collections.Counter()
    for i, rows in runs.items():
        event = slots[(i*17)%len(slots)]
        grid = int(event["grid"])
        check([int(row["entrant"]) for row in rows] == list(range(grid)), "held-out entrant denominator")
        race_contact = False
        counts = collections.Counter()
        for row in rows:
            check(row["track"] == event["track"] and int(row["seed"]) == 7201+i*13 and
                  row["outcome"] in OUTCOMES[1:] and 0 < int(row["ticks"]) < 260000,
                  "held-out race identity or terminal state")
            check(int(row["contacts"]) >= 0 and 0 <= int(row["resets"]) <= 6, "invalid held-out contact or reset count")
            race_contact |= int(row["contacts"]) > 0
            counts[row["outcome"]] += 1
            if row["outcome"] == "FINISHED" and event["format"] != "8":
                check(int(row["sectors"]) == 6*int(event["laps"]) and
                      (event["format"] != "7" or row["serviced"] == "1"), "held-out finish missed gate or pit")
                times.append(float(row["seconds"]))
        contacts.append(race_contact)
        failures.update({k:v for k,v in counts.items() if k != "FINISHED"})
        if event["format"] != "8":
            finish_rates.append(counts["FINISHED"]/grid)
            entrants += grid
            finishes += counts["FINISHED"]
        if i%100 == 0:
            path = directory/f"heldout-{i}.replay"
            session, _, _, _, _, controls, verified, sectors, _ = replay(engine, assets, path)
            check(int(session["seed"]) == 7201+i*13 and session["car"] == str((i//7)%len(fleet)), "held-out replay setup")
            for row in rows:
                lane = int(row["entrant"])
                data = verified[lane]
                check(row["outcome"] == data[0] and int(row["contacts"]) == data[10] and
                      int(row["sectors"]) == len(sectors[lane]) and int(row["ticks"]) == len(controls),
                      "held-out replay result mismatch")
                same(row["seconds"], data[1], "held-out replay time mismatch")
    def interval(values):
        # Resample races, keeping all entrants in each race together.
        import random
        rng = random.Random(718)
        samples = sorted(statistics.fmean(rng.choices(values,k=len(values))) for _ in range(1000))
        return samples[25], samples[974]
    fraction = finishes/entrants
    return {"races":len(runs),"non_elimination_entrants":entrants,"non_elimination_finishers":finishes,
            "entrant_finish_rate":fraction,"race_mean_finish_rate":statistics.fmean(finish_rates),
            "race_mean_finish_95_interval":interval(finish_rates),"any_contact_rate":statistics.fmean(contacts),
            "any_contact_95_interval":interval(contacts),"median_finisher_seconds":statistics.median(times),
            "terminal_failures":dict(failures),"finish_floor_passed":fraction>=.90}


def verify_comparison(root, engine, assets):
    directory = root/"comparison"
    rows = table(directory/"comparison.tsv")
    endpoints = ("track_distance_m","speed_m_s","brake_j","tire_j")
    differences = {}
    for course in ("oxide","hoarfrost","gantry","basaltrun"):
        for level,skill in (("steady",.4),("fast",.72)):
            previous = None
            values = {}
            for arm in ("base","tuned"):
                name = f"{course}-{level}-{arm}"
                row = next(r for r in rows if r["course"]==course and float(r["skill"])==skill and r["arm"]==arm)
                session, _, tune, initial, _, controls, order, _, motion = replay(engine,assets,directory/(name+".replay"))
                check(session["track"]==course and float(session["skill"])==skill and row["finish"]==order[0][0],
                      "comparison identity or terminal outcome")
                same(row["time_s"], order[0][1], "comparison finish seconds")
                same(row["same_input_ticks"],len(controls),"comparison tick denominator")
                for key,actual in zip(endpoints,motion):
                    same(row[key],actual,"comparison telemetry endpoint mismatch")
                telemetry = table(directory/(name+".csv"),",")
                same(telemetry[-1]["tick"],len(controls),"comparison trace is truncated")
                same(telemetry[-1]["speed"],motion[1],"comparison speed trace mismatch")
                for sample in telemetry:
                    for i in range(4):
                        load,grip,fx,fy,temp,wear = (float(sample[f"{k}_{i}"]) for k in ("load","grip","fx","fy","temp","wear"))
                        check(0<=load<=50000 and 0<=grip<=2 and 10<=temp<=145 and 0<=wear<=1 and
                              math.hypot(fx,fy)<=grip*load*1.3+1e-5,"impossible tire force or temperature")
                if previous is not None:
                    old_session, old_tune, old_initial, old_controls = previous
                    expanded = lambda t: t if len(t)==10 else [*t,"200"]
                    tune_changes = [i for i,(a,b) in enumerate(zip(expanded(old_tune),expanded(tune)))
                                    if float(a)!=float(b)]
                    check(session==old_session and initial==old_initial and controls==old_controls and
                          tune_changes==[{"oxide":2,"hoarfrost":9,"gantry":3,"basaltrun":4}[course]],
                          "comparison did not hold controls and initial conditions constant")
                previous = session,tune,initial,controls
                values[arm] = motion
            delta = {key:tuned-base for key,tuned,base in zip(endpoints,values["tuned"],values["base"])}
            check(abs(delta["brake_j"])+abs(delta["tire_j"])>1e-4,"setup produced no physical change")
            differences[f"{course}-{level}"] = delta
    check(len(rows)==16,"comparison denominator")
    full = table(directory/"hoarfrost-full-laps.tsv")
    check([row["arm"] for row in full] == ["base","tuned"], "Hoarfrost full comparison denominator")
    duel = {}
    common = None
    for row in full:
        arm = row["arm"]
        path = directory/f"hoarfrost-full-{arm}.replay"
        session, conditions, tune, initial, _, controls, order, sectors, motion = replay(engine,assets,path,"hoarfrost")
        prefix_session, prefix_conditions, prefix_tune, prefix_initial, _, prefix = read_input(
            directory/f"hoarfrost-steady-{arm}.replay")
        count = int(row["same_input_ticks"])
        check((session,conditions,tune,initial) == (prefix_session,prefix_conditions,prefix_tune,prefix_initial)
              and controls[:count] == prefix and len(prefix)==count, "full comparison input mismatch")
        check(common is None or common==prefix,"full comparison did not use the same control prefix")
        common=prefix
        steer = controls[count-1].split()[2]
        check(len(controls)-count <= 300 and all(c == f"1024 0 {steer} 0" for c in controls[count:]),
              "invalid full comparison continuation")
        player = order[0]
        check(player[0]=="FINISHED" and len(sectors[0])==6 and player[3]==0,"full comparison lap is incomplete")
        for key,value in zip(("finish_tick","finish_s","brakes_j","tire_j","penalty_s"),
                             (len(controls),player[1],motion[2],motion[3],player[3])):
            same(row[key],value,"full comparison result mismatch")
        duel[arm] = {"seconds":player[1],"brakes_j":motion[2],"tire_j":motion[3],"finish_tick":len(controls)}
    return differences,duel


def verify_all(directory, engine, assets):
    slots,fleet = check_content(directory,engine,assets)
    witnesses = [verify_career(directory,slots,fleet,engine,assets,w) for w in EXPECTED_WITNESSES]
    first,second = [table(directory/f"witness-{w}"/"progress.tsv") for w in EXPECTED_WITNESSES]
    a = {(x["round"],x["session"]):x["state"] for x in first}
    b = {(x["round"],x["session"]):x["state"] for x in second if x["session"]!="retry"}
    check(a.keys()==b.keys() and all(a[k]!=b[k] for k in a), "reused career witness")
    comparison,duel=verify_comparison(directory,engine,assets)
    return {"events":len(slots),"courses":EXPECTED_COURSE_COUNT,"vehicles":len(fleet),"witnesses":witnesses,
            "ai":verify_ai(directory,slots,fleet,engine,assets),"comparison":comparison,"finished_setup_laps":duel}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("directory",type=pathlib.Path)
    parser.add_argument("--repo",type=pathlib.Path,default=pathlib.Path("."))
    parser.add_argument("--expected",required=True)
    parser.add_argument("--engine",type=pathlib.Path,help=argparse.SUPPRESS)
    args = parser.parse_args()
    directory = args.directory.resolve()
    claimed = json.loads((directory/"SOURCE_INPUTS.json").read_text())
    expected = git(args.repo,"rev-parse",args.expected+"^{commit}").decode().strip()
    check(claimed == {"commit":expected,"inputs":trusted_inputs(args.repo,expected)},"trusted source manifest mismatch")
    check(json.loads((directory/"MANIFEST.json").read_text()) == manifest(directory),"artifact checksum or count mismatch")
    if args.engine:
        engine = args.engine.resolve()
        metrics = verify_all(directory,engine,engine.parent.parent/"assets")
    else:
        with tempfile.TemporaryDirectory(prefix="career-verify-",dir=directory.parent) as tmp:
            clean = pathlib.Path(tmp)/"clean"
            clean_archive(args.repo,expected,clean,claimed["inputs"])
            subprocess.run(["make","-j4","headless"],cwd=clean,check=True,stdout=sys.stderr,timeout=180)
            metrics = verify_all(directory,clean/"build/apex-tool",clean/"assets")
    print(json.dumps(metrics,indent=2))


if __name__ == "__main__":
    try:
        main()
    except (ValueError,OSError,KeyError,IndexError,StopIteration,subprocess.SubprocessError) as error:
        sys.exit(f"career verification: {error}")
