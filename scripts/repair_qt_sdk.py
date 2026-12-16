#!/usr/bin/env python3
"""Repair a Qt SDK tree that was extracted with 7z.
Usage: repair_qt_sdk.py <qt-sdk-prefix> [--dry-run]
"""

import argparse
import os
import re
import stat
import sys


def is_real_candidate(path):
    """A usable link target: a symlink, or a regular file with content."""
    try:
        st = os.lstat(path)
    except OSError:
        return False
    if stat.S_ISLNK(st.st_mode):
        return True
    return stat.S_ISREG(st.st_mode) and st.st_size > 0


def versioned_targets(directory, name):
    """Real files in `directory` that a version chain for `name` can point at.

    Only names made of the broken entry plus numeric dot segments qualify
    (libQt6Core.so.6 -> libQt6Core.so.6.12.1), so neighbours like
    libQt6Core.prl or libQt6Core.so.debug can never be picked by accident.
    """
    pattern = re.compile(re.escape(name) + r"(\.[0-9]+)+$")
    return sorted(
        entry
        for entry in os.listdir(directory)
        if entry != name
        and pattern.fullmatch(entry)
        and is_real_candidate(os.path.join(directory, entry))
    )


def repair_links(root, dry_run):
    """Rebuild zero-byte *.so* entries as symlinks to the versioned library."""
    repaired = 0
    broken = []
    for directory, _subdirs, files in os.walk(root):
        for name in sorted(files):
            if ".so" not in name:
                continue
            path = os.path.join(directory, name)
            st = os.lstat(path)
            if not stat.S_ISREG(st.st_mode) or st.st_size != 0:
                continue
            targets = versioned_targets(directory, name)
            if not targets:
                broken.append(path)
                continue
            target = targets[-1]  # longest versioned name
            print("link  %s -> %s" % (path, target))
            if not dry_run:
                os.remove(path)
                os.symlink(target, path)
            repaired += 1
    return repaired, broken


def repair_icu(root, dry_run):
    """Expose root-level libicu* libraries where Qt looks for them (lib/)."""
    lib_dir = os.path.join(root, "lib")
    if not os.path.isdir(lib_dir):
        return 0
    linked = 0
    for name in sorted(os.listdir(root)):
        if not name.startswith("libicu"):
            continue
        source = os.path.join(root, name)
        if not is_real_candidate(source):
            continue
        target = os.path.join(lib_dir, name)
        if os.path.lexists(target):
            continue
        print("icu   %s -> ../%s" % (target, name))
        if not dry_run:
            os.symlink(os.path.join("..", name), target)
        linked += 1
    return linked


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", help="Qt SDK prefix (contains bin/, lib/)")
    parser.add_argument("--dry-run", action="store_true",
                        help="print planned repairs without touching the tree")
    args = parser.parse_args()

    root = os.path.abspath(args.prefix)
    if not os.path.isdir(os.path.join(root, "lib")):
        print("error: %s does not look like a Qt SDK prefix" % root,
              file=sys.stderr)
        return 2

    repaired, broken = repair_links(root, args.dry_run)
    linked = repair_icu(root, args.dry_run)
    print("repaired %d library link(s), linked %d ICU librar(ies)" %
          (repaired, linked))
    if broken:
        for path in broken:
            print("error: no versioned target for zero-byte %s" % path,
                  file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
