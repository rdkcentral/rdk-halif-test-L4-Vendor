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

/** @file vts_broadcom_verification.cpp
 * @brief Validates Broadcom decoder properties during playback.
 */
#include "vts_broadcom_verification.h"
#include "vts_verification.h"

#include <fstream>
#include <regex>
#include <string>
#include <ut_log.h>

namespace {

constexpr const char* kDefaultVideoDecoderPath = "/proc/brcm/video_decoder";

/** Generic check result structure for internal use. */
struct GenericDecoderCheck_t {
    bool bAvailable = false;  // True when the check data is available
    bool bPassed = false;  // True when the check passed
    std::string detail;  // Detail text for the check result
};


/**
 * @brief Reads the decoder status from the Broadcom proc file.
 *
 * @param statusContent Receives the file content.
 * @return True when successfully read, false otherwise.
 */
bool readDecoderStatus(std::string &statusContent)
{
    const std::string path = kDefaultVideoDecoderPath;
    std::ifstream statusFile(path);
    if (!statusFile) {
        return false;
    } // end if
    statusContent = std::string(
        (std::istreambuf_iterator<char>(statusFile)),
        std::istreambuf_iterator<char>());
    if (statusFile.bad() == true) {
        return false;
    } // end if
    return true;
} // end readDecoderStatus


/**
 * @brief Validates a decoder metric against zero.
 *
 * @param statusContent Decoder status file content.
 * @param metricName Name of the metric (e.g., "drops", "errors").
 * @param label Label used in messages.
 * @return Check result.
 */
GenericDecoderCheck_t
validateDecoderMetricZero(const std::string &statusContent,
                          const std::string &metricName,
                          const std::string &label)
{
    std::string patternStr = R"(\b)" + metricName + R"(=([0-9]+))";
    const std::regex decodePattern(patternStr, std::regex::icase);
    std::smatch metricMatch;  // Regex match of the metric value
    if (std::regex_search(statusContent, metricMatch, decodePattern) ==
        false) {
        return {false, false, label + " is missing/invalid in " + 
                kDefaultVideoDecoderPath};
    } // end if
    std::uint64_t value = 0;  // Parsed metric value
    try {
        value = std::stoull(metricMatch[1].str());
    } catch (const std::exception &) {
        return {false, false,
                label + " is outside the supported integer range"};
    }
    return {true, value == 0,
            label + "=" + std::to_string(value) + ", expected=0"};
} // end validateDecoderMetricZero


/**
 * @brief Validates a decoder metric against an allowed limit.
 *
 * @param statusContent Decoder status file content.
 * @param metricName Name of the metric (e.g., "drops").
 * @param label Label used in messages.
 * @param allowedLimit Maximum allowed value.
 * @return Check result.
 */
GenericDecoderCheck_t
validateDecoderMetricLimit(const std::string &statusContent,
                           const std::string &metricName,
                           const std::string &label,
                           std::uint64_t allowedLimit)
{
    std::string patternStr = R"(\b)" + metricName + R"(=([0-9]+))";
    const std::regex decodePattern(patternStr, std::regex::icase);
    std::smatch metricMatch;  // Regex match of the metric value
    if (std::regex_search(statusContent, metricMatch, decodePattern) ==
        false) {
        return {false, false, label + " is missing/invalid in " + 
                kDefaultVideoDecoderPath};
    } // end if
    std::uint64_t value = 0;  // Parsed metric value
    try {
        value = std::stoull(metricMatch[1].str());
    } catch (const std::exception &) {
        return {false, false,
                label + " is outside the supported integer range"};
    }
    return {true, value <= allowedLimit,
            label + "=" + std::to_string(value) +
                ", allowed=" + std::to_string(allowedLimit)};
} // end validateDecoderMetricLimit

} // namespace


/**
 * @brief Validates the decoder dropped-frame count against the allowed
 *        limit.
 *
 * @param allowedDrops Maximum number of dropped frames allowed.
 * @return Check result.
 */
BroadcomDecoderDropsCheck_t
validateBroadcomDecoderDrops(std::uint64_t allowedDrops)
{
    std::string statusContent;  // Decoder status file content
    if (readDecoderStatus(statusContent) == false) {
        return {false, false, "Cannot read decoder status: " + 
                std::string(kDefaultVideoDecoderPath)};
    } // end if
    const std::regex decodeLinePattern(
        R"(Decode:\s+)", std::regex::icase);
    if (std::regex_search(statusContent, decodeLinePattern) == false) {
        return {false, false, "Decode line not found in " + 
                std::string(kDefaultVideoDecoderPath)};
    } // end if
    const auto check = validateDecoderMetricLimit(statusContent, "drops",
                                                  "Decoder drop count", allowedDrops);
    return {check.bAvailable, check.bPassed, check.detail};
} // end validateBroadcomDecoderDrops


/**
 * @brief Validates the decoder error count reported in the status file.
 *
 * @return Check result.
 */
BroadcomDecoderErrorsCheck_t validateBroadcomDecoderErrors()
{
    std::string statusContent;  // Decoder status file content
    if (readDecoderStatus(statusContent) == false) {
        return {false, false, "Cannot read decoder status: " + 
                std::string(kDefaultVideoDecoderPath)};
    } // end if
    const std::regex decodeLinePattern(
        R"(Decode:\s+)", std::regex::icase);
    if (std::regex_search(statusContent, decodeLinePattern) == false) {
        return {false, false, "Decode line not found in " + 
                std::string(kDefaultVideoDecoderPath)};
    } // end if
    const auto check = validateDecoderMetricZero(statusContent, "errors",
                                                 "Decoder error count");
    return {check.bAvailable, check.bPassed, check.detail};
} // end validateBroadcomDecoderErrors


/**
 * @brief Validates the decoder overflow count reported in the status
 *        file.
 *
 * @return Check result.
 */
BroadcomDecoderOverflowsCheck_t validateBroadcomDecoderOverflows()
{
    std::string statusContent;  // Decoder status file content
    if (readDecoderStatus(statusContent) == false) {
        return {false, false, "Cannot read decoder status: " + 
                std::string(kDefaultVideoDecoderPath)};
    } // end if
    const std::regex decodeLinePattern(
        R"(Decode:\s+)", std::regex::icase);
    if (std::regex_search(statusContent, decodeLinePattern) == false) {
        return {false, false, "Decode line not found in " + 
                std::string(kDefaultVideoDecoderPath)};
    } // end if
    const auto check = validateDecoderMetricZero(statusContent, "overflows",
                                                 "Decoder overflow count");
    return {check.bAvailable, check.bPassed, check.detail};
} // end validateBroadcomDecoderOverflows


/**
 * @brief Validates the decoder input error count reported in the status
 *        file.
 *
 * @return Check result.
 */
BroadcomDecoderInputErrorsCheck_t validateBroadcomDecoderInputErrors()
{
    std::string statusContent;  // Decoder status file content
    if (readDecoderStatus(statusContent) == false) {
        return {false, false, "Cannot read decoder status: " + 
                std::string(kDefaultVideoDecoderPath)};
    } // end if
    const std::regex decodeLinePattern(
        R"(Decode:\s+)", std::regex::icase);
    if (std::regex_search(statusContent, decodeLinePattern) == false) {
        return {false, false, "Decode line not found in " + 
                std::string(kDefaultVideoDecoderPath)};
    } // end if
    const auto check = validateDecoderMetricZero(statusContent, "input_errors",
                                                 "Decoder input error count");
    return {check.bAvailable, check.bPassed, check.detail};
} // end validateBroadcomDecoderInputErrors


/**
 * @brief Logs the difference between total video frames and decoded frames
 *        as a warning (informational only, not a pass/fail criteria).
 *
 * @param mediaPath Path to the media file.
 */
void logBroadcomDecoderFrameCountDifference(const std::string &mediaPath)
{
    // Get total frames using FFmpeg library (via utility function)
    std::uint64_t totalFrames = getVideoFrameCount(mediaPath);
    if (totalFrames == 0) {
        UT_LOG("WARNING: Could not determine total frame count from media");
        return;
    } // end if
    
    // Get decoded frames from /proc/brcm/video_decoder
    std::string statusContent;  // Decoder status file content
    if (readDecoderStatus(statusContent) == false) {
        UT_LOG("WARNING: Could not read decoder status to compare frame counts");
        return;
    } // end if
    
    std::string patternStr = R"(\b)" + std::string("decoded") + R"(=([0-9]+))";
    const std::regex decodePattern(patternStr, std::regex::icase);
    std::smatch metricMatch;  // Regex match of decoded frames
    if (std::regex_search(statusContent, metricMatch, decodePattern) == false) {
        UT_LOG("WARNING: Decoded frame count not found in /proc/brcm/video_decoder");
        return;
    } // end if
    
    std::uint64_t decodedFrames = 0;  // Decoded frames from proc file
    try {
        decodedFrames = std::stoull(metricMatch[1].str());
    } catch (const std::exception &) {
        UT_LOG("WARNING: Could not parse decoded frame count");
        return;
    } // end try
    
    // Log the difference
    std::int64_t difference = static_cast<std::int64_t>(totalFrames) - 
                              static_cast<std::int64_t>(decodedFrames);
    UT_LOG("WARNING: Broadcom decoder frame count difference: total=%llu, "
           "decoded=%llu, difference=%lld frames",
           static_cast<unsigned long long>(totalFrames),
           static_cast<unsigned long long>(decodedFrames),
           static_cast<long long>(difference));
} // end logBroadcomDecoderFrameCountDifference
// End vts_broadcom_verification.cpp
