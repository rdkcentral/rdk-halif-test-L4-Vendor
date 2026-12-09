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

/** @file vts_test_config.h
 * @brief Parses the AV test configuration, the stream configuration,
 * and one use-case file of the AV tests.
 *
 * The global configuration
 * (av_test_configurations/vts_l4_av_test_config.yaml) holds the stream
 * and scenario settings. Each use case has its own YAML file in
 * AVModule.streams_config_dir (one UT Core test per file). The platform
 * configuration (vts_configuration.h) is a separate file.
 */
#ifndef VTS_TEST_CONFIG_H
#define VTS_TEST_CONFIG_H

#include <cstdint>
#include <map>
#include <string>
#include <vector>

/** One stream of the stream configuration (AVStreams). */
struct L4StreamInfo_t {
    std::string id;  // Test case identifier
    /** Relative path of the stream on the stream server
     * (AVStreams.<id>.input). May contain folders. */
    std::string input;  // Input media file name
    /** Absolute path of the stream file on the device:
     * AVModule.input_streams_path + file name of input. */
    std::string path;  // Path to the input media file
    uint32_t uiDurationS = 0;  // Expected duration in seconds
    uint32_t uiAudioFrames = 0;  // Expected audio frame count
    uint32_t uiVideoFrames = 0;  // Expected video frame count
    uint32_t uiAudioErrorFrames = 0;  // Expected audio error frames
    uint32_t uiVideoErrorFrames = 0;  // Expected video error frames
};

/** One entry of a use-case file: one stream played with one action. */
struct L4Entry_t {
    /** Test case id (tcid), for log messages. */
    std::string tcid;  // Test case ID string
    /** Action from the use-case file, for example "normal_play" or
     * "seek_forward". */
    std::string action;  // Action name from the test plan
    /** Absolute path of the GstValidate scenario file for the action
     * (AVModule.actions). */
    std::string scenario;  // GStreamer validate scenario name
    /** Stream id (key of L4TestConfig_t::streams) whose input equals
     * the entry's stream_name. */
    std::string streamId;  // Stream identifier
};

/** One use case: the UT Core test that runs every entry of its file in
 * order. */
struct L4UseCase_t {
    /** Use case name, equal to the UT Core test name and to the file
     * name without ".yaml". */
    std::string name;  // Name of the item
    /** Pause between two streams of this use case, in milliseconds. */
    uint32_t uiDelayBetweenPlayMs = 0;  // Delay between plays in ms
    /** Entries in file order. */
    std::vector<L4Entry_t> entries;
};

/** The parsed configuration of one use case, with the global stream
 * settings. */
struct L4TestConfig_t {
    /** AVModule.userChoice: ask the operator for a Y/N verdict after
     * each stream. */
    bool bUserChoice = false;  // True when the operator chose it
    /** Absolute directory that holds the stream files on the DUT
     * (AVModule.input_streams_path, resolved). */
    std::string inputStreamsPath;  // Directory of the input streams
    /** Stream id -> stream. */
    std::map<std::string, L4StreamInfo_t> streams;
    /** The use case that was loaded. */
    L4UseCase_t useCase;  // Use case selected for this test
};

class TestConfigLayer_t {
  public:
    /**
     * Parses the global test configuration, its stream_config_files
     * sequence, and the use-case file
     * <streams_config_dir>/<useCase>.yaml.
     *
     * Relative paths are resolved against the install base, which is
     * the parent of the directory that holds the global test
     * configuration file (device layout:
     * <base>/av_test_configurations/vts_l4_av_test_config.yaml).
     *
     * @param globalPath Path to the global test configuration YAML.
     * @param useCase    Use case name, for example "NormalPlayback".
     * @return The parsed configuration.
     * @throws std::runtime_error on a missing or malformed key, an
     * unknown action or stream, or a use-case file whose AVModule.name
     * differs from useCase.
     */
    static L4TestConfig_t load(const std::string &globalPath,
                               const std::string &useCase);
};

#endif // VTS_TEST_CONFIG_H
// End vts_test_config.h
