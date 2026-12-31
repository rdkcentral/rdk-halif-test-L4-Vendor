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
/** @file vts_broadcom_verification.h
 * @brief Broadcom-specific decoder status access.
 */
#ifndef VTS_BROADCOM_VERIFICATION_H
#define VTS_BROADCOM_VERIFICATION_H

#include <string>
#include <cstdint>

struct BroadcomDecoderDropsCheck_t {
    bool bAvailable = false;  // True when the check data is available
    bool bPassed = false;  // True when the check passed
    std::string detail;  // Detail text for the check result
};


/**
 * @brief Validates the decoder dropped-frame count against the allowed
 *        limit.
 *
 * @param allowedDrops Maximum number of dropped frames allowed.
 * @return Check result.
 */
BroadcomDecoderDropsCheck_t
validateBroadcomDecoderDrops(std::uint64_t allowedDrops);

struct BroadcomDecoderErrorsCheck_t {
    bool bAvailable = false;  // True when the check data is available
    bool bPassed = false;  // True when the check passed
    std::string detail;  // Detail text for the check result
};


/**
 * @brief Validates the decoder error count reported in the status file.
 *
 * @return Check result.
 */
BroadcomDecoderErrorsCheck_t validateBroadcomDecoderErrors();


struct BroadcomDecoderOverflowsCheck_t {
    bool bAvailable = false;  // True when the check data is available
    bool bPassed = false;  // True when the check passed
    std::string detail;  // Detail text for the check result
};


/**
 * @brief Validates the decoder overflow count reported in the status
 *        file.
 *
 * @return Check result.
 */
BroadcomDecoderOverflowsCheck_t validateBroadcomDecoderOverflows();


struct BroadcomDecoderInputErrorsCheck_t {
    bool bAvailable = false;  // True when the check data is available
    bool bPassed = false;  // True when the check passed
    std::string detail;  // Detail text for the check result
};


/**
 * @brief Validates the decoder input error count reported in the status
 *        file.
 *
 * @return Check result.
 */
BroadcomDecoderInputErrorsCheck_t validateBroadcomDecoderInputErrors();


/**
 * @brief Logs the difference between total video frames and decoded frames
 *        as a warning (informational only, not a pass/fail criteria).
 *
 * @param mediaPath Path to the media file.
 */
void logBroadcomDecoderFrameCountDifference(const std::string &mediaPath);

#endif // VTS_BROADCOM_VERIFICATION_H
// End vts_broadcom_verification.h
