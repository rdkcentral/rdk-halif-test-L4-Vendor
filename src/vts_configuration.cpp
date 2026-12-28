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

/** @file vts_configuration.cpp
 * @brief Parses the suite's required runtime settings from YAML files.
 */
#include "vts_configuration.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <memory>
#include <stdexcept>
#include <string>

#include <ut_kvp.h>

namespace {

using KvpPtr_t = std::unique_ptr<ut_kvp_instance_t,
                                 decltype(&ut_kvp_destroyInstance)>;


/**
 * @brief Opens a YAML file with the UT Core key-value parser.
 *
 * @param path File path.
 * @return Parser instance that owns the file.
 */
KvpPtr_t openYaml(const std::string &path)
{
    KvpPtr_t document(ut_kvp_createInstance(), &ut_kvp_destroyInstance);
    if (document == nullptr) {
        throw std::runtime_error("Cannot create UT KVP instance for: " +
                                 path);
    } // end if
    if (ut_kvp_open(document.get(), path.c_str()) !=
        UT_KVP_STATUS_SUCCESS) {
        throw std::runtime_error("Cannot parse configuration: " + path);
    } // end if
    return document;
} // end openYaml


/**
 * @brief Reads a required string field and fails when it is missing.
 *
 * @param document Parsed YAML document.
 * @param key Configuration key for error messages.
 * @return Field value.
 */
std::string requiredString(ut_kvp_instance_t *document,
                           const std::string &key)
{
    std::array<char, UT_KVP_MAX_ELEMENT_SIZE> value{};
    if (ut_kvp_getStringField(document, key.c_str(), value.data(),
                              value.size()) != UT_KVP_STATUS_SUCCESS) {
        throw std::runtime_error(
            "Missing or invalid configuration key: " + key);
    } // end if
    if (value.back() != '\0') {
        throw std::runtime_error(
            "Configuration value exceeds UT KVP limit: " + key);
    } // end if
    return value.data();
} // end requiredString

/**
 * @brief Reads an optional string key. A missing or empty key gives an
 *        empty string instead of an error.
 */
std::string optionalString(ut_kvp_instance_t *document,
                           const std::string &key)
{
    std::array<char, UT_KVP_MAX_ELEMENT_SIZE> value{};
    if (ut_kvp_getStringField(document, key.c_str(), value.data(),
                              value.size()) != UT_KVP_STATUS_SUCCESS) {
        return "";
    } // end if
    if (value.back() != '\0') {
        throw std::runtime_error(
            "Configuration value exceeds UT KVP limit: " + key);
    } // end if
    return value.data();
} // end optionalString

} // namespace


/**
 * @brief Loads the configuration for one use case from YAML files.
 *
 * @param path File path.
 * @return Loaded configuration.
 */
L4Configuration_t ConfigurationLayer_t::load(const std::string &path)
{
    const std::string extension =
        path.substr(path.find_last_of('.') + 1);
    if (extension != "yaml" && extension != "yml") {
        throw std::runtime_error(
            "Only YAML configuration is supported");
    } // end if

    KvpPtr_t document = openYaml(path);

    L4Configuration_t configuration;  // Loaded configuration
    configuration.platform = requiredString(document.get(), "platform");
    configuration.audioSink =
        requiredString(document.get(), "elements.audio_sink");
    configuration.videoSink =
        requiredString(document.get(), "elements.video_sink");
    // Platform key is lower-cased, matching the pipeline layer's check.
    std::string platformKey = configuration.platform;
    std::transform(platformKey.begin(), platformKey.end(),
                   platformKey.begin(), [](unsigned char character) {
                       return static_cast<char>(
                           std::tolower(character));
                   });
    configuration.videoSinkCaps =
        optionalString(document.get(), "sink_caps." + platformKey);
    configuration.volume =
        std::stod(requiredString(document.get(), "playback.volume"));
    configuration.bMute =
        requiredString(document.get(), "playback.mute") == "true";
    configuration.frameDropThresholdPercent = std::stod(requiredString(
        document.get(), "verification.frame_drop_threshold_percent"));
    if (!(configuration.frameDropThresholdPercent >= 0.0 &&
          configuration.frameDropThresholdPercent <= 100.0)) {
        throw std::runtime_error(
            "verification.frame_drop_threshold_percent must be in the range 0..100");
    } // end if
    configuration.uiAllowedFrameDrops =
        static_cast<unsigned int>(std::stoul(requiredString(
            document.get(), "verification.allowed_frame_drops")));
    configuration.uiAvSyncToleranceMs =
        static_cast<unsigned int>(std::stoul(requiredString(
            document.get(), "verification.av_sync_tolerance_ms")));
    return configuration;
} // end load
// End vts_configuration.cpp
