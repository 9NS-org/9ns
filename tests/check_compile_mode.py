"""Check the native UCRT64 Ninja compilation database with BUILD_TESTING enabled."""

import json
from pathlib import Path
import shlex
import sys

entries = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
seen = set()
for row in entries:
    source = Path(row["file"])
    if source.suffix != ".cpp":
        continue
    seen.add(source.name)
    args = shlex.split(row["command"], posix=False)
    flags = [arg for arg in args if arg.startswith("-std=")]
    if flags != ["-std=c++26"]:
        sys.exit(f"{source}: expected only -std=c++26, got {flags}")
if not {"main.cpp", "test_config.cpp"} <= seen:
    sys.exit("missing application or test compile commands")
print("Application and tests: -std=c++26")
