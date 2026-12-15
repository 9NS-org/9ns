"""Check the native UCRT64 Ninja compilation database with BUILD_TESTING enabled."""

from collections import Counter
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

root = Path(__file__).resolve().parents[1]
compiled = Counter(
    (Path(row["directory"]) / row["file"]).resolve() for row in entries
)
single_owner = (
    "src/core/ProxyProtocol.cpp",
    "src/core/DnsMessage.cpp",
    "src/core/Config.cpp",
    "src/transports/Stamp.cpp",
)
for relative in single_owner:
    count = compiled[(root / relative).resolve()]
    if count != 1:
        sys.exit(f"{relative}: expected one compile command, got {count}")
print("Application and tests: -std=c++26")
