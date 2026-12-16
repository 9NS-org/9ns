#!/usr/bin/env python3
"""
Usage: check_package_versions.py <VERSION file> <package> [package ...]
"""

import argparse
import io
import re
import sys
import tarfile


def read_version(path):
    with open(path, encoding="utf-8") as handle:
        version = handle.read().strip()
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        print("error: VERSION %r is not X.Y.Z" % version, file=sys.stderr)
        sys.exit(2)
    return version


def ar_members(path):
    """Minimal GNU ar reader for the three members of a .deb."""
    data = open(path, "rb").read()
    if data[:8] != b"!<arch>\n":
        raise ValueError("not a GNU ar archive")
    members = {}
    offset = 8
    while offset + 60 <= len(data):
        header = data[offset:offset + 60]
        name = header[0:16].decode("ascii", "replace").strip().rstrip("/")
        size = int(header[48:58].decode("ascii").strip())
        offset += 60
        members[name] = data[offset:offset + size]
        offset += size + (size % 2)
    return members


def check_deb(path, expected):
    members = ar_members(path)
    control_blob = members.get("control.tar.gz")
    if control_blob is None:
        print("error: %s has no control.tar.gz" % path, file=sys.stderr)
        return False
    ok = True
    with tarfile.open(fileobj=io.BytesIO(control_blob)) as control_tar:
        control = {}
        for entry in control_tar.getmembers():
            if entry.name.lstrip("./") == "control":
                stream = control_tar.extractfile(entry)
                if stream is None:
                    print("error: %s has an unreadable control member" % path,
                          file=sys.stderr)
                    return False
                for line in stream.read().decode().splitlines():
                    if ": " in line:
                        key, value = line.split(": ", 1)
                        control[key] = value
        # Debian version is <upstream>-<revision>; compare the upstream part.
        upstream = control.get("Version", "").rsplit("-", 1)[0]
        if upstream != expected:
            print("error: %s declares Version %s, expected %s"
                  % (path, control.get("Version"), expected), file=sys.stderr)
            ok = False

    payload_blob = members.get("data.tar.gz")
    if payload_blob is not None:
        with tarfile.open(fileobj=io.BytesIO(payload_blob)) as payload_tar:
            for entry in payload_tar.getmembers():
                if entry.name.lstrip("./") == "usr/bin/9ns":
                    stream = payload_tar.extractfile(entry)
                    if stream is None:
                        print("error: %s has an unreadable usr/bin/9ns" % path,
                              file=sys.stderr)
                        return False
                    blob = stream.read()
                    if expected.encode() not in blob:
                        print("error: %s ships a usr/bin/9ns without version %s"
                              % (path, expected), file=sys.stderr)
                        ok = False
                    break
    return ok


def check_rpm(path, expected):
    """Read NAME/VERSION/RELEASE from the rpm header (no rpm tooling needed)."""
    data = open(path, "rb").read()
    if data[:4] != b"\xed\xab\xee\xdb":
        print("error: %s is not an rpm" % path, file=sys.stderr)
        return False

    def read_header(offset):
        if data[offset:offset + 3] != b"\x8e\xad\xe8":
            raise ValueError("bad rpm header magic")

        def word(at):
            return int.from_bytes(data[at:at + 4], "big")

        index_count, store_size = word(offset + 8), word(offset + 12)
        index_start = offset + 16
        store_start = index_start + index_count * 16
        entries = {}
        for i in range(index_count):
            base = index_start + i * 16
            entries[word(base)] = (word(base + 4), word(base + 8), word(base + 12))
        return entries, data[store_start:store_start + store_size], store_start + store_size

    _sig, _store, offset = read_header(96)
    offset = (offset + 7) & ~7  # rpm pads the signature header to 8 bytes
    entries, store, _end = read_header(offset)

    def string_at(tag):
        typ, rel, _count = entries[tag]
        if typ != 6:
            raise ValueError("tag %d is not a string" % tag)
        end = store.index(b"\0", rel)
        return store[rel:end].decode()

    version = string_at(1001)  # RPMTAG_VERSION
    if version != expected:
        print("error: %s declares Version %s, expected %s"
              % (path, version, expected), file=sys.stderr)
        return False
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("version_file", help="root VERSION file")
    parser.add_argument("packages", nargs="+", help=".deb and/or .rpm files")
    args = parser.parse_args()

    expected = read_version(args.version_file)
    ok = True
    for path in args.packages:
        if expected not in path:
            print("error: %s filename does not carry version %s"
                  % (path, expected), file=sys.stderr)
            ok = False
            continue
        if path.endswith(".deb"):
            ok = check_deb(path, expected) and ok
        elif path.endswith(".rpm"):
            ok = check_rpm(path, expected) and ok
        else:
            print("error: %s is neither .deb nor .rpm" % path, file=sys.stderr)
            ok = False
    if not ok:
        return 1
    print("package versions match %s" % expected)
    return 0


if __name__ == "__main__":
    sys.exit(main())
