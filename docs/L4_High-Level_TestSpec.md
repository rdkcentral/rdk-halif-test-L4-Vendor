# L4 AV Pipeline Test Framework: Design Document

| Item | Detail |
|---|---|
| Component | `rdk-halif-test-L4-Vendor` (binary `l4-rdk-audio-video`) |
| Version | `0.2` |
| Status | Draft for customer review |
| Author(s) | Shibu Thomas |
| Reviewers | Sky Team |
| Date | 02-12-2026 |
| Audience | LTTS team and Sky team |

---

## Revision history

| Version | Date | Author | Change |
|---|---|---|---|
| 0.1 | 19-11-2026 | Shibu Thomas | Initial customer draft |
| 0.2 | 02-12-2026 | Shibu Thomas | Applied review comments: Added AV test configuration and scenarios as part of the bundle, playback requirement tables removed and framework requirements renumbered, "Runs on" column added to the layer table |

---

## Approvals

| Role | Name | Signature / date |
|---|---|---|
| Design owner | Shibu Thomas | |
| Reviewer | Sky team | |
| Customer acceptance | Sky Team | |

---

## 1. Introduction

### 1.1 Purpose
This document describes the L4 Audio-Video (AV) pipeline test framework: how a test is defined, how the Python RAFT host runs it on a device, how the device binary parses its configuration and plays the stream, and how results are reported. After reading it, an integration engineer should be able to add a test to the configuration, select suites from the host, and understand what the framework verifies today and what it does not.

### 1.2 Scope
Please refer to [L4 Test Cases](L4_Test_Cases.md).

### 1.3 Terms and abbreviations

| Term | Meaning |
|---|---|
| AV | Audio-Video |
| Platform configuration | `config/platform.yaml` (device: `etc/platform.yaml`). Platform name, elements, sinks, and verification keys. Parsed by `ConfigurationLayer::load` |
| AV test configuration | `av_test_configurations/vts_l4_av_test_config.yaml`. Suites, tests, scenario names, streams, and the operator-verdict switch. Parsed by `TestConfigLayer::load` |
| Stream configuration | `av_test_configurations/vts_l4_av_stream_config.yaml` (`AVStreams`). Stream files and their expected lengths and frame counts. Included from the AV test configuration with `include_<n>` |
| Scenario file | A GstValidate scenario (`.scenario`) that a test runs on the pipeline: play, pause, seek, wait, and stop. Read from `scenario_dir` on the DUT |
| Suite | A UT Core suite, one per use case, for example `NormalPlayback` |
| Test | A UT Core test inside a suite, named `Test1` to `TestN`. Its entry is found in the AV test configuration |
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
- [L4 Stream Mapping](L4_Stream_Mapping.md): test case to stream mapping, with the streams Sky must confirm.
- [L4 AV Low-Level Design](L4_AV_Low_Level_Design.md): low-level design of the framework.


---

## 2. Requirements

### 2.1 Functional requirements

The framework requirements are listed below. Pass criteria are described in LLD section 1.4.2.

| ID | Priority | Requirement | Verified by |
| --- | --- | --- | --- |
| FR-01 | Must | Tests are defined in the AV test configuration, not in C++. Adding a test to an existing suite needs only a configuration change. | LLD section 1.2.1 |
| FR-02 | Must | The RAFT host copies each test's streams to the device before the test and deletes them afterwards. | LLD section 1.1.7 |
| FR-03 | Must | The platform configuration (`platform.yaml`) and its parser stay unchanged. | LLD sections 1.1.3, 1.1.4 |
| FR-04 | Must | The configuration says what to play, and C++ says how to play and validate. | Section 3.1 |
| FR-05 | Should | Stream inputs are relative paths that may include folders. The binary finds each file by its file name under the input streams folder. | LLD section 1.1.4 |
| FR-06 | Must | Results are reported through the same path as the existing VTS suites, with one test run at a time through the UT Core menu. | LLD section 1.3 |

### 2.2 Non-functional requirements

| ID | Category | Requirement |
|---|---|---|
| NFR-01 | Scalability | Test count and stream count shall grow without changes to the host test code or the binary. |
| NFR-02 | Maintainability | Each test's expectations are readable in the AV test configuration, and its playback script in one scenario file. |
| NFR-03 | Portability | The framework shall build for each platform from the same source tree, selected by `platform:` in `config/platform.yaml`. |
| NFR-04 | Reproducibility | All host inputs shall come from this repository. Device inputs (the AV test configuration, the stream configuration, and the scenario files) shall be bundled from the same files. |
| NFR-05 | Fail-fast | Invalid test configuration entries shall be reported before a device run starts, where the host can check them. |
| NFR-06 | Timeouts | Every test shall have a bounded run time derived from its stream length (the scenario watchdog and the host wait). |

### 2.3 Constraints and assumptions
- Target runtime: RDK device with GStreamer, the GstValidate library, and the platform's playbin sinks installed.
- Build host: CMake 3.18 or later, GStreamer and GstValidate development packages, FFmpeg, libfyaml, and GoogleTest. CMake still requires libcurl, but the binary does not use it: the host downloads the streams. Python 3 with PyYAML is needed by the host and the bundle script.
- Cross-compilation: the ARM SDK environment (`SDKTARGETSYSROOT`) must be sourced before the bundle is built.
- The Python host uses the RAFT framework (`python_raft`, `ut-raft`, `rdk_raft`), an external dependency pinned in `build_dependencies.sh` of the unified VTS repository.
- **The AV test configuration and the stream configuration are part of the bundle**, under `<install base>/av_test_configurations/`. The bundle script copies them from the repository. The host reads the same files from the repository to plan the run.
- Stream files are downloaded to the DUT by the host (RAFT `downloadToDevice`), from `AVModule.stream_download_path` plus each stream's relative path, into `AVModule.input_streams_path`. They are deleted after each test.
- Scenario files (`scenarios/*.scenario`) are part of the bundle and are installed under the install base, in the folder named by `AVModule.scenario_dir`.
- The device binary runs one test at a time.

---

## 3. Architecture overview

### 3.1 High-level design (HLD)

```mermaid
flowchart TB
    subgraph build["Build host"]
        cmake["CMake build<br/>(one platform source)"]
        bundle["arm-deps/make-device-bundle.py"]
        cfg_src[("config/platform.yaml")]
        av_src[("av_test_configurations/")]
        cmake --> bundle
        cfg_src --> bundle
        av_src --> bundle
    end

    subgraph host["Test host (Python RAFT, AV scope)"]
        raft["vts_l4_test.py<br/>VTSL4TestClass"]
        helper["vts_l4_helper.py<br/>VTSL4Helper"]
        setup["vts_l4_test_setup.yaml"]
        repo_tc[("av_test_configurations/<br/>(read for planning)")]
        setup --> raft
        repo_tc --> raft
        raft --> helper
    end

    subgraph device["RDK device: /opt/l4-rdk-audio-video"]
        runsh["run.sh"]
        ut["UT Core menu<br/>suites NormalPlayback ... MetadataPropagation"]
        run["runConfiguredTest(suite, name)"]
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
    helper -- "console (SSH)" --> runsh
    run -. "Run Summary (UT Core output)" .-> helper
```

| Layer | Runs on | Responsibility |
|---|---|---|
| Test configuration | Host and DUT | Defines each test's scenario and streams, and the operator-verdict switch |
| Stream configuration | Host and DUT | Defines stream files, expected length, and frame counts |
| Platform configuration | DUT | Platform identity, sinks, and verification keys |
| UT Core suites and tests | DUT | Registers the use-case suites and `Test1` to `TestN`; reports each result |
| Test configuration parser | DUT | Parses and checks the AV test and stream configuration |
| Scenario engine | DUT | Runs the scenario on the platform pipeline and decides pass or fail |
| Platform pipeline | DUT | Builds the playbin pipeline and sinks for one SoC |
| Verification | DUT | Attaches monitors; its issue count is part of the result |
| Orchestration | Host | Deploys the bundle, runs each test through the menu, answers the operator prompt, collects results |

## 4. Low-level design (LLD)

The low-level design is in a separate document: [L4 AV Low-Level Design](L4_AV_Low_Level_Design.md). Its sections are numbered from 1, for example LLD section 1.1.5 (scenario engine) and LLD section 1.2.1 (AV test configuration).

## 5. Extensibility and maintenance

### 5.1 What requires a code change

| Change | Files | Reason |
|---|---|---|
| New suite | `src/vts_audio_video.cpp`, `vts_l4_test.py` (`KNOWN_SUITES`) | Suites are registered at build time |
| New GstValidate action in a scenario | None. Scenario files only | GstValidate parses and runs the actions |
| New validator or metadata check | `src/vts_media_framework.cpp`, `src/vts_verification.cpp` | Current pass criteria are in LLD section 1.4.2 |
| New platform | `config/platform.yaml`, `CMakeLists.txt` | Each platform supplies its own pipeline |
| New platform configuration key | `include/vts_configuration.h`, `src/vts_configuration.cpp`, `config/platform.yaml` | Keys are read explicitly |

---

## 6. Performance and resource considerations
- **Timeouts.** The scenario watchdog is the stream length plus 120 s. The host estimates each test's wait from its streams, a 60 s margin, and 60 s per stream for the download. The download is not in the binary's watchdog.
- **Serial execution.** Tests run one after another on one device, each as a menu selection. The GstValidate runner is created once per process.
- **Memory.** Each stream creates and releases its own pipeline.
