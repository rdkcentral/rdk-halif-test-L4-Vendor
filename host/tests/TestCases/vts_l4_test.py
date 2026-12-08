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

    
    @staticmethod
    def stream_entry_from_name(stream_id):
        """
        Builds an AVStreams entry from a stream file name such as
        vts_h264_1080p_sdr_60.0f_BT709_yuv420p_12M_a0_v3600_60sec.mp4
        (names are the exact file names in docs/L4_Stream_Mapping.md, including the .mp4 or .webm extension).
        The name is used unchanged as the file to download; the extension is only removed for parsing.

        Returns:
            dict or None if the name does not follow the naming pattern.
        """
        ext_match = re.match(r'^(.*)\.(mp4|webm)$', stream_id)
        if not ext_match:
            return None
        match = re.match(r'^(.*?)_a(\d+)_v(\d+)_(\d+)sec(_ae(\d+))?(_ve(\d+))?$', ext_match.group(1))
        if not match:
            return None
        return {
            "input": stream_id,
            "duration": int(match.group(4)),
            "audio_frames": int(match.group(2)),
            "video_frames": int(match.group(3)),
            "audio_error_frames": int(match.group(6)) if match.group(6) else 0,
            "video_error_frames": int(match.group(8)) if match.group(8) else 0,
        }

    @staticmethod
    def stream_id_from_name(stream_name):
        """
        Short id of a stream for AVStreams: the file name without extension, cut before the frame-rate part,
        with dots replaced by underscores. vts_h264_1080p_sdr_60.0f_BT709_... -> vts_h264_1080p_sdr_60,
        vts_aac_11.025k_2ch_... -> vts_aac_11_025k_2ch_...
        """
        stem = re.sub(r'\.(mp4|webm)$', '', stream_name)
        return re.split(r'\.\d+f_', stem)[0].replace('.', '_')

    def polaris_paths(self):
        """
        Maps each stream file name to its Polaris relative path on the stream server, from the table in
        docs/L4_Stream_Mapping.md (for example Video/vts_h264_..._60sec.mp4). Only rows whose path file name
        equals the stream name are used.

        Returns:
            dict or None if the document cannot be read.
        """
        doc = os.path.normpath(os.path.join(dir_path, "..", "..", "..", "docs", "L4_Stream_Mapping.md"))
        mapping = {}
        try:
            with open(doc, 'r') as f:
                for line in f:
                    if not line.startswith("|"):
                        continue
                    cells = [c.strip() for c in line.strip().strip("|").split("|")]
                    if len(cells) < 5:
                        continue
                    stream, rel_path = cells[3], cells[4]
                    if rel_path and os.path.basename(rel_path) == stream:
                        mapping[stream] = rel_path
        except OSError as e:
            self.log.error(f"Cannot read {doc}: {e}")
            return None
        return mapping

    def load_test_plan(self):
        """
        Generates the AV configuration for the selected use cases, locally.

        The use cases are the include_<n> entries that are not commented out in vts_l4_test_info.yaml.
        Each one names a streams_config/<UseCase>.yaml file. The binary runs one UT Core test per use case,
        with the same name, and that test plays every uncommented AVModule.L4Test entry of the file in order.

        Two files are written next to this script: vts_l4_av_test_config.yaml (global settings, actions, and
        the stream config file) and vts_l4_av_stream_config.yaml (AVStreams, one entry per stream name).
        testFunction copies them, and each selected use-case file, to the DUT. They are overwritten on every run.

        Returns:
            tuple: (use_cases, stream_info, test_config_file, stream_config_file), or None on error.
                use_cases is a list of {"name", "source", "entries", "streams"} in configuration order.
                entries is a list of {"tcid", "action", "stream"}; streams is the unique stream names of the use case.
        """
        try:
            with open(self.l4_yaml_path, 'r') as f:
                module = (yaml.safe_load(f) or {}).get("AVModule") or {}
            actions = {a.get("id"): a.get("scenario") for a in (module.get("actions") or [])}
            if not actions:
                self.log.error("AVModule.actions in vts_l4_test_info.yaml is empty")
                return None
            include_keys = sorted((k for k in module if re.fullmatch(r"include_\d+", k)),
                                  key=lambda k: int(k.split("_")[1]))
            use_cases = []
            for key in include_keys:
                source = os.path.join(dir_path, module[key])
                name = os.path.splitext(os.path.basename(source))[0]
                with open(source, 'r') as f:
                    use_case = (yaml.safe_load(f) or {}).get("AVModule") or {}
                if use_case.get("name") != name:
                    self.log.error(f"{source} must set AVModule.name to {name}, got {use_case.get('name')}")
                    return None
                entries = []
                for item in (use_case.get("L4Test") or []):
                    item = item or {}
                    tcid, action, stream = item.get("tcid"), item.get("action"), item.get("stream_name")
                    if not (tcid and action and stream):
                        self.log.error(f"{name}: L4Test entry needs tcid, action and stream_name: {item}")
                        return None
                    if action not in actions:
                        self.log.error(f"{name} {tcid}: action '{action}' is not in AVModule.actions of vts_l4_test_info.yaml")
                        return None
                    entries.append({"tcid": tcid, "action": action, "stream": stream})
                if not entries:
                    self.log.error(f"{name} has no uncommented L4Test entries")
                    return None
                use_cases.append({
                    "name": name,
                    "source": source,
                    "entries": entries,
                    "streams": list(dict.fromkeys(e["stream"] for e in entries)),
                })
        except Exception as e:
            self.log.error(f"Failed to read L4 test selection or streams_config: {e}")
            return None

        polaris = self.polaris_paths()
        if polaris is None:
            return None
        stream_info = {}   # stream file name -> AVStreams entry
        ids = {}           # AVStreams id -> stream file name, to catch collisions
        for use_case in use_cases:
            for sid in use_case["streams"]:
                if sid in stream_info:
                    continue
                parsed = self.stream_entry_from_name(sid)
                if parsed is None:
                    self.log.error(f"{use_case['name']}: stream {sid} does not match the naming pattern")
                    return None
                if sid not in polaris:
                    self.log.error(f"{use_case['name']}: stream {sid} has no Polaris path in docs/L4_Stream_Mapping.md")
                    return None
                stream_id = self.stream_id_from_name(sid)
                if stream_id in ids:
                    self.log.error(f"Stream ids collide: {ids[stream_id]} and {sid} both give id {stream_id}")
                    return None
                ids[stream_id] = sid
                parsed["input"] = polaris[sid]
                stream_info[sid] = {"id": stream_id, **parsed}

        # The binary matches an entry's stream_name with AVStreams input, so the use-case copy that goes to
        # the DUT carries the full input path. The file name in streams_config/ is kept as the source.
        generated_dir = os.path.join(dir_path, "generated")
        os.makedirs(generated_dir, exist_ok=True)
        for use_case in use_cases:
            with open(use_case["source"], 'r') as f:
                doc = yaml.safe_load(f)
            for item in doc["AVModule"]["L4Test"]:
                item["stream_name"] = stream_info[item["stream_name"]]["input"]
            generated = os.path.join(generated_dir, f"{use_case['name']}.yaml")
            with open(generated, 'w') as f:
                f.write("# Generated by vts_l4_test.py from streams_config/. Do not edit.\n"
                        + yaml.safe_dump(doc, sort_keys=False))
            use_case["source"] = generated

        header = "# Generated by vts_l4_test.py from vts_l4_test_info.yaml and streams_config/. Do not edit.\n"
        module_out = {k: v for k, v in module.items() if not re.fullmatch(r"include_\d+", k) and k != "actions"}
        module_out.update({
            "streams_config_dir": "av_test_configurations/streams_config",
            "userChoice": self.cpe.get("playback_manual_verification", 1) == 1,
            "actions": [{"id": k, "scenario": v} for k, v in actions.items()],
        })
        test_config = {"AVModule": module_out,
                       "stream_config_files": [{"path": "av_test_configurations/vts_l4_av_stream_config.yaml"}]}
        stream_config = {"AVStreams": list(stream_info.values())}

        test_config_file = os.path.join(dir_path, "vts_l4_av_test_config.yaml")
        stream_config_file = os.path.join(dir_path, "vts_l4_av_stream_config.yaml")
        try:
            with open(test_config_file, 'w') as f:
                f.write(header + yaml.safe_dump(test_config, sort_keys=False))
            with open(stream_config_file, 'w') as f:
                f.write(header + yaml.safe_dump(stream_config, sort_keys=False))
        except Exception as e:
            self.log.error(f"Failed to write generated L4 configuration: {e}")
            return None

        self.log.info(f"Generated {len(use_cases)} use cases with {sum(len(u['entries']) for u in use_cases)} entries: "
                      f"{[u['name'] for u in use_cases]}")
        return use_cases, stream_info, test_config_file, stream_config_file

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

        # Plan: one UT Core test per use case (streams_config/<UseCase>.yaml), which plays all of its entries.
        plan = self.load_test_plan()
        if plan is None:
            return False
        use_cases, stream_info, test_config_file, stream_config_file = plan
        manual_verification = False
        ut_suite_name = "L4AudioVideoTestSuite"  # UT Core suite registered in src/vts_audio_video.cpp
        scenario_margin_s = 120                  # per-entry time limit added by the binary (kScenarioMarginS)

        # The binary reads the global configuration (L4_TEST_CONFIG) and its use-case files (streams_config_dir)
        # when it starts, so they are copied before the suite is started.
        self.utilities.sftpCopy(self.hal_sessions[0], test_config_file, self.test_config_path)
        self.utilities.sftpCopy(self.hal_sessions[0], stream_config_file, self.test_config_path)
        for use_case in use_cases:
            self.utilities.sftpCopy(self.hal_sessions[0], use_case["source"], f"{self.test_config_path}/streams_config")


        for i, ut_menu in enumerate(self.ut_menu):
            self.log.info(f"[Instance {i}] Starting test case...")
            ut_menu.start()

        for use_case in use_cases:
            use_case_name = use_case["name"]
            entries = use_case["entries"]
            tcids = ", ".join(e["tcid"] for e in entries)
            self.log.testStart(test_suite_name, use_case_name)

            if self.restart_required:
                for i, ut_menu in enumerate(self.ut_menu):
                    self.log.info(f"[Instance {i}] Starting test case...")
                    ut_menu.start()

            self.log.stepStart(f"Test Suite: {test_suite_name} Use case: {use_case_name} TCIDs: {tcids} Streams: {use_case['streams']}")

            # Skip this use case only if its streams can't be copied; the remaining use cases still run.
            streams = [stream_info[sid]["input"] for sid in use_case["streams"]]
            if not self.download_streams_from_list(streams):
                self.log.error(f"Streams for use case {use_case_name} could not be copied to the DUT, skipping it")
                self.test_clean_all_assets()
                self.log.stepResult(False, f"Test Suite: {test_suite_name} Use case: {use_case_name} (streams not downloaded)")
                self.log.testResult(f'{test_suite_name} Finished')
                final_result = False
                continue

            # One run plays every entry: each entry needs its stream length plus the binary's time limit.
            wait_time = sum(stream_info[e["stream"]]["duration"] + scenario_margin_s for e in entries) + 10

            ut_menu = self.ut_menu[0]
            output = ut_menu.select(ut_suite_name, use_case_name, None, wait_time, False)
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
                self.log.error(f"Failed to collect results for use case: {use_case_name}")
            results.append(result)
            self.log.stepResult(result, f"Test Suite: {test_suite_name} Use case: {use_case_name} TCIDs: {tcids}")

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

    def testEndFunction(self, powerOff=False):
        # Remove this test's stream files so the DUT does not fill up with media.
        self.test_cleanup()
        self.log.info("Test end function executed.")

if __name__ == "__main__":
    summaryLogName = os.path.splitext(os.path.basename(__file__))[0] + "_summary"
    summaryLog = logModule("L4Test", level=logModule.INFO)
    test = L4TestClass(summaryLog)
    test.run(False)
