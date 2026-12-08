#!/usr/bin/env python3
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
# * http://www.apache.org/licenses/LICENSE-2.0
# *
# * Unless required by applicable law or agreed to in writing, software
# * distributed under the License is distributed on an "AS IS" BASIS,
# * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# * See the License for the specific language governing permissions and
# * limitations under the License.
# *
#* ******************************************************************************

import os
import yaml
import sys
from pathlib import Path
import re

dir_path = os.path.dirname(os.path.realpath(__file__))
sys.path.append(os.path.join(dir_path, "../"))

from vts_l4_helper import VTSTestHelperClass
from raft.framework.core.logModule import logModule
from raft.framework.plugins.ut_raft import utHelperClass
from raft.framework.plugins.ut_raft.utPlayer import utPlayer
from raft.framework.plugins.ut_raft.utBaseUtils import utBaseUtils
from raft.framework.plugins.ut_raft.utSuiteNavigator import UTSuiteNavigatorClass
from raft.framework.plugins.ut_raft.configRead import ConfigRead
from raft_file_transfer import transferFileToDut

class L4TestClass(VTSTestHelperClass):
    """Test class for running L4 AV module tests (playback + trick modes)."""

    def __init__(self, log: logModule = None):
        super().__init__(
            module_name="VTS",
            test_name="L4_AVModule",
            qc_id="L4_001",
            test_suites=["VTS_L4_AVMODULE"],
            l4_yaml_path=os.path.join(os.path.dirname(os.path.realpath(__file__)), "vts_l4_test_info.yaml"),
            setup_file_name="vts_l4_test_setup.yaml",
            test_config_file_name="vts_l4_test_setup.yaml",
            log=log
        )

    def testPrepareFunction(self):
        TRANSFER_LOCAL_FILE = dir_path + "/" + self.test_config.fields["test"]["artifacts"].pop() or None
        
        if TRANSFER_LOCAL_FILE is None or not os.path.exists(TRANSFER_LOCAL_FILE):
            self.log.error(f"VTS unified test package not found: {TRANSFER_LOCAL_FILE}")
            return False
        TRANSFER_REMOTE_DIR = self.cpe.get("target_directory") + "/VTS"
        
        self.session.write(f"mkdir -p {TRANSFER_REMOTE_DIR}")
        TRANSFER_REMOTE_FILE = f"{TRANSFER_REMOTE_DIR}/{os.path.basename(TRANSFER_LOCAL_FILE)}"
        self.log.stepStart(f'Transfer {TRANSFER_LOCAL_FILE} to {TRANSFER_REMOTE_DIR} on DUT')
        transferred = transferFileToDut(self.dut, TRANSFER_LOCAL_FILE, TRANSFER_REMOTE_FILE, log=self.log)
        self.log.stepResult(transferred, 'File transferred to DUT and verified')
        self.log.stepStart('Extract VTS unified test package on DUT')
        self.session.write(f"cd {TRANSFER_REMOTE_DIR}")
        self.session.write(f"tar -zxf {os.path.basename(TRANSFER_LOCAL_FILE)}")
        self.session.write("cd bin")
        self.log.stepResult(True, 'VTS unified test package extracted')

        return transferred

    
    def load_test_plan(self):
        """
        Reads the L4 test configuration and stream configuration from the repository.

        Returns:
            tuple: (test_plan, stream_info, test_config_file, stream_config_file), or None on error.
                test_plan is a list of {"suite", "test", "tcid", "streams"} in configuration order.
        """
        config_dir = os.path.abspath(os.path.join(dir_path, "..", "..", "..", "av_test_configurations"))
        test_config_file = os.path.join(config_dir, "vts_l4_av_test_config.yaml")
        stream_config_file = os.path.join(config_dir, "vts_l4_av_stream_config.yaml")
        try:
            with open(test_config_file, 'r') as f:
                suites = ((yaml.safe_load(f) or {}).get("AVModule") or {}).get("L4") or {}
            with open(stream_config_file, 'r') as f:
                stream_info = (yaml.safe_load(f) or {}).get("AVStreams") or {}
        except Exception as e:
            self.log.error(f"Failed to read L4 test or stream configuration: {e}")
            return None

        test_plan = []
        for suite_name, tests in suites.items():
            for test_name, test in (tests or {}).items():
                stream_ids = list(test.get("streams") or [])
                missing = [sid for sid in stream_ids if sid not in stream_info]
                if missing:
                    self.log.error(f"{suite_name}.{test_name} uses streams missing from the stream config: {missing}")
                    return None
                test_plan.append({
                    "suite": suite_name,
                    "test": test_name,
                    "tcid": test.get("tc_ref") or f"{suite_name}.{test_name}",
                    "streams": stream_ids,
                })
        self.log.info(f"Loaded {len(test_plan)} tests from {test_config_file}")
        return test_plan, stream_info, test_config_file, stream_config_file

    def testFunction(self):
        """
        The main test function to run L4 tests, looping through each test case.

        Returns:
            bool: Final result of the test.
        """
        # if not self.test_prepare_function():
        #     self.log.error("Test preparation failed")
        #     return False

        final_result = True
        outputs = []
        results = []
        test_suite_name = "VTS_L4_AVMODULE"
        self.waitTime = self.cpe.get("wait_time")
        self.module_name = "AVModule"
        socVendor = self.cpe.get("soc_vendor")
        self.restart_required = False
        self.player_session = self.dut.getConsoleSession("ssh_player")
        self.vts_player =  utPlayer(self.player_session, socVendor)
        self.player_session.prompt = self.prompt
        
        self.utilities = utBaseUtils()
        self.ut_menu = []
        ut_menu = UTSuiteNavigatorClass(self.test_config, None, self.player_session)
        self.ut_menu.append(ut_menu)

        self.utilities.change_directory(self.player_session, self.run_path)

        # Test plan: one entry per test in av_test_configurations/vts_l4_av_test_config.yaml
        plan = self.load_test_plan()
        if plan is None:
            return False
        test_plan, stream_info, test_config_file, stream_config_file = plan
        manual_verification = False

        # The binary reads its test and stream configuration from the bundle directory (L4_TEST_CONFIG)
        # when it starts, so they are copied before the suite is started.
        self.utilities.sftpCopy(self.hal_sessions[0], test_config_file, self.test_config_path)
        self.utilities.sftpCopy(self.hal_sessions[0], stream_config_file, self.test_config_path)


        for i, ut_menu in enumerate(self.ut_menu):
            self.log.info(f"[Instance {i}] Starting test case...")
            ut_menu.start()

        for test_case in test_plan:
            suite_name = test_case["suite"]
            test_name = test_case["test"]
            tcid = test_case["tcid"]
            stream_ids = test_case["streams"]
            self.log.testStart(test_suite_name, tcid)

            if self.restart_required:
                for i, ut_menu in enumerate(self.ut_menu):
                    self.log.info(f"[Instance {i}] Starting test case...")
                    ut_menu.start()

            self.log.stepStart(f"Test Suite: {test_suite_name} TCID: {tcid} Test: {suite_name}.{test_name} Streams: {stream_ids}")

            # Skip this test only if its streams can't be copied; the remaining tests still run.
            streams = [stream_info[sid]["input"] for sid in stream_ids]
            if not self.download_streams_from_list(streams):
                self.log.error(f"Streams for TCID {tcid} could not be copied to the DUT, skipping this test")
                self.test_clean_all_assets()
                self.log.stepResult(False, f"Test Suite: {test_suite_name} TCID: {tcid} Test: {suite_name}.{test_name} (streams not downloaded)")
                self.log.testResult(f'{test_suite_name} Finished')
                final_result = False
                continue

            durations = [stream_info[sid].get("duration") for sid in stream_ids]
            if not durations or None in durations:
                self.log.info(f"No stream duration for TCID {tcid} in stream config")
                wait_time = self.wait_time  # fallback
            else:
                wait_time = sum(durations) + 10

            ut_menu = self.ut_menu[0]
            output = ut_menu.select(suite_name, test_name, None, wait_time, False)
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
            if result is None:
                final_result = False
                run_summary_found = "Run Summary:" in output
                if not run_summary_found:
                    self.log.error("Run Summary not found.")
                    #if the run summary is not found, we need to restart the ut_menu because hal test binary may crashed , we can add some options to check when to restart menu
                    self.restart_required = True
                self.log.error(f"Failed to collect results for TCID: {tcid}")
            results.append(result)
            self.log.stepResult(result, f"Test Suite: {test_suite_name} TCID: {tcid} Test: {suite_name}.{test_name}")

            # Remove this test's stream files so the DUT does not fill up with media.
            self.test_clean_all_assets()

            self.log.testResult(f'{test_suite_name} Finished')

            if self.restart_required:
                for i, ut_menu in enumerate(self.ut_menu):
                    self.log.info("Stopping VTS player...")
                    self.vts_player.stop()
                    self.log.info(f"[Instance {i}] Stopping test case...")
                    ut_menu.stop()


        self.test_cleanup()
        return final_result

    def testEndFunction(self):
            # Remove this test's stream files so the DUT does not fill up with media.
            self.test_cleanup()
            self.log.info("Test end function executed.")

if __name__ == "__main__":
    summaryLogName = os.path.splitext(os.path.basename(__file__))[0] + "_summary"
    summaryLog = logModule("L4Test", level=logModule.INFO)
    test = L4TestClass(summaryLog)
    test.run(False)
