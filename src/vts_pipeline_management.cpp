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

/** @file vts_pipeline_management.cpp
 * @brief Coordinates shared codec checks and platform pipeline construction.
 */
#include "vts_pipeline_management.h"

#include <stdexcept>
#include <algorithm>
#include <cctype>


/** Binds the common layer to the implementation selected by the child build. */
PipelineManagementLayer::PipelineManagementLayer()
    : platformPipelineManagement(createPlatformPipelineManagement())
{
}

/** Validates platform identity, then creates the pipeline element for the detected media. */
GstElement* PipelineManagementLayer::createScenarioGstPipeline(
    const L4Configuration& configuration,
    const std::string& fileUri,
    const MediaInfo& mediaInfo,
    GError** error) const
{
    const std::string compiledPlatform = platformPipelineManagement->platform_name();
    std::string configuredPlatform = configuration.platform;
    std::transform(configuredPlatform.begin(), configuredPlatform.end(),
                   configuredPlatform.begin(), [](unsigned char character) {
                       return static_cast<char>(std::tolower(character));
                   });
    if (configuredPlatform.find(compiledPlatform) == std::string::npos) {
        throw std::runtime_error("Configured platform '" + configuration.platform +
                                 "' does not match the platform selected at CMake configure time ('" +
                                 compiledPlatform + "')");
    }
    MediaInfo detected = mediaInfo;
    if (platformPipelineManagement->requires_codec_detection()) {
        detected = MediaStreamDetector::detect(fileUri);
    }
    return platformPipelineManagement->pipeline_creation(configuration, fileUri, detected, error);
}

