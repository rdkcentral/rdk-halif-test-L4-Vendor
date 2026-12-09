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

/** @file vts_amlogic_verification.h
 * @brief Amlogic-specific decoder status access.
 */
#ifndef VTS_AMLOGIC_VERIFICATION_H
#define VTS_AMLOGIC_VERIFICATION_H

#include <string>
#include <cstdint>

struct AmlogicFrameDimensionsCheck_t {
    bool bAvailable = false;  // True when the check data is available
    bool bPassed = false;  // True when the check passed
    std::string detail;  // Detail text for the check result
};


/**
 * @brief Compares the decoder output dimensions in the status file with
 *        the input video dimensions.
 *
 * @param inputWidth Input video width.
 * @param inputHeight Input video height.
 * @return Check result.
 */
AmlogicFrameDimensionsCheck_t
validateAmlogicFrameDimensions(int inputWidth, int inputHeight);

struct AmlogicDropCountCheck_t {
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
AmlogicDropCountCheck_t
validateAmlogicDropCount(std::uint64_t allowedDrops);

struct AmlogicErrorCountCheck_t {
    bool bAvailable = false;  // True when the check data is available
    bool bPassed = false;  // True when the check passed
    std::string detail;  // Detail text for the check result
};


/**
 * @brief Validates the decoder frame error count reported in the status
 *        file.
 *
 * @return Check result.
 */
AmlogicErrorCountCheck_t validateAmlogicFrameErrorCount();


/**
 * @brief Validates the decoder hardware error count reported in the
 *        status file.
 *
 * @return Check result.
 */
AmlogicErrorCountCheck_t validateAmlogicHardwareErrorCount();

#endif // VTS_AMLOGIC_VERIFICATION_H
// End vts_amlogic_verification.h
