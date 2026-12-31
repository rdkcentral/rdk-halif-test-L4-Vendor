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

/** @file vts_realtek_verification.h
 * @brief Validates Realtek decoder properties during playback.
 */
#ifndef VTS_REALTEK_VERIFICATION_H
#define VTS_REALTEK_VERIFICATION_H

#include <cstdint>
#include <string>

/** Check result for Realtek decoder dropped frames. */
struct RealtekDecoderDroppedCheck_t {
    bool bAvailable = false;
    bool bPassed = false;
    std::string detail;
};

/** Check result for Realtek decoder errors. */
struct RealtekDecoderErrorsCheck_t {
    bool bAvailable = false;
    bool bPassed = false;
    std::string detail;
};

/** Check result for Realtek decoder overflows. */
struct RealtekDecoderOverflowsCheck_t {
    bool bAvailable = false;
    bool bPassed = false;
    std::string detail;
};

/**
 * @brief Validates the decoder dropped-frame count against the allowed
 *        limit.
 *
 * @param allowedDropped Maximum number of dropped frames allowed.
 * @return Check result.
 */
RealtekDecoderDroppedCheck_t
validateRealtekDecoderDropped(std::uint64_t allowedDropped);

/**
 * @brief Validates the decoder error count reported in the status file.
 *
 * @return Check result.
 */
RealtekDecoderErrorsCheck_t validateRealtekDecoderErrors();

/**
 * @brief Validates the decoder overflow count reported in the status
 *        file.
 *
 * @return Check result.
 */
RealtekDecoderOverflowsCheck_t validateRealtekDecoderOverflows();


/**
 * @brief Logs the difference between total video frames and decoded frames
 *        as a warning (informational only, not a pass/fail criteria).
 *
 * @param mediaPath Path to the media file.
 */
void logRealtekDecoderFrameCountDifference(const std::string &mediaPath);

#endif // VTS_REALTEK_VERIFICATION_H
