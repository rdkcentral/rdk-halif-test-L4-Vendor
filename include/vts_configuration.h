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

/** @file vts_configuration.h
 * @brief Defines the runtime settings loaded from the platform YAML file.
 */
#ifndef VTS_CONFIGURATION_H
#define VTS_CONFIGURATION_H

#include <string>

struct L4Configuration {
    // Platform identity.
    std::string platform;

    // Playback sinks.
    std::string audioSink;
    std::string videoSink;

    // Runtime limits use seconds, frames, and milliseconds respectively.
    double volume;
    bool mute;
    /** Maximum dropped frames as a percentage of the stream's total video frames. */
    double frameDropThresholdPercent;
    /** Maximum dropped frames, used only when the stream has no total video frame count. */
    unsigned int allowedFrameDrops;
    unsigned int avSyncToleranceMs;
};

class ConfigurationLayer {
public:
    /**
     * Loads the platform configuration from a YAML file.
     * @param path Path to a .yaml or .yml file.
     * @return Parsed configuration.
     */
    static L4Configuration load(const std::string& path);
};

#endif
