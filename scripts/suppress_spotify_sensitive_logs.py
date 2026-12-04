Import("env")

# Patches the downloaded SpotifyArduino library before each build:
# - turns off debug/serial output that would print tokens
# - raises the network read timeout, because the "currently playing" response
#   is regularly cut off at the default 2 s (ArduinoJson "IncompleteInput")
# - accepts any 2xx status for player commands (Spotify does not always
#   answer play/pause/next/previous with 204)
# - sends transferPlayback's "play" flag as a JSON boolean

import os
import re


project_dir = env.subst("$PROJECT_DIR")
environment = env.subst("$PIOENV")
library_dir = os.path.join(
    project_dir,
    ".pio",
    "libdeps",
    environment,
    "SpotifyArduino",
    "src",
)
library_header = os.path.join(library_dir, "SpotifyArduino.h")
library_source = os.path.join(library_dir, "SpotifyArduino.cpp")

SPOTIFY_TIMEOUT_MS = 5000

for path in (library_header, library_source):
    if not os.path.isfile(path):
        raise RuntimeError("SpotifyArduino dependency was not found at %s" % path)


def patch_file(path, patcher):
    with open(path, "r", encoding="utf-8") as source_file:
        original = source_file.read()
    patched = patcher(original)
    if patched != original:
        with open(path, "w", encoding="utf-8") as source_file:
            source_file.write(patched)


def patch_header(source):
    for macro in ("SPOTIFY_DEBUG", "SPOTIFY_SERIAL_OUTPUT"):
        enabled = "#define %s 1" % macro
        disabled = "//#define %s 1" % macro
        if enabled in source:
            source = source.replace(enabled, disabled, 1)
        elif disabled not in source:
            raise RuntimeError(
                "Unexpected SpotifyArduino header; cannot safely disable %s" % macro
            )

    source, count = re.subn(
        r"#define SPOTIFY_TIMEOUT \d+",
        "#define SPOTIFY_TIMEOUT %d" % SPOTIFY_TIMEOUT_MS,
        source,
        count=1,
    )
    if count != 1:
        raise RuntimeError("Unexpected SpotifyArduino header; SPOTIFY_TIMEOUT not found")
    return source


TRANSFER_BODY_STRING = r'"{\"device_ids\":[\"%s\"],\"play\":\"%s\"}"'
TRANSFER_BODY_BOOL = r'"{\"device_ids\":[\"%s\"],\"play\":%s}"'


def patch_source(source):
    source = source.replace(
        "return statusCode == 204;",
        "return statusCode >= 200 && statusCode < 300;",
    )
    # transferPlayback sends "play" as a JSON string; the Web API wants a
    # boolean. Used to resume on a device Spotify no longer considers active.
    source = source.replace(TRANSFER_BODY_STRING, TRANSFER_BODY_BOOL)
    if TRANSFER_BODY_BOOL not in source:
        raise RuntimeError("Unexpected SpotifyArduino source; transferPlayback body not found")
    return source


patch_file(library_header, patch_header)
patch_file(library_source, patch_source)
