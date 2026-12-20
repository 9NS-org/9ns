"""Check the native Linux or UCRT64 Ninja compilation database."""

import argparse
from collections import Counter
import json
from pathlib import Path
import shlex
import sys

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("database", type=Path)
parser.add_argument("--release", action="store_true", help="expect BUILD_TESTING=OFF")
parser.add_argument("--core-only", action="store_true", help="expect NS9_CORE_ONLY=ON")
options = parser.parse_args()
entries = json.loads(options.database.read_text(encoding="utf-8"))
seen = set()
for row in entries:
    source = Path(row["file"])
    if source.suffix != ".cpp":
        continue
    seen.add(source.name)
    args = shlex.split(row["command"], posix=sys.platform != "win32")
    flags = [arg for arg in args if arg.startswith("-std=")]
    if flags != ["-std=c++26"]:
        sys.exit(f"{source}: expected only -std=c++26, got {flags}")
required = set() if options.core_only else {"main.cpp"}
if not options.core_only and "main.cpp" not in seen and "Main.cpp" in seen:
    required.discard("main.cpp")
if options.core_only and "main.cpp" in seen:
    sys.exit("unexpected desktop command in core-only build")
if not options.release:
    required.add("test_config.cpp")
if missing := required - seen:
    sys.exit(f"missing compile commands: {', '.join(sorted(missing))}")
if options.release and "test_config.cpp" in seen:
    sys.exit("unexpected test commands in release build")

root = Path(__file__).resolve().parents[1]
compiled = Counter(
    (Path(row["directory"]) / row["file"]).resolve() for row in entries
)
single_owner = (
    "src/core/net/ProxyProtocol.cpp",
    "src/core/wire/DnsMessage.cpp",
    "src/core/config/Config.cpp",
    "src/core/config/Stamp.cpp",
)
for relative in single_owner:
    count = compiled[(root / relative).resolve()]
    if count != 1:
        sys.exit(f"{relative}: expected one compile command, got {count}")
scope = "Core" if options.core_only else "Application"
if not options.release:
    scope += " and tests"
print(f"{scope}: -std=c++26")
