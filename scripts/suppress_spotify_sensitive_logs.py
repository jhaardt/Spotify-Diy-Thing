Import("env")

import os


project_dir = env.subst("$PROJECT_DIR")
environment = env.subst("$PIOENV")
library_header = os.path.join(
    project_dir,
    ".pio",
    "libdeps",
    environment,
    "SpotifyArduino",
    "src",
    "SpotifyArduino.h",
)

if not os.path.isfile(library_header):
    raise RuntimeError(
        "SpotifyArduino dependency was not found at %s" % library_header
    )

with open(library_header, "r", encoding="utf-8") as source_file:
    source = source_file.read()

for macro in ("SPOTIFY_DEBUG", "SPOTIFY_SERIAL_OUTPUT"):
    enabled = "#define %s 1" % macro
    disabled = "//#define %s 1" % macro
    if enabled in source:
        source = source.replace(enabled, disabled, 1)
    elif disabled not in source:
        raise RuntimeError(
            "Unexpected SpotifyArduino header; cannot safely disable %s" % macro
        )

with open(library_header, "w", encoding="utf-8") as source_file:
    source_file.write(source)
