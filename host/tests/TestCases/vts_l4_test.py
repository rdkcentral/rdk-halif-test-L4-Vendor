#!/usr/bin/env python3
# ** *****************************************************************************
# *
# * If not stated otherwise in this file or this component's LICENSE file the
# * following copyright and licenses apply:
# *
# * Copyright 2026 RDK Management
# *
# * Licensed under the Apache License, Version 2.0 (the "License");
# * you may not use this file except in compliance with the License.
# * You may obtain a copy of the License at
# *
# * http://www.apache.org/licenses/LICENSE-2.0
# *
# * Unless required by applicable law or agreed to in writing, software
# * distributed under the License is distributed on an "AS IS" BASIS,
# * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# * See the License for the specific language governing permissions and
# * limitations under the License.
# *
# * ******************************************************************************

import os
import yaml
import sys
from pathlib import Path
import re
import tempfile
import time

dir_path = os.path.dirname(os.path.realpath(__file__))
sys.path.append(os.path.join(dir_path, "../"))

# Maximum time to wait for the bundle archive to be extracted on the DUT.
TAR_EXTRACT_TIMEOUT_S = 10

from vts_l4_helper import VTSTestHelperClass
from raft.framework.core.logModule import logModule
from raft.framework.plugins.ut_raft import utHelperClass
from raft.framework.plugins.ut_raft.utPlayer import utPlayer
from raft.framework.plugins.ut_raft.utBaseUtils import utBaseUtils
from raft.framework.plugins.ut_raft.utSuiteNavigator import UTSuiteNavigatorClass
from raft.framework.plugins.ut_raft.configRead import ConfigRead


class L4TestClass(VTSTestHelperClass):
    """Test class for running L4 AV module tests (playback + trick modes)."""

    def __init__(self, log: logModule = None):
        super().__init__(
            module_name="VTS",
            test_name="L4_AVModule",
            qc_id="L4_001",
            test_suites=["AVModule"],
            l4_yaml_path=os.path.join(
                os.path.dirname(os.path.realpath(__file__)), "vts_l4_test_info.yaml"
            ),
            setup_file_name="vts_l4_test_setup.yaml",
            test_config_file_name="vts_l4_test_setup.yaml",
            log=log,
        )

    def testPrepareFunction(self):
        TRANSFER_LOCAL_FILE = (
            dir_path + "/" + self.test_config.fields["test"]["artifacts"].pop() or None
        )
        if TRANSFER_LOCAL_FILE is None or not os.path.exists(TRANSFER_LOCAL_FILE):
            self.log.error(f"VTS unified test package not found: {TRANSFER_LOCAL_FILE}")
            return False
        TRANSFER_REMOTE_DIR = self.cpe.get("target_directory")
        self.session.write(f"mkdir -p {TRANSFER_REMOTE_DIR}")
        TRANSFER_REMOTE_FILE = f"{TRANSFER_REMOTE_DIR}/{os.path.basename(TRANSFER_LOCAL_FILE)}"
        self.log.stepStart(f"Transfer {TRANSFER_LOCAL_FILE} to {TRANSFER_REMOTE_DIR} on DUT")
        self.utilities.sftpCopy(self.hal_sessions[0], TRANSFER_LOCAL_FILE, TRANSFER_REMOTE_DIR)
        self.log.stepResult(True, "File transferred to DUT and verified")
        self.log.stepStart("Extract VTS unified test package on DUT")
        # Run tar in the foreground and wait for its exit status, so the test does not start while
        # files are still being written.
        session = self.hal_sessions[0]
        session.write(
            f"cd {TRANSFER_REMOTE_DIR} && tar -zxf"
            f" {os.path.basename(TRANSFER_LOCAL_FILE)}; echo TAR_RC=$?"
        )
        output = ""
        exit_code = None
        deadline = time.time() + TAR_EXTRACT_TIMEOUT_S
        while exit_code is None and time.time() < deadline:
            output += session.read_until(session.prompt)
            match = re.search(r"TAR_RC=(\d+)", output)
            if match:
                exit_code = int(match.group(1))
        if exit_code != 0:
            self.log.stepResult(False, f"Extraction failed (tar exit code {exit_code}): {output}")
            return False
        # Confirm the files the test needs are in place before continuing.
        bundle_dir = f"{TRANSFER_REMOTE_DIR}/l4-rdk-audio-video"
        session.write(
            f"test -x {bundle_dir}/bin/l4-rdk-audio-video && test -x {bundle_dir}/run.sh"
            f" && echo BUNDLE_CHECK_OK"
        )
        check = session.read_until(session.prompt)
        if "BUNDLE_CHECK_OK" not in check:
            self.log.stepResult(False, f"Extracted bundle is incomplete in {bundle_dir}")
            return False

        return True

    def testFunction(self):
        """
        Runs every L4 test case of the selected use cases, one test case at a time.

        For each test case the configuration files are generated, copied to the DUT with the
        use-case file and the stream, and the use case runs once in the UT Core suite.

        Returns:
            bool: True if every test case passed, False otherwise.
        """
        final_result = True
        outputs = []
        results = []
        test_suite_name = (
            "L4AudioVideoTestSuite"  # UT Core suite registered in src/vts_audio_video.cpp
        )
        scenario_margin_s = 120  # per-entry time limit added by the binary
        self.waitTime = self.cpe.get("wait_time")
        self.module_name = "AVModule"
        socVendor = self.cpe.get("soc_vendor")
        self.restart_required = False
        self.player_session = self.dut.getConsoleSession("ssh_player")

        self.vts_player = utPlayer(self.player_session, socVendor)

        self.player_session.prompt = self.prompt

        self.utilities = utBaseUtils()
        self.ut_menu = []
        ut_menu = UTSuiteNavigatorClass(self.test_config, None, self.player_session)
        self.ut_menu.append(ut_menu)

        self.utilities.change_directory(self.player_session, self.run_path)

        # Only the selection is read here. Files are generated and copied per test case.
        selection = self.read_test_selection()
        if selection is None:
            self.log.stepResult(False, "L4 test selection could not be read, see errors above")
            return False
        module, actions, use_cases = selection
        test_config_path = os.path.join(dir_path, "vts_l4_av_test_config.yaml")
        stream_config_path = os.path.join(dir_path, "vts_l4_av_stream_config.yaml")

        for i, ut_menu in enumerate(self.ut_menu):
            self.log.info(f"[Instance {i}] Starting test case...")
            ut_menu.start()

        test_cases = [(use_case, entry) for use_case in use_cases for entry in use_case["entries"]]
        for use_case, test_case in test_cases:
            tcid = test_case["tcid"]
            action = test_case["action"]
            stream_name = test_case["stream"]
            use_case_name = use_case["name"]
            self.log.testStart(test_suite_name, tcid)

            if self.restart_required:
                for i, ut_menu in enumerate(self.ut_menu):
                    self.log.info(f"[Instance {i}] Starting test case...")
                    ut_menu.start()

            self.log.stepStart(
                f"Test Suite: {test_suite_name} TCID: {tcid} Use case: {use_case_name} "
                f"Action: {action} Stream: {stream_name}"
            )

            # The files for this test case are written and copied before it runs, and overwritten
            # for the next.
            with tempfile.TemporaryDirectory() as tmp_dir:
                use_case_path = os.path.join(tmp_dir, f"{use_case_name}.yaml")
                if not self.generate_l4_yaml_files_for_test_case(
                    module,
                    actions,
                    use_case,
                    test_case,
                    test_config_path,
                    stream_config_path,
                    use_case_path,
                ):
                    self.log.error(f"Failed to generate YAML files for TCID: {tcid}")
                    self.log.stepResult(
                        False,
                        f"Test Suite: {test_suite_name} TCID: {tcid} "
                        f"(configuration not generated)",
                    )
                    final_result = False
                    continue

                if not self.copy_yaml_and_stream(
                    test_config_path,
                    stream_config_path,
                    use_case_path,
                    stream_name,
                    tcid,
                    use_case_name,
                ):
                    self.log.error(f"Failed to copy YAML files or stream for TCID: {tcid}")
                    self.log.stepResult(
                        False,
                        f"Test Suite: {test_suite_name} TCID: {tcid} " f"(files not copied to DUT)",
                    )
                    final_result = False
                    continue

            # Stream length plus the binary's time limit, and a fixed allowance for start-up.
            duration = self.stream_entry_from_name(stream_name)["duration"]
            wait_time = duration + scenario_margin_s + 10

            ut_menu = self.ut_menu[0]
            output = ut_menu.select(test_suite_name, use_case_name, None, wait_time, False)
            outputs.append(output)

            # Decide manual vs auto based on device config flag first
            playback_verification_flag = self.cpe.get("playback_manual_verification", 1)

            if playback_verification_flag == 1:
                # Manual verification enabled: only proceed if the prompt appears
                if "Is the stream playback good (Y/N)?" in output:
                    failed = not self.testVerifyAVPlayback(True)
                    if failed:
                        self.player_session.write("N")
                        self.log.info("Playback verification failed.")
                    else:
                        self.player_session.write("Y")
                        self.log.info("Playback verification passed.")

            # Capture the summary from the same console used by ut_menu.
            if "Run Summary:" not in output:
                output += self.player_session.read_until("Run Summary:", timeout=60)
            if "Run Summary:" in output and "Elapsed time =" not in output:
                output += self.player_session.read_until("Elapsed time =", timeout=60)
            result = ut_menu.collect_results(output, True)
            if result is False:
                final_result = False
            if result is None:
                final_result = False
                if "Run Summary:" not in output:
                    self.log.error("Run Summary not found.")
                    # Restart the ut_menu: the hal test binary may have crashed.
                    self.restart_required = True
                self.log.error(f"Failed to collect results for TCID: {tcid}")
            results.append(result)
            self.log.stepResult(
                result, f"Test Suite: {test_suite_name} TCID: {tcid} Action: {action}"
            )

            # Remove this test case's stream from the DUT
            self.test_clean_all_assets()

            self.log.testResult(f"{test_suite_name} Finished")

            if self.restart_required:
                for i, ut_menu in enumerate(self.ut_menu):
                    self.log.info("Stopping VTS player...")
                    self.vts_player.stop()
                    self.log.info(f"[Instance {i}] Stopping test case...")
                    ut_menu.stop()

        self.test_cleanup()
        return final_result

    def testEndFunction(self, powerOff=False):
        self.test_cleanup()
        self.log.info("Test ended. Clean Up Complete")


if __name__ == "__main__":
    summaryLogName = os.path.splitext(os.path.basename(__file__))[0] + "_summary"
    summaryLog = logModule("L4Test", level=logModule.INFO)
    test = L4TestClass(summaryLog)
    test.run(False)
