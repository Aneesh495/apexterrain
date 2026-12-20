#!/bin/sh
set -eu
tool=$1
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"$tool" profiles "$tmp/profiles" >"$tmp/results"
source="$tmp/profiles/mica-s2.replay"
other="$tmp/profiles/lumen-r.replay"
ghost=$("$tool" import-ghost "$source" "$tmp/state")
if "$tool" import-ghost "$source" "$tmp/state" >"$tmp/out" 2>"$tmp/err"; then
    echo "an equal verified ghost was replaced" >&2
    exit 1
fi
grep -q 'an equal or faster verified ghost is already present' "$tmp/err"
cmp "$source" "$ghost"
cp "$other" "$ghost"
"$tool" import-ghost "$source" "$tmp/state" >"$tmp/out"
cmp "$source" "$ghost"
printf 'interrupted recording\n' >"$ghost"
"$tool" import-ghost "$source" "$tmp/state" >"$tmp/out"
cmp "$source" "$ghost"
echo 'PASS ghost import preserves an equal ghost and recovers invalid slots'
