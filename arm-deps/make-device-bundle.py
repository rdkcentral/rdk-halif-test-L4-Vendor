#!/usr/bin/env python3
# Builds the standalone bundle that runs from /opt/l4-rdk-audio-video on a device that does not carry our
# dependency libraries: the stripped test binary, the shared libraries it needs from our dependency build,
# the device config with /opt paths, the test configs and scenarios, and a launcher script.
# Stream files are not bundled: the test host copies the streams each test needs to the device at run time.
# build-arm.sh runs this after packaging, with the RDK ARM SDK environment sourced: it provides
# SDKTARGETSYSROOT and the arm-oe-linux-gnueabi readelf and strip tools.
# Usage: python3 -I make-device-bundle.py <stage-dir> <output-dir>
import os
import shutil
import subprocess
import sys
import tarfile

SRC_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUNDLE = "l4-rdk-audio-video"
BINARY = "usr/bin/rdkgstreamerplugin/l4test/l4-rdk-audio-video"
# Test configs are read relative to the install base; the test config includes the stream config by this path.
TEST_CONFIG_DIR = "av_test_configurations"
TEST_CONFIG_FILES = ["vts_l4_av_test_config.yaml", "vts_l4_av_stream_config.yaml"]
SCENARIO_DIR = "scenarios"
# The launcher lives at the repo root with the other bundle inputs; copied as-is, with its mode.
RUN_SCRIPT = "run.sh"
READELF = "arm-oe-linux-gnueabi-readelf"
STRIP = "arm-oe-linux-gnueabi-strip"
# Provided by the device's own C and C++ runtime; the bundle does not carry these.
DEVICE_BASE = {
    "ld-linux-armhf.so.3", "libc.so.6", "libm.so.6", "libdl.so.2", "libpthread.so.0",
    "librt.so.1", "libresolv.so.2", "libutil.so.1", "libgcc_s.so.1", "libstdc++.so.6",
}


def needed(path):
    out = subprocess.run([READELF, "-d", path], capture_output=True, text=True, check=True).stdout
    return [line.split("[")[1].split("]")[0] for line in out.splitlines() if "(NEEDED)" in line]


def collect(binary, search):
    """Walks NEEDED entries from the binary. Returns ({soname: realpath}, [names not found])."""
    found = {}
    missing = []
    queue = [binary]
    while queue:
        for name in needed(queue.pop(0)):
            if name in found or name in missing:
                continue
            real = None
            for directory in search:
                candidate = os.path.join(directory, name)
                if os.path.exists(candidate):
                    real = os.path.realpath(candidate)
                    break
            if real is None:
                missing.append(name)
                continue
            found[name] = real
            queue.append(real)
    return found, missing


def copy_stripped(src, dst):
    shutil.copyfile(src, dst)
    os.chmod(dst, 0o755)
    subprocess.run([STRIP, "--strip-unneeded", dst], check=True)


def main(stage, out_root):
    binary = os.path.join(stage, BINARY)
    sysroot = os.environ.get("SDKTARGETSYSROOT")
    if not os.path.isfile(binary):
        sys.exit("ERROR: test binary not found, build it first: " + binary)
    if not sysroot:
        sys.exit("ERROR: SDKTARGETSYSROOT is not set; source the RDK ARM SDK environment first")

    found, missing = collect(binary, [os.path.join(sysroot, "lib"), os.path.join(sysroot, "usr/lib")])
    unresolved = [name for name in missing if name not in DEVICE_BASE]
    if unresolved:
        sys.exit("ERROR: shared libraries not found in the SDK sysroot: " + ", ".join(unresolved))

    test_config_src = os.path.join(SRC_DIR, TEST_CONFIG_DIR)
    scenario_src = os.path.join(SRC_DIR, SCENARIO_DIR)
    missing_test_files = [name for name in TEST_CONFIG_FILES
                          if not os.path.isfile(os.path.join(test_config_src, name))]
    if missing_test_files:
        sys.exit("ERROR: missing from %s/: %s" % (TEST_CONFIG_DIR, ", ".join(missing_test_files)))
    if not os.path.isfile(os.path.join(SRC_DIR, RUN_SCRIPT)):
        sys.exit("ERROR: missing launcher: " + os.path.join(SRC_DIR, RUN_SCRIPT))
    scenarios = sorted(name for name in os.listdir(scenario_src) if name.endswith(".scenario"))
    if not scenarios:
        sys.exit("ERROR: no .scenario files in " + scenario_src)

    with open(os.path.join(SRC_DIR, "config", "platform.yaml")) as f:
        original = f.read()

    bundle = os.path.join(out_root, BUNDLE)
    archive = bundle + ".tar.gz"
    if os.path.exists(bundle):
        shutil.rmtree(bundle)
    for sub in ("bin", "lib", "etc", "share/video-inputs", TEST_CONFIG_DIR, SCENARIO_DIR):
        os.makedirs(os.path.join(bundle, sub))

    copy_stripped(binary, os.path.join(bundle, "bin", os.path.basename(binary)))

    bundled = sorted(name for name in found if name not in DEVICE_BASE)
    for name in bundled:
        copy_stripped(found[name], os.path.join(bundle, "lib", name))

    with open(os.path.join(bundle, "etc", "platform.yaml"), "w") as f:
        f.write(original)

    for name in TEST_CONFIG_FILES:
        shutil.copy2(os.path.join(test_config_src, name), os.path.join(bundle, TEST_CONFIG_DIR, name))
    for name in scenarios:
        shutil.copy2(os.path.join(scenario_src, name), os.path.join(bundle, SCENARIO_DIR, name))

    shutil.copy2(os.path.join(SRC_DIR, RUN_SCRIPT), os.path.join(bundle, RUN_SCRIPT))

    lib_bytes = sum(os.path.getsize(os.path.join(bundle, "lib", name)) for name in bundled)
    with tarfile.open(archive, "w:gz") as tar:
        tar.add(bundle, arcname=BUNDLE)

    print("Device bundle: %s" % bundle)
    print("Device archive: %s" % archive)
    print("  %d bundled libraries, %d KB stripped" % (len(bundled), lib_bytes // 1024))
    print("  the device must provide: %s" % ", ".join(sorted(DEVICE_BASE)))


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("Usage: make-device-bundle.py <stage-dir> <output-dir>")
    os.makedirs(sys.argv[2], exist_ok=True)
    main(sys.argv[1], sys.argv[2])
