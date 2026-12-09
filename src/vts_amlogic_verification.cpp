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

/** @file vts_amlogic_verification.cpp
 * @brief Validates Amlogic decoder properties during playback.
 */
#include "vts_amlogic_verification.h"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>

namespace {

constexpr const char *gpchDefaultVdecStatusPath =
    "/sys/class/vdec/vdec_status";

/**
 * @brief Validates an optional override path from environment.
 *
 * Accept only absolute paths with safe characters and no ".." segments.
 */
bool isValidStatusPath(const std::string &candidate)
{
    if (candidate.empty() == true || candidate[0] != '/') {
        return false;
    } // end if
    if (candidate.find("..") != std::string::npos) {
        return false;
    } // end if
    if (candidate.find_first_of("\r\n\t") != std::string::npos) {
        return false;
    } // end if
    static const std::regex safePathPattern(R"(^/[A-Za-z0-9._/\-]+$)");
    return std::regex_match(candidate, safePathPattern);
} // end isValidStatusPath

/**
 * @brief Reads one error count from the decoder status file.
 *
 * @param propertyPattern Pattern that matches the count property.
 * @param label Label used in messages.
 * @return Check result.
 */
AmlogicErrorCountCheck_t
validateErrorCount(const std::regex &propertyPattern,
                   const std::string &label)
{
    const char *configuredPath = std::getenv("VDEC_STATUS_PATH");
    std::string path = gpchDefaultVdecStatusPath;
    if (configuredPath != nullptr && *configuredPath != '\0') {
        const std::string candidatePath(configuredPath);
        if (isValidStatusPath(candidatePath) == true) {
            path = candidatePath;
        }
    }
    std::ifstream statusFile(path);
    if (statusFile.fail() == true) {
        return {false, false, "Cannot read decoder status: " + path};
    } // end if
    const std::string status(
        (std::istreambuf_iterator<char>(statusFile)),
        std::istreambuf_iterator<char>());
    if (statusFile.bad() == true) {
        return {false, false,
                "Could not complete decoder status read: " + path};
    } // end if
    const std::regex channelPattern(
        R"(vdec\s+channel\s+([0-9]+)\s+statistics\s*:)",
        std::regex::icase);
    const auto channels =
        std::distance(std::sregex_iterator(status.begin(), status.end(),
                                           channelPattern),
                      std::sregex_iterator());
    if (channels == 0) {
        return {false, false, "No active decoder channel in " + path};
    } // end if
    if (channels != 1) {
        return {true, false,
                "Multiple decoder channels; cannot identify the "
                "current stream"};
    } // end if
    std::smatch propertyMatch;  // Regex match of the property value
    if (std::regex_search(status, propertyMatch, propertyPattern) ==
        false) {
        return {false, false, label + " is missing/invalid in " + path};
    } // end if
    std::uint64_t count = 0;  // Parsed error count
    try {
        count = std::stoull(propertyMatch[1].str());
    } catch (const std::exception &) {
        return {false, false,
                label + " is outside the supported integer range"};
    }
    return {true, count == 0,
            label + "=" + std::to_string(count) + ", expected=0"};
} // end validateErrorCount

} // namespace


/**
 * @brief Validates the decoder frame error count reported in the status
 *        file.
 *
 * @return Check result.
 */
AmlogicErrorCountCheck_t validateAmlogicFrameErrorCount()
{
    static const std::regex pattern(
        R"(\bfra\s+err\s+count\s*:\s*([0-9]+)(?=\s|$|[A-Za-z_]))",
        std::regex::icase);
    return validateErrorCount(pattern, "Decoder frame error count");
} // end validateAmlogicFrameErrorCount


/**
 * @brief Validates the decoder hardware error count reported in the
 *        status file.
 *
 * @return Check result.
 */
AmlogicErrorCountCheck_t validateAmlogicHardwareErrorCount()
{
    static const std::regex pattern(
        R"(\bhw\s+err\s+count\s*:\s*([0-9]+)(?=\s|$|[A-Za-z_]))",
        std::regex::icase);
    return validateErrorCount(pattern, "Decoder hardware error count");
} // end validateAmlogicHardwareErrorCount


/**
 * @brief Compares the decoder output dimensions in the status file with
 *        the input video dimensions.
 *
 * @param inputWidth Input video width.
 * @param inputHeight Input video height.
 * @return Check result.
 */
AmlogicFrameDimensionsCheck_t
validateAmlogicFrameDimensions(int inputWidth, int inputHeight)
{
    if (inputWidth <= 0 || inputHeight <= 0) {
        return {true, false, "Input video dimensions are unavailable"};
    }
    const char *configuredPath = std::getenv("VDEC_STATUS_PATH");
    std::string path = gpchDefaultVdecStatusPath;
    if (configuredPath != nullptr && *configuredPath != '\0') {
        const std::string candidatePath(configuredPath);
        if (isValidStatusPath(candidatePath) == true) {
            path = candidatePath;
        } // end if
    } // end if
    std::ifstream statusFile(path);
    if (statusFile.fail() == true) {
        return {false, false, "Cannot read decoder status: " + path};
    } // end if
    const std::string status(
        (std::istreambuf_iterator<char>(statusFile)),
        std::istreambuf_iterator<char>());
    if (statusFile.bad() == true) {
        return {false, false,
                "Could not complete decoder status read: " + path};
    } // end if

    const std::regex channelPattern(
        R"(vdec\s+channel\s+([0-9]+)\s+statistics\s*:)",
        std::regex::icase);
    const auto channels =
        std::distance(std::sregex_iterator(status.begin(), status.end(),
                                           channelPattern),
                      std::sregex_iterator());
    if (channels == 0) {
        return {false, false, "No active decoder channel in " + path};
    } // end if
    if (channels != 1) {
        return {true, false,
                "Multiple decoder channels; cannot identify the "
                "current stream"};
    } // end if
    const std::regex widthPattern(R"(frame\s+width\s*:\s*([0-9]+)\b)",
                                  std::regex::icase);
    const std::regex heightPattern(R"(frame\s+height\s*:\s*([0-9]+)\b)",
                                   std::regex::icase);
    std::smatch widthMatch;  // Regex match of the width value
    std::smatch heightMatch;  // Regex match of the height value
    if (std::regex_search(status, widthMatch, widthPattern) == false ||
        std::regex_search(status, heightMatch, heightPattern) ==
            false) {
        return {false, false,
                "Decoder frame width or height is missing/invalid in " +
                    path};
    } // end if
    int iOutputWidth = 0;  // Output width in pixels
    int iOutputHeight = 0;  // Output height in pixels
    try {
        iOutputWidth = std::stoi(widthMatch[1].str());
        iOutputHeight = std::stoi(heightMatch[1].str());
    } catch (const std::exception &) {
        return {false, false,
                "Decoder dimensions are outside the supported integer "
                "range"};
    }
    if (iOutputWidth <= 0 || iOutputHeight <= 0) {
        return {false, false, "Decoder frame dimensions are not ready"};
    } // end if
    const bool matches =
        iOutputWidth == inputWidth && iOutputHeight == inputHeight;
    return {true, matches,
            "Input=" + std::to_string(inputWidth) + "x" +
                std::to_string(inputHeight) +
                ", decoder=" + std::to_string(iOutputWidth) + "x" +
                std::to_string(iOutputHeight) +
                (matches ? " (match)" : " (mismatch)")};
} // end validateAmlogicFrameDimensions


/**
 * @brief Validates the decoder dropped-frame count against the allowed
 *        limit.
 *
 * @param allowedDrops Maximum number of dropped frames allowed.
 * @return Check result.
 */
AmlogicDropCountCheck_t
validateAmlogicDropCount(std::uint64_t allowedDrops)
{
    const char* configuredPath = std::getenv("VDEC_STATUS_PATH");
    const std::string path = configuredPath && *configuredPath ? configuredPath : gpchDefaultVdecStatusPath;
    std::ifstream statusFile(path);
    if (statusFile.fail() == true) {
        return {false, false, "Cannot read decoder status: " + path};
    } // end if
    const std::string status(
        (std::istreambuf_iterator<char>(statusFile)),
        std::istreambuf_iterator<char>());
    if (statusFile.bad() == true) {
        return {false, false,
                "Could not complete decoder status read: " + path};
    } // end if
    const std::regex channelPattern(
        R"(vdec\s+channel\s+([0-9]+)\s+statistics\s*:)",
        std::regex::icase);
    const auto channels =
        std::distance(std::sregex_iterator(status.begin(), status.end(),
                                           channelPattern),
                      std::sregex_iterator());
    if (channels == 0) {
        return {false, false, "No active decoder channel in " + path};
    } // end if
    if (channels != 1) {
        return {true, false,
                "Multiple decoder channels; cannot identify the "
                "current stream"};
    } // end if
    const std::regex dropPattern(
        R"(\bdrop\s+count\s*:\s*([0-9]+)(?=\s|$|[A-Za-z_]))",
        std::regex::icase);
    std::smatch dropMatch;  // Regex match of the drop count
    if (std::regex_search(status, dropMatch, dropPattern) == false) {
        return {false, false,
                "Decoder drop count is missing/invalid in " + path};
    } // end if
    std::uint64_t drops = 0;  // Parsed drop count
    try {
        drops = std::stoull(dropMatch[1].str());
    } catch (const std::exception &) {
        return {false, false,
                "Decoder drop count is outside the supported integer "
                "range"};
    }
    return {true, drops <= allowedDrops,
            "Decoder drop count=" + std::to_string(drops) +
                ", allowed=" + std::to_string(allowedDrops)};
} // end validateAmlogicDropCount
// End vts_amlogic_verification.cpp
