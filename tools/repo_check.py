#!/usr/bin/env python3

import argparse
import os
import shutil
import sys

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
if TOOLS_DIR not in sys.path:
    sys.path.insert(0, TOOLS_DIR)
import repolib

ROOT = repolib.repo_root()
TRANSLATION_ERROR_BASELINE = 195
DOCS_ERROR_BASELINE = 7

FAILURES = []

def fail(check, message):
    FAILURES.append(f"{check}: {message}")
    print(f"FAIL {check}: {message}")


def ok(check, message):
    print(f"ok   {check}: {message}")


def check_version():
    name = "version"
    try:
        version = repolib.read_version(ROOT)
    except (OSError, ValueError) as exc:
        fail(name, f"cannot read VERSION: {exc}")
        return
    with open(os.path.join(ROOT, "CMakeLists.txt"), encoding="utf-8") as handle:
        root_cmake = handle.read()
    if 'file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" NS9_VERSION' not in root_cmake:
        fail(name, "root CMakeLists.txt no longer derives NS9_VERSION from VERSION")
        return
    offenders = []
    for base in ("packaging", "scripts"):
        for dirpath, _dirnames, filenames in os.walk(os.path.join(ROOT, base)):
            for filename in filenames:
                path = os.path.join(dirpath, filename)
                try:
                    with open(path, encoding="utf-8", errors="replace") as handle:
                        text = handle.read()
                except OSError:
                    continue
                if version in text:
                    offenders.append(os.path.relpath(path, ROOT))
    if offenders:
        fail(name, f"version {version} hardcoded in: {', '.join(sorted(offenders))}")
        return
    ok(name, f"VERSION {version} is the single source")


def check_script_syntax():
    name = "syntax"
    python_failures = []
    for base in ("scripts", "tests"):
        for dirpath, _dirnames, filenames in os.walk(os.path.join(ROOT, base)):
            for filename in filenames:
                if not filename.endswith(".py"):
                    continue
                path = os.path.join(dirpath, filename)
                try:
                    with open(path, encoding="utf-8") as handle:
                        compile(handle.read(), path, "exec")
                except (OSError, SyntaxError) as exc:
                    python_failures.append(f"{os.path.relpath(path, ROOT)}: {exc}")
    if python_failures:
        fail(name, "; ".join(python_failures))
        return
    shell_failures = []
    for dirpath, _dirnames, filenames in os.walk(os.path.join(ROOT, "scripts")):
        for filename in filenames:
            if not filename.endswith(".sh"):
                continue
            path = os.path.join(dirpath, filename)
            result = repolib.run(["bash", "-n", path])
            if result.returncode != 0:
                shell_failures.append(f"{os.path.relpath(path, ROOT)}: {result.stderr.strip()}")
    if shell_failures:
        fail(name, "; ".join(shell_failures))
        return
    ok(name, "all Python compiles and every shell script parses")


def find_lupdate(explicit):
    if explicit:
        return explicit
    found = shutil.which("lupdate")
    if found:
        return found
    prefix = os.environ.get("MSYSTEM_PREFIX")
    if prefix:
        candidate = os.path.join(prefix, "bin", "lupdate.exe")
        if os.path.exists(candidate):
            return candidate
    return None


def check_translations(lupdate):
    name = "translations"
    if not lupdate:
        ok(name, "skipped (lupdate not found; install Qt LinguistTools)")
        return
    command = [sys.executable, os.path.join(ROOT, "scripts", "validate_translations.py"),
               "--lupdate", lupdate]
    result = repolib.run(command, cwd=ROOT)
    output = result.stdout + result.stderr
    errors = repolib.error_lines(output)
    count = len(errors)
    if count > TRANSLATION_ERROR_BASELINE:
        fail(name, f"{count} catalog errors exceeds the recorded baseline "
                   f"{TRANSLATION_ERROR_BASELINE}")
        for line in errors[:10]:
            print(f"     {line}")
        return
    if count < TRANSLATION_ERROR_BASELINE:
        ok(name, f"{count} catalog errors, below the baseline {TRANSLATION_ERROR_BASELINE} "
                 "- lower TRANSLATION_ERROR_BASELINE in scripts/repo_check.py")
        return
    ok(name, f"{count} catalog errors, unchanged from the recorded baseline")


def check_docs():
    name = "docs"
    command = [sys.executable, os.path.join(ROOT, "tools", "check_docs_structure.py"), "--quiet"]
    result = repolib.run(command, cwd=ROOT)
    output = result.stdout + result.stderr
    errors = repolib.error_lines(output)
    count = len(errors)
    if count > DOCS_ERROR_BASELINE:
        fail(name, f"{count} locale structure errors exceeds the recorded baseline "
                   f"{DOCS_ERROR_BASELINE}")
        for line in errors[:10]:
            print(f"     {line}")
        return
    if count < DOCS_ERROR_BASELINE:
        ok(name, f"{count} locale structure errors, below the baseline {DOCS_ERROR_BASELINE} "
                 "- lower DOCS_ERROR_BASELINE in scripts/repo_check.py")
        return
    ok(name, f"{count} locale structure errors, unchanged from the recorded baseline")


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--lupdate", help="path to lupdate (default: PATH or $MSYSTEM_PREFIX/bin)")
    args = parser.parse_args()
    check_version()
    check_script_syntax()
    check_docs()
    check_translations(find_lupdate(args.lupdate))
    print()
    if FAILURES:
        print(f"{len(FAILURES)} check(s) failed")
        return 1
    print("repository check passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
