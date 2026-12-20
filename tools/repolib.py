"""Shared plumbing for the repository tools: root discovery, version parsing,
subprocess execution and reporting. Stdlib only; no side effects on import."""
import os
import re
import subprocess
import sys

VERSION_RE = re.compile(r"^\d+\.\d+\.\d+$")


def repo_root():
    """The repository root, derived from this file's location (tools/repolib.py)."""
    return os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def read_version(root=None):
    """The VERSION file contents, stripped. Raises ValueError when not X.Y.Z."""
    root = root or repo_root()
    with open(os.path.join(root, "VERSION"), encoding="utf-8") as handle:
        version = handle.read().strip()
    if not VERSION_RE.match(version):
        raise ValueError(f"VERSION {version!r} is not X.Y.Z")
    return version


def run(command, cwd=None):
    """Runs a command and returns CompletedProcess with text output."""
    return subprocess.run(command, cwd=cwd or repo_root(), capture_output=True, text=True)


def error_lines(output):
    """Lines the repository checkers prefix with ERROR:."""
    return [line for line in output.splitlines() if line.startswith("ERROR:")]


def emit(stream, text):
    print(text, file=stream)
