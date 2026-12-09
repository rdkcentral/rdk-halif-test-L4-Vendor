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

/** @file vts_audio_video.h
 * @brief UT Core test runner for the AV L4 suites.
 */
#ifndef VTS_AUDIO_VIDEO_H
#define VTS_AUDIO_VIDEO_H

#include <cstdint>
#include <string>

#include "vts_configuration.h"
#include "vts_test_config.h"

void registerAvTestGroups();

/**
 * Runs one use case of the AV tests: every entry of its use-case file, in file order.
 *
 * Each entry plays its stream with the scenario of its action. When the configuration sets userChoice, the
 * operator is asked for a Y/N verdict after each stream. The use case passes only if every entry passes.
 *
 * @param useCase Use case and UT Core test name, for example "NormalPlayback".
 * @return true when the use case passes.
 */
bool runConfiguredTest(const std::string& useCase);

/**
 * Plays one media file with a GstValidate scenario on the platform pipeline and evaluates the run.
 *
 * @param configuration Platform configuration (pipeline elements and sinks).
 * @param suite Suite of the test (e.g. NormalPlayback). Selects which scenario checks run for it.
 * @param scenarioPath Absolute path of the .scenario file, read by GstValidate.
 * @param mediaPath Absolute path of the media file.
 * @param timeoutS Time limit of the run in seconds. The run is failed when it expires.
 * @param expectedVideoFrames Total video frames of the stream from the stream configuration; 0 when unknown.
 * @param expectedDurationS Stream duration in seconds from the stream configuration; 0 when unknown.
 * @return true when all normal-playback checks pass (see NormalPlaybackChecks in vts_verification.h).
 */
bool runScenarioFile(const L4Configuration& configuration,
                     const std::string& suite,
                     const std::string& scenarioPath,
                     const std::string& mediaPath,
                     uint32_t timeoutS,
                     uint32_t expectedVideoFrames,
                     uint32_t expectedDurationS);

#endif // VTS_AUDIO_VIDEO_H
