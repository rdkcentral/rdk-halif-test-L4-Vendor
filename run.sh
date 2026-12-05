#!/bin/sh
# Runs the L4 AV test from /opt/l4-rdk-audio-video with the bundled libraries.
# The GStreamer plugins are not bundled: GStreamer loads the device's own plugins from its system path.
# Usage: ./run.sh [UT-Core arguments]
BASE=/opt/l4-rdk-audio-video
export LD_LIBRARY_PATH="${BASE}/lib${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
export L4_CONFIG="${BASE}/etc/platform.yaml"
export L4_TEST_CONFIG="${BASE}/av_test_configurations/vts_l4_av_test_config.yaml"
export GST_REGISTRY="${GST_REGISTRY:-/tmp/l4-gst-registry.bin}"
export TMPDIR="${TMPDIR:-/tmp}"
cd "${BASE}" || exit 1
exec "${BASE}/bin/l4-rdk-audio-video" "$@"
