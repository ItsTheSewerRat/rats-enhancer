"""Embed the managed camera and HUD bridge in the native addon."""
import sys
from pathlib import Path

source, target = map(Path, sys.argv[1:])
data = source.read_bytes()
with target.open("w", encoding="ascii", newline="\n") as header:
    header.write("#pragma once\nnamespace wuwa::camera_motion {\n")
    header.write("inline constexpr unsigned char bridge_image[] = {\n")
    for start in range(0, len(data), 24):
        header.write("  " + ",".join(map(str, data[start:start + 24])) + ",\n")
    header.write("};\n}\n")
