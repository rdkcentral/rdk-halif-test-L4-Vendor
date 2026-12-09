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
| 0.1 | 19-11-2026 | Initial customer draft |
| 0.2 | 09-12-2026 | Updated document based on review comments in #26 |

---

This document is the low-level design (LLD) of the L4 AV pipeline test framework.

---

## 1. Overall execution sequence

This section traces one test run from the RAFT host to the device and back. Inputs are in section 2, components in section 3, and error handling in section 6. Participants: the RAFT host and VTSL4Helper are in section 3.2; the device, UT Core and `runConfiguredTest` in sections 3.3 and 3.4; the configuration parsers in sections 3.5 and 3.6; `runScenarioFile` in section 3.7; GStreamer and playbin in sections 3.7 and 3.8.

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
        H->>D: copy contents of av_test_configurations/ and the use-case file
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

## 2. Inputs and required artifacts

### 2.1 AV test configuration (`av_test_configurations/vts_l4_av_test_config.yaml`)

The global file lists the stream configuration, the global settings, and the action-to-scenario map. The use-case files (section 3.6) hold the tests. The example is the global file.

```yaml
stream_config_files:
  - path: av_test_configurations/vts_l4_av_stream_config.yaml

AVModule:
  input_streams_path: "share/video-inputs"                 # stream directory on the DUT, relative to the install base
  scenario_dir: "scenarios"
  streams_config_dir: "av_test_configurations/streams_config"
  player: "gstreamer"
  userChoice: true                                         # ask the operator after each stream
  actions:
    - id: normal_play
      scenario: "NormalPlayback.scenario"
    - id: pause_resume
      scenario: "PauseResume.scenario"
    - id: trick_modes
      scenario: "TrickModes.scenario"
    - id: seek_forward
      scenario: "SeekForward.scenario"
    - id: seek_backward
      scenario: "SeekBackward.scenario"
    - id: adaptive_bitrate
      scenario: "AdaptiveBitrate.scenario"
    - id: metadata_propagation
      scenario: "MetadataPropagation.scenario"
```

| Key | Rule |
|---|---|
| `stream_config_files` | Optional list of `path` entries, each a stream configuration file (section 2.2) |
| `AVModule.input_streams_path` | Required. Directory of the stream files on the DUT, relative to the install base |
| `AVModule.scenario_dir` | Optional; default `scenarios`. Folder of the scenario files, relative to the install base |
| `AVModule.streams_config_dir` | Required. Folder of the use-case files, relative to the install base |
| `AVModule.userChoice` | `true` or `false`; default `true` |
| `AVModule.actions` | List of `id` and `scenario`. Each `scenario` is a plain file name in `scenario_dir` |

Use-case file (`<streams_config_dir>/<UseCase>.yaml`):

```yaml
AVModule:
  name: NormalPlayback                                     # must equal the file name
  input_streams_path: share/video-inputs
  delay_between_play: 100                                  # ms between entries; default 0
  L4Test:
    - tcid: VTS_L4_H264_1501
      use_case: NormalPlayback
      action: normal_play                                  # must be an id in AVModule.actions
      stream_name: Video/vts_h264_1080p_sdr_60.0f_BT709_yuv420p_12M_a0_v3600_60sec.mp4   # must be an input in AVStreams
```

| Key | Rule |
|---|---|
| `AVModule.name` | Must equal the use-case file name |
| `AVModule.delay_between_play` | Non-negative integer (ms); default 0 |
| `L4Test[].tcid` | Test case ID from `docs/L4_Test_Cases.md` |
| `L4Test[].action` | Must be an `id` in `AVModule.actions` |
| `L4Test[].stream_name` | Must equal the `input` of a stream in `AVStreams` |

Use-case files and their entries. Each entry is one test case of `docs/L4_Test_Cases.md`, identified by its `tcid`.

| UT Core test (`AVModule.name`) | Use-case file | Entries | Action |
|---|---|---|---|
| `NormalPlayback` | `NormalPlayback.yaml` | 21 | `normal_play` |
| `PauseResume` | `PauseResume.yaml` | 13 | `pause_resume` |
| `TrickModes` | `TrickModes.yaml` | 13 | `trick_modes` |
| `Seek` | `Seek.yaml` | 26 | `seek_forward` (13 entries), `seek_backward` (13 entries) |
| `AdaptiveBitrate` | `AdaptiveBitrate.yaml` | 5 | `adaptive_bitrate` |
| `MetadataPropagation` | `MetadataPropagation.yaml` | 7 | `metadata_propagation` |

### 2.2 Stream configuration (`av_test_configurations/vts_l4_av_stream_config.yaml`)

The file has one entry per stream in `AVStreams`, a list with an `id` for each stream.

```yaml
AVStreams:
  - id: vts_h264_1080p_sdr_60
    input: Video/vts_h264_1080p_sdr_60.0f_BT709_yuv420p_12M_a0_v3600_60sec.mp4   # relative path on the stream server; the file is stored under its file name
    duration: 60                      # seconds
    audio_frames: 0
    video_frames: 3600
    audio_error_frames: 0
    video_error_frames: 0
```

| Key | Rule |
|---|---|
| `id` | Required. Stream id |
| `input` | Required. Relative path on the stream server |
| `duration` | Required. Length in seconds |
| `audio_frames`, `video_frames`, `audio_error_frames`, `video_error_frames` | Optional; default 0 |

### 2.3 Scenario files (`scenarios/*.scenario`)

A scenario is a GstValidate script that drives the playback pipeline of one test entry. The scenario of each action is fixed by this design. A tester chooses the action of an entry in the use-case file (section 2.1), not the scenario file, and does not edit a scenario. The scenario files are deliverables of this LLD: their text is in Appendix A, and the bundle installs them under `scenarios/` (section 7.1).

#### 2.3.1 Binding of scenario files to actions

| Scenario file | Behaviour | Action id in `AVModule.actions` |
|---|---|---|
| `NormalPlayback.scenario` | Plays the stream from the start to EOS. | `normal_play` |
| `PauseResume.scenario` | Plays, pauses at 30 s for 5 s, resumes at 35 s, plays to EOS. | `pause_resume` |
| `TrickModes.scenario` | Plays, fast-forwards at 2x, rewinds at 2x, plays at 0.5x, rewinds at 4x, returns to 1x, plays to EOS. | `trick_modes` |
| `SeekForward.scenario` | Plays, seeks forward to 30 s at 5 s, plays to EOS. | `seek_forward` |
| `SeekBackward.scenario` | Plays, seeks back to 2 s at 5 s, plays to EOS. | `seek_backward` |
| `AdaptiveBitrate.scenario` | Plays the stream from the start to EOS. No scenario action forces a stream switch. | `adaptive_bitrate` |
| `MetadataPropagation.scenario` | Plays the stream from the start to EOS. No scenario action is used for metadata checks. | `metadata_propagation` |

#### 2.3.2 Syntax

Each line of a scenario file is one action with `key=value` parameters, separated by commas. The first line of every file is the `description` header.

| Action | Parameters | Effect |
|---|---|---|
| `description` | `handles-states`, `need-clock-sync`, `seek` | Header. `seek=true` declares that the scenario uses `seek` actions. |
| `play` | `playback-time` | Start or resume playback at the given playback position. |
| `pause` | `playback-time`, `duration` | Pause at the given playback position for `duration` seconds. |
| `seek` | `name`, `playback-time`, `start`, `rate`, `flags` | At `playback-time`, seek to `start` (absolute media time in seconds). `rate` is the playback rate after the seek; a negative value plays in reverse. `flags` is `accurate+flush`. |
| `wait` | `duration` | Take no action for `duration` seconds. |

The `stop` action is not used (section 2.3.3).

#### 2.3.3 Rules

- Every scenario ends at EOS. A scenario must not contain a `stop` action, because `stop` sets the pipeline to NULL before EOS and the run then fails.
- All `playback-time` and `start` values are below 60 s. A stream shorter than the largest position used by a scenario cannot be run with that scenario.
- A `rate` of 2x or 4x shortens the wall-clock time spent on a media segment, and a rate of 0.5x lengthens it. The time limit in section 3.7 includes this.
- The bundle build fails when the scenario source folder has no `.scenario` file. The bundle copies every `.scenario` file of that folder to `scenarios/`.
- A change to a scenario is a design change. The scenario file, its binding in table 2.3.1 and Appendix A are changed together, and the version of this document is incremented.

### 2.4 Configuration design

| File | Location on the device | Keys |
|---|---|---|
| `platform.yaml` | `etc/platform.yaml` (bundle) | Section 3.5 |
| AV test configuration | `av_test_configurations/vts_l4_av_test_config.yaml` (bundled; copied to the device by the host at test time) | Section 2.1 |
| Stream configuration | `av_test_configurations/vts_l4_av_stream_config.yaml` (bundled; copied to the device by the host at test time) | Section 2.2 |
| Use-case files | `av_test_configurations/streams_config/<UseCase>.yaml` (copied by the host) | Section 2.1 |

Host configuration:

| File | Key | Effect |
|---|---|---|
| `host/tests/configs/vts_deviceConfig.yml` | `target_directory` | Directory on the device that receives the bundle (`/opt`) |
| | `prompt` | Console prompt used by RAFT |
| | `all_wait_time` | Timeout that limits the total duration of the suite |
| | `streams_download_url` | Stream server URL. The host downloads each stream from `<URL>` plus its `input` |
| `host/tests/TestCases/vts_l4_test_setup.yaml` | `VTS.test.suites.0.name` | UT Core suite to run: `L4AudioVideoTestSuite` |
| | `VTS.test.suites.0.tests` | Use cases to run, in order (currently `NormalPlayback`) |
| | `VTS.test.artifacts` | Bundle archive (`../../../build-arm/device/l4-rdk-audio-video.tar.gz`) |
| | `VTS.test.execute` | `.././run.sh` |

Environment overrides on the device: `L4_CONFIG` (platform configuration) and `L4_TEST_CONFIG` (AV test configuration).

### 2.5 Required artifacts

A test run uses the artifacts below. The bundle layout is in section 7.1, and the host steps that copy and download them are in section 3.2.

| Artifact | Source | Reaches the device | Section |
|---|---|---|---|
| Platform configuration (`config/platform.yaml`) | Repository | Bundle, as `etc/platform.yaml` | 2.4 |
| AV test configuration (`vts_l4_av_test_config.yaml`) | Repository | Bundle; the host copies it before each test | 2.1 |
| Stream configuration (`vts_l4_av_stream_config.yaml`) | Repository | Bundle; the host copies it before each test | 2.2 |
| Use-case files (`streams_config/<UseCase>.yaml`) | Repository | Bundle; the host copies them before each test | 2.1 |
| Scenario files (`scenarios/*.scenario`) | Repository | Bundle | 2.3 |
| Stream files | Stream server | The host downloads them for each test and deletes them after it | 3.2 |

## 3. Components

Components are listed in the order they take part in a run, starting with the host.

### 3.1 Class and data design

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
        +string scenarioDir
        +map actions
        +uint delayBetweenPlayMs
        +map streams
        +vector tests
    }
    class L4StreamInfo {
        +string input
        +string path
        +uint durationS
        +uint audioFrames
        +uint videoFrames
        +uint audioErrorFrames
        +uint videoErrorFrames
    }
    class L4TestEntry {
        +string tcid
        +string action
        +string streamName
    }
    class ConfigurationLayer {
        +load(path) L4Configuration$
    }
    class TestConfigLayer {
        +load(globalPath, useCase) L4TestConfig$
        +find(config, tcid) L4TestEntry$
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

### 3.2 Python RAFT test host
- Files: `host/tests/TestCases/vts_l4_test.py`, `host/tests/TestCases/vts_l4_helper.py`, `host/tests/TestCases/vts_l4_test_setup.yaml`, `host/tests/configs/vts_deviceConfig.yml`, `host/tests/configs/vts_rack_config.yml`.
- Flow (the same shape as the existing VTS suites):
  1. Read the global AV test configuration, its stream configuration and the use-case files from the repository (`load_test_plan()`), and check them against the rules in sections 2.1 and 2.2.
  2. Build the run plan: the host builds the plan from the `include_<n>` entries in `vts_l4_test_info.yaml`.
  3. Deploy the bundle archive to `target_directory` and extract it there (`/opt/l4-rdk-audio-video`).
  4. Change into the bundle directory and start the UT Core menu (`./run.sh`).
  5. For each planned test: copy the global AV test configuration, the stream configuration and the use-case file to `av_test_configurations/` on the device (the use-case file goes to `streams_config/`), then download the stream files with `downloadToDevice` (the host downloads using `streams_download_url` from `vts_deviceConfig.yml`, plus the `input` of each stream in `AVStreams`; destination = `input_streams_path`), select the suite `L4AudioVideoTestSuite` and the test for the use case in the menu with a timeout of the sum over its entries of the stream length plus 120 s, plus 10 s, then delete the stream files with `deleteFromDevice`. A failed download fails that test and the run continues.
  6. If the console shows the operator question, the host sends `Y` or `N`.
  7. Record each step in the RAFT step log, collect the result with the RAFT UT helper (`collect_results`), stop the menu, and return the overall verdict.

### 3.3 Entry point and UT Core
- Files: `src/vts_main.cpp`, `src/vts_audio_video.cpp`.
- `main()` calls `UT_init`, runs `UT_run_tests`, and returns the exit status. The suite and its tests are registered at start-up (section 3.4).
- One suite, `L4AudioVideoTestSuite`. It has one test per use case: `NormalPlayback`, `PauseResume`, `TrickModes`, `Seek`, `AdaptiveBitrate` and `MetadataPropagation`. Each test calls `runConfiguredTest(useCase)`.
- Exit status: `0` all tests passed, `1` at least one failed, `-1` (shown as `255`) UT Core could not start.

### 3.4 Test runner
- Files: `src/vts_audio_video.cpp`, `include/vts_audio_video.h`.
- One UT Core suite, `L4AudioVideoTestSuite`, with one test per use case (`NormalPlayback`, `PauseResume`, `TrickModes`, `Seek`, `AdaptiveBitrate`, `MetadataPropagation`), registered with `AVL4_TEST`.
- `runConfiguredTest(useCase)`:
  1. Loads the platform configuration (`L4_CONFIG` or the compiled default).
  2. Loads the global test configuration (`L4_TEST_CONFIG` or `av_test_configurations/vts_l4_av_test_config.yaml` in the install base) and the use-case file (section 3.6).
  3. For each entry of the use case, in file order: checks that the scenario file and the stream file exist (the host has already downloaded the stream, section 3.2), then runs `runScenarioFile()` with the scenario named by the entry's action (section 2.1) and a time limit of the stream length plus 120 s. Asks the operator when `userChoice` is true. Waits `delay_between_play` milliseconds after each entry.
  4. Logs `PASS` or `FAIL` for the use case. A missing scenario or stream file fails that entry, and the run continues with the next entry.

### 3.5 Platform configuration parser
- Files: `include/vts_configuration.h`, `src/vts_configuration.cpp`, `config/platform.yaml`.
- `ConfigurationLayer::load(path)` reads `platform.yaml` through the UT Core YAML parser (UT KVP: `ut_kvp_open`, `ut_kvp_getStringField`) using dotted keys, and fills `L4Configuration`.
- The playback engine uses `elements.audio_sink` and `elements.video_sink` through the platform layer, and `verification.frame_drop_threshold_percent` and `verification.allowed_frame_drops` in the buffer status check (section 4.2). The keys `playback.volume`, `playback.mute` and `verification.av_sync_tolerance_ms` are parsed and kept; the engine does not use them.

### 3.6 AV test configuration and stream configuration parser
- Files: `include/vts_test_config.h`, `src/vts_test_config.cpp`.
- `TestConfigLayer::load(globalPath, useCase)` reads two files:
  1. **Global file** (`vts_l4_av_test_config.yaml`): the stream folder (`input_streams_path`), the scenario folder (`scenario_dir`, default `scenarios`), the use-case folder (`streams_config_dir`), the operator switch (`userChoice`, default `true`), the stream definitions (`AVStreams`, also from each file in `stream_config_files`), and the action-to-scenario map (`AVModule.actions`).
  2. **Use-case file** (`<streams_config_dir>/<useCase>.yaml`): `AVModule.name` (must equal the use case), `AVModule.delay_between_play` (optional, default 0) and the tests in `AVModule.L4Test`.
- Relative paths are resolved against the install base, the parent of the folder that holds the global file.
- A stream `input` must be a relative path that does not start with `/` and does not contain `..`. Only its file name is kept, so the file is at `input_streams_path/<file name>`.
- The stream download URL (`streams_download_url`) is read by the host from `vts_deviceConfig.yml`, not by the binary.
- Each test entry has `tcid`, `action` and `stream_name`. The action must be in `AVModule.actions`, and the stream name must be a stream `input`.
- A scenario name must be a plain file name (no `/`, `\` or `..`).
- A missing or invalid key, a bad value, an unknown action or stream, or a use-case name that differs from `AVModule.name` is an error. The runner logs `test configuration failed` and fails the test.

### 3.7 Scenario engine
- Files: `src/vts_media_framework.cpp`.
- `runScenarioFile(configuration, suite, scenarioPath, mediaPath, timeoutS, expectedVideoFrames, expectedDurationS)` plays one scenario on one stream and returns `true` when the playback checks of section 4.2 pass. Its parameters:
  - `configuration`: the platform configuration (section 3.5).
  - `suite`: the use-case name, for example `NormalPlayback`. The audio duration check (section 4.2) applies to `NormalPlayback` only.
  - `scenarioPath`: the GstValidate scenario file (section 2.3).
  - `mediaPath`: the stream file on the device.
  - `timeoutS`: the watchdog limit, the stream length plus 120 s.
  - `expectedVideoFrames`: the `video_frames` count of the stream (section 2.2). It sets the drop limit of the buffer status check.
  - `expectedDurationS`: the `duration` of the stream (section 2.2). It is the expected audio length.

  The function runs these steps:
  1. Each scenario runs in its own child process. GStreamer and GstValidate are initialised once in that process.
  2. Creates the platform pipeline for the media file (`PipelineManagementLayer`).
  3. Attaches a GstValidate monitor to the pipeline.
  4. Creates a GstValidate scenario from the `.scenario` file and attaches it to the pipeline. GstValidate runs the actions (`play`, `pause`, `seek`, `wait`).
  5. Sets the pipeline to PLAYING and runs a GLib main loop. The loop ends on EOS or on a pipeline ERROR. A scenario ends only at EOS (section 2.3.3).
  6. A watchdog ends the loop after `timeoutS` seconds and fails the run.
  7. Stops the pipeline and asks GstValidate for its issue count. The run passes only if EOS was reached, and there was no pipeline error, no timeout, and no GstValidate issue.
- Time limit of a stream: its length in the stream configuration plus 120 s.

### 3.8 Platform pipeline layer
- Files: `src/vts_pipeline_management.cpp`, `include/vts_pipeline_management.h`, `include/vts_pipeline_management_interface.h`, `src/vts_<platform>_pipeline_management.cpp`, `src/vts_verification.cpp`.
- `PipelineManagementLayer` checks that the configured `platform:` matches the platform compiled in (case-insensitive substring match), then asks the platform implementation for a playbin pipeline. Audio-only files get the audio sink, video-only files get the video sink, and files with both get both sinks. `MediaStreamDetector` (FFmpeg) detects the streams on platforms that need it.

## 4. Validation

### 4.1 Pass criteria
A test passes when, for every stream:
- the host downloaded the stream (a failed download fails the test before the device run).
- the stream file exists.
- the scenario reaches EOS (section 2.3.3) without a pipeline ERROR and before the time limit.
- GstValidate reports no issue.
- every playback check of section 4.2 passes, is N/A or is SKIPPED (section 4.3).
- when `userChoice` is true, the operator answers `Y`.

The intended criteria for each suite are in [L4 Test Cases](L4_Test_Cases.md), section "Validation Methods".

Check results are described in section 4.3.

### 4.2 Playback checks

Each stream run evaluates the twelve checks below. Each check is logged with the stream file name and the check name, for example `clip.mp4 caps ok: ...`. The checks read the observations of the run: GStreamer bus messages, buffer and caps probes on the video and audio sink pads, sink signals and sink properties, and, on the Amlogic platform, the decoder status file.

| Check | Passes when | Fails when | N/A when | SKIPPED when |
|---|---|---|---|---|
| `decoder_lifecycle` | The video sink goes PAUSED then PLAYING, the pipeline reaches PLAYING, and the sink renders a first video frame. | The sink has no decode-error callback; the sink reports a decode error; the sink does not reach PAUSED, or does not reach PLAYING after PAUSED; the pipeline never reaches PLAYING; no first frame is rendered. | No video stream. | Never. |
| `decoder_dimensions` | The decoder frame width and height equal the width and height of the file. | The decoder status cannot be read, shows no channel or several channels, or the dimensions differ from the file. | No video stream. | Platform without the decoder status (not Amlogic). |
| `decoder_drop_count` | The decoder drop count is at most `allowed_frame_drops`. | The decoder status cannot be read, shows no channel or several channels, or the count is missing or above the limit. | No video stream. | Platform without the decoder status. |
| `decoder_frame_error_count` | The decoder frame error count (`fra err count`) is 0. | The decoder status cannot be read, shows no channel or several channels, the property is missing, or the count is above 0. | No video stream. | Platform without the decoder status. |
| `decoder_hardware_error_count` | The decoder hardware error count (`hw err count`) is 0. | The decoder status cannot be read, shows no channel or several channels, the property is missing, or the count is above 0. | No video stream. | Platform without the decoder status. |
| `caps` | Caps are negotiated at the video sink pad; H.264 caps include `alignment=au`; the width, height and frame rate in the caps equal those of the file. | No caps event at the video sink pad; H.264 caps without `alignment=au`; a size or frame rate that differs from the file. | No video stream. | Never. |
| `buffer_flow` | At least one buffer passes the video sink pad. | No buffer passes the video sink pad. | No video stream. | Never. |
| `buffer_status` | Dropped frames are at most `frame_drop_threshold_percent` of the stream's `video_frames`, or, when `video_frames` is 0, at most `allowed_frame_drops`; the sink reports no buffer underflow. | The drop limit is exceeded; the sink reports a buffer-underflow event; the sink has no buffer-underflow callback. | No video stream. | Never. |
| `av_sync` | The sink's PTS-error callback reports no error. | The sink reports a PTS error; the sink has no PTS-error callback. | No audio stream. | Never. |
| `pipeline_state` | The pipeline state changes are NULL to READY, READY to PAUSED and PAUSED to PLAYING, with no further change during the run. | A state change is missing or unexpected. | Never. | Never. |
| `audio_caps` | Caps are negotiated at the audio sink pad. For raw PCM, the sample rate equals the sample rate of the file; encoded (passthrough) caps are accepted. | No caps event at the audio sink pad; raw PCM at a sample rate that differs from the file. | No audio stream. | Never. |
| `audio_duration` | The span from the first to the last audio PTS is within 0.25 s of the `duration` of the stream. | No timestamped audio buffer reaches the audio sink; the span differs from the stream duration. | No audio stream; the use case is not `NormalPlayback`; the stream configuration has no duration. | Never. |

Notes on the checks:

- The sink signals `decode-error-callback`, `pts-error-callback` and `buffer-underflow-callback` are connected when the video sink exposes them. A sink that does not expose a signal fails the check that needs it (`decoder_lifecycle`, `av_sync` or `buffer_status`).
- Dropped frames for `buffer_status` come from the sink's `stats` property (`dropped`) when the sink exposes it. Otherwise they come from the QoS messages of the pipeline.
- The four decoder checks read the Amlogic decoder status file, `/sys/class/vdec/vdec_status`, or the path in the `VDEC_STATUS_PATH` environment variable. They run on the Amlogic platform only.
- The video checks are N/A for an audio-only file. `av_sync` is N/A for a video-only file, because it compares audio with video.

### 4.3 Check results

Each check ends in one of four results:

- **PASS:** the check ran and its condition holds. It is logged as `ok`.
- **FAIL:** the condition does not hold. It is logged as `failed` and the stream run fails.
- **N/A:** the check does not apply to the media or the use case (see table 4.2). It counts as passed and is logged as `SKIPPED`, with a detail that starts with `Not applicable:`.
- **SKIPPED:** the check cannot run on this platform (the decoder status checks outside the Amlogic platform). It counts as passed and is logged as `SKIPPED`, with a detail that gives the reason.

## 5. Logging and results

### 5.1 Reporting path
- The binary reports each test through UT Core: its log lines, its PASS or FAIL assertion, and the `Run Summary:` at the end.
- The host reads that console output with the same RAFT UT helper the existing VTS suites use (`collect_results`).

### 5.2 Logging and diagnostics
- **Binary:** UT Core logs (`UT_LOG`, `UT_LOG_ERROR`) on the console. Each stream logs its file, its expected length and frame counts, and the scenario it runs. Use `run.sh -l <dir>` for a log directory on the device.
- **GStreamer and GstValidate:** their debug output is controlled by `GST_DEBUG`.
- **Host:** RAFT step logs, one step per test, with the suite, test, and streams.

## 6. Error handling

| Condition | Behaviour | Reported as |
|---|---|---|
| AV test configuration invalid (rules in 2.1) | Run stops | `AV test configuration error: ...` |
| Bundle archive missing | Run stops | `Artifact not found` |
| Platform configuration missing or invalid | Test fails | `platform configuration failed: ...` in UT log |
| AV test configuration missing or invalid on device | Test fails | `test configuration failed (...)` in UT log |
| Use-case file missing, or its `AVModule.name` differs from the use case | Test fails | `test configuration failed (...)` in UT log |
| Stream file missing on device | Test fails | `stream file not found` |
| Stream download fails (`downloadToDevice`) | Test fails; the run continues | `Failed to download streams` in host log |
| Stream download URL missing (`streams_download_url` in `vts_deviceConfig.yml`) | Run stops | `AV test configuration error` in host log |
| Scenario name is not a plain file name (section 3.6) | Test fails | `test configuration failed (...)` in UT log |
| Scenario file not found | Test fails | `scenario file not found` |
| Platform mismatch | Test fails | Exception message in UT log |
| Pipeline cannot be created | Test fails | `Could not create pipeline` |
| Pipeline ERROR during the scenario | Test fails | `Pipeline error: ...` |
| End of stream during the scenario | Verdict comes from GstValidate | `GStreamer Validate reported N issue(s)` if any |
| Pipeline reaches NULL before EOS | Test fails | `Run stopped without reaching EOS` |
| State change fails | Test fails | `Failed to set PLAYING` |
| Scenario runs past its time limit (stream length plus 120 s) | Test fails | `Scenario did not finish within its time limit` |
| GstValidate reports an issue | Test fails | `GStreamer Validate reported N issue(s)` |
| Operator answers `N` or gives no answer | Test fails | Host log: operator verdict |
| Binary crashes or hangs | Menu restarted; test fails | `Run Summary not found` |

## 7. Deployment

### 7.1 Bundle contents
- Files: `build-arm.sh` (creates the bundle), `config/platform.yaml`, `scenarios/`, `av_test_configurations/`.
- Output: `l4-rdk-audio-video.tar.gz`, containing:

```
l4-rdk-audio-video/
├── run.sh                        standalone script; sets LD_LIBRARY_PATH, L4_CONFIG and L4_TEST_CONFIG, then runs the binary
├── bin/l4-rdk-audio-video        stripped test binary
├── lib/                          shared libraries not provided by the device base image
├── etc/platform.yaml             platform configuration
├── av_test_configurations/       AV test configuration, stream configuration and use-case files from the repository; the host copies them to the device before each test (section 3.2)
├── scenarios/                    GstValidate scenario files (section 2.3)
└── share/video-inputs/           stream folder, empty at build time (section 3.2)
```

- The bundle contains the platform configuration, the scenarios and the AV test configuration folder. The host copies the contents of `av_test_configurations/` to the device before each test (section 3.2).
- It does not contain stream files: the host downloads each test's streams to `share/video-inputs` on the device and deletes them after the test (section 3.2).
- `etc/platform.yaml` holds only platform-specific configuration. Stream details and test definitions are in the AV test configuration.

### 7.2 Build, packaging and deployment

Build sequence:
1. CMake lists the sources, selects the platform file from `config/platform.yaml`, and builds `l4-rdk-audio-video`.
2. `build-arm.sh` packages the binary, its libraries, `etc/platform.yaml` (copied from `config/platform.yaml`) and `scenarios/` and the contents of `av_test_configurations/` into `l4-rdk-audio-video.tar.gz` (section 7.1).
3. The host test (`vts_l4_test.py`) deploys the archive and runs the suite.

Manual run (without the host):

```bash
mkdir -p /tmp/l4-results
/opt/l4-rdk-audio-video/run.sh -l /tmp/l4-results
```

The command runs the UT Core menu. Select a suite and a test there, as the host does. Running one test from the command line is not documented here; confirm the UT Core option on the device before scripting it.

Exit status: `0` all tests passed, `1` a test failed, `255` UT Core did not start.

---

## Appendix A: Scenario files

The text of each scenario file, as delivered in `scenarios/`. The binding of each file to an action is in table 2.3.1.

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
