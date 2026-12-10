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

/** @file vts_main.cpp
 * @brief UT Core process entry point for the audio/video child target.
 *
 * Tests are registered by UT_ADD_TEST; group mappings are registered
 * explicitly before UT_init().
 */

#include <ut.h>
#include "vts_audio_video.h"

/**
 * @brief Registers the test groups, then runs the UT Core tests for the
 *        audio/video child target.
 *
 * @param argc Argument count.
 * @param argv Argument vector.
 * @return 0 when all tests pass, 1 when any test fails, -1 when UT Core
 *         cannot start.
 */
int main(int argc, char **argv)
{
    registerAvTestGroups();

    UT_status_t status = UT_init(argc, argv);
    if (status != UT_STATUS_OK) {
        return -1;
    } // end if

    status = UT_run_tests();
    UT_exit();
    return (status == UT_STATUS_OK) ? 0 : 1;
} // end main
// End vts_main.cpp
