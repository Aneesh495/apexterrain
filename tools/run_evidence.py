#!/usr/bin/env python3
"""Produce immutable observations and semantic verifier controls from a clean source archive."""
import argparse
import csv
import json
import os
import pathlib
import platform
import re
import shutil
import subprocess
import tarfile
import tempfile
import time

from verify import digest, git, manifest, trusted_inputs


def json_file(path, data):
    path.write_text(json.dumps(data, indent=2, sort_keys=True)+"\n")


def write_manifest(root):
    json_file(root/"MANIFEST.json", manifest(root))


def inventory(repo, machine_cap):
    disk = shutil.disk_usage(repo)
    project = sum(f.stat().st_size for f in repo.rglob("*") if f.is_file() and not f.is_symlink())
    if disk.used+400_000_000>machine_cap or project+400_000_000>5_000_000_000:
        raise RuntimeError(f"storage budget cannot reserve 400 MB: machine uses {disk.used} bytes, cap {machine_cap} bytes")
    return {"disk_used_bytes": disk.used,"project_observed_bytes": project}


def clean_archive(repo, ref, checkout, inputs):
    checkout.mkdir()
    with subprocess.Popen(["git","-C",str(repo),"archive",ref],stdout=subprocess.PIPE) as process:
        with tarfile.open(fileobj=process.stdout,mode="r|") as archive:
            archive.extractall(checkout,filter="data")
        if process.wait():
            raise RuntimeError("clean source archive failed")
    for name, expected in inputs.items():
        if digest((checkout/name).read_bytes())!=expected:
            raise RuntimeError(f"archive bytes differ from Git object {name}")


def replace_replay(root, mutation):
    path = root/"walkthrough"/"oxide-assisted.replay"
    rows = path.read_text().splitlines()
    result = next(i for i, line in enumerate(rows) if line.startswith("result "))
    header = rows[result].split()
    if mutation=="lap":
        header[2] = str(float(header[2]) - 1.25)
    elif mutation=="sector":
        header[3] = str(int(header[3]) - 1)
    else:
        control = rows[result+1+1200].split()
        control[0] = "0" if control[0]!="0" else "4096"
        rows[result+1+1200] = " ".join(control)
    rows[result] = " ".join(header)
    path.write_text("\n".join(rows)+"\n")


def mutate_telemetry(root, column, value):
    path = root/"walkthrough"/"oxide-assisted.csv"
    with path.open(newline="") as stream:
        reader = csv.DictReader(stream)
        rows = list(reader)
        fields = reader.fieldnames
    rows[500][column] = value
    with path.open("w",newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields)
        writer.writeheader()
        writer.writerows(rows)


def verifier(repo, root, ref, engine):
    return [os.fspath(pathlib.Path(os.sys.executable)),str(repo/"tools"/"verify.py"),str(root),
            "--repo",str(repo),"--expected",ref,"--engine",str(engine)]


def negative_controls(repo, root, ref, engine):
    def wrong_source(copy):
        path=copy/"SOURCE_INPUTS.json"
        rows=json.loads(path.read_text())
        rows["inputs"]["src/vehicle.cpp"]="0"*64
        json_file(path,rows)

    def corrupt(copy):
        with (copy/"physics.log").open("ab") as f:
            f.write(b"extra bytes")

    controls = (
        ("impossible-traction", lambda p: mutate_telemetry(p,"fx_0","5000000"), True, "traction capacity"),
        ("unaccounted-work", lambda p: mutate_telemetry(p,"work_drive_j","700000000"), True, "kinetic energy balance"),
        ("fabricated-lap", lambda p: replace_replay(p,"lap"), True, "physical result"),
        ("skipped-gate", lambda p: replace_replay(p,"sector"), True, "physical result"),
        ("wrong-control", lambda p: replace_replay(p,"control"), True, "physical result"),
        ("wrong-trusted-source", wrong_source, True, "trusted source manifest"),
        ("missing-raw-table", lambda p: (p/"soak"/"soak.csv").unlink(), True, "missing or invalid raw table"),
        ("corrupt",corrupt,False,"artifact checksum"),
    )
    reports=[]
    for name, mutate, rehash, reason in controls:
        with tempfile.TemporaryDirectory(prefix="negative-",dir=root.parent) as folder:
            copy=pathlib.Path(folder)/"bundle"
            shutil.copytree(root,copy)
            mutate(copy)
            if rehash:
                write_manifest(copy)
            invocation=verifier(repo,copy,ref,engine)
            probe=subprocess.run(invocation,text=True,capture_output=True,timeout=110)
            report={"name":name,"rehash":rehash,"argv":invocation,"exit":probe.returncode,
                    "stderr":probe.stderr.strip(),"expected":reason}
            reports.append(report)
            if probe.returncode==0 or reason not in probe.stderr:
                json_file(root/"NEGATIVE_CONTROLS.json",reports)
                raise RuntimeError(f"negative control failed: {name}, exit {probe.returncode}, {probe.stderr}")
    json_file(root/"NEGATIVE_CONTROLS.json",reports)


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--run-id",required=True)
    parser.add_argument("--profile",choices=("full","diagnostic"),required=True)
    parser.add_argument("--gpu",action="store_true")
    parser.add_argument("--machine-cap",type=int,default=400_000_000_000)
    args=parser.parse_args()
    if re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]{0,63}",args.run_id) is None:
        parser.error("invalid run id")

    repo=pathlib.Path(__file__).resolve().parent.parent
    out=repo/"evidence"/args.run_id
    timestamp=lambda: time.strftime("%Y-%m-%dT%H:%M:%SZ",time.gmtime())
    initial_resources=inventory(repo,args.machine_cap)
    out.mkdir(parents=True)
    ref=git(repo,"rev-parse","HEAD").decode().strip()
    inputs=trusted_inputs(repo,ref)
    json_file(out/"SOURCE_INPUTS.json",{"commit":ref,"inputs":inputs})
    json_file(out/"DATASETS.json",{"external":[],"source":"authored synthetic courses and vehicle specifications",
              "track_sources":{k:v for k,v in inputs.items() if k.startswith("assets/tracks/")}})
    full=args.profile=="full"
    run_gpu=args.gpu or full
    def version(*cmd):
        p=subprocess.run(cmd,capture_output=True,text=True,check=False)
        return p.stdout.strip().splitlines()[0] if p.stdout.strip() else "unavailable"
    environment={"profile":args.profile,"run_id":args.run_id,"start_utc":timestamp(),
        "platform":platform.platform(),"machine":platform.machine(),"logical_cpu":os.cpu_count(),
        "build":version("clang++","--version"),"raylib":version("pkg-config","--modversion","raylib"),
        "machine_cap_bytes":args.machine_cap,"precision":"IEEE 754 binary64 with contraction disabled","tick_hz":120,"vehicle_substeps":2,
        "cpu_reference":"Apple M2 MacBook Air 8 CPU cores, 16 GB; GPU 10 cores",
        "actual_cpu":version("sysctl","-n","machdep.cpu.brand_string"),"gpu_requested":run_gpu}
    json_file(out/"ENVIRONMENT.json",environment)
    resources=[dict(initial_resources,event="before",time=timestamp())]
    failed=[]
    metrics=None
    checked=False

    with tempfile.TemporaryDirectory(prefix="apex-reference-",dir=repo/"evidence") as temp:
        checkout=pathlib.Path(temp)/"clean"
        clean_archive(repo,ref,checkout,inputs)
        engine=checkout/"build"/"apex-tool"
        game=checkout/"build"/"gravel-circuit"
        env=dict(os.environ,APEX_ASSETS=str(checkout/"assets"))

        def run(name,argv,timeout=120,required=True):
            started=time.monotonic()
            print(f"{name}...", flush=True)
            stamp=timestamp()
            invocation=[str(a) for a in argv]
            with (out/(name+".log")).open("wb") as log:
                try:
                    code=subprocess.run(invocation,cwd=checkout,stdout=log,stderr=subprocess.STDOUT,
                                        check=False,timeout=timeout,env=env).returncode
                except subprocess.TimeoutExpired:
                    code=124
                except OSError as error:
                    log.write(str(error).encode())
                    code=127
            details={"name":name,"argv":invocation,"start_utc":stamp,"exit":code,
                     "seconds":round(time.monotonic()-started,3),"required":required}
            with (out/"COMMANDS.jsonl").open("a") as stream:
                stream.write(json.dumps(details)+"\n")
            resources.append(dict(inventory(repo,args.machine_cap),event=name,time=timestamp()))
            json_file(out/"RESOURCES.json",resources)
            if code:
                failed.append(name)
            return code==0

        if run("build",["make","-j","4","build"],240):
            run("tire-fit",[os.sys.executable,"tools/fit_tire.py"])
            for name in ("physics","test"):
                run(name,["make","physics-check" if name=="physics" else "test"])
            for name,method,count in [
                ("cook","cook",None),("campaign","campaign",None),("profiles","profiles",None),
                ("walkthrough","walkthrough",None),("pairs","paired",200 if full else 12),
                ("races","races",300 if full else 12),("ticks","bench",None),("soak","soak",7200 if full else 120)]:
                target={"cook":"cooked","pairs":"paired","ticks":"bench"}.get(name,name)
                run(name,[engine,method,out/target,*([count] if count else [])],1500 if full else 180)
            if run_gpu:
                for tag,w,h in [("normal",1280,800),("constrained",850,530)]:
                    run(f"gpu-{tag}",[game,"--state",checkout/("gpu-state-"+tag),"--capture",out/"gpu"/tag,
                                      "--size",w,h],60)
                if full:
                    run("gpu-real-time",[game,"--state",checkout/"gpu-state-real-time","--capture",out/"gpu"/"real-time",
                                         "--real-time-capture"],120)
        json_file(out/"ACCEPTANCE.json",{"status":"unverified","profile":args.profile,"failed_commands":failed,
                  "publication":"unverified","manual_full_campaign":"unverified","external_trace":"unverified"})
        write_manifest(out)
        if not failed:
            process=subprocess.run(verifier(repo,out,ref,engine),text=True,capture_output=True,timeout=120)
            (out/"verification.log").write_text(process.stdout+process.stderr)
            if process.returncode:
                failed.append("independent verification")
            else:
                metrics=json.loads(process.stdout)
                write_manifest(out)
                try:
                    negative_controls(repo,out,ref,engine)
                    checked=True
                except RuntimeError as error:
                    (out/"negative-error.log").write_text(str(error))
                    failed.append("negative controls")
        coverage={
            "G01":"passed" if checked else "unverified","G02":"passed" if checked else "unverified",
            "G03":"passed" if checked else "unverified","G04":"passed" if checked else "unverified","G05":"passed" if checked else "unverified",
            "G06":"passed" if checked else "unverified","G07":"passed" if checked else "unverified",
            "G08":"passed" if checked else "unverified","G09":"passed" if checked and full else "unverified",
            "G10":"passed" if checked else "unverified","G11":"unverified","G12":"unverified","G13":"passed" if checked and full and "real-time" in metrics["native"] else "unverified",
            "G14":"passed" if checked else "unverified","G15":"unverified","G16":"passed" if checked else "unverified",
        }
        json_file(out/"COVERAGE.json",coverage)
        json_file(out/"ACCEPTANCE.json",{"profile":args.profile,"status":"incomplete" if full else "diagnostic",
                  "verified_executed_workloads":checked,"metrics":metrics,"failed_workloads":failed,
                  "manual_full_campaign":"unverified","publication":"unverified","external_trace":"unverified"})
        write_manifest(out)
        if not failed:
            process=subprocess.run(verifier(repo,out,ref,engine),text=True,capture_output=True,timeout=120)
            if process.returncode:
                print(process.stderr,end="")
                return 1
        print(out)
    return int(bool(failed) or full)


if __name__=="__main__":
    raise SystemExit(main())
