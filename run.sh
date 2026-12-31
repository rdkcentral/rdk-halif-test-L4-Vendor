#!/bin/sh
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


# Runs the L4 AV test from /opt/l4-rdk-audio-video with the bundled libraries.
# The GStreamer plugins are not bundled: GStreamer loads the device's own plugins from its system path.
# Usage: ./run.sh [UT-Core arguments]

BASE=/opt/l4-rdk-audio-video

export LD_LIBRARY_PATH="${BASE}/lib${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
export L4_CONFIG="${BASE}/etc/platform.yaml"
export L4_TEST_CONFIG="${BASE}/av_test_configurations/vts_l4_av_test_config.yaml"
export GST_REGISTRY="${GST_REGISTRY:-/tmp/l4-gst-registry.bin}"
export TMPDIR="${TMPDIR:-/tmp}"

# Realtek-specific GStreamer workaround
if grep -qE '^[[:space:]]*platform:[[:space:]]*realtek([[:space:]]|$)' "$L4_CONFIG"; then
    export LD_PRELOAD="/usr/lib/libgstreamer-1.0.so.0${LD_PRELOAD:+:$LD_PRELOAD}"
fi

cd "${BASE}" || exit 1

exec "${BASE}/bin/l4-rdk-audio-video" "$@"
