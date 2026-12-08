#!/usr/bin/env bash
# Builds the standalone bundle that runs from /tmp/l4-rdk-audio-video on a device that does not carry our
# dependency libraries: the stripped test binary, the shared libraries it needs from our dependency build,
# the device config with /tmp paths, the test media and a launcher script.
# build-arm.sh runs this after packaging, with the RDK ARM SDK environment sourced: it provides
# SDKTARGETSYSROOT and the arm-oe-linux-gnueabi readelf and strip tools.
# Usage: make-device-bundle.sh <stage-dir> <output-dir>
set -e

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
SRC_DIR=$(dirname "${SCRIPT_DIR}")
BUNDLE=l4-rdk-audio-video
BINARY=usr/bin/rdkgstreamerplugin/l4test/l4-rdk-audio-video
DEVICE_VIDEO_DIR=/usr/share/rdk/l4-rdk-audio-video/video-inputs 
BUNDLE_VIDEO_DIR=/opt/VTS/l4-rdk-audio-video/share/video-inputs
READELF=arm-oe-linux-gnueabi-readelf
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
    out=$("${READELF}" -d "$1") || exit 1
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

# Prints the video-inputs file names that the config refers to by device path.
referenced_media() {
    local line value
    while IFS= read -r line || [[ -n "${line}" ]]; do
        line=$(trim "${line}")
        [[ -z "${line}" || "${line}" == \#* || "${line}" != *:* ]] && continue
        value=$(trim "${line#*:}")
        while [[ "${value}" == \"* ]]; do value=${value#\"}; done
        while [[ "${value}" == *\" ]]; do value=${value%\"}; done
        value=${value#file://}
        if [[ "${value}" == "${DEVICE_VIDEO_DIR}/"* ]]; then
            printf '%s\n' "${value##*/}"
        fi
    done < "$1"
}

write_run_script() {
    cat > "$1" <<'EOF'
#!/bin/sh
# Runs the L4 AV test from /tmp/l4-rdk-audio-video with the bundled libraries.
# The GStreamer plugins are not bundled: GStreamer loads the device's own plugins from its system path.
# Usage: ./run.sh [UT-Core arguments]
BASE=/opt/VTS/l4-rdk-audio-video
# export LD_LIBRARY_PATH="${BASE}/lib${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
export LD_LIBRARY_PATH=/usr/lib/:/opt/:/opt/VTS/l4-rdk-audio-video/lib
export L4_CONFIG="${BASE}/etc/platform.yaml"
export L4_TEST_CONFIG="${BASE}/av_test_configurations/vts_l4_av_test_config.yaml"
export GST_REGISTRY="${GST_REGISTRY:-/tmp/l4-gst-registry.bin}"
export TMPDIR="${TMPDIR:-/tmp}"
export XDG_RUNTIME_DIR=/tmp
export WAYLAND_DISPLAY=westeros-cobalt
export AAMP_ENABLE_WESTEROS_SINK=1
export WESTEROS_SINK_VIRTUAL_WIDTH=1920
export WESTEROS_SINK_VIRTUAL_HEIGHT=1080
export WESTEROS_SINK_AMLOGIC_USE_DMABUF=1
export WESTEROS_GL_USE_AMLOGIC_AVSYNC=1
export WESTEROS_SINK_USE_FREERUN=1
export AAMP_ENABLE_OPT_OVERRIDE=TRUE
export FORCE_SAP=TRUE
export FORCE_SVP=TRUE
cd "${BASE}" || exit 1
exec "${BASE}/bin/l4-rdk-audio-video" "$@"
EOF
}

main() {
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
    mkdir -p "${bundle_dir}/bin" "${bundle_dir}/lib" "${bundle_dir}/etc" "${bundle_dir}/share/video-inputs" "$bundle_dir/av_test_configurations" "${bundle_dir}/scenarios"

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

    local test_config_src=${SRC_DIR}/av_test_configurations
    local scenario_src=${SRC_DIR}/scenarios
    local config_name scenario_file
    for config_name in vts_l4_av_test_config.yaml vts_l4_av_stream_config.yaml; do
        [[ -f "${test_config_src}/${config_name}" ]] || die "ERROR: missing from av_test_configurations/: ${config_name}"
        cp -p "${test_config_src}/${config_name}" "${bundle_dir}/av_test_configurations/${config_name}"
    done
    for scenario_file in "${scenario_src}"/*.scenario; do
        [[ -f "${scenario_file}" ]] || die "ERROR: no .scenario files in ${scenario_src}"
        cp -p "${scenario_file}" "${bundle_dir}/scenarios/"
    done

    write_run_script "${bundle_dir}/run.sh"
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

if [[ $# -ne 2 ]]; then
    die "Usage: make-device-bundle.sh <stage-dir> <output-dir>"
fi
mkdir -p "$2"
main "$1" "$2"
