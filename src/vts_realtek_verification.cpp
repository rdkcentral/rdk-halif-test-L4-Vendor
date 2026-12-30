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

/** @file vts_realtek_verification.cpp
 * @brief Validates Realtek decoder properties during playback.
 */
#include "vts_realtek_verification.h"
#include "vts_verification.h"

#include <fstream>
#include <regex>
#include <string>
#include <ut_log.h>

namespace {

constexpr const char* kDefaultVideoStatusPath = "/proc/video";

/** Generic check result structure for internal use. */
struct GenericDecoderCheck_t {
    bool bAvailable = false;  // True when the check data is available
    bool bPassed = false;  // True when the check passed
    std::string detail;  // Detail text for the check result
};


/**
 * @brief Reads the decoder status from the Realtek proc file.
 *
 * @param statusContent Receives the file content.
 * @return True when successfully read, false otherwise.
 */
bool readVideoStatus(std::string &statusContent)
{
    const std::string path = kDefaultVideoStatusPath;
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
} // end readVideoStatus


/**
 * @brief Validates a decoder metric against zero.
 *
 * @param statusContent Video status file content.
 * @param metricName Name of the metric (e.g., "errors").
 * @param label Label used in messages.
 * @return Check result.
 */
GenericDecoderCheck_t
validateVideoMetricZero(const std::string &statusContent,
                        const std::string &metricName,
                        const std::string &label)
{
    std::string patternStr = R"(\b)" + metricName + R"(=([0-9]+))";
    const std::regex decodePattern(patternStr, std::regex::icase);
    std::smatch metricMatch;  // Regex match of the metric value
    if (std::regex_search(statusContent, metricMatch, decodePattern) ==
        false) {
        return {false, false, label + " is missing/invalid in " + 
                kDefaultVideoStatusPath};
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
} // end validateVideoMetricZero


/**
 * @brief Validates a decoder metric against an allowed limit.
 *
 * @param statusContent Video status file content.
 * @param metricName Name of the metric (e.g., "dropped").
 * @param label Label used in messages.
 * @param allowedLimit Maximum allowed value.
 * @return Check result.
 */
GenericDecoderCheck_t
validateVideoMetricLimit(const std::string &statusContent,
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
                kDefaultVideoStatusPath};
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
} // end validateVideoMetricLimit

} // namespace


/**
 * @brief Validates the decoder dropped-frame count against the allowed
 *        limit.
 *
 * @param allowedDropped Maximum number of dropped frames allowed.
 * @return Check result.
 */
RealtekDecoderDroppedCheck_t
validateRealtekDecoderDropped(std::uint64_t allowedDropped)
{
    std::string statusContent;  // Video status file content
    if (readVideoStatus(statusContent) == false) {
        return {false, false, "Cannot read video status: " + 
                std::string(kDefaultVideoStatusPath)};
    } // end if
    const std::regex decodeLinePattern(
        R"(Decode:\s+)", std::regex::icase);
    if (std::regex_search(statusContent, decodeLinePattern) == false) {
        return {false, false, "Decode line not found in " + 
                std::string(kDefaultVideoStatusPath)};
    } // end if
    const auto check = validateVideoMetricLimit(statusContent, "dropped",
                                                "Decoder dropped count", allowedDropped);
    return {check.bAvailable, check.bPassed, check.detail};
} // end validateRealtekDecoderDropped


/**
 * @brief Validates the decoder error count reported in the status file.
 *
 * @return Check result.
 */
RealtekDecoderErrorsCheck_t validateRealtekDecoderErrors()
{
    std::string statusContent;  // Video status file content
    if (readVideoStatus(statusContent) == false) {
        return {false, false, "Cannot read video status: " + 
                std::string(kDefaultVideoStatusPath)};
    } // end if
    const std::regex decodeLinePattern(
        R"(Decode:\s+)", std::regex::icase);
    if (std::regex_search(statusContent, decodeLinePattern) == false) {
        return {false, false, "Decode line not found in " + 
                std::string(kDefaultVideoStatusPath)};
    } // end if
    const auto check = validateVideoMetricZero(statusContent, "errors",
                                               "Decoder error count");
    return {check.bAvailable, check.bPassed, check.detail};
} // end validateRealtekDecoderErrors


/**
 * @brief Validates the decoder overflow count reported in the status
 *        file.
 *
 * @return Check result.
 */
RealtekDecoderOverflowsCheck_t validateRealtekDecoderOverflows()
{
    std::string statusContent;  // Video status file content
    if (readVideoStatus(statusContent) == false) {
        return {false, false, "Cannot read video status: " + 
                std::string(kDefaultVideoStatusPath)};
    } // end if
    const std::regex decodeLinePattern(
        R"(Decode:\s+)", std::regex::icase);
    if (std::regex_search(statusContent, decodeLinePattern) == false) {
        return {false, false, "Decode line not found in " + 
                std::string(kDefaultVideoStatusPath)};
    } // end if
    const auto check = validateVideoMetricZero(statusContent, "overflows",
                                               "Decoder overflow count");
    return {check.bAvailable, check.bPassed, check.detail};
} // end validateRealtekDecoderOverflows


/**
 * @brief Logs the difference between total video frames and decoded frames
 *        as a warning (informational only, not a pass/fail criteria).
 *
 * @param mediaPath Path to the media file.
 */
void logRealtekDecoderFrameCountDifference(const std::string &mediaPath)
{
    // Get total frames using FFmpeg library (via utility function)
    std::uint64_t totalFrames = getVideoFrameCount(mediaPath);
    if (totalFrames == 0) {
        UT_LOG("WARNING: Could not determine total frame count from media");
        return;
    } // end if
    
    // Get decoded frames from /proc/video
    std::string statusContent;  // Video status file content
    if (readVideoStatus(statusContent) == false) {
        UT_LOG("WARNING: Could not read video status to compare frame counts");
        return;
    } // end if
    
    std::string patternStr = R"(\b)" + std::string("decoded") + R"(=([0-9]+))";
    const std::regex decodePattern(patternStr, std::regex::icase);
    std::smatch metricMatch;  // Regex match of decoded frames
    if (std::regex_search(statusContent, metricMatch, decodePattern) == false) {
        UT_LOG("WARNING: Decoded frame count not found in /proc/video");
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
    UT_LOG("WARNING: Realtek decoder frame count difference: total=%llu, "
           "decoded=%llu, difference=%lld frames",
           static_cast<unsigned long long>(totalFrames),
           static_cast<unsigned long long>(decodedFrames),
           static_cast<long long>(difference));
} // end logRealtekDecoderFrameCountDifference
// End vts_realtek_verification.cpp
