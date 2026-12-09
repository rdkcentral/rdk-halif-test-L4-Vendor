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

/** @file vts_configuration.cpp
 * @brief Parses the suite's required runtime settings from YAML files.
 */
#include "vts_configuration.h"

#include <array>
#include <memory>
#include <stdexcept>
#include <string>

#include <ut_kvp.h>

namespace {

using KvpPtr = std::unique_ptr<ut_kvp_instance_t, decltype(&ut_kvp_destroyInstance)>;

KvpPtr openYaml(const std::string& path)
{
    KvpPtr document(ut_kvp_createInstance(), &ut_kvp_destroyInstance);
    if (!document) {
        throw std::runtime_error("Cannot create UT KVP instance for: " + path);
    }
    if (ut_kvp_open(document.get(), path.c_str()) != UT_KVP_STATUS_SUCCESS) {
        throw std::runtime_error("Cannot parse configuration: " + path);
    }
    return document;
}

std::string requiredString(ut_kvp_instance_t* document, const std::string& key)
{
    std::array<char, UT_KVP_MAX_ELEMENT_SIZE> value{};
    if (ut_kvp_getStringField(document, key.c_str(), value.data(), value.size()) != UT_KVP_STATUS_SUCCESS) {
        throw std::runtime_error("Missing or invalid configuration key: " + key);
    }
    if (value.back() != '\0') {
        throw std::runtime_error("Configuration value exceeds UT KVP limit: " + key);
    }
    return value.data();
}

} // namespace

L4Configuration ConfigurationLayer::load(const std::string& path)
{
    const std::string extension = path.substr(path.find_last_of('.') + 1);
    if (extension != "yaml" && extension != "yml") {
        throw std::runtime_error("Only YAML configuration is supported");
    }

    KvpPtr document = openYaml(path);

    L4Configuration configuration;
    configuration.platform = requiredString(document.get(), "platform");
    configuration.audioSink = requiredString(document.get(), "elements.audio_sink");
    configuration.videoSink = requiredString(document.get(), "elements.video_sink");
    configuration.volume = std::stod(requiredString(document.get(), "playback.volume"));
    configuration.mute = requiredString(document.get(), "playback.mute") == "true";
    configuration.frameDropThresholdPercent = std::stod(requiredString(document.get(), "verification.frame_drop_threshold_percent"));
    configuration.allowedFrameDrops = static_cast<unsigned int>(std::stoul(requiredString(document.get(), "verification.allowed_frame_drops")));
    configuration.avSyncToleranceMs = static_cast<unsigned int>(std::stoul(requiredString(document.get(), "verification.av_sync_tolerance_ms")));
    return configuration;
}
