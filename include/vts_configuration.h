/*
 * If not stated otherwise in this file or this component's Licenses.txt
 * file the following copyright and licenses apply:
 *
 * Copyright 2026 RDK Management
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or
 * implied. See the License for the specific language governing
 * permissions and limitations under the License.
 */

/** @file vts_configuration.h
 * @brief Defines the runtime settings loaded from the platform YAML
 * file.
 */
#ifndef VTS_CONFIGURATION_H
#define VTS_CONFIGURATION_H

#include <string>

struct L4Configuration_t {
    // Platform identity.
    std::string platform;  // Target platform name

    // Playback sinks.
    std::string audioSink;  // GStreamer audio sink element name
    std::string videoSink;  // GStreamer video sink element name
    /** Expected sink input caps for this platform; empty when the
     * check is not declared. */
    std::string videoSinkCaps;  // Expected sink input caps

    // Runtime limits use seconds, frames, and milliseconds
    // respectively.
    double volume = 0.0;  // Playback volume setting
    bool bMute = false;  // True when audio is muted
    /** Maximum dropped frames as a percentage of the stream's total
     * video frames. */
    double frameDropThresholdPercent = 0.0;  // Drop limit in percent
    /** Maximum dropped frames, used only when the stream has no total
     * video frame count. */
    unsigned int uiAllowedFrameDrops = 0;  // Allowed frame drops
    unsigned int uiAvSyncToleranceMs = 0;  // Sync tolerance in ms
};

class ConfigurationLayer_t {
  public:
    /**
     * Loads the platform configuration from a YAML file.
     * @param path Path to a .yaml or .yml file.
     * @return Parsed configuration.
     */
    static L4Configuration_t load(const std::string &path);
};

#endif // VTS_CONFIGURATION_H
// End vts_configuration.h
