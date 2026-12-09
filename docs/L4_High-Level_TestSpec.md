# L4 AV Pipeline Test Framework: Design Document

| Item | Detail |
|---|---|
| Component | `rdk-halif-test-L4-Vendor` (binary `l4-rdk-audio-video`) |
| Version | `0.3` |
| Status | Draft for customer review |
| Author(s) | Shibu Thomas |
| Date | 07-12-2026 |
| Audience | LTTS team and customer team |

---

## Revision history

| Version | Date | Author | Change |
|---|---|---|---|
| 0.1 | 19-11-2026 | Shibu Thomas | Initial customer draft |
| 0.2 | 09-12-2026 | Shibu Thomas | Updated document based on review comments in #26 |

---

## 1. Introduction

### 1.1 Purpose
This document describes the L4 Audio-Video (AV) pipeline test framework: how a test is defined, how the Python RAFT host runs it on a device, how the device binary parses its configuration and plays the stream, and how results are reported. After reading it, an integration engineer should be able to add a test to the configuration, select suites from the host, and understand what the framework verifies today and what it does not.

### 1.2 Scope
The framework runs the 85 test cases of [L4 Test Cases](L4_Test_Cases.md) as six UT Core tests, one per use case: `NormalPlayback`, `PauseResume`, `TrickModes`, `Seek`, `AdaptiveBitrate` and `MetadataPropagation`.

### 1.3 Terms and abbreviations

| Term | Meaning |
|---|---|
| AV | Audio-Video |
| Platform configuration | `config/platform.yaml` (device: `etc/platform.yaml`). Platform name, elements, sinks, and verification keys. Parsed by `ConfigurationLayer::load` |
| AV test configuration | `av_test_configurations/vts_l4_av_test_config.yaml`. Suites, tests, streams, and the operator-verdict switch. Parsed by `TestConfigLayer::load` |
| Stream configuration | `av_test_configurations/vts_l4_av_stream_config.yaml` (`AVStreams`). Stream files and their expected lengths and frame counts. Listed in `stream_config_files` of the AV test configuration (LLD section 2.1) |
| Scenario file | A GstValidate scenario (`.scenario`) that drives the pipeline of one test with play, pause, seek, and wait actions. It ends at EOS. The file for each action is fixed by the design (LLD section 2.3) |
| Suite | The UT Core suite `L4AudioVideoTestSuite`, which holds one test per use case |
| Test | A UT Core test in the suite, one per use case: `NormalPlayback`, `PauseResume`, `TrickModes`, `Seek`, `AdaptiveBitrate` and `MetadataPropagation`. The use-case file lists its entries |
| GstValidate | GStreamer validation framework. Attaches monitors to the pipeline and reports issues |
| playbin | GStreamer high-level playback element |
| UT Core | Unit-test framework that registers suites and tests, runs them, and prints the run summary |
| RAFT | Python test framework that connects to devices, deploys artifacts, runs tests, and collects results |
| Bundle | Self-contained tar.gz for the device |
| EOS | End of stream |
| TC ID | Test case identifier in `docs/L4_Test_Cases.md` |

### 1.4 References
- [L4 Test Cases](L4_Test_Cases.md): test case specification and TC IDs.
- [L4 Build Steps](L4_Build_Steps.md): build and manual run instructions.
- [L4 Stream Mapping](L4_Stream_Mapping.md): test case to stream mapping.
- [L4 AV Low-Level Design](L4_AV_Low_Level_Design.md): low-level design of the framework.


---

## 2. Requirements

### 2.1 Functional requirements

The framework requirements are listed below. Pass criteria are described in LLD section 4.1.

| ID | Priority | Requirement | Verified by |
| --- | --- | --- | --- |
| FR-01 | Must | Tests are defined in the AV test configuration, not in C++. Adding a test case to an existing use case needs only a configuration change. A new use case also needs one `AVL4_TEST` line. | LLD section 2.1 |
| FR-02 | Must | The RAFT host copies each test's streams to the device before the test and deletes them afterwards. | LLD section 3.2 |
| FR-03 | Must | The platform configuration (`platform.yaml`) and its parser stay unchanged. | LLD sections 3.5, 3.6 |
| FR-04 | Must | The configuration says what to play, and C++ says how to play and validate. | Section 3.1 |
| FR-05 | Should | Stream inputs are relative paths that may include folders. The binary finds each file by its file name under the input streams folder. | LLD section 3.6 |
| FR-06 | Must | Results are reported through the same path as the existing VTS suites, with one test run at a time through the UT Core menu. | LLD section 1 |

### 2.2 Non-functional requirements

| ID | Category | Requirement |
|---|---|---|
| NFR-01 | Scalability | Test count and stream count shall grow without changes to the host test code or the binary. |
| NFR-02 | Maintainability | Each test's expectations are readable in the AV test configuration, and its playback script in one scenario file. |
| NFR-03 | Portability | The framework shall build for each platform from the same source tree, selected by `platform:` in `config/platform.yaml`. |
| NFR-04 | Reproducibility | All host inputs shall come from this repository. The scenario files are bundled from the repository. The bundle carries the AV test configuration, the stream configuration and the use-case files from the repository. The host copies them to the device before each test. |
| NFR-05 | Fail-fast | Invalid test configuration entries shall be reported before a device run starts, where the host can check them. |
| NFR-06 | Timeouts | Every test shall have a bounded run time derived from its stream length (the scenario watchdog and the host wait). |

### 2.3 Constraints and assumptions
- Target runtime: RDK device with GStreamer, the GstValidate library, and the platform's playbin sinks installed.
- Build host: CMake 3.18 or later, GStreamer and GstValidate development packages, FFmpeg, GoogleTest, and the libraries that UT Control's YAML parser (UT KVP) is built on: libfyaml and libcurl. The L4 code reads YAML only through the UT KVP API. libcurl is used only for configuration includes given as http or https URLs. Python 3 with PyYAML is needed by the host.
- Cross-compilation: the ARM SDK environment (`SDKTARGETSYSROOT`) must be sourced before the bundle is built.
- Stream files are downloaded to the DUT by the host (RAFT `downloadToDevice`), using `streams_download_url` from `vts_deviceConfig.yml` plus each stream's relative path, into `AVModule.input_streams_path`. They are deleted after each test.
- Scenario files (`scenarios/*.scenario`) are fixed by the design. They are part of the bundle and are installed under `<install base>/scenarios/` (LLD section 2.3).
- The device binary runs one test at a time.

---

## 3. Architecture overview

### 3.1 High-level design (HLD)

```mermaid
flowchart TB
    subgraph build["Build host"]
        cmake["CMake build<br/>(one platform source)"]
        bundle["build-arm.sh<br/>(creates the bundle)"]
        cfg_src[("config/platform.yaml")]
        av_cfg_src[("av_test_configurations/")]
        cmake --> bundle
        cfg_src --> bundle
        av_cfg_src --> bundle
    end

    subgraph host["Test host (Python RAFT, AV scope)"]
        raft["vts_l4_test.py<br/>VTSL4TestClass"]
        helper["vts_l4_helper.py<br/>VTSL4Helper"]
        setup["vts_l4_test_setup.yaml"]
        repo_tc[("av_test_configurations/ and streams_config/<br/>(read for planning)")]
        setup --> raft
        repo_tc --> raft
        raft --> helper
    end

    subgraph device["RDK device: /opt/l4-rdk-audio-video"]
        runsh["run.sh"]
        ut["UT Core menu<br/>suite L4AudioVideoTestSuite, one test per use case"]
        run["runConfiguredTest(useCase)"]
        platform_cfg["ConfigurationLayer::load<br/>(etc/platform.yaml, unchanged)"]
        test_cfg["TestConfigLayer::load<br/>(av_test_configurations/*.yaml)"]
        engine["runScenarioFile()<br/>GstValidate scenario"]
        ppl["PipelineManagementLayer<br/>platform plugin"]
        gv["GstValidate monitors"]
        pb["playbin + platform sinks"]
        runsh --> ut --> run
        run --> platform_cfg
        run --> test_cfg
        run --> engine --> ppl --> pb
        engine --> gv
    end

    bundle -- "artifact tar.gz" --> helper
    helper -. "copies av_test_configurations/ (bundled) to the device" .-> test_cfg
    helper -- "console (SSH)" --> runsh
    run -. "Run Summary (UT Core output)" .-> helper
```

| Layer | Runs on |
|---|---|
| Test configuration | Host and DUT |
| Stream configuration | Host and DUT |
| Platform configuration | DUT |
| UT Core suites and tests | DUT |
| Test configuration parser | DUT |
| Scenario engine | DUT |
| Platform pipeline | DUT |
| Verification | DUT |
| Orchestration | Host |

## 4. Low-level design (LLD)

The low-level design is in a separate document: [L4 AV Low-Level Design](L4_AV_Low_Level_Design.md). Its sections are numbered from 1, for example LLD section 3.7 (scenario engine) and LLD section 2.1 (AV test configuration).

## 5. Extensibility and maintenance

### 5.1 What requires a code change

| Change | Files | Reason |
|---|---|---|
| New test | `src/vts_audio_video.cpp` (an `AVL4_TEST` line) | Tests are registered at build time |
| New GstValidate action in a scenario | None. Scenario files only | GstValidate parses and runs the actions |
| New validator or metadata check | `src/vts_media_framework.cpp`, `src/vts_verification.cpp` | Current pass criteria are in LLD section 4.1 |
| New platform | `config/platform.yaml`, `CMakeLists.txt` | Each platform supplies its own pipeline |
| New platform configuration key | `include/vts_configuration.h`, `src/vts_configuration.cpp`, `config/platform.yaml` | Keys are read explicitly |

---

## 6. Performance and resource considerations
- **Timeouts.** The scenario watchdog is the stream length plus 120 s. The host waits for a test for the sum over its entries of the stream length plus 120 s, plus 10 s. The stream download is not in the binary's watchdog.
- **Serial execution.** Tests run one after another on one device, each as a menu selection. The GstValidate runner is created once per process.
- **Memory.** Each stream creates and releases its own pipeline.
