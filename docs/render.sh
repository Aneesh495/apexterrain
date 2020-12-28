#!/bin/sh
set -eu
for path in docs/diagrams/*.dot; do
    dot -Tsvg "$path" -o "${path%.dot}.svg"
done
python3 docs/render_courses.py
python3 - <<'PY'
import pathlib
import re
import xml.etree.ElementTree as ET
paths = list(pathlib.Path("docs/diagrams").glob("*.svg"))
assert len(paths) >= 12
for p in paths:
    assert ET.parse(p).getroot().tag.endswith("svg"), p
for p in [pathlib.Path("README.md"), *pathlib.Path("docs").glob("*.md")]:
    content = p.read_text()
    assert "\u2014" not in content, p
    for target in re.findall(r"\]\(([^\s)]+)\)", content):
        if "://" in target or target.startswith("#"):
            continue
        assert (p.parent/target.split("#")[0]).exists(), (p, target)
print(f"Checked {len(paths)} SVGs and local document links")
PY
