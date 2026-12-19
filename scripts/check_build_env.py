#!/usr/bin/env python3
"""Check that this machine can satisfy the 9NS toolchain gate and run the offline suite.

    python3 scripts/check_build_env.py            # human readable report
    python3 scripts/check_build_env.py --quiet    # exit code only

Exit codes: 0 = every hard requirement is met, 1 = something is missing, 2 = usage error.

Why this exists: cmake/NativeToolchain.cmake fails the configure with a FATAL_ERROR when the
compiler or Qt does not match the pin, and the message names only the first problem. This script
checks every prerequisite in one pass so a fresh machine (or container) can be fixed in one go.

Stdlib only, no imports beyond the standard library, so it runs before anything is installed.
"""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys

QT_PIN = "6.12.1"
GCC_MIN = (16, 2)
GCC_MAX = (16, 3)  # exclusive
CMAKE_MIN = (3, 21)
CURL_MIN = (7, 85)

OK = "PASS"
BAD = "FAIL"
WARN = "WARN"


def run(cmd: list[str]) -> tuple[bool, str]:
    try:
        out = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
    except (OSError, subprocess.TimeoutExpired):
        return False, ""
    text = (out.stdout or "") + (out.stderr or "")
    return out.returncode == 0, text.strip()


def first_line(text: str) -> str:
    return text.splitlines()[0].strip() if text.strip() else ""


def version_tuple(text: str, parts: int = 2) -> tuple[int, ...] | None:
    digits: list[int] = []
    for chunk in text.replace("-", ".").replace("_", ".").split("."):
        num = "".join(ch for ch in chunk if ch.isdigit())
        if num:
            digits.append(int(num))
        if len(digits) >= parts:
            break
    return tuple(digits[:parts]) if len(digits) >= parts else None


def pkg_version(module: str) -> tuple[bool, str]:
    if not shutil.which("pkg-config"):
        return False, "pkg-config is not installed"
    ok, out = run(["pkg-config", "--modversion", module])
    return ok, first_line(out) if ok else "not found"


def qmake_query() -> str:
    """Qt version from a qmake found on PATH or under CMAKE_PREFIX_PATH/QT6_DIR."""
    candidates: list[str] = []
    for env in ("CMAKE_PREFIX_PATH", "QT6_DIR", "Qt6_DIR"):
        value = os.environ.get(env, "")
        for entry in value.split(os.pathsep):
            if entry:
                candidates.append(os.path.join(entry, "bin", "qmake"))
                candidates.append(os.path.join(entry, "qmake"))
    for name in ("qmake6", "qmake"):
        found = shutil.which(name)
        if found:
            candidates.append(found)
    for candidate in candidates:
        if candidate and os.path.exists(candidate):
            ok, out = run([candidate, "-query", "QT_VERSION"])
            if ok and out:
                return first_line(out)
    return ""


class Report:
    def __init__(self, quiet: bool) -> None:
        self.quiet = quiet
        self.rows: list[tuple[str, str, str, str]] = []
        self.hard_failures = 0
        self.soft_failures = 0

    def add(self, status: str, item: str, detail: str, fix: str = "") -> None:
        self.rows.append((status, item, detail, fix))
        if status == BAD:
            self.hard_failures += 1
        elif status == WARN:
            self.soft_failures += 1

    def emit(self) -> None:
        if self.quiet:
            return
        width = max(len(item) for _, item, _, _ in self.rows)
        for status, item, detail, fix in self.rows:
            print(f"  [{status}] {item.ljust(width)}  {detail}")
            if fix and status != OK:
                print(f"         {' ' * width}  -> {fix}")


def check(report: Report) -> None:
    # --- build tools -------------------------------------------------------------------
    if shutil.which("cmake"):
        ok, out = run(["cmake", "--version"])
        version = version_tuple(out.splitlines()[0]) if ok and out else None
        if version and version >= CMAKE_MIN:
            report.add(OK, "cmake", f"{first_line(out)}")
        else:
            report.add(BAD, "cmake", f"{first_line(out) or 'unknown'} (need >= {CMAKE_MIN[0]}.{CMAKE_MIN[1]})",
                       "install cmake >= 3.21")
    else:
        report.add(BAD, "cmake", "not found", "apt install cmake  (or pip install cmake)")

    if shutil.which("ninja"):
        ok, out = run(["ninja", "--version"])
        report.add(OK, "ninja", first_line(out))
    else:
        report.add(WARN, "ninja", "not found (any generator works)",
                   "apt install ninja-build  (recommended, matches CI)")

    # --- compiler pin ------------------------------------------------------------------
    cxx = shutil.which("g++") or shutil.which("c++")
    if not cxx:
        report.add(BAD, "g++ 16.2.x", "no g++ on PATH", "use the gcc:16.2 image or MSYS2 UCRT64")
    else:
        ok, out = run([cxx, "-dumpfullversion"])
        version = version_tuple(first_line(out), 3) if ok else None
        try:
            exact = version is not None and GCC_MIN <= version[:2] < GCC_MAX
        except TypeError:
            exact = False
        detail = f"{first_line(out) or 'unknown'} ({cxx})"
        if exact:
            report.add(OK, "g++ 16.2.x", detail)
        else:
            report.add(BAD, "g++ 16.2.x", detail + " — outside the pin",
                       "cmake/NativeToolchain.cmake rejects this; use gcc:16.2 or MSYS2 UCRT64")

    # --- Qt pin ------------------------------------------------------------------------
    qt_version = qmake_query()
    qt_pc: dict[str, str] = {}
    for module in ("Qt6Core", "Qt6Widgets", "Qt6Network", "Qt6Svg", "Qt6Test"):
        ok, version = pkg_version(module)
        qt_pc[module] = version if ok else ""
    pkg_versions = {v for v in qt_pc.values() if v}
    if qt_version == QT_PIN or (pkg_versions == {QT_PIN}):
        source = "qmake" if qt_version else "pkg-config"
        report.add(OK, f"Qt {QT_PIN} (exact)", f"via {source}")
    else:
        found = qt_version or ", ".join(f"{m}={v or '-'}" for m, v in qt_pc.items())
        report.add(BAD, f"Qt {QT_PIN} (exact)", found,
                   "scripts/fetch-qt-sdk.sh <prefix> then export CMAKE_PREFIX_PATH=<prefix>")

    missing_modules = [m for m, v in qt_pc.items() if not v]
    if missing_modules and qt_version == QT_PIN:
        report.add(WARN, "Qt pkg-config modules", "missing: " + ", ".join(missing_modules),
                   "harmless when CMAKE_PREFIX_PATH points at the SDK")

    # --- link dependencies -------------------------------------------------------------
    ok, version = pkg_version("libcurl")
    if ok and version_tuple(version) and version_tuple(version) >= CURL_MIN:  # type: ignore[operator]
        report.add(OK, "libcurl", version)
    else:
        report.add(BAD, "libcurl >= 7.85", version or "not found", "apt install libcurl4-openssl-dev")

    ok, version = pkg_version("libsystemd")
    report.add(OK if ok else BAD, "libsystemd", version if ok else "not found",
               "" if ok else "apt install libsystemd-dev")

    ok, _ = pkg_version("libsodium")
    if ok or os.path.exists("/usr/include/sodium.h"):
        report.add(OK, "libsodium", "present")
    else:
        report.add(BAD, "libsodium", "not found", "apt install libsodium-dev")

    ok, version = pkg_version("openssl")
    report.add(OK if ok else BAD, "OpenSSL", version if ok else "not found",
               "" if ok else "apt install libssl-dev")

    ok, version = pkg_version("nlohmann_json")
    if ok or os.path.exists("/usr/include/nlohmann/json.hpp"):
        report.add(OK, "nlohmann-json", version or "header present")
    else:
        report.add(WARN, "nlohmann-json", "not installed (CMake can fetch it at configure time)",
                   "apt install nlohmann-json3-dev to avoid a configure-time download")

    # --- translation toolchain ---------------------------------------------------------
    lupdate = shutil.which("lupdate") or shutil.which("lupdate6")
    if lupdate:
        ok, out = run([lupdate, "-version"])
        text = first_line(out)
        if QT_PIN in text:
            report.add(OK, "lupdate", text)
        else:
            report.add(BAD, "lupdate", text or "unknown version",
                       "qt_add_translations needs the SDK's lupdate for " + QT_PIN)
    elif qt_version == QT_PIN:
        report.add(OK, "lupdate", "provided by the Qt SDK")
    else:
        report.add(WARN, "lupdate", "not found", "needed by qt_add_translations (9ns_lrelease target)")

    # --- optional but used by the suite ------------------------------------------------
    ok, out = run([sys.executable, "--version"])
    report.add(OK if ok else WARN, "python3", first_line(out) if ok else "not found")

    seven = next((s for s in ("7zz", "7z", "7za") if shutil.which(s)), "")
    report.add(OK if seven else WARN, "7z (fetch-qt-sdk.sh)", seven or "not found",
               "" if seven else "apt install p7zip-full")


def main() -> int:
    parser = argparse.ArgumentParser(description="Check the 9NS build prerequisites.")
    parser.add_argument("--quiet", action="store_true", help="exit code only")
    args = parser.parse_args()

    if not args.quiet:
        print("9NS build environment check")
        print(f"  required: GCC 16.2.x, Qt {QT_PIN} EXACT, cmake >= {CMAKE_MIN[0]}.{CMAKE_MIN[1]}, "
              f"libcurl >= {CURL_MIN[0]}.{CURL_MIN[1]}, libsystemd, libsodium, OpenSSL")
        print("")

    report = Report(args.quiet)
    check(report)
    report.emit()

    if report.hard_failures:
        if not args.quiet:
            print("")
            print(f"NOT READY: {report.hard_failures} hard requirement(s) missing.")
            print("The repository's own gate (cmake/NativeToolchain.cmake) will stop the configure.")
            print("A ready-made Linux environment: docker build -f scripts/build-env/Dockerfile -t 9ns-build .")
        return 1

    if not args.quiet:
        print("")
        if report.soft_failures:
            print(f"READY (with {report.soft_failures} warning(s)).")
        else:
            print("READY.")
        print("")
        print("Run the P1 baseline sequence:")
        print("  cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \\")
        print("        -DBUILD_TESTING=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON")
        print("  cmake --build build")
        print("  ctest --test-dir build --no-tests=error --output-on-failure")
        print("  ctest --test-dir build -N | tail -1     # registered test count")
    return 0


if __name__ == "__main__":
    sys.exit(main())
