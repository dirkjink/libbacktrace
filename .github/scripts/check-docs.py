#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause
"""Check the specification's structure and the rule IDs cited in the repository.

The rules of this repository live in docs/spec/, one file per area, each rule
under a heading "### <ID>: <title> {#<id>}" (docs/spec/index.md, "Rule
format"; decision record 0002, D7). This script keeps that structure honest:

- every spec file other than index.md and enforcement.md belongs to an area
  of the table in docs/spec/index.md; its rule headings have the format, the
  prefix of their area and the ID as anchor, and every ID occurs once;
- every rule has "*Enforced by:*" linking to at least one check in
  docs/spec/enforcement.md, and "*Rationale:*", unless it is withdrawn;
- every check in docs/spec/enforcement.md has "*Enforces:*", which lists
  exactly the rules that name the check;
- every rule ID cited in a tracked file exists, and a withdrawn one is cited
  only in a "Former IDs" section. Decision records (docs/decisions/) keep
  the IDs of their time, and docs/spec/index.md and this script use
  examples; they are exempt;
- the guide (docs/guide/) uses no RFC 2119 keyword in capitals outside code:
  it explains rules, it does not make them.

Findings print as "docs: <file>:<line>: <message>"; the exit code is 1 if
there is one. Runs in the job "Format, spelling and submodules" of the
Build workflow.

Usage: python3 .github/scripts/check-docs.py              check the repository
       python3 .github/scripts/check-docs.py --self-test  run the built-in cases
       python3 .github/scripts/check-docs.py --nav-pages  print the site path
                                                          of every page in the
                                                          nav of mkdocs.yml
"""

from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

SPEC = "docs/spec/"
SPEC_INDEX = SPEC + "index.md"
ENFORCEMENT = SPEC + "enforcement.md"
GUIDE = "docs/guide/"
# Cite IDs that are gone or were never assigned: decision records keep the
# state of their time, the format description and this script's self-test
# use examples.
CITATION_EXEMPT = ("docs/decisions/", SPEC_INDEX, ".github/scripts/check-docs.py")

# A row of the areas table: | Name | `PFX` | `file.md` | covers |
AREA_ROW = re.compile(r"^\|[^|]+\|\s*`([A-Z]+)`\s*\|\s*`([a-z-]+\.md)`\s*\|")
HEADING = re.compile(r"^(#{1,6})\s+(.*?)\s*$")
RULE_HEADING = re.compile(r"^([A-Z]+)-([1-9][0-9]*): (\S.*?) \{#([a-z]+-[0-9]+)\}$")
CHECK_HEADING = re.compile(r"^(\S.*?) \{#([a-z0-9-]+)\}$")
CHECK_LINK = re.compile(r"\benforcement\.md#([a-z0-9-]+)")
KEYWORDS = re.compile(r"\b(MUST|REQUIRED|SHALL|SHOULD|RECOMMENDED|MAY|OPTIONAL)\b")
FENCE = re.compile(r"^\s*(```|~~~)")
INLINE_CODE = re.compile(r"`+[^`]*`+")


def finding(findings: list[str], path: str, line: int, message: str) -> None:
    findings.append(f"docs: {path}:{line}: {message}")


def prose_lines(text: str):
    """Yield (line number, line) outside fenced code, inline code removed."""
    fenced = False
    for number, line in enumerate(text.splitlines(), 1):
        if FENCE.match(line):
            fenced = not fenced
            continue
        if not fenced:
            yield number, INLINE_CODE.sub("", line)


def headings(text: str):
    """Yield (line number, level, heading text) outside fenced code."""
    fenced = False
    for number, line in enumerate(text.splitlines(), 1):
        if FENCE.match(line):
            fenced = not fenced
        match = None if fenced else HEADING.match(line)
        if match:
            yield number, len(match.group(1)), match.group(2)


def sections(text: str, level: int):
    """Split text at headings of the given level or higher.

    Yields (line number, heading text or None, body lines); headings inside
    fenced code do not count.
    """
    start, title, body = 1, None, []
    fenced = False
    for number, line in enumerate(text.splitlines(), 1):
        if FENCE.match(line):
            fenced = not fenced
        match = None if fenced else HEADING.match(line)
        if match and len(match.group(1)) <= level:
            yield start, title, body
            start, title, body = number, line, []
        else:
            body.append(line)
    yield start, title, body


def read_areas(files: dict[str, str], findings: list[str]) -> dict[str, str]:
    """Map each spec file of an area to its prefix, from docs/spec/index.md."""
    areas = {}
    for number, line in enumerate(files.get(SPEC_INDEX, "").splitlines(), 1):
        match = AREA_ROW.match(line)
        if match:
            prefix, name = match.groups()
            if SPEC + name in areas or prefix in areas.values():
                finding(findings, SPEC_INDEX, number, f"area {prefix} ({name}) listed twice")
            areas[SPEC + name] = prefix
    if not areas:
        finding(findings, SPEC_INDEX, 1, "no areas table")
    return areas


def read_rules(files, areas, findings):
    """Return {ID: (path, line, withdrawn, checks named)}, the lines inside
    "Former IDs" sections and the lines of rule headings, per file."""
    rules = {}
    former = {}  # path -> line numbers inside "Former IDs"
    defining = {}  # path -> line numbers of rule headings
    id_start = re.compile(r"^[A-Z]+-[0-9]")
    for path in sorted(p for p in files if p.startswith(SPEC) and p.endswith(".md")):
        if path in (SPEC_INDEX, ENFORCEMENT):
            continue
        if path not in areas:
            finding(findings, path, 1, "spec file of no area (docs/spec/index.md, \"Areas\")")
            continue
        text = files[path]
        defining[path] = set()
        for number, level, heading in headings(text):
            if id_start.match(heading):
                defining[path].add(number)
                if level != 3:
                    finding(findings, path, number,
                            'rule heading must be "### <ID>: <title> {#<id>}"')
        for start, title, body in sections(text, 2):
            if title and re.match(r"^##\s+Former IDs\s*$", title):
                former[path] = set(range(start, start + len(body) + 1))
        for start, title, body in sections(text, 3):
            if title is None:
                continue
            level, heading = HEADING.match(title).groups()
            if len(level) != 3 or not id_start.match(heading):
                continue
            match = RULE_HEADING.match(heading)
            if not match:
                finding(findings, path, start,
                        'rule heading must be "### <ID>: <title> {#<id>}"')
                continue
            prefix, number, _, anchor = match.groups()
            rule_id = f"{prefix}-{number}"
            if prefix != areas[path]:
                finding(findings, path, start, f"{rule_id} in the file of area {areas[path]}")
            if anchor != rule_id.lower():
                finding(findings, path, start, f"{rule_id} needs the anchor {{#{rule_id.lower()}}}")
            if rule_id in rules:
                other = rules[rule_id]
                finding(findings, path, start, f"{rule_id} also at {other[0]}:{other[1]}")
                continue
            content = "\n".join(body)
            withdrawn = re.search(r"^\*Withdrawn:\*\s*\S", content, re.M) is not None
            checks = set()
            if not withdrawn:
                # The list item with its indented continuation lines.
                enforced = re.search(r"^- \*Enforced by:\*(.*(?:\n[ \t]+\S.*)*)", content, re.M)
                if not enforced:
                    finding(findings, path, start, f"{rule_id} has no *Enforced by*")
                else:
                    checks = set(CHECK_LINK.findall(enforced.group(1)))
                    if not checks:
                        finding(findings, path, start,
                                f"{rule_id}: *Enforced by* links to no check in enforcement.md")
                if not re.search(r"^- \*Rationale:\*\s*\S", content, re.M):
                    finding(findings, path, start, f"{rule_id} has no *Rationale*")
            rules[rule_id] = (path, start, withdrawn, checks)
    return rules, former, defining


def check_enforcement(files, rules, id_pattern, findings):
    """Compare each check's *Enforces* with the rules that name it."""
    text = files.get(ENFORCEMENT)
    if text is None:
        finding(findings, ENFORCEMENT, 1, "missing")
        return 0
    checks = {}
    for start, title, body in sections(text, 3):
        if title is None or not title.startswith("### "):
            continue
        match = CHECK_HEADING.match(title[4:].strip())
        if not match:
            finding(findings, ENFORCEMENT, start, 'check heading must be "### <title> {#<anchor>}"')
            continue
        anchor = match.group(2)
        enforces = re.search(r"^- \*Enforces:\*(.*(?:\n[ \t]+\S.*)*)", "\n".join(body), re.M)
        if not enforces:
            finding(findings, ENFORCEMENT, start, f"check {anchor} has no *Enforces*")
            continue
        listed = {f"{p}-{n}" for p, n in id_pattern.findall(enforces.group(1))}
        if not listed and not re.fullmatch(r"\s*none yet\.?\s*", enforces.group(1)):
            finding(findings, ENFORCEMENT, start,
                    f'check {anchor}: *Enforces* lists no rule ID and is not "none yet"')
        checks[anchor] = (start, listed)
    for rule_id, (path, line, withdrawn, named) in sorted(rules.items()):
        for anchor in sorted(named - checks.keys()):
            finding(findings, path, line, f"{rule_id} names the unknown check {anchor}")
    for anchor, (line, listed) in checks.items():
        naming = {r for r, (_, _, withdrawn, named) in rules.items()
                  if anchor in named and not withdrawn}
        for rule_id in sorted(listed - naming):
            finding(findings, ENFORCEMENT, line,
                    f"check {anchor} lists {rule_id}, which does not name it")
        for rule_id in sorted(naming - listed):
            finding(findings, ENFORCEMENT, line,
                    f"check {anchor} does not list {rule_id}, which names it")
    return len(checks)


def check_citations(files, rules, former, defining, id_pattern, findings):
    for path, text in sorted(files.items()):
        if path.startswith(CITATION_EXEMPT):
            continue
        for number, line in enumerate(text.splitlines(), 1):
            if number in defining.get(path, ()):
                continue
            for prefix, digits in id_pattern.findall(line):
                rule_id = f"{prefix}-{digits}"
                if rule_id not in rules:
                    finding(findings, path, number, f"cites {rule_id}, which does not exist")
                elif rules[rule_id][2] and number not in former.get(path, ()):
                    finding(findings, path, number,
                            f"cites the withdrawn {rule_id} outside a Former IDs section")


def check_guide(files, findings):
    for path, text in sorted(files.items()):
        if not (path.startswith(GUIDE) and path.endswith(".md")):
            continue
        for number, line in prose_lines(text):
            match = KEYWORDS.search(line)
            if match:
                finding(findings, path, number,
                        f'"{match.group(1)}" in capitals: the guide states no rules (RFC 2119)')


def check(files: dict[str, str]) -> tuple[list[str], int, int]:
    """Check a tree given as {path: text}; return findings, rules, checks."""
    findings: list[str] = []
    areas = read_areas(files, findings)
    if not areas:
        return findings, 0, 0
    prefixes = "|".join(sorted(areas.values()))
    id_pattern = re.compile(rf"\b({prefixes})-([1-9][0-9]*)\b")
    rules, former, defining = read_rules(files, areas, findings)
    checks = check_enforcement(files, rules, id_pattern, findings)
    check_citations(files, rules, former, defining, id_pattern, findings)
    check_guide(files, findings)
    return findings, len(rules), checks


def repository_files() -> dict[str, str]:
    """Every file git tracks or would track, as text; binary files are left out."""
    listed = subprocess.run(
        ["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"],
        check=True, capture_output=True).stdout.decode().split("\0")
    files = {}
    for path in filter(None, listed):
        try:
            files[path] = Path(path).read_text(encoding="utf-8")
        except (UnicodeDecodeError, FileNotFoundError, IsADirectoryError):
            pass
    return files


def nav_pages(mkdocs_yml: str) -> list[str]:
    """Site paths of the pages in the nav: "VCPKG.md" -> "VCPKG/index.html".

    Reads the nav block line by line (no YAML parser on the runner); a page
    is a value ending in .md, an external link is no page.
    """
    pages, in_nav = [], False
    for line in mkdocs_yml.splitlines():
        if re.match(r"^\S", line):
            in_nav = line.startswith("nav:")
            continue
        match = re.match(r'^\s*-\s+(?:(?:"[^"]*"|[^:"]+):\s+)?([^\s"#]+\.md)\s*(?:#.*)?$', line)
        if in_nav and match:
            page = match.group(1)[:-3]
            pages.append("index.html" if page == "index" else
                         page[:-5] + "index.html" if page.endswith("/index") else
                         page + "/index.html")
    return pages


def self_test() -> int:
    index = ("| Area | Prefix | File | Covers |\n| --- | --- | --- | --- |\n"
             "| Layout | `LAY` | `layout.md` | x |\n| CMake | `CMK` | `cmake.md` | x |\n"
             "Example: `LAY-99` is not checked here.\n")
    enforcement = ("# Enforcement\n\n### Layout checker {#layout}\n\n- *Enforces:* LAY-1, LAY-2\n\n"
                   "### Review {#review}\n\n- *Enforces:* none yet\n")
    rule = ("### {id}: Title {{#{anchor}}}\n\nText.\n\n- *Enforced by:* "
            "[layout](enforcement.md#layout)\n- *Rationale:* [guide](../guide/x.md)\n\n")
    layout = ("# Layout\n\n" + rule.format(id="LAY-1", anchor="lay-1")
              + rule.format(id="LAY-2", anchor="lay-2")
              + "### LAY-3: Old {#lay-3}\n\n*Withdrawn:* 2027-01-01, replaced by LAY-2.\n\n"
              + "## Former IDs\n\n| Old | New |\n| --- | --- |\n| R1 | LAY-1, LAY-3 |\n")
    valid = {SPEC_INDEX: index, ENFORCEMENT: enforcement, SPEC + "layout.md": layout,
             GUIDE + "x.md": "# X\n\nA package must have `MUST`.\n\n```\nMUST\n```\n",
             "CMakeLists.txt": "# LAY-1\n", "docs/decisions/0009.md": "LAY-42 LAY-3\n"}

    def variant(path, old, new):
        files = dict(valid)
        assert old in files[path], (path, old)
        files[path] = files[path].replace(old, new, 1)
        return files

    def add(path, text):
        files = dict(valid)
        files[path] = files.get(path, "") + text
        return files

    cases = [
        ("valid", valid, None),
        ("valid without rules", {SPEC_INDEX: index, ENFORCEMENT: enforcement.replace(
            "LAY-1, LAY-2", "none yet")}, None),
        ("no areas table", {SPEC_INDEX: "# Specification\n", ENFORCEMENT: enforcement},
         "no areas table"),
        ("spec file of no area", add(SPEC + "other.md", "# Other\n"), "spec file of no area"),
        ("rule heading level", variant(SPEC + "layout.md", "### LAY-1", "#### LAY-1"),
         "rule heading must be"),
        ("rule heading without anchor", variant(SPEC + "layout.md", " {#lay-1}", ""),
         "rule heading must be"),
        ("wrong anchor", variant(SPEC + "layout.md", "{#lay-1}", "{#lay-01}"),
         "needs the anchor {#lay-1}"),
        ("prefix of another area", variant(SPEC + "layout.md", "LAY-2: Title {#lay-2}",
                                           "CMK-2: Title {#cmk-2}"), "CMK-2 in the file of area LAY"),
        ("duplicate ID", variant(SPEC + "layout.md", "LAY-2: Title {#lay-2}",
                                 "LAY-1: Title {#lay-1}"), "LAY-1 also at"),
        ("no Enforced by", variant(SPEC + "layout.md", "- *Enforced by:* [layout](enforcement.md#layout)\n- *Rationale:* [guide](../guide/x.md)\n\n### LAY-2",
                                   "- *Rationale:* [guide](../guide/x.md)\n\n### LAY-2"),
         "LAY-1 has no *Enforced by*"),
        ("Enforced by without a check", variant(SPEC + "layout.md", "[layout](enforcement.md#layout)",
                                                "review"), "links to no check"),
        ("no Rationale", variant(SPEC + "layout.md", "- *Rationale:* [guide](../guide/x.md)\n\n### LAY-2",
                                 "\n### LAY-2"), "LAY-1 has no *Rationale*"),
        ("unknown check", variant(SPEC + "layout.md", "enforcement.md#layout", "enforcement.md#nope"),
         "LAY-1 names the unknown check nope"),
        ("check lists a rule that does not name it", variant(
            SPEC + "layout.md", "[layout](enforcement.md#layout)", "[review](enforcement.md#review)"),
         "check layout lists LAY-1, which does not name it"),
        ("check misses a rule that names it", variant(ENFORCEMENT, "LAY-1, LAY-2", "LAY-2"),
         "check layout does not list LAY-1, which names it"),
        ("Enforced by over two lines", dict(valid, **{
            ENFORCEMENT: enforcement.replace("none yet", "LAY-1"),
            SPEC + "layout.md": layout.replace(
                "- *Enforced by:* [layout](enforcement.md#layout)\n- *Rationale:* [guide](../guide/x.md)\n\n### LAY-2",
                "- *Enforced by:* [review](enforcement.md#review);\n  [layout](enforcement.md#layout)\n"
                "- *Rationale:* [guide](../guide/x.md)\n\n### LAY-2", 1)}), None),
        ("check lists a withdrawn rule", variant(ENFORCEMENT, "LAY-1, LAY-2", "LAY-1, LAY-2, LAY-3"),
         "lists LAY-3, which does not name it"),
        ("check without Enforces", variant(ENFORCEMENT, "- *Enforces:* none yet\n", ""),
         "check review has no *Enforces*"),
        ("Enforces neither IDs nor none yet", variant(ENFORCEMENT, "none yet", "nothing"),
         'is not "none yet"'),
        ("check heading without anchor", variant(ENFORCEMENT, "### Review {#review}", "### Review"),
         "check heading must be"),
        ("citation of a missing rule", add("backtrace/CMakeLists.txt", "# see LAY-9\n"),
         "cites LAY-9, which does not exist"),
        ("citation of a withdrawn rule", add("README.md", "LAY-3\n"),
         "cites the withdrawn LAY-3 outside a Former IDs section"),
        ("keyword in the guide", add(GUIDE + "y.md", "A package MUST NOT do this.\n"),
         '"MUST" in capitals'),
        ("keyword in a guide table", add(GUIDE + "y.md", "| a | b |\n| --- | --- |\n| SHOULD | x |\n"),
         '"SHOULD" in capitals'),
    ]
    failed = 0
    for name, files, expected in cases:
        findings, _, _ = check(files)
        ok = not findings if expected is None else any(expected in f for f in findings)
        print(f"{'ok  ' if ok else 'FAIL'} {name}")
        if not ok:
            failed += 1
            for line in findings or ["(no finding)"]:
                print(f"       {line}")
    expected_nav = ["index.html", "spec/index.html", "VCPKG/index.html", "a/b/index.html"]
    nav = nav_pages('site_name: x\nnav:\n  - Start: index.md\n  - Spec:\n'
                    '      - Overview: spec/index.md\n      - "v: x": VCPKG.md  # c\n'
                    '      - a/b.md\n  - Ext: https://example.org/\nother:\n  - c.md\n')
    ok = nav == expected_nav
    print(f"{'ok  ' if ok else 'FAIL'} nav pages")
    if not ok:
        failed += 1
        print(f"       {nav}")
    print(f"docs: self-test {'failed' if failed else 'ok'} ({len(cases) + 1 - failed}/{len(cases) + 1})")
    return 1 if failed else 0


def main(argv: list[str]) -> int:
    if argv == ["--self-test"]:
        return self_test()
    if argv == ["--nav-pages"]:
        print("\n".join(nav_pages(Path("mkdocs.yml").read_text(encoding="utf-8"))))
        return 0
    if argv:
        print(__doc__.split("\n\n")[-1], file=sys.stderr)
        return 2
    findings, rules, checks = check(repository_files())
    for line in findings:
        print(line)
    if findings:
        return 1
    print(f"docs: ok ({rules} rule(s), {checks} check(s))")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
