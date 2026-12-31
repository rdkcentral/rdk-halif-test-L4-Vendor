#!/usr/bin/env bash
#** *****************************************************************************
# *
# * If not stated otherwise in this file or this component's LICENSE file the
# * following copyright and licenses apply:
# *
# * Copyright 2025 RDK Management
# *
# * Licensed under the Apache License, Version 2.0 (the "License");
# * you may not use this file except in compliance with the License.
# * You may obtain a copy of the License at
# *
# *
# * http://www.apache.org/licenses/LICENSE-2.0
# *
# * Unless required by applicable law or agreed to in writing, software
# * distributed under the License is distributed on an "AS IS" BASIS,
# * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# * See the License for the specific language governing permissions and
# * limitations under the License.
# *
#** ******************************************************************************


# Cross-compile l4-rdk-audio-video for the 32-bit ARM target (armv7vet2hf) with the RDK toolchain.
# Follows the "For ARM target" steps of rdk-halif-aidl-unified-vts: source the RDK ARM SDK first,
# then build. Run it inside the rdk-kirkstone Docker image, where the SDK lives under /opt/toolchains.
#
# Usage:
#   ./build-arm.sh [Target=arm]         build the test (default: Target=arm)
#   ./build-arm.sh clean [Target=arm]   remove build-arm/
#   ./build-arm.sh help                 print this message
#
# Source the RDK ARM toolchain first
#   source /opt/toolchains/rdk-glibc-x86_64-arm-toolchain/environment-setup-armv7vet2hf-neon-oe-linux-gnueabi
set -e

TOP=$(cd "$(dirname "$0")" && pwd)

usage() {
    cat <<'EOF'
Usage:
  ./build-arm.sh [Target=arm]         build the test (default: Target=arm)
  ./build-arm.sh clean [Target=arm]   remove build-arm/
  ./build-arm.sh help                 print this message
EOF
}

COMMAND=build
TARGET=arm
for arg in "$@"; do
    case "${arg}" in
        clean) COMMAND=clean ;;
        help|-h|--help) usage; exit 0 ;;
        [Tt]arget=*) TARGET=${arg#*=} ;;
        *) echo "Unknown argument: ${arg}" >&2; usage >&2; exit 1 ;;
    esac
done

case "${TARGET}" in
    arm) ;;
    *) echo "Invalid Target: ${TARGET}. Only Target=arm is supported." >&2; exit 1 ;;
esac

TARGET_DIR=${TOP}/build-${TARGET}

# ---- Runtime bundle (ARM only) ----------------------------------------------
# The bundle holds the stripped test binary, the shared libraries it needs from the staged packages,
# the runtime config with /opt/l4-rdk-audio-video paths, the scenarios and run.sh.
# The C and C++ runtime is provided by the runtime environment, so it is not bundled.
BUNDLE=l4-rdk-audio-video
BINARY=usr/bin/rdkgstreamerplugin/l4test/l4-rdk-audio-video
RUNTIME_VIDEO_DIR=/usr/share/rdk/l4-rdk-audio-video/video-inputs
BUNDLE_VIDEO_DIR=/opt/l4-rdk-audio-video/share/video-inputs
BUNDLE_READELF=arm-oe-linux-gnueabi-readelf
BUNDLE_STRIP=arm-oe-linux-gnueabi-strip
RUNTIME_BASE=(
    ld-linux-armhf.so.3 libc.so.6 libm.so.6 libdl.so.2 libpthread.so.0
    librt.so.1 libresolv.so.2 libutil.so.1 libgcc_s.so.1 libstdc++.so.6
)

declare -A FOUND=()
MISSING=()
SEARCH=()

die() {
    echo "$*" >&2
    exit 1
}

in_list() {
    local needle=$1 item
    shift
    for item in "$@"; do
        [[ "${item}" == "${needle}" ]] && return 0
    done
    return 1
}

is_runtime_base() {
    in_list "$1" "${RUNTIME_BASE[@]}"
}

# Prints the SONAME of each NEEDED entry of the ELF file $1.
needed() {
    local out
    out=$("${BUNDLE_READELF}" -d "$1") || exit 1
    printf '%s\n' "${out}" | sed -n '/(NEEDED)/s/[^[]*\[\([^]]*\)\].*/\1/p'
}

# Walks NEEDED entries from the binary, filling FOUND (soname -> realpath) and MISSING (names not found).
collect() {
    local queue=("$1") idx=0 cur names name directory candidate real
    while (( idx < ${#queue[@]} )); do
        cur=${queue[idx]}
        idx=$((idx + 1))
        names=$(needed "${cur}")
        while IFS= read -r name; do
            [[ -z "${name}" ]] && continue
            [[ -n "${FOUND[$name]+x}" ]] && continue
            in_list "${name}" "${MISSING[@]}" && continue
            real=
            for directory in "${SEARCH[@]}"; do
                candidate=${directory}/${name}
                if [[ -e "${candidate}" ]]; then
                    real=$(readlink -f "${candidate}")
                    break
                fi
            done
            if [[ -z "${real}" ]]; then
                MISSING+=("${name}")
                continue
            fi
            FOUND[$name]=${real}
            queue+=("${real}")
        done <<< "${names}"
    done
}

copy_stripped() {
    cp "$1" "$2"
    chmod 755 "$2"
    "${BUNDLE_STRIP}" --strip-unneeded "$2"
}

# make_bundle <stage-dir> <output-dir>
make_bundle() {
    local stage=$1 out_root=$2
    local binary=${stage}/${BINARY}
    [[ -f "${binary}" ]] || die "ERROR: test binary not found: ${binary}"
    command -v "${BUNDLE_READELF}" >/dev/null 2>&1 || die "ERROR: ${BUNDLE_READELF} is not on PATH. Source the RDK ARM toolchain first."
    command -v "${BUNDLE_STRIP}" >/dev/null 2>&1 || die "ERROR: ${BUNDLE_STRIP} is not on PATH. Source the RDK ARM toolchain first."

    # Shared libraries come from the staged packages (build-arm/usr/lib), the same place the link uses.
    SEARCH=("${TARGET_DIR}/usr/lib")
    collect "${binary}"

    local unresolved=() name
    for name in "${MISSING[@]}"; do
        is_runtime_base "${name}" || unresolved+=("${name}")
    done
    if (( ${#unresolved[@]} > 0 )); then
        die "ERROR: shared libraries not found in ${SEARCH[0]}: $(IFS=', '; echo "${unresolved[*]}")"
    fi

    local bundle_dir=${out_root}/${BUNDLE}
    local archive=${bundle_dir}.tar.gz
    rm -rf "${bundle_dir}"
    mkdir -p "${bundle_dir}/bin" "${bundle_dir}/lib" "${bundle_dir}/etc" "${bundle_dir}/share/video-inputs" "${bundle_dir}/av_test_configurations" "${bundle_dir}/scenarios"

    copy_stripped "${binary}" "${bundle_dir}/bin/$(basename "${binary}")"

    local bundled=() soname
    while IFS= read -r soname; do
        bundled+=("${soname}")
    done < <(for soname in "${!FOUND[@]}"; do
                 is_runtime_base "${soname}" || printf '%s\n' "${soname}"
             done | LC_ALL=C sort)
    for name in "${bundled[@]}"; do
        copy_stripped "${FOUND[$name]}" "${bundle_dir}/lib/${name}"
    done

    sed "s|${RUNTIME_VIDEO_DIR}|${BUNDLE_VIDEO_DIR}|g" "${TOP}/config/platform.yaml" > "${bundle_dir}/etc/platform.yaml"

    # av_test_configurations/ is left empty in the bundle: the host test writes the AV configs there at test time.
    local scenario_file
    for scenario_file in "${TOP}"/scenarios/*.scenario; do
        [[ -f "${scenario_file}" ]] || die "ERROR: no .scenario files in ${TOP}/scenarios"
        cp -p "${scenario_file}" "${bundle_dir}/scenarios/"
    done

    # The launcher is maintained in the repo root (run.sh) and copied unchanged.
    [[ -f "${TOP}/run.sh" ]] || die "ERROR: missing launcher: ${TOP}/run.sh"
    cp -p "${TOP}/run.sh" "${bundle_dir}/run.sh"
    chmod 755 "${bundle_dir}/run.sh"

    tar -czf "${archive}" -C "${out_root}" "${BUNDLE}"

    echo "Runtime bundle: ${bundle_dir}"
    echo "Runtime archive: ${archive}"
    echo "  ${#bundled[@]} bundled libraries"
}

if [ "${COMMAND}" = clean ]; then
    rm -rf "${TARGET_DIR}"
    echo "Cleaned ${TARGET_DIR}"
    exit 0
fi

if [ -z "${CC:-}" ]; then
    echo "ERROR: CC is not set. Source the RDK ARM toolchain before running Target=arm." >&2
    exit 1
fi

DEPS_REQUESTED=${L4_DEPS_PATH:-${TOP}/../l4-deps}
if ! L4_DEPS_PATH=$(cd "${DEPS_REQUESTED}" 2>/dev/null && pwd); then
    echo "ERROR: L4_DEPS_PATH is not a directory: ${DEPS_REQUESTED}" >&2
    echo "Set L4_DEPS_PATH to the folder holding the prebuilt dependency packages (default: ../l4-deps)." >&2
    exit 1
fi

echo "Target: ${TARGET}"
echo "L4_DEPS_PATH: ${L4_DEPS_PATH}"

# The package has usr/lib and usr/include, copied into the build tree.
for sub in lib include; do
    if [ ! -d "${L4_DEPS_PATH}/usr/${sub}" ]; then
        echo "ERROR: ${L4_DEPS_PATH}/usr/${sub} is missing. The package must have usr/lib and usr/include." >&2
        exit 1
    fi
done
mkdir -p "${TARGET_DIR}/usr/lib" "${TARGET_DIR}/usr/include"
cp -r "${L4_DEPS_PATH}/usr/lib/." "${TARGET_DIR}/usr/lib/"
cp -r "${L4_DEPS_PATH}/usr/include/." "${TARGET_DIR}/usr/include/"
echo "Staged ${L4_DEPS_PATH} into ${TARGET_DIR}/usr"

if ! command -v cmake >/dev/null 2>&1; then
    echo "ERROR: cmake is not on PATH. Source the RDK ARM toolchain first." >&2
    exit 1
fi

echo "Configuring CMake into ${TARGET_DIR}/cmake"
cmake -S "${TOP}" -B "${TARGET_DIR}/cmake" \
    -DL4_DEPS_ROOT="${TARGET_DIR}/usr" \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DCMAKE_INSTALL_SYSCONFDIR=/etc \
    -DL4_CONFIG_INSTALL_PATH=/opt/l4-rdk-audio-video/etc/platform.yaml

echo "Building into ${TARGET_DIR}/cmake"
cmake --build "${TARGET_DIR}/cmake" -j"$(nproc)"

# Install into a staging tree. The paths match what the test binary and its config expect at run time.
STAGE_DIR=${TARGET_DIR}/stage
rm -rf "${STAGE_DIR}"
DESTDIR="${STAGE_DIR}" cmake --install "${TARGET_DIR}/cmake"

# Refuse to package a host binary: the output must be an ARM ELF.
BIN=${STAGE_DIR}/${BINARY}
[ -f "${BIN}" ] || die "ERROR: test binary was not installed: ${BIN}"
if ! readelf -h "${BIN}" | grep -q 'Machine:.*ARM'; then
    die "ERROR: ${BIN} is not an ARM binary. Source the RDK ARM toolchain first."
fi

make_bundle "${STAGE_DIR}" "${TARGET_DIR}/device"
