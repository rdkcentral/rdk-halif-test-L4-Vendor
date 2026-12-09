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

/** @file vts_audio_video.cpp
 * @brief UT Core suite of the AV L4 tests and the runner that executes
 * one use case.
 *
 * The suite has one test: the NormalPlayback use case. Each test runs
 * every entry of its use-case file in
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

static constexpr unsigned long ulConsoleLineBytes = 32;  // line buffer

namespace {

namespace fs = std::filesystem;


/**
 * @brief Runs a scenario in a child process so a crash does not stop
 *        the test run.
 *
 * @param scenario Work to run in the child process.
 * @return True when the child exits successfully.
 */
bool runInChildProcess(const std::function<bool()> &scenario)
{
    std::fflush(nullptr);
    const pid_t pid = fork();
    if (pid < 0) {
        UT_LOG_ERROR("Could not fork scenario process.");
        return false;
    } // end if
    if (pid == 0) {
        const bool bPassed = scenario();
        std::fflush(nullptr);
        _exit(bPassed ? 0 : 1);
    } // end if

    int status = 0;  // Exit status of the child process
    pid_t waited = 0;  // Process ID returned by waitpid
    do {
        waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);
    if (waited < 0) {
        UT_LOG_ERROR("Could not wait for scenario process.");
        return false;
    } // end if
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
} // end runInChildProcess


/** Question printed after each stream when userChoice is set. The
 * Python host looks for this exact text. */
constexpr const char *gpchQualityQuestion =
    "Is the stream playback good (Y/N)?";


/**
 * @brief Asks the operator a yes or no question on the console.
 *
 * @param question Question text shown to the operator.
 * @return True for yes.
 */
bool askOperator(const char *question)
{
    std::printf("\n%s\n", question);
    std::fflush(stdout);

    char line[ulConsoleLineBytes] = {0};
    while (std::fgets(line, sizeof(line), stdin) != nullptr) {
        for (const char *character = line; *character != '\0';
             ++character) {
            if (std::isspace(static_cast<unsigned char>(*character)) ==
                0) {
                return *character == 'Y' || *character == 'y';
            } // end if
        }
    } // end while
    UT_LOG_ERROR("No operator answer on stdin");
    return false;
} // end askOperator


/**
 * @brief Returns the path of the platform configuration file.
 *
 * @return Platform configuration path.
 */
std::string platformConfigPath()
{
    const char *override = std::getenv("L4_CONFIG");
    return override ? override : L4_DEFAULT_CONFIG_PATH;
} // end platformConfigPath


/**
 * @brief Returns the path of the test configuration file.
 *
 * @return Test configuration path.
 */
std::string testConfigPath()
{
    const char *override = std::getenv("L4_TEST_CONFIG");
    return override
               ? override
               : "av_test_configurations/vts_l4_av_test_config.yaml";
} // end testConfigPath

} // namespace


/**
 * @brief Runs the configured use case and checks its result.
 *
 * @param useCase Use case name.
 * @return True when the use case passes.
 */
bool runConfiguredTest(const std::string &useCase)
{
    L4Configuration_t configuration;  // Configuration for this test run
    try {
        configuration =
            ConfigurationLayer_t::load(platformConfigPath());
    } catch (const std::exception &error) {
        UT_LOG_ERROR("%s: platform configuration failed: %s",
                     useCase.c_str(), error.what());
        return false;
    }

    L4TestConfig_t config;  // Test configuration for this run
    try {
        config = TestConfigLayer_t::load(testConfigPath(), useCase);
    } catch (const std::exception &error) {
        UT_LOG_ERROR("%s: test configuration failed: %s",
                     useCase.c_str(), error.what());
        return false;
    }

    UT_LOG("%s: %zu stream(s) in use case", useCase.c_str(),
           config.useCase.entries.size());

    bool bPassed = true;  // True when the test passed
    for (const L4Entry_t &entry : config.useCase.entries) {
        const L4StreamInfo_t &stream =
            config.streams.at(entry.streamId);
        const std::string step =
            useCase + " " + entry.tcid + " (" + entry.action + ")";

        if (fs::is_regular_file(entry.scenario) == false) {
            UT_LOG_ERROR("%s: scenario file not found: %s",
                         step.c_str(), entry.scenario.c_str());
            bPassed = false;
            continue;
        } // end if
        if (fs::is_regular_file(stream.path) == false) {
            UT_LOG_ERROR("%s: stream file not found: %s", step.c_str(),
                         stream.path.c_str());
            bPassed = false;
            continue;
        } // end if

        UT_LOG("%s: stream %s (%s), expected %u s, frames audio=%u "
               "video=%u, error frames audio=%u video=%u",
               step.c_str(), entry.streamId.c_str(),
               stream.path.c_str(), stream.uiDurationS,
               stream.uiAudioFrames, stream.uiVideoFrames,
               stream.uiAudioErrorFrames, stream.uiVideoErrorFrames);

        // Time limit of the scenario: the stream length plus a fixed
        // margin for setup and teardown.
        constexpr uint32_t uiScenarioMarginS = 120;
        if (runInChildProcess([&] {
                return runScenarioFile(
                    configuration, useCase, entry.scenario, stream.path,
                    stream.uiDurationS + uiScenarioMarginS,
                    stream.uiVideoFrames, stream.uiDurationS);
            }) == false) {
            UT_LOG_ERROR("%s: playback failed", step.c_str());
            bPassed = false;
        } else if (config.bUserChoice == true &&
                   askOperator(gpchQualityQuestion) == false) {
            UT_LOG_ERROR("%s: operator reported a problem",
                         step.c_str());
            bPassed = false;
        } // end if

        if (config.useCase.uiDelayBetweenPlayMs > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(
                config.useCase.uiDelayBetweenPlayMs));
        } // end if
    } // end for

    UT_LOG("%s: %s", useCase.c_str(), bPassed ? "PASS" : "FAIL");
    return bPassed;
} // end runConfiguredTest

/* ---- UT Core suite: one test per use case. The use-case files in
 * streams_config define the entries. ---- */

#define AVL4_TEST(SUITE, NAME)                                         \
    UT_ADD_TEST(SUITE, NAME)                                           \
    {                                                                  \
        UT_ASSERT_TRUE(runConfiguredTest(#NAME));                      \
    }


/**
 * @brief Registers the audio/video suite with the UT Core test group.
 */
void registerAvTestGroups()
{
    UTCore::UT_add_suite_withGroupID("L4AudioVideoTestSuite",
                                     UT_TESTS_L4);
} // end registerAvTestGroups

class L4AudioVideoTestSuite_t : public UTCore {};
AVL4_TEST(L4AudioVideoTestSuite_t, NormalPlayback)
// End vts_audio_video.cpp
