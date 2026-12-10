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

/** @file vts_pipeline_management.cpp
 * @brief Coordinates shared codec checks and platform pipeline
 * construction.
 */
#include "vts_pipeline_management.h"

#include <stdexcept>
#include <algorithm>
#include <cctype>


/**
 * @brief Creates the platform implementation selected at build time.
 */
PipelineManagementLayer_t::PipelineManagementLayer_t()
    : platformPipelineManagement(createPlatformPipelineManagement())
{
} // end PipelineManagementLayer_t


/**
 * @brief Creates the GStreamer pipeline for one scenario file through
 *        the platform implementation.
 *
 * @param configuration Test configuration for the run.
 * @param fileUri Media file path or URI.
 * @param mediaInfo Stream information from the probe.
 * @param error Receives a GError on failure.
 * @return Pipeline element, or nullptr on failure.
 */
GstElement *PipelineManagementLayer_t::createScenarioGstPipeline(
    const L4Configuration_t &configuration, const std::string &fileUri,
    const MediaInfo_t &mediaInfo, GError **error) const
{
    const std::string compiledPlatform =
        platformPipelineManagement->platform_name();
    // Platform from the configuration
    std::string configuredPlatform = configuration.platform;
    std::transform(
        configuredPlatform.begin(), configuredPlatform.end(),
        configuredPlatform.begin(), [](unsigned char character) {
            return static_cast<char>(std::tolower(character));
        });
    if (configuredPlatform.find(compiledPlatform) ==
        std::string::npos) {
        throw std::runtime_error("Configured platform '" +
                                 configuration.platform +
                                 "' does not match the platform "
                                 "selected at CMake configure time ('" +
                                 compiledPlatform + "')");
    } // end if
    MediaInfo_t detected = mediaInfo;  // Detected media information
    if (platformPipelineManagement->requires_codec_detection() ==
        true) {
        detected = MediaStreamDetector_t::detect(fileUri);
    } // end if
    return platformPipelineManagement->pipeline_creation(
        configuration, fileUri, detected, error);
} // end createScenarioGstPipeline
// End vts_pipeline_management.cpp
