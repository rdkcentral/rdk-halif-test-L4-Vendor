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

/** @file vts_audio_video.cpp
 * @brief UT Core suite of the AV L4 tests and the runner that executes one use case.
 *
 * The suite has one test: the NormalPlayback use case. Each test runs every entry of its use-case file in
 * av_test_configurations/streams_config/<use case>.yaml, in file order.
 */
#include "vts_audio_video.h"

#include <ut.h>
#include <ut_log.h>

#include <cerrno>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <functional>
#include <thread>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

namespace fs = std::filesystem;

bool runInChildProcess(const std::function<bool()>& scenario)
{
    std::fflush(nullptr);
    const pid_t pid = fork();
    if (pid < 0) {
        UT_LOG_ERROR("Could not fork scenario process.");
        return false;
    }
    if (pid == 0) {
        const bool passed = scenario();
        std::fflush(nullptr);
        _exit(passed ? 0 : 1);
    }

    int status = 0;
    pid_t waited;
    do {
        waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);
    if (waited < 0) {
        UT_LOG_ERROR("Could not wait for scenario process.");
        return false;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

/** Question printed after each stream when userChoice is set. The Python host looks for this exact text. */
constexpr const char* kQualityQuestion = "Is the stream playback good (Y/N)?";

/** Prints the question and reads the operator answer from stdin. Only the first non-blank character counts. */
bool askOperator(const char* question)
{
    std::printf("\n%s\n", question);
    std::fflush(stdout);

    char line[32] = {0};
    while (std::fgets(line, sizeof(line), stdin)) {
        for (const char* character = line; *character != '\0'; ++character) {
            if (!std::isspace(static_cast<unsigned char>(*character))) {
                return *character == 'Y' || *character == 'y';
            }
        }
    }
    UT_LOG_ERROR("No operator answer on stdin");
    return false;
}

/** Platform configuration: L4_CONFIG when set, otherwise the path compiled into the binary. */
std::string platformConfigPath()
{
    const char* override = std::getenv("L4_CONFIG");
    return override ? override : L4_DEFAULT_CONFIG_PATH;
}

/** Global test configuration: L4_TEST_CONFIG when set, otherwise the default location in the install base. */
std::string testConfigPath()
{
    const char* override = std::getenv("L4_TEST_CONFIG");
    return override ? override : "av_test_configurations/vts_l4_av_test_config.yaml";
}

} // namespace

bool runConfiguredTest(const std::string& useCase)
{
    L4Configuration configuration;
    try {
        configuration = ConfigurationLayer::load(platformConfigPath());
    } catch (const std::exception& error) {
        UT_LOG_ERROR("%s: platform configuration failed: %s", useCase.c_str(), error.what());
        return false;
    }

    L4TestConfig config;
    try {
        config = TestConfigLayer::load(testConfigPath(), useCase);
    } catch (const std::exception& error) {
        UT_LOG_ERROR("%s: test configuration failed: %s", useCase.c_str(), error.what());
        return false;
    }

    UT_LOG("%s: %zu stream(s) in use case", useCase.c_str(), config.useCase.entries.size());

    bool passed = true;
    for (const L4Entry& entry : config.useCase.entries) {
        const L4StreamInfo& stream = config.streams.at(entry.streamId);
        const std::string step = useCase + " " + entry.tcid + " (" + entry.action + ")";

        if (!fs::is_regular_file(entry.scenario)) {
            UT_LOG_ERROR("%s: scenario file not found: %s", step.c_str(), entry.scenario.c_str());
            passed = false;
            continue;
        }
        if (!fs::is_regular_file(stream.path)) {
            UT_LOG_ERROR("%s: stream file not found: %s", step.c_str(), stream.path.c_str());
            passed = false;
            continue;
        }

        UT_LOG("%s: stream %s (%s), expected %u s, frames audio=%u video=%u, error frames audio=%u video=%u",
               step.c_str(), entry.streamId.c_str(), stream.path.c_str(), stream.durationS,
               stream.audioFrames, stream.videoFrames, stream.audioErrorFrames, stream.videoErrorFrames);

        // Time limit of the scenario: the stream length plus a fixed margin for setup and teardown.
        constexpr uint32_t kScenarioMarginS = 120;
        if (!runInChildProcess([&] {
                return runScenarioFile(configuration, useCase, entry.scenario, stream.path,
                                       stream.durationS + kScenarioMarginS, stream.videoFrames,
                                       stream.durationS);
            })) {
            UT_LOG_ERROR("%s: playback failed", step.c_str());
            passed = false;
        } else if (config.userChoice && !askOperator(kQualityQuestion)) {
            UT_LOG_ERROR("%s: operator reported a problem", step.c_str());
            passed = false;
        }

        if (config.useCase.delayBetweenPlayMs > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(config.useCase.delayBetweenPlayMs));
        }
    }

    UT_LOG("%s: %s", useCase.c_str(), passed ? "PASS" : "FAIL");
    return passed;
}

/* ---- UT Core suite: one test per use case. The use-case files in streams_config define the entries. ---- */

#define AVL4_TEST(SUITE, NAME) \
    UT_ADD_TEST(SUITE, NAME) { UT_ASSERT_TRUE(runConfiguredTest(#NAME)); }

void registerAvTestGroups()
{
    UTCore::UT_add_suite_withGroupID("L4AudioVideoTestSuite", UT_TESTS_L4);
}

class L4AudioVideoTestSuite : public UTCore {};
AVL4_TEST(L4AudioVideoTestSuite, NormalPlayback)
