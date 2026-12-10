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
# Usage: ./build-arm.sh          build the test and the device bundle in build-arm/device/
#        ./build-arm.sh clean    remove build-arm/
set -e

SRC_DIR=$(cd "$(dirname "$0")" && pwd)
WORK_DIR=${WORK_DIR:-${SRC_DIR}/build-arm}

if [ "$1" = "clean" ]; then
    rm -rf "${WORK_DIR}"
    exit 0
fi

RDK_SDK_ENV=${RDK_SDK_ENV:-/opt/toolchains/rdk-glibc-x86_64-arm-toolchain/environment-setup-armv7vet2hf-neon-oe-linux-gnueabi}
UT_CORE_VERSION=${UT_CORE_VERSION:-5.1.0}
UT_CONTROL_VERSION=${UT_CONTROL_VERSION:-2.1.1}

UT_CORE_DIR=${WORK_DIR}/ut-core
UT_CONTROL_DIR=${WORK_DIR}/ut-control
BUILD_DIR=${WORK_DIR}/cmake
STAGE_DIR=${WORK_DIR}/stage

# The SDK script sets CC, CXX, CFLAGS, LDFLAGS and PKG_CONFIG_SYSROOT_DIR for the ARM target.
if [ ! -f "${RDK_SDK_ENV}" ]; then
    echo "ERROR: RDK ARM SDK environment not found: ${RDK_SDK_ENV}" >&2
    exit 1
fi
. "${RDK_SDK_ENV}"
if [ -z "${CC}" ]; then
    echo "ERROR: CC is not set after sourcing ${RDK_SDK_ENV}" >&2
    exit 1
fi

# Lists the test dependencies the SDK sysroot is missing.
missing_deps() {
    local out="" mod
    for mod in gstreamer-1.0 gstreamer-audio-1.0 gstreamer-app-1.0 gst-validate-1.0 libavformat libavcodec libavutil libcurl libfyaml; do
        pkg-config --exists "${mod}" || out="${out} ${mod}"
    done
    printf '#include <gtest/gtest.h>\n#include <gmock/gmock.h>\n' | ${CXX} -E -x c++ - >/dev/null 2>&1 \
        || out="${out} gtest/gmock"
    echo "${out}"
}

# Prebuilt test dependencies (a sysroot tree built by arm-deps/build-dep.sh) are copied into the SDK sysroot when it lacks them.
DEP_SYSROOT=${DEP_SYSROOT:-${SRC_DIR}/arm-deps/sysroot}
if [ -n "$(missing_deps)" ] && [ -d "${DEP_SYSROOT}" ]; then
    if [ -z "${SDKTARGETSYSROOT:-}" ]; then
        echo "ERROR: SDKTARGETSYSROOT is not set after sourcing ${RDK_SDK_ENV}" >&2
        exit 1
    fi
    cp -a "${DEP_SYSROOT}/." "${SDKTARGETSYSROOT}/"
fi

# GLib 2.74 from the dependency build replaces the SDK's older GLib (2.66), which lacks g_memdup2 that the device's plugins use.
# Copied unconditionally, because the SDK already has a GLib and the copy above only fills in what is missing.
if [ -d "${DEP_SYSROOT}" ] && [ -n "${SDKTARGETSYSROOT:-}" ]; then
    (cd "${DEP_SYSROOT}" && find . \( -name 'libglib-2.0.so*' -o -name 'libgobject-2.0.so*' -o -name 'libgio-2.0.so*' -o -name 'libgmodule-2.0.so*' -o -path '*/glib-2.0/*' \) -print0 \
        | tar --null -T - -cf -) | tar -xf - -C "${SDKTARGETSYSROOT}"
fi

# Fail early and list everything the SDK sysroot is missing.
MISSING=$(missing_deps)
if [ -n "${MISSING}" ]; then
    echo "ERROR: missing in the SDK sysroot:${MISSING}" >&2
    echo "Build them once with: ./build-arm-docker.sh deps (writes ${DEP_SYSROOT})." >&2
    echo "Or point DEP_SYSROOT at a prebuilt sysroot tree." >&2
    exit 1
fi

if [ ! -d "${SRC_DIR}/video-inputs" ]; then
    echo "ERROR: ${SRC_DIR}/video-inputs not found. Copy the test media folder into the project root." >&2
    exit 1
fi

# Clone once, then check out the exact release tag.
fetch_tag() {
    local repo=$1 tag=$2 dir=$3
    if [ ! -d "${dir}/.git" ]; then
        git clone -q "https://github.com/rdkcentral/${repo}.git" "${dir}"
    fi
    git -C "${dir}" fetch -q --tags origin
    git -C "${dir}" checkout -q "refs/tags/${tag}"
}
fetch_tag ut-core "${UT_CORE_VERSION}" "${UT_CORE_DIR}"
fetch_tag ut-control "${UT_CONTROL_VERSION}" "${UT_CONTROL_DIR}"

# The install tree uses the paths the binary and config expect on a device: the binary under
# /usr/bin/rdkgstreamerplugin/l4test, platform.yaml under /etc/rdk/ut-core, and video-inputs under
# /usr/share/rdk/l4-rdk-audio-video. The device bundle is built from this tree.
# The compiled-in default config points at the bundle so the binary works without L4_CONFIG.
cmake -S "${SRC_DIR}" -B "${BUILD_DIR}" \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DCMAKE_INSTALL_SYSCONFDIR=/etc \
    -DUT_CORE_DIR="${UT_CORE_DIR}" \
    -DUT_CONTROL_DIR="${UT_CONTROL_DIR}" \
    -DL4_CONFIG_INSTALL_PATH=/opt/l4-rdk-audio-video/etc/platform.yaml
cmake --build "${BUILD_DIR}" -j"$(nproc)"

rm -rf "${STAGE_DIR}"
DESTDIR="${STAGE_DIR}" cmake --install "${BUILD_DIR}"

# Refuse to package a host binary: the output must be an ARM ELF.
BIN=${STAGE_DIR}/usr/bin/rdkgstreamerplugin/l4test/l4-rdk-audio-video
if ! "${READELF:-readelf}" -h "${BIN}" | grep -q 'Machine:.*ARM'; then
    echo "ERROR: ${BIN} is not an ARM binary" >&2
    exit 1
fi

# ---- Device bundle ----------------------------------------------------------
# Builds the standalone bundle that runs from /opt/l4-rdk-audio-video on a device that does not carry our
# dependency libraries: the stripped test binary, the shared libraries it needs from our dependency build,
# the device config with /opt/l4-rdk-audio-video paths, the test configs, the scenarios and the launcher (run.sh from the repo root).
# Uses SDKTARGETSYSROOT and the arm-oe-linux-gnueabi readelf and strip tools from the SDK sourced above.

BUNDLE=l4-rdk-audio-video
BINARY=usr/bin/rdkgstreamerplugin/l4test/l4-rdk-audio-video
DEVICE_VIDEO_DIR=/usr/share/rdk/l4-rdk-audio-video/video-inputs
BUNDLE_VIDEO_DIR=/opt/l4-rdk-audio-video/share/video-inputs
BUNDLE_READELF=arm-oe-linux-gnueabi-readelf
STRIP=arm-oe-linux-gnueabi-strip
# Provided by the device's own C and C++ runtime; the bundle does not carry these.
DEVICE_BASE=(
    ld-linux-armhf.so.3 libc.so.6 libm.so.6 libdl.so.2 libpthread.so.0
    librt.so.1 libresolv.so.2 libutil.so.1 libgcc_s.so.1 libstdc++.so.6
)

declare -A found=()
missing=()
SEARCH=()

die() {
    echo "$*" >&2
    exit 1
}

join() {
    local sep=$1 out="" item
    shift
    for item in "$@"; do
        out+="${out:+${sep}}${item}"
    done
    printf '%s' "${out}"
}

in_list() {
    local needle=$1 item
    shift
    for item in "$@"; do
        [[ "${item}" == "${needle}" ]] && return 0
    done
    return 1
}

is_device_base() {
    in_list "$1" "${DEVICE_BASE[@]}"
}

trim() {
    local s=$1
    s=${s#"${s%%[![:space:]]*}"}
    s=${s%"${s##*[![:space:]]}"}
    printf '%s' "${s}"
}

# Prints the SONAME of each NEEDED entry of the ELF file $1.
needed() {
    local out
    out=$("${BUNDLE_READELF}" -d "$1") || exit 1
    printf '%s\n' "${out}" | sed -n '/(NEEDED)/s/[^[]*\[\([^]]*\)\].*/\1/p'
}

# Walks NEEDED entries from the binary, filling found (soname -> realpath) and missing (names not found).
collect() {
    local queue=("$1") idx=0 cur names name directory candidate real
    while (( idx < ${#queue[@]} )); do
        cur=${queue[idx]}
        idx=$((idx + 1))
        names=$(needed "${cur}")
        while IFS= read -r name; do
            [[ -z "${name}" ]] && continue
            [[ -n "${found[$name]+x}" ]] && continue
            in_list "${name}" "${missing[@]}" && continue
            real=
            for directory in "${SEARCH[@]}"; do
                candidate=${directory}/${name}
                if [[ -e "${candidate}" ]]; then
                    real=$(readlink -f "${candidate}")
                    break
                fi
            done
            if [[ -z "${real}" ]]; then
                missing+=("${name}")
                continue
            fi
            found[$name]=${real}
            queue+=("${real}")
        done <<< "${names}"
    done
}

copy_stripped() {
    cp "$1" "$2"
    chmod 755 "$2"
    "${STRIP}" --strip-unneeded "$2"
}

# make_device_bundle <stage-dir> <output-dir>
make_device_bundle() {
    local stage=$1 out_root=$2
    local binary=${stage}/${BINARY}
    local sysroot=${SDKTARGETSYSROOT:-}
    [[ -f "${binary}" ]] || die "ERROR: test binary not found, build it first: ${binary}"
    [[ -n "${sysroot}" ]] || die "ERROR: SDKTARGETSYSROOT is not set; source the RDK ARM SDK environment first"

    SEARCH=("${sysroot}/lib" "${sysroot}/usr/lib")
    collect "${binary}"

    local unresolved=() name
    for name in "${missing[@]}"; do
        is_device_base "${name}" || unresolved+=("${name}")
    done
    if (( ${#unresolved[@]} > 0 )); then
        die "ERROR: shared libraries not found in the SDK sysroot: $(join ', ' "${unresolved[@]}")"
    fi

    local config_src=${SRC_DIR}/config/platform.yaml

    local bundle_dir=${out_root}/${BUNDLE}
    local archive=${bundle_dir}.tar.gz
    rm -rf "${bundle_dir}"
    mkdir -p "${bundle_dir}/bin" "${bundle_dir}/lib" "${bundle_dir}/etc" "${bundle_dir}/share/video-inputs" "${bundle_dir}/av_test_configurations" "${bundle_dir}/scenarios"

    copy_stripped "${binary}" "${bundle_dir}/bin/$(basename "${binary}")"

    local bundled=() soname
    while IFS= read -r soname; do
        bundled+=("${soname}")
    done < <(for soname in "${!found[@]}"; do
                 is_device_base "${soname}" || printf '%s\n' "${soname}"
             done | LC_ALL=C sort)
    for name in "${bundled[@]}"; do
        copy_stripped "${found[$name]}" "${bundle_dir}/lib/${name}"
    done

    sed "s|${DEVICE_VIDEO_DIR}|${BUNDLE_VIDEO_DIR}|g" "${config_src}" > "${bundle_dir}/etc/platform.yaml"

    # av_test_configurations/ is left empty in the bundle: the host test writes the AV configs there at test time.
    local scenario_src=${SRC_DIR}/scenarios
    local scenario_file
    for scenario_file in "${scenario_src}"/*.scenario; do
        [[ -f "${scenario_file}" ]] || die "ERROR: no .scenario files in ${scenario_src}"
        cp -p "${scenario_file}" "${bundle_dir}/scenarios/"
    done

    # The launcher is maintained in the repo root (run.sh) and copied unchanged.
    [[ -f "${SRC_DIR}/run.sh" ]] || die "ERROR: missing launcher: ${SRC_DIR}/run.sh"
    cp -p "${SRC_DIR}/run.sh" "${bundle_dir}/run.sh"
    chmod 755 "${bundle_dir}/run.sh"

    local lib_bytes=0
    for name in "${bundled[@]}"; do
        lib_bytes=$((lib_bytes + $(stat -c %s "${bundle_dir}/lib/${name}")))
    done
    tar -czf "${archive}" -C "${out_root}" "${BUNDLE}"

    local device_base
    device_base=$(printf '%s\n' "${DEVICE_BASE[@]}" | LC_ALL=C sort | paste -sd, - | sed 's/,/, /g')
    echo "Device bundle: ${bundle_dir}"
    echo "Device archive: ${archive}"
    echo "  ${#bundled[@]} bundled libraries, $((lib_bytes / 1024)) KB stripped"
    echo "  the device must provide: ${device_base}"
}

make_device_bundle "${STAGE_DIR}" "${WORK_DIR}/device"
