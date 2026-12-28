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

/** @file vts_pipeline_management.h
 * @brief Declares common pipeline assembly and construction.
 */
#ifndef VTS_PIPELINE_MANAGEMENT_H
#define VTS_PIPELINE_MANAGEMENT_H

#include "vts_configuration.h"
#include "vts_verification.h"
#include <gst/gst.h>
#include <string>

/** Coordinates codec detection, platform checks, and pipeline creation.
 * Platform-specific configuration is loaded from YAML; pipeline logic
 * is generic for all supported platforms.
 */
class PipelineManagementLayer_t {
  public:
    /** Creates the pipeline management coordinator. */
    PipelineManagementLayer_t();

    /**
     * @brief Creates the GStreamer pipeline for one scenario file.
     *
     * @param configuration Test configuration for the run.
     * @param fileUri Media file path or URI.
     * @param mediaInfo Stream information from the probe.
     * @param error Receives a GError on failure.
     * @return Pipeline element, or nullptr on failure.
     */
    GstElement *
    createScenarioGstPipeline(const L4Configuration_t &configuration,
                              const std::string &fileUri,
                              const MediaInfo_t &mediaInfo,
                              GError **error) const;

  private:
    /** Returns the platform name defined at CMake configure time. */
    std::string platform_name() const;
};

#endif // VTS_PIPELINE_MANAGEMENT_H
// End vts_pipeline_management.h
