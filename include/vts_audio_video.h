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

/** @file vts_audio_video.h
 * @brief UT Core test runner for the AV L4 suites.
 */
#ifndef VTS_AUDIO_VIDEO_H
#define VTS_AUDIO_VIDEO_H

#include <cstdint>
#include <string>

#include "vts_configuration.h"
#include "vts_test_config.h"

/**
 * @brief Registers the audio/video suite with the UT Core test group.
 */
void registerAvTestGroups();


/**
 * @brief Runs the configured use case and checks its result.
 *
 * @param useCase Use case name.
 * @return True when the use case passes.
 */
bool runConfiguredTest(const std::string &useCase);


/**
 * @brief Plays one scenario file and checks the playback result.
 *
 * @param configuration Test configuration for the run.
 * @param suite UT Core suite name.
 * @param scenarioPath Scenario file path.
 * @param mediaPath Media file path.
 * @param timeoutS Timeout in seconds.
 * @param expectedVideoFrames Expected number of video frames.
 * @param expectedDurationS Expected playback duration in seconds.
 * @return True when the scenario passes.
 */
bool runScenarioFile(const L4Configuration_t &configuration,
                     const std::string &suite,
                     const std::string &scenarioPath,
                     const std::string &mediaPath, uint32_t timeoutS,
                     uint32_t expectedVideoFrames,
                     uint32_t expectedDurationS);

#endif // VTS_AUDIO_VIDEO_H
// End vts_audio_video.h
