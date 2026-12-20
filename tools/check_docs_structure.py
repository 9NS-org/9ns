#!/usr/bin/env python3
import argparse
import os
import re
import sys

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
if TOOLS_DIR not in sys.path:
    sys.path.insert(0, TOOLS_DIR)
import repolib

ROOT = repolib.repo_root()

LOCALES = [name[len("9ns_"):-len(".ts")] for name in
           sorted(os.listdir(os.path.join(ROOT, "translations"))) if name.startswith("9ns_") and name.endswith(".ts")]

FAMILIES = [
    ("readme", "README.md", "docs/readme/README.{}.md"),
    ("features", "docs/features/features.md", "docs/features/features.{}.md"),
    ("install", "docs/install/install.md", "docs/install/install.{}.md"),
]

HEADING_RE = re.compile(r"^(#{1,6})\s+(.*?)\s*#*\s*$")
LINK_RE = re.compile(r"\[[^\]]*\]\(([^)\s]+)(?:\s+\"[^\"]*\")?\)")
SCHEME_RE = re.compile(r"^[a-zA-Z][a-zA-Z0-9+.-]*:")


def parse(text):
    headings = []
    links = []
    fences = 0
    fence = None
    for line in text.splitlines():
        stripped = line.strip()
        if stripped.startswith("```") or stripped.startswith("~~~"):
            marker = stripped[:3]
            if fence is None:
                fence = marker
                fences += 1
            elif marker == fence:
                fence = None
            continue
        if fence is not None:
            continue
        heading = HEADING_RE.match(line)
        if heading:
            headings.append(len(heading.group(1)))
        links.extend(LINK_RE.findall(line))
    return headings, links, fences


def read(path):
    with open(path, encoding="utf-8", errors="replace") as handle:
        return parse(handle.read())


def resolve(source_file, target):
    if target.startswith("#") or SCHEME_RE.match(target):
        return None
    target = target.split("#", 1)[0]
    if not target:
        return None
    return os.path.normpath(os.path.join(os.path.dirname(source_file), target))


def compare(problems, family, locale, english_path, locale_path):
    en_headings, en_links, en_fences = read(english_path)
    lo_headings, lo_links, lo_fences = read(locale_path)
    label = f"{family}/{locale}"
    if lo_headings != en_headings:
        position = next((i for i, (a, b) in enumerate(zip(en_headings, lo_headings)) if a != b),
                        min(len(en_headings), len(lo_headings)))
        problems.append(f"{label}: heading structure differs at heading {position + 1} "
                        f"(english {en_headings}, locale {lo_headings})")
    if lo_fences != en_fences:
        problems.append(f"{label}: {lo_fences} fenced code blocks, english has {en_fences}")
    for target in lo_links:
        path = resolve(locale_path, target)
        if path is not None and not os.path.exists(os.path.join(ROOT, path)):
            problems.append(f"{label}: broken relative link {target!r} -> {path}")


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--quiet", action="store_true", help="only print problems")
    args = parser.parse_args()
    problems = []
    checked = 0
    for family, english, pattern in FAMILIES:
        english_path = os.path.join(ROOT, english)
        if not os.path.exists(english_path):
            problems.append(f"{family}: english source {english} is missing")
            continue
        for locale in LOCALES:
            locale_path = os.path.join(ROOT, pattern.format(locale))
            if not os.path.exists(locale_path):
                problems.append(f"{family}/{locale}: locale file {pattern.format(locale)} is missing")
                continue
            compare(problems, family, locale, english_path, locale_path)
            checked += 1
    for problem in problems:
        print(f"ERROR: {problem}")
    if not args.quiet:
        print(f"checked {checked} locale files across {len(FAMILIES)} families")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
