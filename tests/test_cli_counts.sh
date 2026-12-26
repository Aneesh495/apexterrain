#!/bin/sh
set -eu
bin="$1"
"$bin" --help | grep -q "usage: apex-tool"
if "$bin" races /tmp/apex-cli-bad nope >/tmp/apex-cli-bad.out 2>/tmp/apex-cli-bad.err; then
  echo "invalid count succeeded" >&2
  exit 1
fi
grep -q "invalid count: nope" /tmp/apex-cli-bad.err
if "$bin" races /tmp/apex-cli-junk 2abc >/tmp/apex-cli-junk.out 2>/tmp/apex-cli-junk.err; then
  echo "trailing junk succeeded" >&2
  exit 1
fi
grep -q "invalid count: 2abc" /tmp/apex-cli-junk.err
echo "apex-tool count checks passed"
