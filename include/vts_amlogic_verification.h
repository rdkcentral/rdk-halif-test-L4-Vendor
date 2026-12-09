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

/** @file vts_amlogic_verification.h
 * @brief Amlogic-specific decoder status access.
 */
#ifndef VTS_AMLOGIC_VERIFICATION_H
#define VTS_AMLOGIC_VERIFICATION_H

#include <string>
#include <cstdint>

struct AmlogicFrameDimensionsCheck {
	bool available = false;
	bool passed = false;
	std::string detail;
};

AmlogicFrameDimensionsCheck validateAmlogicFrameDimensions(int inputWidth, int inputHeight);

struct AmlogicDropCountCheck {
	bool available = false;
	bool passed = false;
	std::string detail;
};

AmlogicDropCountCheck validateAmlogicDropCount(std::uint64_t allowedDrops);

struct AmlogicErrorCountCheck {
	bool available = false;
	bool passed = false;
	std::string detail;
};

AmlogicErrorCountCheck validateAmlogicFrameErrorCount();
AmlogicErrorCountCheck validateAmlogicHardwareErrorCount();

#endif // VTS_AMLOGIC_VERIFICATION_H
