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

/** @file vts_pipeline_management_interface.h
 * @brief Defines the platform-specific pipeline construction contract.
 */
#ifndef VTS_PIPELINE_MANAGEMENT_INTERFACE_H
#define VTS_PIPELINE_MANAGEMENT_INTERFACE_H

#include "vts_configuration.h"
#include "vts_verification.h"

#include <gst/gst.h>
#include <memory>
#include <string>

/** Implemented by each supported hardware platform. */
class PipelineManagementInterface_t {
  public:
    /** Releases the platform implementation through the interface. */
    virtual ~PipelineManagementInterface_t() = default;

    /**
     * @brief Identifies this platform implementation for configuration
     *        and build checks.
     *
     * @return Platform name.
     */
    virtual std::string platform_name() const = 0;

    /**
     * @brief Reports whether stream probing is needed before the sinks
     *        are attached.
     *
     * @return True when codec detection is required.
     */
    virtual bool requires_codec_detection() const
    {
        return false;
    } // end requires_codec_detection

    /**
     * @brief Selects the playbin pipeline that matches the audio and
     *        video streams in the file.
     *
     * @param configuration Test configuration for the run.
     * @param fileUri Media file path or URI.
     * @param mediaInfo Stream information from the probe.
     * @param error Receives a GError on failure.
     * @return Pipeline element for the file. Throws when no stream is
     *         found.
     */
    virtual GstElement *
    pipeline_creation(const L4Configuration_t &configuration,
                      const std::string &fileUri,
                      const MediaInfo_t &mediaInfo,
                      GError **error) const = 0;
};


/**
 * @brief Creates the pipeline management implementation for this
 *        platform.
 *
 * @return Owned pointer to the platform implementation.
 */
std::unique_ptr<PipelineManagementInterface_t>
createPlatformPipelineManagement();

#endif // VTS_PIPELINE_MANAGEMENT_INTERFACE_H
// End vts_pipeline_management_interface.h
