#!/usr/bin/env python3
"""Run the frozen career workloads in an isolated archive of a Git revision."""

import argparse
import concurrent.futures
import csv
import json
import os
import pathlib
import platform
import re
import shutil
import subprocess
import sys
import tempfile
import time

from run_evidence import clean_archive, inventory, json_file, write_manifest
from verify import git, percent, trusted_inputs

MACHINE_CAP = 400_000_000_000


def change_row(path, field, value, index=0):
    with path.open(newline="") as stream:
        reader = csv.DictReader(stream,delimiter="\t")
        rows = list(reader)
        keys = reader.fieldnames
    rows[index][field] = value
    with path.open("w",newline="") as stream:
        writer = csv.DictWriter(stream,keys,delimiter="\t")
        writer.writeheader()
        writer.writerows(rows)


def change_replay(root, kind):
    path = root/"witness-0/1-qualifying.replay"
    lines = path.read_text().splitlines()
    i = next(i for i,line in enumerate(lines) if line.startswith("result "))
    if kind == "lap":
        fields = lines[i].split()
        fields[2] = str(float(fields[2])-1.25)
        lines[i] = " ".join(fields)
    elif kind == "control":
        fields = lines[i+1201].split()
        fields[0] = "0" if fields[0] != "0" else "4096"
        lines[i+1201] = " ".join(fields)
    else:
        fields = lines[1].split()
        fields[1] = "brine"
        lines[1] = " ".join(fields)
    path.write_text("\n".join(lines)+"\n")


def duplicate_course(root):
    original = root/"cooked/tideworks.course"
    copy = root/"cooked/windward.course"
    # Match the full route and topology while retaining a different course identity.
    copy.write_text(original.read_text().replace(" tideworks ", " windward ", 1))


def negative_controls(out, command):
    rows = []
    cases = (
        ("fake-lap",lambda p:change_replay(p,"lap"),"physical result",True),
        ("duplicate-course",duplicate_course,"duplicated course geometry",True),
        ("impossible-tire",lambda p:change_row(p/"witness-0/progress.tsv","tire_c","175"),"impossible tire state",True),
        ("invalid-award",lambda p:change_row(p/"witness-0/progress.tsv","medal","3"),"invalid championship award",True),
        ("changed-control",lambda p:change_replay(p,"control"),"physical result",True),
        ("input-mismatch",lambda p:change_replay(p,"course"),"career replay input mismatch",True),
        ("missing-replay",lambda p:(p/"witness-0/1-qualifying.replay").unlink(),"missing or oversized replay",True),
        ("unhashed-corruption",lambda p:(p/"witness-0/1-qualifying.replay").write_text("truncated"),"artifact checksum",False),
    )
    for name,mutate,reason,rehash in cases:
        with tempfile.TemporaryDirectory(dir=out.parent,prefix="career-control-") as tmp:
            copy=pathlib.Path(tmp)/"bundle"
            shutil.copytree(out,copy)
            mutate(copy)
            if rehash:
                write_manifest(copy)
            checked = subprocess.run([*command,copy],capture_output=True,text=True,timeout=75,check=False)
            rows.append({"case":name,"rehashed":rehash,"exit":checked.returncode,
                         "observed":checked.stderr.strip(),"expected":reason})
            if checked.returncode == 0 or reason not in checked.stderr:
                json_file(out/"NEGATIVE_CONTROLS.json",rows)
                raise RuntimeError(f"{name} did not fail for the expected reason: {checked.stderr.strip()}")
    json_file(out/"NEGATIVE_CONTROLS.json",rows)
    return rows


def version(*command):
    try:
        return subprocess.check_output(command,text=True,stderr=subprocess.DEVNULL,timeout=10).splitlines()[0]
    except (OSError,IndexError,subprocess.SubprocessError):
        return "unavailable"


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--run-id",required=True)
    parser.add_argument("--gpu",action="store_true")
    parser.add_argument("--jobs",type=int,default=4,choices=range(1,7))
    args=parser.parse_args()
    if re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]{0,63}",args.run_id) is None:
        parser.error("invalid run ID")
    repo=pathlib.Path(__file__).resolve().parent.parent
    resources=[inventory(repo,MACHINE_CAP)]
    ref=git(repo,"rev-parse","HEAD").decode().strip()
    inputs=trusted_inputs(repo,ref)
    out=repo/"evidence"/args.run_id
    out.mkdir(parents=True)
    json_file(out/"SOURCE_INPUTS.json",{"commit":ref,"inputs":inputs})
    json_file(out/"ENVIRONMENT.json",{"run_id":args.run_id,"started_utc":time.strftime("%Y-%m-%dT%H:%M:%SZ",time.gmtime()),
              "compiler":version("c++","--version"),"raylib":version("pkg-config","--modversion","raylib"),
              "platform":platform.platform(),"logical_cores":os.cpu_count(),
              "cpu":version("sysctl","-n","machdep.cpu.brand_string"),"tick_hz":120,"substeps":2,
              "heldout_seeds":"7201 + 13*race_index, race_index 0..599","gpu_requested":args.gpu})
    failed = []
    def keep(details):
        with (out/"COMMANDS.jsonl").open("a") as stream:
            stream.write(json.dumps(details)+"\n")
        if details["exit"]:
            failed.append(details["name"])
        print(f'{details["name"]} exit {details["exit"]} after {details["seconds"]:.2f}s',flush=True)

    native, metrics, negatives = {}, None, []
    with tempfile.TemporaryDirectory(prefix="career-source-",dir=out.parent) as place:
        clean=pathlib.Path(place)/"clean"
        clean_archive(repo,ref,clean,inputs)
        engine=clean/"build/apex-tool"
        env=dict(os.environ,APEX_ASSETS=str(clean/"assets"))
        def run(name,command,timeout=220):
            command=list(map(str,command))
            start=time.monotonic()
            timestamp=time.strftime("%Y-%m-%dT%H:%M:%SZ",time.gmtime())
            with (out/(name+".log")).open("w") as stream:
                try:
                    code=subprocess.run(command,cwd=clean,env=env,stdout=stream,stderr=subprocess.STDOUT,
                                        check=False,timeout=timeout).returncode
                except subprocess.TimeoutExpired:
                    code=124
                except OSError as error:
                    stream.write(str(error))
                    code=127
            return {"name":name,"argv":command,"utc":timestamp,"seconds":round(time.monotonic()-start,3),
                    "exit":code,"timeout":timeout}
        keep(run("build",["make","-j4","build" if args.gpu else "headless"]))
        if not failed:
            for name,command in (
                ("tests",["make","test"]),
                ("catalog",[engine,"career-audit",out/"catalog"]),
                ("cook",[engine,"cook",out/"cooked"]),
                ("courses",[engine,"course-check",out/"courses"]),
                ("comparison",[engine,"career-demo",out/"comparison"]),
            ):
                keep(run(name,command))
            parallel_jobs = [(f"witness-{i}",[engine,"career-playthrough",out/f"witness-{i}",i]) for i in range(2)]
            parallel_jobs += [(f"ai-{i}",[engine,"career-ai",out/"ai",i]) for i in range(6)]
            with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
                pending = [pool.submit(run,*job) for job in parallel_jobs]
                for finished in concurrent.futures.as_completed(pending):
                    keep(finished.result())
            resources.append(inventory(repo,MACHINE_CAP))
            keep(run("bench",[engine,"bench",out/"bench"]))
            keep(run("soak",[engine,"soak",out/"soak",7200],timeout=650))
            if args.gpu:
                keep(run("package",[sys.executable,clean/"tools/package.py","--revision",ref,
                                    "--output",clean/"dist"]))
                pkg=next((clean/"dist").glob("*.zip"),None)
                if pkg:
                    installed=clean/"installed"
                    keep(run("install",["ditto","-x","-k",pkg,installed]))
                    app=installed/"Gravel Circuit.app"
                    keep(run("signature",["codesign","--verify","--deep","--strict",app]))
                    for label,w,h,flags in (("normal",1280,800,["--real-time-capture"]),("compact",850,530,[])):
                        output=out/"native"/label
                        executable=app/"Contents/MacOS/GravelCircuit"
                        keep(run(f"native-{label}",[executable,"--capture",output,"--state",
                            clean/f"state-{label}","--size",w,h,*flags],timeout=120))
                        if not (output/"frames.csv").is_file():
                            continue
                        with (output/"frames.csv").open() as stream:
                            frames=[float(frame["ms"]) for frame in csv.DictReader(stream) if frame["mode"]=="real-time"]
                        if frames:
                            native[label]={"frames":len(frames),"p95_ms":percent(frames,.95),"p99_ms":percent(frames,.99)}
                        if (output/"rendered-session.replay").is_file():
                            keep(run(f"native-{label}-replay",[engine,"audit-replay",output/"rendered-session.replay"]))
                    license_capture=out/"native"/"license"
                    keep(run("native-license",[executable,"--capture-career",license_capture,"--state",
                             clean/"state-license"],timeout=75))
                    for name in ("license-qualifying","license-race"):
                        if (license_capture/(name+".replay")).is_file():
                            keep(run(name,[engine,"audit-replay",license_capture/(name+".replay")]))
        resources.append(inventory(repo,MACHINE_CAP))
        json_file(out/"RESOURCES.json",resources)
        # Keep the reference against the frozen preview independently visible.
        write_manifest(out)
        if not failed:
            command=[sys.executable,clean/"tools/career_verify.py","--repo",repo,"--expected",ref,"--engine",engine]
            started=time.monotonic()
            verification=clean/"verification-result.json"
            with verification.open("w") as stream:
                try:
                    process=subprocess.run(command+[out],cwd=clean,env=env,stdout=stream,stderr=subprocess.STDOUT,
                                           timeout=300,check=False)
                    status=process.returncode
                except subprocess.TimeoutExpired:
                    status=124
            shutil.copy2(verification,out/"verification.log")
            result={"name":"verification","argv":list(map(str,command+[out])),"exit":status,
                    "seconds":round(time.monotonic()-started,3),"timeout":300}
            keep(result)
            if not result["exit"]:
                metrics=json.loads((out/"verification.log").read_text())
                write_manifest(out)
                try:
                    negatives=negative_controls(out,command)
                except RuntimeError as error:
                    failed.append("semantic negative controls")
                    (out/"negative-error.log").write_text(str(error)+"\n")
    coverage = {
        "catalog": "passed" if metrics else "unverified",
        "career_replay_and_awards": "passed" if metrics else "unverified",
        "heldout_ai": ("passed" if metrics["ai"]["finish_floor_passed"] else "failed") if metrics else "unverified",
        "same_input_setup_response": "passed" if metrics else "unverified",
        "semantic_negative_controls": "passed" if len(negatives)==8 else "unverified",
        "native_arm64_render": "passed" if native.get("normal",{}).get("frames",0)>=3000 and
             native["normal"]["p99_ms"]<20 else "unverified",
        "gpu_allocation_and_multi_region_budgets": "unverified",
        "physical_controller_and_wheel": "unverified",
        "external_vehicle_calibration": "unverified",
        "production_and_history_floors": "unverified",
    }
    json_file(out/"ACCEPTANCE.json",{"scope":"career preview","source":ref,"failed_commands":failed,
              "coverage":coverage,"metrics":metrics,"native":native})
    write_manifest(out)
    print(out)
    return int(bool(failed) or metrics is None or not metrics["ai"]["finish_floor_passed"])


if __name__ == "__main__":
    sys.exit(main())
