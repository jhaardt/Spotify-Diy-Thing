Import("env")

import os

framework_dir = env.PioPlatform().get_package_dir("framework-arduinoespressif32")
if not framework_dir:
    raise RuntimeError("Could not locate the Arduino ESP32 framework package")

network_include_dir = os.path.join(framework_dir, "libraries", "Network", "src")
network_header = os.path.join(network_include_dir, "Network.h")
if os.path.isfile(network_header):
    env.Append(CPPPATH=[network_include_dir])
