# L4 AV Pipeline Test Framework: Low-Level Design

| Item | Detail |
|---|---|
| Component | `rdk-halif-test-L4-Vendor` (binary `l4-rdk-audio-video`) |
| Version | `0.2` |
| Status | Draft for customer review |
| Author(s) | Shibu Thomas |
| Date | 07-12-2026 |
| Audience | LTTS team and customer team |

**Revision history**

| Version | Date | Change |
|---|---|---|
| 0.2 | 07-12-2026 | Corrected after review of version 0.1. Removed the scenario status table. Fixed the scenario file for each suite and testcase (section 1.2.4). Removed the scenario and scenario folder configuration keys. Added the scenario files as Appendix A. |
| 0.1 | - | Reviewed version. |

---

This document is the low-level design (LLD) of the L4 AV pipeline test framework.

---

## 1. Low-level design (LLD)

### 1.1 Component description

#### 1.1.1 Entry point and UT Core
- Files: `src/vts_main.cpp`, `src/vts_audio_video.cpp` (suite classes).
- `main()` calls `UT_init`, runs `UT_run_tests`, and returns the exit status. Suites are registered by `UT_ADD_TEST_TO_GROUP` and `UT_ADD_TEST` at build time.
- Suites: `NormalPlayback`, `PauseResume`, `TrickModes`, `Seek`, `AdaptiveBitrate`, `MetadataPropagation`. Each has testcase IDs `Test1` to `TestN`. A test calls `runConfiguredTest(suite, name)`.
- Exit status: `0` all tests passed, `1` at least one failed, `-1` (shown as `255`) UT Core could not start.

#### 1.1.2 Test runner
- Files: `src/vts_audio_video.cpp`, `include/vts_audio_video.h`.
- `runConfiguredTest(suite, name)`:
  1. Loads the platform configuration (`L4_CONFIG` or the compiled default).
  2. Loads the AV test configuration (`L4_TEST_CONFIG` or `av_test_configurations/vts_l4_av_test_config.yaml` in the install base).
  3. Finds the entry `<suite>.<name>`. A missing entry is a failure with a log message.
  4. Checks that the scenario file exists. For each stream of the entry (the host has already downloaded it, section 1.1.7): checks that the stream file exists, runs `runScenarioFile()` with the scenario fixed for the test (section 1.2.4) and a time limit of the stream length plus 120 s, then asks the operator when `userChoice` is true. Waits `delay_between_play` milliseconds.

#### 1.1.3 Platform configuration parser
- Files: `include/vts_configuration.h`, `src/vts_configuration.cpp`, `config/platform.yaml`.
- `ConfigurationLayer::load(path)` flattens `platform.yaml` (libfyaml) into dotted keys and fills `L4Configuration`.
- The playback engine uses `elements.audio_sink` and `elements.video_sink` through the platform layer. The other keys are parsed and kept as they were; the current engine does not use them.

#### 1.1.4 AV test configuration and stream configuration parser
- Files: `include/vts_test_config.h`, `src/vts_test_config.cpp`.
- `TestConfigLayer::load(path)`:
  - Resolves relative paths against the install base: the parent of the directory that holds the file.
  - Reads every `include_<n>` file and merges its `AVStreams`. Reads the file's own `AVStreams` next.
  - Reads `AVModule.input_streams_path` and `AVModule.userChoice`.
  - A stream's `input` is a relative path on the stream server and may contain folders (for example `Audio/vts_aac_....mp4`). It is rejected if it starts with `/` or contains `..`. The binary keeps only the file name, so the file is found at `input_streams_path/<file name>`.
  - `AVModule.stream_download_path` is read by the host, not by the binary.
  - The scenario folder is `scenarios`, relative to the install base. It is not a configuration key.
  - Reads `AVModule.L4.<Suite>.<Test>`: `controls.delay_between_play` and `streams` (stream ids, each of which must exist). The scenario of a test is not read from the configuration. It is fixed by section 1.2.4.
- Checks: a missing key, a malformed value, an unknown stream id, or an unknown key path raises an error. The keys `scenario` and `scenario_dir` are unknown key paths and are rejected. The runner logs the error and fails the test.
- `TestConfigLayer::find(config, suite, name)` returns the entry or nothing.

#### 1.1.5 Scenario engine
- Files: `src/vts_media_framework.cpp`.
- `runScenarioFile(configuration, scenarioPath, mediaPath, timeoutS)`:
  1. Initializes GStreamer and GstValidate once per process.
  2. Creates the platform pipeline for the media file (`PipelineManagementLayer`).
  3. Attaches a GstValidate monitor to the pipeline.
  4. Creates a GstValidate scenario from the `.scenario` file and attaches it to the pipeline. GstValidate runs the actions (`play`, `pause`, `seek`, `wait`).
  5. Sets the pipeline to PLAYING and runs a GLib main loop. The loop ends on EOS or on a pipeline ERROR. A scenario ends only at EOS (section 1.2.4.3).
  6. A watchdog ends the loop after `timeoutS` seconds and fails the run.
  7. Stops the pipeline and asks GstValidate for its issue count. The run passes only if EOS was reached, and there was no pipeline error, no timeout, and no GstValidate issue.
- Time limit of a stream: its length in the stream configuration plus 120 s.

#### 1.1.6 Platform pipeline layer
- Files: `src/vts_pipeline_management.cpp`, `include/vts_pipeline_management.h`, `include/vts_pipeline_management_interface.h`, `src/vts_<platform>_pipeline_management.cpp`, `src/vts_verification.cpp`.
- `PipelineManagementLayer` checks that the configured `platform:` matches the platform compiled in (case-insensitive substring match), then asks the platform implementation for a playbin pipeline. Audio-only files get the audio sink, video-only files get the video sink, and files with both get both sinks. `MediaStreamDetector` (FFmpeg) detects the streams on platforms that need it.

#### 1.1.7 Python RAFT test host
- Files: `host/tests/TestCases/vts_l4_test.py`, `host/tests/TestCases/vts_l4_helper.py`, `host/tests/TestCases/vts_l4_test_setup.yaml`, `host/tests/configs/vts_deviceConfig.yml`, `host/tests/configs/vts_rack_config.yml`.
- Flow (the same shape as the existing VTS suites):
  1. Read the AV test configuration and its stream configuration from the repository (`load_test_config`). Reject unknown suites, testcase IDs outside `Test1` to `TestN`, unknown actions, and unknown stream ids.
  2. Build the run plan: the configured tests of the suites listed in `suites` in the setup file, in configuration order.
  3. Deploy the bundle archive to `target_directory` and extract it there (`/opt/l4-rdk-audio-video`).
  4. Change into the bundle directory and start the UT Core menu (`./run.sh`).
  5. For each planned test: download its stream files with `downloadToDevice` (URL = `stream_download_path` + `AVStreams.<id>.input`, destination = `input_streams_path`), select `<suite>` and `<test>` in the menu with a timeout from `estimate_wait` (each stream adds `DOWNLOAD_MARGIN_S` seconds), then delete the stream files with `deleteFromDevice`. A failed download fails that test and the run continues.
  6. If the console shows the operator question, answer `Y` or `N` followed by a newline.
  7. Wait for `Run Summary:` and `Elapsed time =`, then collect the result with the RAFT UT helper (`collect_results`). A missing summary or a segmentation fault marks the test failed, and the menu is restarted.
  8. Record each step in the RAFT step log, stop the menu, and return the overall verdict.

#### 1.1.8 Bundle
- Files: `arm-deps/make-device-bundle.py`, `config/platform.yaml`, `av_test_configurations/`, `scenarios/`.
- Output: `l4-rdk-audio-video.tar.gz`, containing:

```
l4-rdk-audio-video/
├── run.sh                        sets LD_LIBRARY_PATH, L4_CONFIG and L4_TEST_CONFIG, then runs the binary
├── bin/l4-rdk-audio-video        stripped test binary
├── lib/                          shared libraries not provided by the device base image
├── etc/platform.yaml             platform configuration
├── av_test_configurations/       AV test configuration and stream configuration (sections 1.2.1, 1.2.2)
├── scenarios/                    GstValidate scenario files (section 1.2.4)
└── share/video-inputs/           stream folder, empty at build time (section 1.1.7)
```

- The bundle contains the test configurations and the scenarios. 
- It does not contain stream files: the host downloads each test's streams to `share/video-inputs` on the device and deletes them after the test (section 1.1.7).
- `etc/platform.yaml` holds only platform-specific configuration. Stream details and test definitions are in the AV test configuration.

### 1.2 Class and data design

```mermaid
classDiagram
    class L4Configuration {
        +string platform
        +string audioSink
        +string videoSink
        +... other platform keys
    }
    class L4TestConfig {
        +bool userChoice
        +string inputStreamsPath
        +map streams
        +vector tests
    }
    class L4StreamInfo {
        +string input
        +string path
        +uint durationS
        +uint audioFrames
        +uint videoFrames
    }
    class L4TestEntry {
        +string suite
        +string name
        +string scenario
        +uint delayBetweenPlayMs
        +vector streams
    }
    class ConfigurationLayer {
        +load(path) L4Configuration$
    }
    class TestConfigLayer {
        +load(path) L4TestConfig$
        +find(config, suite, name) L4TestEntry$
    }
    class runConfiguredTest {
        <<function>>
    }
    class runScenarioFile {
        <<function>>
    }
    class PipelineManagementLayer
    class VTSL4TestClass
    class VTSL4Helper

    L4TestConfig o--> L4StreamInfo
    L4TestConfig o--> L4TestEntry
    TestConfigLayer ..> L4TestConfig
    ConfigurationLayer ..> L4Configuration
    runConfiguredTest ..> ConfigurationLayer
    runConfiguredTest ..> TestConfigLayer
    runConfiguredTest ..> runScenarioFile
    runScenarioFile ..> PipelineManagementLayer
    VTSL4TestClass --|> VTSL4Helper
```

#### 1.2.1 AV test configuration (`av_test_configurations/vts_l4_av_test_config.yaml`)

The file is generated from `docs/L4_Test_Cases.md`. Each test case is one `TestN` entry in its suite, in document order. The example is the first NormalPlayback entry.

```yaml
include_0: av_test_configurations/vts_l4_av_stream_config.yaml

AVModule:
  input_streams_path: "share/video-inputs"                 # stream directory on the DUT, relative to the install base
  stream_download_path: "http://<stream server>/streams"   # the host downloads from here (not read by the binary)
  player: "gstreamer"
  userChoice: true                                         # ask the operator after each stream

  L4:
    NormalPlayback:                                        # suite (use case section 1.0)
      Test1:                                               # testcase ID, Test1 to TestN
        tc_ref: "VTS_L4_H264_AC3_1001"                             # documentation only
        controls:
          delay_between_play: 100                          # ms between streams of this test
        streams:
          - vts_h264_1080p_sdr_60_0f_BT709_yuv420p_8M_ac3_48k_6ch_512k_a1875_v3600_60sec                                   # stream id from AVStreams
```

| Key | Rule |
|---|---|
| `AVModule.input_streams_path` | Directory of the stream files on the DUT, relative to the install base |
| `AVModule.stream_download_path` | Stream server URL. The host downloads each stream from `<URL>/<input>` |
| `AVModule.userChoice` | `true` or `false`; default `true` |
| `AVModule.L4.<Suite>` | `<Suite>` is one of the six suite names |
| `<Test>` (testcase ID) | `Test1` to `TestN` |
| `tc_ref` | Test case ID from `docs/L4_Test_Cases.md`. Documentation only |
| `controls.delay_between_play` | Non-negative integer (ms); default 0 |
| `streams` | Non-empty list of stream ids that exist in `AVStreams` |


#### 1.2.2 Stream configuration (`av_test_configurations/vts_l4_av_stream_config.yaml`)

The file has 37 streams. Each stream id is derived from its file name.

```yaml
AVStreams:
  vts_h264_1080p_sdr_60_0f_BT709_yuv420p_8M_ac3_48k_6ch_512k_a1875_v3600_60sec:
    input: "Audio_Video/HD/vts_h264_1080p_sdr_60.0f_BT709_yuv420p_8M_ac3_48k_6ch_512k_a1875_v3600_60sec.mp4"    # relative path on the stream server; the file is stored under its file name
    duration: 60                      # seconds
    audio_frames: 1875
    video_frames: 3600
    audio_error_frames: 0
    video_error_frames: 0
```

#### 1.2.3 Platform configuration keys used by the test

| Key | Used by | Effect |
|---|---|---|
| `platform` | `PipelineManagementLayer` | Must match the platform compiled in |
| `elements.audio_sink`, `elements.video_sink` | Platform pipeline | Sinks of the playbin |
| Other keys | Parsed only | Kept unchanged (section 1.1.3) |

#### 1.2.4 Scenario files (`scenarios/*.scenario`)

A scenario is a GstValidate script that drives the playback pipeline of one test. The scenario of each suite and testcase is fixed by this design. A tester does not select, override or edit a scenario. The scenario files are deliverables of this LLD: their text is in Appendix A, and the bundle installs them under `scenarios/` (section 1.1.8).

##### 1.2.4.1 Binding of suites and testcases to scenario files

| Suite | Testcase IDs | Scenario file | Behaviour |
|---|---|---|---|
| `NormalPlayback` | `Test1` to `Test21` | `NormalPlayback.scenario` | Plays the stream from the start to EOS. |
| `PauseResume` | `Test1` to `Test13` | `PauseResume.scenario` | Plays, pauses at 30 s for 5 s, resumes at 35 s, plays to EOS. |
| `TrickModes` | `Test1` to `Test13` | `TrickModes.scenario` | Plays, fast-forwards at 2x, rewinds at 2x, plays at 0.5x, rewinds at 4x, returns to 1x, plays to EOS. |
| `Seek` | `Test1` to `Test13` | `SeekForward.scenario` | Plays, seeks forward to 30 s at 5 s, plays to EOS. |
| `Seek` | `Test14` to `Test26` | `SeekBackward.scenario` | Plays, seeks back to 2 s at 5 s, plays to EOS. |
| `AdaptiveBitrate` | `Test1` to `Test5` | `AdaptiveBitrate.scenario` | Plays the stream from the start to EOS. No scenario action forces a stream switch. |
| `MetadataPropagation` | `Test1` to `Test7` | `MetadataPropagation.scenario` | Plays the stream from the start to EOS. No scenario action is used for metadata checks. |

##### 1.2.4.2 Syntax

Each line of a scenario file is one action with `key=value` parameters, separated by commas. The first line of every file is the `description` header.

| Action | Parameters | Effect |
|---|---|---|
| `description` | `handles-states`, `need-clock-sync`, `seek` | Header. `seek=true` declares that the scenario uses `seek` actions. |
| `play` | `playback-time` | Start or resume playback at the given playback position. |
| `pause` | `playback-time`, `duration` | Pause at the given playback position for `duration` seconds. |
| `seek` | `name`, `playback-time`, `start`, `rate`, `flags` | At `playback-time`, seek to `start` (absolute media time in seconds). `rate` is the playback rate after the seek; a negative value plays in reverse. `flags` is `accurate+flush`. |
| `wait` | `duration` | Take no action for `duration` seconds. |

The `stop` action is not used (section 1.2.4.3).

##### 1.2.4.3 Rules

- Every scenario ends at EOS. A scenario must not contain a `stop` action, because `stop` sets the pipeline to NULL before EOS and the run then fails.
- All `playback-time` and `start` values are below 60 s. A stream shorter than the largest position used by a scenario cannot be run with that scenario.
- A `rate` of 2x or 4x shortens the wall-clock time spent on a media segment, and a rate of 0.5x lengthens it. The time limit in section 1.1.5 includes this.
- The bundle build checks that every scenario file listed in table 1.2.4.1 is present in `scenarios/`.
- A change to a scenario is a design change. The scenario file, its binding in table 1.2.4.1 and Appendix A are changed together, and the version of this document is incremented.


### 1.3 Sequence of a typical run

```mermaid
sequenceDiagram
    participant R as RAFT host (vts_l4_test.py)
    participant H as VTSL4Helper
    participant D as Device (run.sh, UT Core)
    participant T as runConfiguredTest
    participant C as Config parsers
    participant E as runScenarioFile
    participant G as GstValidate and playbin

    R->>R: load and check AV test configuration
    R->>H: deploy_artifact()
    H->>D: copy and extract bundle
    R->>H: start menu, enter bundle directory
    loop each planned test (configuration order)
        H->>D: downloadToDevice(stream URLs, input_streams_path)
        H->>D: select <suite>, <test>
        D->>T: run test
        T->>C: load platform.yaml and AV test configuration
        C-->>T: configuration and entry
        loop each stream of the test
            T->>E: runScenarioFile(scenario, stream, time limit)
            E->>G: pipeline, monitor, scenario actions (play, pause, seek, wait)
            G-->>E: end, error, or issue count
            E-->>T: pass or fail
            opt userChoice is true
                T->>D: print "Is the stream playback good (Y/N)?"
                D-->>H: question on console
                H->>D: Y or N
            end
        end
        T-->>D: UT Core result
        D-->>H: Run Summary and Elapsed time
        H->>D: deleteFromDevice(stream files)
        H-->>R: collected result of the test
    end
```

### 1.4 Result and validation

#### 1.4.1 Reporting path
- The binary reports each test through UT Core: its log lines, its PASS or FAIL assertion, and the `Run Summary:` at the end.
- The host reads that console output with the same RAFT UT helper the existing VTS suites use (`collect_results`).

#### 1.4.2 Pass criteria
A test passes when, for every stream:
- the host downloaded the stream (a failed download fails the test before the device run);
- the stream file exists;
- the scenario reaches EOS (section 1.2.4.3) without a pipeline ERROR and before the time limit;
- GstValidate reports no issue; and
- when `userChoice` is true, the operator answers `Y`.

### 1.5 Configuration design

| File | Location on the device | Keys |
|---|---|---|
| `platform.yaml` | `etc/platform.yaml` (bundle) | Section 1.1.3 |
| AV test configuration | `av_test_configurations/vts_l4_av_test_config.yaml` (bundle) | Section 1.2.1 |
| Stream configuration | `av_test_configurations/vts_l4_av_stream_config.yaml` (bundle) | Section 1.2.2 |

Host configuration:

| File | Key | Effect |
|---|---|---|
| `host/tests/configs/vts_deviceConfig.yml` | `target_directory` | Directory on the device that receives the bundle (`/opt`) |
| | `prompt` | Console prompt used by RAFT |
| | `wait_time` | Not used by the current host |
| `host/tests/TestCases/vts_l4_test_setup.yaml` | `suites` | Suites to run, in order. Each must be one of the six suite names |
| | `test.artifacts` | Bundle archive (`build-arm/device/l4-rdk-audio-video.tar.gz`) |
| | `test.execute` | `./run.sh` |

Environment overrides on the device: `L4_CONFIG` (platform configuration) and `L4_TEST_CONFIG` (AV test configuration).

### 1.6 Error handling

| Condition | Where detected | Behaviour | Reported as |
|---|---|---|---|
| AV test configuration invalid (rules in 1.2.1) | Host, before the device run | Run stops | `AV test configuration error: ...` |
| Bundle archive missing | Host | Run stops | `Artifact not found` |
| Platform configuration missing or invalid | Binary, per test | Test fails | `platform configuration failed: ...` in UT log |
| AV test configuration missing or invalid on device | Binary, per test | Test fails | `test configuration failed (...)` in UT log |
| Test not defined in the configuration | Binary | Test fails | `<suite>.<test> is not defined in ...` |
| Stream file missing on device | Binary, per stream | Test fails | `stream file not found` |
| Stream download fails (`downloadToDevice`) | Host, before the test | Test fails; the run continues | `Failed to download streams` in host log |
| Stream download URL missing (`stream_download_path`) | Host, when the configuration is loaded | Run stops | `AV test configuration error` in host log |
| Scenario file not found | Binary, per test | Test fails | `scenario file not found` |
| Platform mismatch | Pipeline layer | Test fails | Exception message in UT log |
| Pipeline cannot be created | Platform layer | Test fails | `Could not create pipeline` |
| Pipeline ERROR during the scenario | Bus handler | Test fails | `Pipeline error: ...` |
| End of stream during the scenario | Bus handler | Verdict comes from GstValidate | `GStreamer Validate reported N issue(s)` if any |
| Pipeline reaches NULL before EOS | Scenario engine | Test fails | `Run stopped without reaching EOS` |
| State change fails | Scenario engine | Test fails | `Failed to set PLAYING` |
| Scenario runs past its time limit (stream length plus 120 s) | Watchdog | Test fails | `Scenario did not finish within its time limit` |
| GstValidate reports an issue | Runner | Test fails | `GStreamer Validate reported N issue(s)` |
| Operator answers `N` or gives no answer | Test runner | Test fails | Host log: operator verdict |
| Binary crashes or hangs | Host | Menu restarted; test fails | `Run Summary not found` |

### 1.7 Logging and diagnostics
- **Binary:** UT Core logs (`UT_LOG`, `UT_LOG_ERROR`) on the console. Each stream logs its file, its expected length and frame counts, and the scenario it runs. Use `run.sh -l <dir>` for a log directory on the device.
- **GStreamer and GstValidate:** their debug output is controlled by `GST_DEBUG`.
- **Host:** RAFT step logs, one step per test, with the suite, test, and streams.

### 1.8 Build, packaging and deployment

Build sequence:
1. CMake lists the sources, selects the platform file from `config/platform.yaml`, and builds `l4-rdk-audio-video`.
2. `arm-deps/make-device-bundle.py` packages the binary, its libraries, `etc/platform.yaml` (copied from `config/platform.yaml`), `av_test_configurations/`, and `scenarios/` into `l4-rdk-audio-video.tar.gz` (section 1.1.8).
3. The host test (`vts_l4_test.py`) deploys the archive and runs the suites.

Manual run (without the host):

```bash
mkdir -p /tmp/l4-results
/opt/l4-rdk-audio-video/run.sh -l /tmp/l4-results
```

The command runs the UT Core menu. Select a suite and a test there, as the host does. Running one test from the command line is not documented here; confirm the UT Core option on the device before scripting it.

Exit status: `0` all tests passed, `1` a test failed, `255` UT Core did not start.

---

## Appendix A: Scenario files

The text of each scenario file, as delivered in `scenarios/`. The binding of each file to suites and testcases is in table 1.2.4.1.

### A.1 `AdaptiveBitrate.scenario`

```text
description, handles-states=true, need-clock-sync=true
play, playback-time=0.0
```

### A.2 `MetadataPropagation.scenario`

```text
description, handles-states=true, need-clock-sync=true
play, playback-time=0.0
```

### A.3 `NormalPlayback.scenario`

```text
description, handles-states=true, need-clock-sync=true
play, playback-time=0.0
```

### A.4 `PauseResume.scenario`

```text
description, handles-states=true, need-clock-sync=true
play, playback-time=0.0
pause, playback-time=30.0, duration=5.0
play, playback-time=35.0
```

### A.5 `SeekBackward.scenario`

```text
description, seek=true, handles-states=true, need-clock-sync=true
play, playback-time=0.0
wait, duration=5.0
seek, name=BackwardSeek, playback-time=5.0, start=2.0, flags=accurate+flush
```

### A.6 `SeekForward.scenario`

```text
description, seek=true, handles-states=true, need-clock-sync=true
play, playback-time=0.0
wait, duration=5.0
seek, name=ForwardSeek, playback-time=5.0, start=30.0, flags=accurate+flush
```

### A.7 `TrickModes.scenario`

```text
description, seek=true, handles-states=true, need-clock-sync=true
play, playback-time=0.0
wait, duration=3.0
seek, name=FastForward2x, start=3.0, rate=2.0, flags=accurate+flush
wait, duration=5.0
seek, name=Rewind2x, start=13.0, rate=-2.0, flags=accurate+flush
wait, duration=5.0
seek, name=SlowForward0_5x, start=3.0, rate=0.5, flags=accurate+flush
wait, duration=6.0
seek, name=Rewind4x, start=50.0, rate=-4.0, flags=accurate+flush
wait, duration=3.0
seek, name=Normal1x, start=38.0, rate=1.0, flags=accurate+flush
```

---
