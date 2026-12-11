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
#** ******************************************************************************
"""
AV L4 pipeline test, run by the RAFT framework.

Flow:
  1. Read the global AV test configuration (av_test_configurations/vts_l4_av_test_config.yaml) and its stream
     configuration.
  2. Deploy the bundle archive to the device.
  3. For each use case in USE_CASES, read its YAML file (host/tests/TestCases/streams_config/<use case>.yaml),
     copy the file and the streams it names to the DUT, and run the UT Core test of that use case through the UT Core menu:
     suite L4AudioVideoTestSuite, test <use case>. The device plays every entry of the use case in file order.
  4. Collect each result and return the overall verdict.
"""

import os
import sys

import yaml

dir_path = os.path.dirname(os.path.realpath(__file__))
sys.path.append(os.path.join(dir_path, "../"))

from raft.framework.core.logModule import logModule

from vts_l4_helper import WAIT_MARGIN_S, VTSL4Helper

REPO_ROOT = os.path.normpath(os.path.join(dir_path, "../../.."))
TEST_CONFIG_FILE = os.path.join(REPO_ROOT, "av_test_configurations", "vts_l4_av_test_config.yaml")
SETUP_FILE = "vts_l4_test_setup.yaml"
# Use-case YAML files, next to this script. The device gets the same files under streams_config_dir (global config).
STREAMS_CONFIG_DIR = "streams_config"

# UT Core suite registered by src/vts_audio_video.cpp. Its tests are the use cases below.
SUITE_NAME = "L4AudioVideoTestSuite"
# Use cases, one UT Core test each. Each name is also the file name of its use-case YAML.
USE_CASES = ("NormalPlayback", "PauseResume", "TrickModes", "Seek", "AdaptiveBitrate", "MetadataPropagation")
# Seconds the binary adds to each stream for setup and teardown (src/vts_audio_video.cpp kScenarioMarginS).
SCENARIO_MARGIN_S = 120
# Seconds allowed per stream for the DUT to download it (the binary fetches it inside the test).
DOWNLOAD_MARGIN_S = 60


class TestConfigError(Exception):
    """Raised when the AV test configuration is malformed or names an unknown use case, action, or stream."""


def load_global_config(path: str) -> dict:
    """
    Reads the global AV test configuration and its include_<n> stream configurations.

    Returns:
        dict with keys: streams (stream id -> {"input", "duration"}), actions (action -> scenario file),
        stream_download_path, input_streams_path, streams_config_dir.
    """
    with open(path, "r", encoding="utf-8") as f:
        data = yaml.safe_load(f) or {}

    module = data.get("AVModule")
    if not isinstance(module, dict):
        raise TestConfigError("AVModule must be a mapping")

    streams = {}
    for key, value in data.items():
        if key.startswith("include_"):
            with open(os.path.join(REPO_ROOT, value), "r", encoding="utf-8") as f:
                included = yaml.safe_load(f) or {}
            streams.update(included.get("AVStreams", {}))
    streams.update(data.get("AVStreams", {}))

    for key in ("stream_download_path", "input_streams_path", "streams_config_dir", "actions"):
        if not module.get(key):
            raise TestConfigError(f"AVModule.{key} is missing")

    return {
        "streams": streams,
        "actions": module["actions"],
        "stream_download_path": module["stream_download_path"],
        "input_streams_path": module["input_streams_path"],
        "streams_config_dir": module["streams_config_dir"],
    }


def load_use_case(config: dict, use_case: str) -> dict:
    """
    Reads the YAML file of one use case.

    Returns:
        dict with keys: name, delay_ms, entries (list of {"tcid", "action", "stream_name"}), and
        streams (stream_name -> duration in seconds, from AVStreams).
    """
    path = os.path.join(dir_path, STREAMS_CONFIG_DIR, f"{use_case}.yaml")
    with open(path, "r", encoding="utf-8") as f:
        data = yaml.safe_load(f) or {}

    module = data.get("AVModule")
    if not isinstance(module, dict) or module.get("name") != use_case:
        raise TestConfigError(f"{path}: AVModule.name must be {use_case}")

    entries = module.get("L4Test") or []
    if not entries:
        raise TestConfigError(f"{path}: L4Test has no entries")

    durations = {}
    for entry in entries:
        where = f"{use_case}/{entry.get('tcid')}"
        if entry.get("action") not in config["actions"]:
            raise TestConfigError(f"{where}: action {entry.get('action')!r} is not in AVModule.actions")
        stream_name = entry.get("stream_name")
        matches = [s for s in config["streams"].values() if s.get("input") == stream_name]
        if not matches:
            raise TestConfigError(f"{where}: stream_name {stream_name!r} is not an AVStreams input")
        durations[stream_name] = int(matches[0]["duration"])

    return {
        "name": use_case,
        "delay_ms": int(module.get("delay_between_play", 0)),
        "entries": entries,
        "streams": durations,
    }


def estimate_wait(use_case: dict) -> int:
    """Device timeout for one use case: each entry's stream length, its scenario margin, download and pause time, plus a margin."""
    total = WAIT_MARGIN_S
    for entry in use_case["entries"]:
        duration = use_case["streams"][entry["stream_name"]]
        total += duration + SCENARIO_MARGIN_S + DOWNLOAD_MARGIN_S
    total += use_case["delay_ms"] * len(use_case["entries"]) // 1000
    return total


class VTSL4TestClass(VTSL4Helper):
    """RAFT test class for the AV L4 pipeline suite."""

    def __init__(self, log: logModule = None):
        super().__init__(test_name="L4_AVModule", qc_id="L4_001", setup_file_name=SETUP_FILE, log=log)
        with open(os.path.join(dir_path, SETUP_FILE), "r", encoding="utf-8") as f:
            self.suites = list((yaml.safe_load(f) or {}).get("VTS", {}).get("suites", []))

    def testFunction(self) -> bool:
        """Runs every use case of the suite. Returns True when all of them pass."""
        if self.suites != [SUITE_NAME]:
            self.log.error(f"Setup must list exactly the suite {SUITE_NAME}, got: {', '.join(self.suites)}")
            return False

        try:
            config = load_global_config(TEST_CONFIG_FILE)
            plan = [load_use_case(config, use_case) for use_case in USE_CASES]
        except (TestConfigError, OSError, yaml.YAMLError, KeyError) as error:
            self.log.error(f"AV test configuration error: {error}")
            return False

        self.log.testStart(self.test_name, self.qc_id)

        if not self.deploy_artifact():
            self.log.error("Failed to deploy the bundle to the device")
            return False

        self.enter_run_path()
        self.start_menu()

        stream_dir = "/".join([self.run_path, config["input_streams_path"].strip("/")])
        final_result = True
        try:
            for use_case in plan:
                step = f"Suite: {SUITE_NAME} Test: {use_case['name']} Entries: {len(use_case['entries'])}"
                self.log.stepStart(step)
                passed = False
                try:
                    inputs = list(use_case["streams"])
                    local_yaml = os.path.join(dir_path, STREAMS_CONFIG_DIR, f"{use_case['name']}.yaml")
                    remote_dir = "/".join([self.run_path, config["streams_config_dir"].strip("/")])
                    # download_streams sets the list of files to remove, so the YAML is added after it.
                    if (self.download_streams(inputs, config["stream_download_path"], stream_dir)
                            and self.upload_use_case(local_yaml, remote_dir)):
                        result = self.run_test(SUITE_NAME, use_case["name"], estimate_wait(use_case))
                        passed = result is True
                finally:
                    self.remove_streams()
                final_result = final_result and passed
                self.log.stepResult(passed, step)
        finally:
            self.stop_menu()

        self.log.testResult(f"{self.test_name} finished")
        return final_result


if __name__ == "__main__":
    summaryLog = logModule("VTSL4Test", level=logModule.INFO)
    test = VTSL4TestClass(summaryLog)
    test.run(False)
