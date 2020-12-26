#!/usr/bin/env python3
"""Build and verify an offline arm64 macOS application bundle."""
import argparse
import hashlib
import os
import pathlib
import plistlib
import platform
import re
import shutil
import subprocess
import tempfile

VERSION = "0.2.0"
BUILD_NAME = "Gravel Circuit.app"
LAUNCHER = """#!/bin/sh
set -eu
contents=$(CDPATH= cd "$(dirname "$0")/.." && pwd)
export APEX_ASSETS="$contents/Resources/assets"
export APEX_STATE="${APEX_STATE:-$HOME/Library/Application Support/Gravel Circuit}"
exec "$contents/MacOS/gravel-circuit" "$@"
"""


def command(*argv):
    return subprocess.check_output(argv,text=True).strip()


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--build",default="build",type=pathlib.Path)
    parser.add_argument("--output",default="dist",type=pathlib.Path)
    parser.add_argument("--revision",help=argparse.SUPPRESS)
    args=parser.parse_args()
    if (platform.system(),platform.machine())!=("Darwin","arm64"):
        parser.error("this binary package requires a macOS arm64 build")
    project=pathlib.Path(__file__).resolve().parent.parent
    release=args.output.resolve()
    release.mkdir(parents=True,exist_ok=True)
    program=(args.build/"gravel-circuit").resolve()
    linked=command("otool","-L",str(program))
    if any(c in linked for c in ("/opt/homebrew","/usr/local","@rpath","@loader_path")):
        raise RuntimeError("game has an external runtime library")
    if "arm64" not in command("lipo","-archs",str(program)).split():
        raise RuntimeError("built game is not arm64")
    tools=["codesign","ditto","lipo","otool"]
    if any(not shutil.which(tool) for tool in tools):
        raise RuntimeError("Apple command line developer tools are required")
    rev=args.revision or command("git","-C",str(project),"rev-parse","HEAD")
    if re.fullmatch(r"[0-9a-f]{40}",rev) is None:
        parser.error("invalid source revision")
    with tempfile.TemporaryDirectory(prefix="gravel-package-",dir=release) as work:
        work=pathlib.Path(work)
        app=work/BUILD_NAME
        contents=app/"Contents"
        macos=contents/"MacOS"
        resources=contents/"Resources"
        macos.mkdir(parents=True)
        resources.mkdir()
        shutil.copy2(program,macos/"gravel-circuit")
        shutil.copytree(project/"assets"/"tracks",resources/"assets"/"tracks")
        shutil.copytree(project/"docs"/"licenses",resources/"licenses")
        (resources/"BUILD_REVISION").write_text(rev+"\n")
        target=macos/"GravelCircuit"
        target.write_text(LAUNCHER)
        target.chmod(0o755)
        values={"CFBundleDevelopmentRegion":"en","CFBundleExecutable":"GravelCircuit",
            "CFBundleIdentifier":"org.apexterrain.gravelcircuit","CFBundleName":"Gravel Circuit",
            "CFBundleDisplayName":"Gravel Circuit","CFBundlePackageType":"APPL","CFBundleInfoDictionaryVersion":"6.0",
            "CFBundleVersion":"3","CFBundleShortVersionString":VERSION,"LSMinimumSystemVersion":"26.0",
            "NSHighResolutionCapable":True,"NSHumanReadableCopyright":"Original game by the Apex Terrain contributors"}
        with (contents/"Info.plist").open("wb") as stream:
            plistlib.dump(values,stream)
        command("codesign","--force","--sign","-",str(macos/"gravel-circuit"))
        command("codesign","--force","--sign","-",str(app))
        command("codesign","--verify","--deep","--strict",str(app))
        archive=work/"out.zip"
        command("ditto","-c","-k","--keepParent",str(app),str(archive))
        result=release/f"gravel-circuit-{VERSION}-macos-arm64.zip"
        os.replace(archive,result)
    checksum=hashlib.sha256(result.read_bytes()).hexdigest()
    result.with_suffix(".sha256").write_text(f"{checksum}  {result.name}\n")
    print(result)


if __name__=="__main__":
    main()
