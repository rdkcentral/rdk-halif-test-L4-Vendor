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

/** @file vts_pipeline_management.h
 * @brief Declares common pipeline assembly.
 */
#ifndef VTS_PIPELINE_MANAGEMENT_H
#define VTS_PIPELINE_MANAGEMENT_H

#include "vts_configuration.h"
#include "vts_pipeline_management_interface.h"
#include <gst/gst.h>
#include <string>



/** Coordinates codec detection, platform checks, and pipeline creation. */
class PipelineManagementLayer {
public:
    /** Creates the platform implementation selected during CMake configuration. */
    PipelineManagementLayer();

    /**
     * Builds the platform pipeline after checking the configured platform.
     * @param configuration Runtime platform and element settings.
     * @param fileUri Input media path.
     * @param mediaInfo Stream details of the media, used when the platform does not require codec detection.
     * @param error Receives any GStreamer parse error.
     * @return The caller-owned pipeline element, or null on failure.
     */
                                    GstElement* createScenarioGstPipeline(const L4Configuration& configuration,
                                                                          const std::string& fileUri,
                                                                          const MediaInfo& mediaInfo,
                                                                          GError** error) const;

private:

    std::unique_ptr<PipelineManagementInterface> platformPipelineManagement;
};

#endif
