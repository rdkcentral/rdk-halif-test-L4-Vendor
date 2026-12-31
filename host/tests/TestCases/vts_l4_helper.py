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
import sys
import yaml
import re
from pathlib import Path

dir_path = os.path.dirname(os.path.realpath(__file__))
sys.path.append(os.path.join(dir_path, "../"))

from raft.framework.plugins.ut_raft.configRead import ConfigRead
from raft.framework.plugins.ut_raft import utHelperClass
from raft.framework.core.logModule import logModule
from raft.framework.plugins.ut_raft.utSuiteNavigator import UTSuiteNavigatorClass
from raft.framework.plugins.ut_raft.utBaseUtils import utBaseUtils
from raft.framework.plugins.ut_raft.utUserResponse import utUserResponse


class VTSTestHelperClass(utHelperClass):
    """
    Generic VTS helper class for test execution (L1, L2, L3, L4).
    Provides common functionality for environment setup, binary copying, test execution, cleanup,
    and L4 YAML generation. Can be used for any module (VTS,AVModule, DSModule, etc.).
    """

    def get_stream_extension(self, stream_name):
        """
        Extracts the file extension from a stream name.

        Args:
            stream_name (str): The name of the stream file.
        """
        _, stream_ext = os.path.splitext(stream_name)
        return stream_ext.lstrip(".") if stream_ext else "mp4"

    def __init__(
        self,
        module_name: str,
        test_name: str,
        qc_id: str,
        test_suites: list = None,
        l4_yaml_path: str = None,
        setup_file_name: str = None,
        test_config_file_name: str = None,
        log: logModule = None,
    ):
        """
        Initializes the helper class.

        Args:
            module_name (str): Name of the module (e.g., "AVModule").
            test_name (str): Name of the test (e.g., "L4_AVModule").
            qc_id (str): QC ID for the test (e.g., "L4_001").
            test_suites (list, optional): List of test suite names to run. If None, runs all suites.
            l4_yaml_path (str, optional): Path to L4 input YAML file for generating YAML files.
            log (logModule, optional): Parent log class. Defaults to None.
        """
        super().__init__(test_name, qc_id, log)
        self.log = log or logModule(self.__class__.__name__, level=logModule.INFO)
        self.module_name = module_name
        self.test_name = test_name
        self.qc_id = qc_id
        self.test_suites = test_suites or []
        # Default L4 YAML path based on module name
        default_l4_path = (
            f"vts_l4_{module_name.lower()}_test_info.yaml"
            if module_name
            else "vts_l4_test_info.yaml"
        )
        self.l4_yaml_path = l4_yaml_path or os.path.join(dir_path, default_l4_path)
        self.rack_device = "dut"

        # Load configurations (allow override for L1/L2/L3 runners)
        # Default to module-specific setup file if not provided
        setup_file = setup_file_name
        test_cfg_file = test_config_file_name
        self.test_setup_path = os.path.join(dir_path, setup_file)
        self.test_config_local_path = os.path.join(dir_path, test_cfg_file)
        self.test_setup = ConfigRead(self.test_setup_path, self.module_name)
        self.test_config = ConfigRead(self.test_config_local_path, self.module_name)

        # Device settings
        device_test_setup = self.cpe.get("test")
        self.target_workspace = self.cpe.get("target_directory")
        # Target-side relative path to copy test configs (used by L4)
        self.test_config_path = self.cpe.get("test_config_path")
        self.prompt = self.cpe.get("prompt")
        self.wait_time = self.cpe.get("wait_time")
        self.all_wait_time = self.cpe.get("all_wait_time")
        self.stream_download_url = device_test_setup.get("streams_download_url")
        self.download_path = self.cpe.get("download_path")

        # Initialize sessions
        self.instance_list = self.test_setup.fields.get("num_of_instances", 1)
        self.hal_sessions = [
            self.dut.getConsoleSession(f"ssh_hal_test_{i}") for i in range(self.instance_list)
        ]
        for session in self.hal_sessions:
            session.prompt = self.prompt

        # Setup test environment
        self.bin_path = "l4-rdk-audio-video/bin/"
        self.profile_path = "profiles/"
        self.target_workspace = os.path.join(self.target_workspace).replace("\\", "/")
        self.run_path = os.path.join(self.target_workspace, self.bin_path).replace("\\", "/")
        self.download_path = os.path.join(self.run_path, self.download_path)

        # Profile and test menu setup
        profile = device_test_setup.get("profile")
        directory, filename = os.path.split(profile)
        name, ext = os.path.splitext(filename)
        self.module_config_profile_files = []
        self.ut_menu = []
        self.copied_binaries = []  # Track copied binaries for cleanup

        for i in range(self.instance_list):
            if self.instance_list == 1:
                final_profile = os.path.join(directory, filename)
            else:
                final_profile = os.path.join(directory, f"{name}_instance_{i+1}{ext}")
            self.module_config_profile_files.append(final_profile)

            profile_file_path = os.path.join(
                self.profile_path, os.path.basename(final_profile)
            ).replace("\\", "/")
            # Append profile path to execution command
            self.test_config.test.execute = self.test_config.test.execute

            hal_session = self.hal_sessions[i]
            ut_menu = UTSuiteNavigatorClass(self.test_config, None, hal_session)
            self.ut_menu.append(ut_menu)

        self.utilities = utBaseUtils()
        # Create user response Class
        self.testUserResponse = utUserResponse()
        self.test_streams = []

    def download_streams_from_list(self, streams: list) -> bool:
        """
        Download the provided list of stream paths to the DUT and record their
        target locations in self.test_streams.

        Args:
            streams (list): List of relative stream paths from the server root.

        Returns:
            bool: True if successful or list is empty, False otherwise.
        """
        try:
            if not streams:
                return True

            if not self.stream_download_url:
                self.log.error("streams_download_url not configured; cannot download streams")
                return False

            urls = []
            self.test_streams = []
            for spath in streams:
                full_url = os.path.join(self.stream_download_url, str(spath).lstrip("/"))
                urls.append(full_url)
                self.test_streams.append(
                    os.path.join(self.download_path, os.path.basename(str(spath)))
                )

            self.downloadToDevice(urls, self.download_path, self.rack_device, True)
            return True
        except Exception as e:
            self.log.error(f"Failed downloading streams list: {e}")
            return False

    def restart_services(self, testsuite_name: str):
        """
        Legacy method - process restart between test cases has been disabled.
        Kept for backward compatibility but does nothing.
        """
        pass

    def parse_stream_name(self, stream_name: str, tcid: str) -> dict:
        """
        Parses stream name to extract metadata from the filename pattern.

        Args:
            stream_name (str): Stream name (e.g.,
            "vts_h264_1440p_sdr_23f_BT709_YCbCr420_18M_aac_16000_1ch_1024k_a939_v1439_61sec.mp4").
            tcid (str): Test case ID (e.g., "VTS_L4_H264_AAC1001").

        Returns:
            dict: Extracted stream information.
        """

        # Remove extension for parsing
        base_name = os.path.splitext(stream_name)[0]
        stream_ext = self.get_stream_extension(stream_name)

        # Pattern to match: ..._aXXX_vYYY_ZZsec where:
        # aXXX = audio frames (e.g., a939)
        # vYYY = video frames (e.g., v1439)
        # ZZsec = duration in seconds (e.g., 61sec)
        # Optional: aeXXX = audio error frames, veYYY = video error frames

        pattern = r"^(.*?)_a(\d+)_v(\d+)_(\d+)sec(_ae(\d+))?(_ve(\d+))?(?:\.[^.]+)?$"
        match = re.match(pattern, base_name)

        if not match:
            self.log.info(f"Could not parse stream name pattern: {stream_name}")
            if not stream_ext:
                self.log.info(
                    f"No extension found in stream name: {stream_name}. Defaulting to .mp4"
                )
                stream_ext = "mp4"
            # Return defaults if parsing fails
            input == stream_name

            str_name = f"{self.tcid}.{stream_ext}"  # Use original extension

            return {
                "input": str_name,  # Original stream name
                "duration": 60,
                "audio_frames": 00,
                "video_frames": 00,
                "audio_error_frames": 0,
                "video_error_frames": 0,
            }

        # Extract groups from regex match
        groups = match.groups()
        audio_frames = int(groups[1])  # aXXX
        video_frames = int(groups[2])  # vYYY
        duration = int(groups[3])  # ZZsec

        # Check for error frames (optional groups)
        audio_error_frames = int(groups[5]) if groups[5] else 0  # aeXXX
        video_error_frames = int(groups[7]) if groups[7] else 0  # veYYY
        if not stream_ext:
            stream_ext = "mp4"
        str_name = f"{self.tcid}.{stream_ext}"  # Use original extension

        stream_info = {
            "input": str_name,  # Original stream name
            "duration": duration,
            "audio_frames": audio_frames,
            "video_frames": video_frames,
            "audio_error_frames": audio_error_frames,
            "video_error_frames": video_error_frames,
        }

        self.log.debug(
            f"Parsed stream {stream_name}: duration={duration}s,"
            f" audio_frames={audio_frames}, video_frames={video_frames},"
            f" audio_errors={audio_error_frames}, video_errors={video_error_frames}"
        )
        return stream_info

    @staticmethod
    def stream_entry_from_name(stream_id):
        """
        Builds an AVStreams entry from a stream file name such as
        vts_h264_1080p_sdr_60.0f_BT709_yuv420p_12M_a0_v3600_60sec.mp4.
        The name is used unchanged as the file to download. The extension is removed only for
        parsing.

        Returns:
            dict or None if the name does not follow the naming pattern.
        """
        ext_match = re.match(r"^(.*)\.(mp4|webm)$", stream_id)
        if not ext_match:
            return None
        match = re.match(
            r"^(.*?)_a(\d+)_v(\d+)_(\d+)sec(_ae(\d+))?(_ve(\d+))?$", ext_match.group(1)
        )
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
        Short id of a stream for AVStreams: the file name without extension, cut before the
        frame-rate
        part, with dots replaced by underscores.

        Returns:
            str: For example vts_h264_1080p_sdr_60 for vts_h264_1080p_sdr_60.0f_BT709_....
        """
        stem = re.sub(r"\.(mp4|webm)$", "", stream_name)
        return re.split(r"\.\d+f_", stem)[0].replace(".", "_")

    def read_test_selection(self):
        """
        Reads the test selection without writing any file: the AVModule settings, the actions and
        the
        use cases. Configuration files are generated per test case, not here.

        Returns:
            tuple or None: (module, actions, use_cases) on success, None on error.
                module (dict): the AVModule mapping of vts_l4_test_info.yaml.
                actions (dict): action id to scenario file name.
                use_cases (list): {"name", "source", "module", "entries"} in configuration order.
                    entries is a list of {"tcid", "action", "stream", "raw"}.
        """
        try:
            with open(self.l4_yaml_path, "r") as f:
                module = (yaml.safe_load(f) or {}).get("AVModule") or {}
            actions = {a.get("id"): a.get("scenario") for a in (module.get("actions") or [])}
            if not actions:
                self.log.error("AVModule.actions in vts_l4_test_info.yaml is empty")
                return None
            include_keys = sorted(
                (k for k in module if re.fullmatch(r"include_\d+", k)),
                key=lambda k: int(k.split("_")[1]),
            )
            use_cases = []
            for key in include_keys:
                source = os.path.join(os.path.dirname(self.l4_yaml_path), module[key])
                name = os.path.splitext(os.path.basename(source))[0]
                with open(source, "r") as f:
                    use_case = (yaml.safe_load(f) or {}).get("AVModule") or {}
                if use_case.get("name") != name:
                    self.log.error(
                        f"{source} must set AVModule.name to {name}, got {use_case.get('name')}"
                    )
                    return None
                entries = []
                for item in use_case.get("L4Test") or []:
                    item = item or {}
                    tcid, action, stream = (
                        item.get("tcid"),
                        item.get("action"),
                        item.get("stream_name"),
                    )
                    if not (tcid and action and stream):
                        self.log.error(
                            f"{name}: L4Test entry needs tcid, action and stream_name: {item}"
                        )
                        return None
                    if action not in actions:
                        self.log.error(
                            f"{name} {tcid}: action '{action}' is not in AVModule.actions "
                            f"of vts_l4_test_info.yaml"
                        )
                        return None
                    entries.append({"tcid": tcid, "action": action, "stream": stream, "raw": item})
                if not entries:
                    self.log.error(f"{name} has no uncommented L4Test entries")
                    return None
                use_cases.append(
                    {"name": name, "source": source, "module": use_case, "entries": entries}
                )
        except Exception as e:
            self.log.error(f"Failed to read L4 test selection or streams_config: {e}")
            return None
        return module, actions, use_cases

    def install_relative_stream_path(self) -> str:
        """
        Returns the stream folder relative to the install base on the device, derived from
        download_path in the device config. For example
        /opt/l4-rdk-audio-video/share/video-inputs/ gives share/video-inputs.

        Raises:
            ValueError: If download_path does not start with the install base.
        """
        install_base = "/opt/l4-rdk-audio-video/"
        device_path = str(self.cpe.get("download_path") or "").rstrip("/") + "/"
        if not device_path.startswith(install_base):
            raise ValueError(
                f"download_path in the device config must start with {install_base}, "
                f"got {device_path}"
            )
        return device_path[len(install_base):].strip("/")

    def generate_l4_yaml_files_for_test_case(
        self,
        module: dict,
        actions: dict,
        use_case: dict,
        test_case: dict,
        test_config_path: str,
        stream_config_path: str,
        use_case_path: str,
    ) -> bool:
        """
        Generates the configuration files of one test case: the global AV test configuration, the
        stream configuration for its stream, and a use-case file that holds only its entry.

        Args:
            module (dict): The AVModule mapping of vts_l4_test_info.yaml.
            actions (dict): Action id to scenario file name.
            use_case (dict): One use case from read_test_selection.
            test_case (dict): The entry to generate for: tcid, action, stream and raw.
            test_config_path (str): Output path of vts_l4_av_test_config.yaml.
            stream_config_path (str): Output path of vts_l4_av_stream_config.yaml.
            use_case_path (str): Output path of the single-entry use-case file.

        Returns:
            bool: True if all three files were written, False otherwise.
        """
        try:
            stream_name = test_case["stream"]
            parsed = self.stream_entry_from_name(stream_name)
            if parsed is None:
                self.log.error(
                    f"{test_case['tcid']}: stream {stream_name} does not match the naming pattern"
                )
                return False
            stream_id = self.stream_id_from_name(stream_name)

            header = (
                "# Generated by vts_l4_test_og.py from vts_l4_test_info.yaml and streams_config/. "
                "Do not edit.\n"
            )
            module_out = {
                k: v
                for k, v in module.items()
                if not re.fullmatch(r"include_\d+", k) and k != "actions"
            }
            module_out.update(
                {
                    "streams_config_dir": "av_test_configurations/streams_config",
                    "input_streams_path": self.install_relative_stream_path(),
                    "userChoice": self.cpe.get("playback_manual_verification", 1) == 1,
                    "actions": [{"id": k, "scenario": v} for k, v in actions.items()],
                }
            )
            test_config = {
                "AVModule": module_out,
                "stream_config_files": [
                    {"path": "av_test_configurations/vts_l4_av_stream_config.yaml"}
                ],
            }
            stream_config = {"AVStreams": [{"id": stream_id, **parsed}]}
            single = {"AVModule": {**use_case["module"], "L4Test": [test_case["raw"]]}}

            outputs = (
                (test_config_path, test_config),
                (stream_config_path, stream_config),
                (use_case_path, single),
            )
            for path, content in outputs:
                with open(path, "w") as f:
                    f.write(header + yaml.safe_dump(content, sort_keys=False))
            self.log.info(
                f"Generated {test_config_path}, {stream_config_path} and {use_case_path} "
                f"for TCID: {test_case['tcid']}"
            )
            return True
        except Exception as e:
            self.log.error(
                f"Failed to generate L4 YAML files for TCID {test_case.get('tcid')}: {e}"
            )
            return False

    def copy_yaml_and_stream(
        self,
        test_config_path: str,
        stream_config_path: str,
        use_case_path: str,
        stream_name: str,
        tcid: str,
        use_case_name: str,
    ) -> bool:
        """
        Copies the configuration files, the use-case file and the stream of one test case to the
        DUT.

        Args:
            test_config_path (str): Local path of vts_l4_av_test_config.yaml.
            stream_config_path (str): Local path of vts_l4_av_stream_config.yaml.
            use_case_path (str): Local path of the single-entry use-case file.
            stream_name (str): Stream file name as written in the use-case file.
            tcid (str): Test case ID, for log messages.
            use_case_name (str): Use case name, which is also the use-case file name.

        Returns:
            bool: True if everything was copied, False otherwise.
        """
        try:
            self.utilities.sftpCopy(self.hal_sessions[0], test_config_path, self.test_config_path)
            self.utilities.sftpCopy(self.hal_sessions[0], stream_config_path, self.test_config_path)
            self.utilities.sftpCopy(
                self.hal_sessions[0], use_case_path, f"{self.test_config_path}/streams_config"
            )
            self.log.info(f"Copied configuration files and {use_case_name}.yaml for TCID {tcid}")
        except Exception as e:
            self.log.error(f"Failed to copy configuration files for TCID {tcid}: {e}")
            return False
        return self.download_streams_from_list([stream_name])

    # TODO: Current version supports only manual verification.
    def testVerifyAVPlayback(self, manual=False):
        """
        Verifies whether video is being AV playback is fine without artifacts or not.

        Args:
            manual (bool, optional): Indicates if manual verification is required.
                                     Defaults to False (automatic verification).

        Returns:
            bool: Verification result (True if the AV playback is fine without artifacts, False
            otherwise).
        """
        if manual == True:
            return self.testUserResponse.getUserYN(
                "Is AV playback is fine without artifacts (Y/N):"
            )
        else:
            # TODO: Add automation verification methods
            return False

    def copy_binaries(self):
        """
        Copies binaries specified in the test configuration to the DUT.

        Returns:
            bool: True if all binaries are copied successfully, False otherwise.
        """
        try:
            artifacts = self.test_config.test.artifacts
            if not artifacts:
                self.log.warning("No artifacts specified in the configuration file.")
                return True

            self.log.info(f"Copying {len(artifacts)} binaries to {self.target_workspace}...")
            for artifact in artifacts:
                artifact_path = os.path.normpath(os.path.join(dir_path, artifact))
                if not os.path.exists(artifact_path):
                    self.log.error(f"Artifact file {artifact_path} does not exist")
                    return False

                # Copy the artifact to the DUT
                self.utilities.sftpCopy(self.hal_sessions[0], artifact_path, self.target_workspace)
                self.copied_binaries.append(
                    os.path.join(self.target_workspace, os.path.basename(artifact_path))
                )
                self.log.info(f"Copied {artifact_path} to {self.target_workspace}")
                self.utilities.change_directory(self.hal_sessions[0], self.target_workspace)

                # Extract if the artifact is a tar.gz file
                self.utilities.untar(
                    self.hal_sessions[0], os.path.basename(artifact_path), self.target_workspace
                )
                self.log.info(f"Extracted {artifact_path} in {self.target_workspace}")

                # Ensure run.sh is executable
                self.utilities.change_directory(self.hal_sessions[0], self.run_path)
            return True
        except Exception as e:
            self.log.error(f"Failed to copy binaries: {str(e)}")
            return False

    def clean_binaries(self):
        """
        Removes copied binaries from the DUT.

        Returns:
            bool: True if cleanup is successful, False otherwise.
        """
        try:
            if not self.copied_binaries:
                self.log.info("No binaries to clean up.")
                return True

            self.log.info("Cleaning up binaries from DUT...")
            self.deleteFromDevice(self.copied_binaries, self.rack_device, False)
            self.copied_binaries = []
            self.log.info("Binary cleanup completed.")
            return True
        except Exception as e:
            self.log.error(f"Failed to clean up binaries: {str(e)}")
            return False

    def test_prepare_function(self):
        """
        Prepares the environment by copying binaries and setting up the test.

        Returns:
            bool: True if preparation is successful, False otherwise.
        """
        self.log.testStart(self.test_name, self.qc_id)

        # Copy binaries to DUT
        if not self.copy_binaries():
            self.log.error("Failed to copy binaries to DUT")
            return False

        # Change to run directory
        for session in self.hal_sessions:
            self.utilities.change_directory(session, self.run_path)

        return True

    def test_download_all_assets(self):
        """
        Placeholder for downloading all assets (not used since streams are copied per test case).

        Returns:
            bool: True (no-op).
        """
        self.log.info("Stream downloading handled per test case in L4TestClass")
        return True

    def test_clean_all_assets(self):
        """
        Removes all downloaded streams from the DUT.

        Returns:
            bool: True if cleanup is successful, False otherwise.
        """
        try:
            if self.test_streams:
                self.log.info("Cleaning up downloaded streams...")
                self.deleteFromDevice(self.test_streams, self.rack_device, False)
                self.test_streams = []
            else:
                self.log.info("No streams to clean up")
            return True
        except Exception as e:
            self.log.error(f"Failed to clean up streams: {str(e)}")
            return False

    def runTest(self, test_suite: str, test_case: str, use_all_wait_time: bool = False):
        """
        Runs a specific test case for the given test suite.

        Args:
            test_suite (str): Name of the test suite.
            test_case (str): Specific test case to run.
            use_all_wait_time (bool): Use all_wait_time instead of wait_time for L2/L3/L4 tests.

        Returns:
            True if the test passes, False if it fails, or the string "SKIPPED"
            if every instance reported the test as skipped.
        """
        outputs = []
        results = []

        wait_time = self.all_wait_time if use_all_wait_time else self.wait_time

        # Load prompt config only for VTS_L3_PlaneControl test case (once, outside loop)
        prompt = None
        if test_suite == "VTS_L3_PlaneControl":
            self.test_promptPath = os.path.join(dir_path, "vts_avmodule_prompt.yaml")
            self.testPrompt = ConfigRead(self.test_promptPath, self.module_name)
            fields = getattr(self.testPrompt, "fields", {})
            if test_case is not None:
                prompt = fields.get(test_case)

        for i, ut_menu in enumerate(self.ut_menu):
            self.log.info(f"[Instance {i}] Running test case: {test_case} in suite {test_suite}...")
            output = ut_menu.select(test_suite, test_case, prompt, wait_time, False)

            run_summary_found = "Run Summary:" in output and "Segmentation fault" not in output
            if not run_summary_found:
                self.log.error(
                    f"[Instance {i}] Run Summary not found - test case likely crashed."
                    f" Marking as FAILED."
                )
                # Restart the menu to recover the session for next tests
                self.log.info(
                    f"[Instance {i}] Restarting ut_menu to prepare for next test cases..."
                )
                ut_menu.stop()
                ut_menu.start()
                # Mark this test as failed and skip retry (don't run the same crashed test again)
                outputs.append("")  # Empty output for failed case
                results.append(False)  # Explicitly mark as failed
                continue

            outputs.append(output)

        # Collect results only for tests that actually ran (not already marked as failed)
        for i, (ut_menu, output) in enumerate(zip(self.ut_menu, outputs)):
            # Skip if we already marked this as failed (empty output from crash)
            if not output:
                continue
            result = ut_menu.collect_results(output, True)
            # Replace the placeholder result if we're processing this output
            if i < len(results):
                results[i] = result if result is not None else False
            else:
                results.append(result if result is not None else False)
            self.log.info(f"[Instance {i}] Result: {result}")

        # "SKIPPED" is truthy but must not be collapsed into True by all() -
        # a run where anything explicitly failed is still FAILED, a run where
        # every instance was skipped is SKIPPED, otherwise it's a pass.
        if not results:
            return False
        if any(r is False for r in results):
            return False
        if all(r == "SKIPPED" for r in results):
            return "SKIPPED"
        return True

    def run_all(self, test_suite: str, use_all_wait_time: bool = False):
        """
        Runs all test cases in the specified test suite.

        Args:
            test_suite (str): Name of the test suite.
            use_all_wait_time (bool): Use all_wait_time instead of wait_time for L2/L3/L4 tests.

        Returns:
            True if all tests pass, False if any fail, or the string "SKIPPED"
            if every instance reported the suite as skipped.
        """
        return self.runTest(test_suite, None, use_all_wait_time)

    def test_cleanup(self):
        """
        Cleans up after test execution.

        Returns:
            bool: True if cleanup is successful, False otherwise.
        """
        # self.log.testStart(self.test_name, self.tcid)
        self.test_clean_all_assets()
        self.clean_binaries()
        # self.log.testResult(f'{self.test_name} Finished')
        return True
