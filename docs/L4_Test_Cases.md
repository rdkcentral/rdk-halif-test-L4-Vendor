# L4 Testcases

## Table of Contents

- [Overview](#overview)
- [AV Playback](#10-av-playback)
  - [Normal AV playback](#11-normal-av-playback)
  - [Audio only](#12-audio-only)
  - [Video only](#13-video-only)
- [Pause / Resume](#20-pause_resume)
  - [Audio and video combined](#21-audio--video-combined)
  - [Audio Only](#22-audio-only)
  - [Video Only](#23-video-only)
- [Trick mode](#30-trick-modes-fast-forward--rewind)
  - [Audio and video combined](#31-audio--video-combined)
  - [Audio Only](#32-audio-only)
  - [Video Only](#33-video-only)
- [Forward Seek](#40-forward-seek)
  - [Audio and video combined](#41-audio--video-combined)
  - [Audio Only](#42-audio-only)
  - [Video Only](#43-video-only)
- [Backward Seek](#50-backward-seek)
  - [Audio and video combined](#51-audio--video-combined)
  - [Audio Only](#52-audio-only)
  - [Video Only](#53-video-only)
- [Adaptive Bitrate (ABR) Streaming](#60-adaptive-bitrate-resolution-switching)
  - [Low-to-High Bitrate](#61-low-to-high-bitrate)
  - [High-to-Low Bitrate](#62-high-to-low-bitrate)
- [HDR Metadata Propagation](#70-metadata-propagation)
- [Validation-Methods](#validation-methods)
  - [Validation-Pre-Conditions](#validation-pre-conditions)
  - [Additional-validation-methods](#Additional-validation-methods)
- [Metrics to be validated](#metrics-to-be-validated)
  - [Metrics to be discussed with SKY Team](#metrics-to-be-discussed-with-sky-team)
- [Gst-validate-launcher Metrics being validated](#gst-validate-launcher-metrics-being-validated)

## Overview
This document defines a comprehensive media playback validation test cases for L4 with validation methods and metrics used for validation.

The objective of these test cases is to verify the correct functioning of the media pipeline, decoder functionality, rendering, audio/video synchronization, and playback stability across supported stream formats and codec combinations.
The current test coverage includes the following primary playback scenarios:

- Normal playback
- Pause and Resume
- Trick Modes
- Forward Seek
- Backward Seek
- Adaptive Bitrate (ABR) streaming
- HDR Metadata Propagation

###### Future Scope

The following areas are planned for future revisions to extend the L4 media playback test coverage:

- Audio Codec Switching / Track Switching
- Robustness and Error Handling
- Performance and Longevity
- Discontinuity Handling / Segment Transitions
- Pixel Format Coverage
- AV Synchronization
- Interlaced Signaling

This test plan is structured around primary use cases to ensure comprehensive validation of the media pipeline:

## 1.0 AV playback

### 1.1 Normal AV playback

**Purpose:**
Validate complete decoder lifecycle, buffer processing, callback handling, flush/EOS behavior, and A/V synchronization.

**Test case description:** Verify complete audio and video playback of the stream, covering decoder lifecycle, buffer flow, A/V synchronization, callback handling, and correct flush/EOS processing for the whole playback session.

**Expected behaviour:** Continuous playback from start to EOS, with successful caps negotiation and no decoder errors, stalls, or A/V drift.

| TC ID | Video Codec | Audio Codec | Validation caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_H264_AC3_1001 | H264 | AC3 | Video Caps: video/x-h264 alignment=au <br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)60/1,<br><br>Audio Caps:<br>audio/x-ac3<br>framed=(boolean)true,<br>rate=(int)48000,<br> channels=(int)6 | vts_h264_1080p_sdr_60.0f_BT709_yuv420p_8M_ac3_48k_6ch_512k_a1875_v3600_60sec.mp4 |
| VTS_L4_H265_EAC3_1001 | H265 | EAC3 | Video Caps: video/x-h265 alignment=au<>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)60/1,<br><br>Audio Caps:<br>audio/x-Eac3<br>framed=(boolean)true,<br>rate=(int)48000,<br> channels=(int)6 | vts_h265_1080i_sdr_60.0f_BT709_yuv420p_8M_eac3_48k_6ch_512k_a1875_v3599_60sec.mp4 |
| VTS_L4_MPEG2_AAC_1001 | MPEG | AAC | Video Caps: video/mpeg, mpegversion=(int)2, systemstream=(boolean)false,<br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)60/1,<br><br>Audio Caps:<br>audio/mpeg, mpegversion=(int)4<br>framed=(boolean)true,<br>rate=(int)48000,<br> channels=(int)6 | vts_mpeg2_1080p_sdr_60.0f_BT709_yuv420p_20M_aac_48k_6ch_256k_a2814_v3600_60sec.mp4 |
| VTS_L4_VP9_AAC_1001 | VP9 | AAC | Video Caps: video/x-VP9 alignment=au <br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)60/1,<br><br>Audio Caps:<br>audio/x-aac<br>framed=(boolean)true,<br>rate=(int)48000,<br> channels=(int)2 | vts_vp9_1080p_sdr_60.0f_BT709_yuv420p_15M_aac_48k_2ch_512k_a2814_v3600_60sec.mp4 |
| VTS_L4_AV1_AAC_1001 | AV1 | AAC | Video Caps: video/x-AV1 alignment=au <br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)30/1,<br><br>Audio Caps:<br>audio/x-aac<br>framed=(boolean)true,<br>rate=(int)48000,<br> channels=(int)2 | vts_av1_1080p_sdr_30.0f_BT709_yuv420p_10M_aac_48k_2ch_256k_a2814_v1800_60sec.mp4 |
| VTS_L4_H264_AC3_1001_01 | H264 | AC3 | Video Caps: video/x-H264 alignment=nal<br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)60/1,<br><br>Audio Caps:<br>audio/x-ac3<br>framed=(boolean)true,<br>rate=(int)48000,<br> channels=(int)6 | vts_h264_1080p_sdr_60.0f_BT709_yuv420p_8M_ac3_48k_6ch_512k_a1875_v3600_60sec.mp4 |
| VTS_L4_H265_EAC3_1001_01 | H265 | EAC3 | Video Caps: video/x-H265 alignment=nal<br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)60/1,<br><br>Audio Caps:<br>audio/x-eac3<br>framed=(boolean)true,<br>rate=(int)48000,<br> channels=(int)6 | vts_h265_1080i_sdr_60.0f_BT709_yuv420p_8M_eac3_48k_6ch_512k_a1875_v3599_60sec.mp4 |

### 1.2 Audio Only

**Purpose:**
Validate audio-only decoder lifecycle, buffer queueing, flush/EOS handling, and state transitions across multiple audio codecs and sample rates.

**Test case description:** Verify audio-only playback of the stream, covering decoder lifecycle, buffer flow, callback handling, and correct flush/EOS processing. Compressed audio is verified in passthrough mode where applicable.

**Expected behaviour:** Continuous audio playback from start to EOS, with no underruns or decoder errors.

| TC ID | Video Codec | Audio Codec | Validation caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_AAC_1201 | NA | AAC | Audio Caps:<br>audio/x-aac<br>framed=(boolean)true,<br>rate=(int)11025,<br> channels=(int)2 | vts_aac_11.025k_2ch_64k_a647_v0_60sec.mp4 |
| VTS_L4_AC3_1201 | NA | AC3 | Audio Caps:<br>audio/x-ac3<br>framed=(boolean)true,<br>rate=(int)32000,<br> channels=(int)2 | vts_ac3_32k_2ch_128k_a1250_v0_60sec.mp4 |
| VTS_L4_EAC3_1201 | NA | EAC3 | Audio Caps:<br>audio/x-eac3<br>framed=(boolean)true,<br>rate=(int)32000,<br> channels=(int)3 | vts_eac3_32k_3ch_128k_a1250_v0_60sec.mp4 |
| VTS_L4_EAC3_ATMOS_1201 | NA | EAC3 with Atmos | Audio Caps:<br>audio/x-eac3<br>framed=(boolean)true,<br>rate=(int)32000,<br> channels=(int)2 | vts_eac3_atmos_32k_2ch_128k_a1250_v0_60sec.mp4 |
| VTS_L4_PCM_1201 | NA | PCM | Audio Caps: audio/x-raw<br>framed=(boolean)true,<br>rate=(int)44100,<br> channels=(int)2 | vts_pcm_44.1k_2ch_a2584_v0_60sec.mp4 |
| VTS_L4_OPUS_1201 | NA | Opus | Audio Caps: audio/x-opus<br>framed=(boolean)true,<br>rate=(int)12000,<br> channels=(int)2 | vts_opus_12k_2ch_128k_a3001_v0_61sec.webm |
| VTS_L4_VORBIS_1201 | NA | Vorbis | Audio Caps: audio/x-vorbis<br>framed=(boolean)true,<br>rate=(int)44100,<br> channels=(int)2 | vts_vorbis_44.1k_2ch_128k_a2586_v0_61sec.webm |
| VTS_L4_FLAC_1201 | NA | FLAC | Audio Caps: audio/x-flac<br>framed=(boolean)true,<br>rate=(int)44100,<br> channels=(int)2 | vts_flac_44.1k_2ch_a575_v0_60sec.mp4 |
| VTS_L4_MP3_1201 | NA | MP3 | Audio Caps: audio/x-mp3<br>framed=(boolean)true,<br>rate=(int)16000,<br> channels=(int)2 | vts_mp3_16k_2ch_128k_a1669_v0_60sec.mp4 |

### 1.3 Video only

**Purpose:**
Validate video-only decode pipeline across various codecs, resolutions, and HDR modes without audio track dependencies.

**Test case description:** Verify video-only decoding of the stream, covering decoder initialization, buffer processing, timestamp continuity, flushing, EOS handling, and state transitions, without any audio dependency. HDR metadata is checked where the stream carries it.

**Expected behaviour:** Continuous video playback from start to EOS, with no audio track dependency and HDR metadata preserved where signalled.

| TC ID | Video Codec | Audio Codec | Validation caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_H264_1501 | H.264 | NA | Video Caps: video/x-h264<br>alignment=au<br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)60/1, | vts_h264_1080p_sdr_60.0f_BT709_yuv420p_12M_a0_v3600_60sec.mp4 |
| VTS_L4_HEVC_1501 | H.265 | NA | Video Caps: video/x-h265<br>alignment=au<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)24/1, | vts_h265_2160p_hdr10_24.0f_BT2020_yuv420p_25M_a0_v1440_60sec.mp4 |
| VTS_L4_HEVC_1502 | H.265 | NA | Video Caps: video/x-h265<br>alignment=au<br>width=(int)1920<br>height=(int)1080,<br>framerate=(fraction)60/1, | vts_h265_1080p_sdr_60.0f_BT709_yuv420p_5M_a0_v3600_60sec.mp4 |
| VTS_L4_VP9_1501 | VP9 | NA | Video Caps: video/x-vp9<br>alignment=au<br>width=(int)3840<br>height=(int)2160,<br>framerate=(fraction)60/1, | vts_vp9_2160p_sdr_60.0f_BT709_yuv420p_15M_a0_v3600_60sec.webm |
| VTS_L4_AV1_1501 | AV1 | NA | Video Caps: video/x-AV1<br>alignment=au<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)60/1, | vts_av1_2160p_hdr10_60.0f_BT2020_yuv420p_15M_a0_v3600_60sec.mp4 |

## 2.0 Pause_Resume

### 2.1 Audio + Video Combined

**Purpose:**
Validate the combined audio+video pause/resume pipeline for decoder continuity, frame flow, buffer management, callback reporting, and A/V sync during deliberate pause and resume transitions.

**Test case description:** Verify that combined audio and video playback can be paused and resumed, covering decoder continuity, frame flow, buffer management, callback reporting, and A/V synchronization across the pause and resume transitions. Interlace mode and HDR metadata are checked to remain unchanged where signalled.

**Expected behaviour:** Playback resumes from the paused position after the pause interval, with A/V synchronization maintained and stream properties unchanged.

| TC ID | Video Codec | Audio Codec | Validation caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_H264_AAC_7001 | H.264 (SDR, 8-bit 4:2:0) | AAC (6-ch) | Video Caps:<br>video/x-h264, alignment=au, stream-format=avc, width=1920, height=1080, framerate=(fraction)60/1<br><br>Audio Caps (bitstream):<br>audio/mpeg, mpegversion=4, stream-format=raw, rate=48000, channels=6<br><br>Audio Caps (decoded, audiosink pad):<br>audio/x-raw, format=F32LE, rate=48000, channels=6 | vts_h264_1080p_sdr_60.0f_BT709_yuv420p_20M_aac_48k_6ch_512k_a28126_v36000_600sec.mp4 |
| VTS_L4_H264_AC3_7001 | H.264 (1080i interlaced, SDR) | AC3 (5.1 layout, 6-ch) | Video Caps:<br>video/x-h264, alignment=au, interlace-mode=interleaved, width=1920, height=1080, framerate=(fraction)30000/1001<br><br>Audio Caps:<br>audio/x-ac3, rate=48000, channels=6 | vts_h264_1080i_sdr_29.97f_BT709_yuv420p_5M_ac3_48k_6ch_256k_a1875_v1797_60sec.mp4 |
| VTS_L4_H265_EAC3_7001 | H.265 (HEVC, HDR10, Main10) | EAC3 (5.1 layout, 6-ch) | Video Caps:<br>video/x-h265, profile=main10, colorimetry=bt2020-10, width=3840, height=2160, framerate=(fraction)60/1<br><br>Audio Caps:<br>audio/x-eac3, rate=48000, channels=6 | vts_h265_2160p_hdr10_60.0f_BT2020_yuv420p_18M_eac3_48k_6ch_512k_a18750_v36000_600sec.mp4 |
| VTS_L4_VP9_OPUS_7001 | VP9 (4K, SDR) | OPUS (8-ch) | Video Caps:<br>video/x-vp9, width=3840, height=2160, framerate=(fraction)60/1<br><br>Audio Caps:<br>audio/x-opus, rate=48000, channels=8 | vts_vp9_2160p_sdr_60.0f_BT2020_yuv420p_18M_opus_48k_8ch_256k_a30001_v36000_601sec.webm |
| VTS_L4_AV1_AC3_7001 | AV1 (4K, HLG) | AC3 (5.1 layout, 6-ch) | Video Caps:<br>video/x-av1, profile=0, colorimetry=bt2020-10, width=3840, height=2160, framerate=(fraction)60/1<br><br>Audio Caps:<br>audio/x-ac3, rate=48000, channels=6 | vts_av1_2160p_hlg_60.0f_BT2020_yuv420p_20M_ac3_48k_6ch_512k_a18750_v36000_600sec.mp4 |

### 2.2 Audio Only

**Purpose:**
Validate audio-only pause/resume playback for decoder lifecycle, EOS handling, sample continuity, underrun detection, and buffer stability while pausing and resuming playback.

**Test case description:** Verify that audio-only playback can be paused and resumed, covering decoder lifecycle, EOS handling, sample continuity, underrun detection, and buffer stability.

**Expected behaviour:** Audio playback resumes from the paused position after the pause interval, with no underruns or sample discontinuity.

| TC ID | Video Codec | Audio Codec | Validation caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_AAC_1301 | N/A | AAC (6-ch) | Audio Caps:<br>audio/mpeg, mpegversion=4, stream-format=raw, rate=48000, channels=6 | vts_aac_48k_6ch_512k_a28126_v36000_600sec.mp4 |
| VTS_L4_AC3_1301 | N/A | AC3 (5.1 layout, 6-ch) | Audio Caps:<br>audio/x-ac3, rate=48000, channels=6 | vts_ac3_48k_6ch_512k_a28126_v36000_600sec.mp4 |
| VTS_L4_EAC3_1301 | N/A | EAC3 (5.1 layout, 6-ch) | Audio Caps:<br>audio/x-eac3, rate=48000, channels=6 | vts_eac3_48k_6ch_512k_a28126_v36000_600sec.mp4 |

### 2.3 Video Only

**Purpose:**
Validate video-only pause/resume playback for decoder initialization, frame continuity, render order, buffer health, and playback stability without any audio dependency.

**Test case description:** Verify that video-only playback can be paused and resumed, covering decoder initialization, frame continuity, render order, buffer health, and playback stability, without any audio dependency. HDR metadata is checked to remain unchanged after resume where signalled.

**Expected behaviour:** Video playback resumes from the paused position after the pause interval, with frame continuity and HDR metadata unchanged where signalled.

| TC ID | Video Codec | Audio Codec | Validation caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_H264_1601 | H.264 (1080p, SDR) | N/A | Video Caps:<br>video/x-h264, alignment=au, stream-format=avc, width=1920, height=1080, framerate=(fraction)60/1 | vts_h264_1080p_sdr_60.0f_BT709_yuv420p_12M_a0_v3600_60sec.mp4 |
| VTS_L4_HEVC_1601 | H.265 (HEVC, 4K HDR10, Main10) | N/A | Video Caps:<br>video/x-h265, profile=main10, alignment=au, colorimetry=bt2020-10, width=3840, height=2160, framerate=(fraction)24/1 | vts_h265_2160p_hdr10_24.0f_BT2020_yuv420p_25M_a0_v1440_60sec.mp4 |
| VTS_L4_HEVC_1602 | H.265 (HEVC, 1080p, SDR) | N/A | Video Caps:<br>video/x-h265, alignment=au, stream-format=hvc1, width=1920, height=1080, framerate=(fraction)60/1 | vts_h265_1080p_sdr_60.0f_BT709_yuv420p_5M_a0_v3600_60sec.mp4 |
| VTS_L4_VP9_1601 | VP9 (4K, SDR) | N/A | Video Caps:<br>video/x-vp9, width=3840, height=2160, framerate=(fraction)60/1 | vts_vp9_2160p_sdr_60.0f_BT709_yuv420p_15M_a0_v3600_60sec.webm |
| VTS_L4_AV1_1601 | AV1 (4K, HDR10) | N/A | Video Caps:<br>video/x-av1, profile=0, colorimetry=bt2020-10, width=3840, height=2160, framerate=(fraction)60/1 | vts_av1_2160p_hdr10_60.0f_BT2020_yuv420p_15M_a0_v3600_60sec.mp4 |

## 3.0 Trick Modes (Fast-Forward & Rewind)

### 3.1 Audio + Video Combined

**Purpose:**
Validate the combined audio+video trick-mode pipeline for decoder continuity, frame flow, buffer management, callback reporting, and A/V sync during fast-forward and rewind playback.

**Test case description:** Verify combined audio and video playback in fast-forward and rewind modes, covering decoder continuity, frame flow, buffer management, callback reporting, and A/V synchronization during trick play.

**Expected behaviour:** Playback operates at the requested rate and returns correctly to normal playback.

| TC ID | Video Codec | Audio Codec | Validation caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_H264_AAC_7001_01 | H.264 | AAC | Video Caps:<br>video/x-h264<br>alignment=au<br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)60/1<br><br>Audio Caps:<br>audio/mpeg<br>mpegversion=(int)4<br>rate=(int)48000,<br>channels=(int)6 | vts_h264_1080p_sdr_60.0f_BT709_yuv420p_20M_aac_48k_6ch_512k_a28126_v36000_600sec.mp4 |
| VTS_L4_H264_AC3_7001_01 | H.264 | AC3 | Video Caps:<br>video/x-h264<br>alignment=au<br>interlace=true<br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)30000/1001<br><br>Audio Caps:<br>audio/x-ac3<br>rate=(int)48000,<br>channels=(int)6 | vts_h264_1080i_sdr_29.97f_BT709_yuv420p_5M_ac3_48k_6ch_256k_a1875_v1797_60sec.mp4 |
| VTS_L4_H265_EAC3_7001_01 | H.265 | EAC3 | Video Caps:<br>video/x-h265<br>alignment=au<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)60/1,<br>color-transfer=smpte2084<br><br>Audio Caps:<br>audio/x-eac3<br>rate=(int)48000,<br>channels=(int)6 | vts_h265_2160p_hdr10_60.0f_BT2020_yuv420p_18M_eac3_48k_6ch_512k_a18750_v36000_600sec.mp4 |
| VTS_L4_VP9_OPUS_7001_01 | VP9 | OPUS | Video Caps:<br>video/x-vp9<br>alignment=tu<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)60/1<br><br>Audio Caps:<br>audio/x-opus<br>rate=(int)48000,<br>channels=(int)8 | vts_vp9_2160p_sdr_60.0f_BT2020_yuv420p_18M_opus_48k_8ch_256k_a30001_v36000_601sec.webm |
| VTS_L4_AV1_AC3_7001_01 | AV1 | AC3 | Video Caps:<br>video/x-av1<br>alignment=tu<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)60/1,<br>color-transfer=hlg<br><br>Audio Caps:<br>audio/x-ac3<br>rate=(int)48000,<br>channels=(int)6 | vts_av1_2160p_hlg_60.0f_BT2020_yuv420p_20M_ac3_48k_6ch_512k_a18750_v36000_600sec.mp4 |

### 3.2 Audio Only

**Purpose:**
Validate audio-only trick-mode playback for decoder lifecycle, EOS handling, sample continuity, underrun detection, and buffer stability while switching between fast-forward and rewind.

**Test case description:** Verify audio-only playback in fast-forward and rewind modes, covering decoder lifecycle, EOS handling, sample continuity, underrun detection, and buffer stability while switching between trick modes.

**Expected behaviour:** Playback operates at the requested rate and returns correctly to normal playback.

| TC ID | Video Codec | Audio Codec | Validation caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_AAC_1301_01 | N/A | AAC | Audio Caps:<br>audio/mpeg<br>rate=(int)48000,<br>channels=(int)6 | vts_aac_48k_6ch_512k_a28126_v36000_600sec.mp4 |
| VTS_L4_AC3_1301_01 | N/A | AC3 | Audio Caps:<br>audio/x-ac3<br>rate=(int)48000,<br>channels=(int)6 | vts_ac3_48k_6ch_512k_a28126_v36000_600sec.mp4 |
| VTS_L4_EAC3_1301_01 | N/A | EAC3 | Audio Caps:<br>audio/x-eac3<br>rate=(int)48000,<br>channels=(int)6 | vts_eac3_48k_6ch_512k_a28126_v36000_600sec.mp4 |

### 3.3 Video Only

**Purpose:**
Validate video-only trick-mode playback for decoder initialization, frame continuity, render order, buffer health, flush/EOS handling, and reverse/forward playback stability without any audio dependency.

**Test case description:** Verify video-only playback in fast-forward and rewind modes, covering decoder initialization, frame continuity, render order, buffer health, flush/EOS handling, and playback stability, without any audio dependency.

**Expected behaviour:** Playback operates at the requested rate and returns correctly to normal playback.

| TC ID | Video Codec | Audio Codec | Validation caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_H264_1601_01 | H.264 | N/A | Video Caps:<br>video/x-h264<br>alignment=au<br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)60/1 | vts_h264_1080p_sdr_60.0f_BT709_yuv420p_12M_a0_v3600_60sec.mp4 |
| VTS_L4_HEVC_1601_01 | H.265 | N/A | Video Caps:<br>video/x-h265<br>alignment=au<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)24/1,<br>color-transfer=smpte2084 | vts_h265_2160p_hdr10_24.0f_BT2020_yuv420p_25M_a0_v1440_60sec.mp4 |
| VTS_L4_HEVC_1602_01 | H.265 | N/A | Video Caps:<br>video/x-h265<br>alignment=au<br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)60/1 | vts_h265_1080p_sdr_60.0f_BT709_yuv420p_5M_a0_v3600_60sec.mp4 |
| VTS_L4_VP9_1601_01 | VP9 | N/A | Video Caps:<br>video/x-vp9<br>alignment=tu<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)60/1 | vts_vp9_2160p_sdr_60.0f_BT709_yuv420p_15M_a0_v3600_60sec.webm |
| VTS_L4_AV1_1601_01 | AV1 | N/A | Video Caps:<br>video/x-av1<br>alignment=tu<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)60/1,<br>color-transfer=smpte2084 | vts_av1_2160p_hdr10_60.0f_BT2020_yuv420p_15M_a0_v3600_60sec.mp4 |

## 4.0 Forward seek

### 4.1 Audio + Video (combined)

**Purpose:**
Validate the combined audio+video forward seek pipeline for correct seek and flush event handling, accurate landing position, decoder continuity, frame flow, buffer management, callback reporting, and A/V sync after each forward seek, through to a single EOS.

**Test case description:** Verify that combined audio and video playback can seek forward, covering seek and flush event handling, landing position accuracy, decoder continuity, frame flow, buffer management, callback reporting, and A/V synchronization after each seek through to a single EOS. Interlace signalling and HDR metadata are checked to remain unchanged where present.

**Expected behaviour:** Playback resumes from the requested seek position within the accepted tolerance, with stream properties unchanged after the seek.

| TC ID | Video Codec | Audio Codec | Validation caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_H264_AAC_7001_02 | H.264 | AAC | **Video Caps:**<br>video/x-h264<br>alignment=au<br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)60/1<br><br>**Audio Caps:**<br>audio/mpeg<br>mpegversion=(int)4<br>rate=(int)48000,<br>channels=(int)6 | vts_h264_1080p_sdr_60.0f_BT709_yuv420p_20M_aac_48k_6ch_512k_a28126_v36000_600sec.mp4 |
| VTS_L4_H264_AC3_7001_02 | H.264 | AC3 | **Video Caps:**<br>video/x-h264<br>alignment=au<br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)30000/1001<br><br>**Audio Caps:**<br>audio/x-ac3<br>framed=(boolean)true,<br>rate=(int)48000,<br>channels=(int)6 | vts_h264_1080i_sdr_29.97f_BT709_yuv420p_5M_ac3_48k_6ch_256k_a1875_v1797_60sec.mp4 |
| VTS_L4_H265_EAC3_7001_02 | H.265 | EAC3 | **Video Caps:**<br>video/x-h265<br>alignment=au<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)60/1<br><br>**Audio Caps:**<br>audio/x-eac3<br>framed=(boolean)true,<br>rate=(int)48000,<br>channels=(int)6 | vts_h265_2160p_hdr10_60.0f_BT2020_yuv420p_18M_eac3_48k_6ch_512k_a18750_v36000_600sec.mp4 |
| VTS_L4_VP9_OPUS_7001_02 | VP9 | OPUS | **Video Caps:**<br>video/x-vp9<br>alignment=au<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)60/1<br><br>**Audio Caps:**<br>audio/x-opus<br>rate=(int)48000,<br>channels=(int)8 | vts_vp9_2160p_sdr_60.0f_BT2020_yuv420p_18M_opus_48k_8ch_256k_a30001_v36000_601sec.webm |
| VTS_L4_AV1_AC3_7001_02 | AV1 | AC3 | **Video Caps:**<br>video/x-av1<br>alignment=au<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)60/1<br><br>**Audio Caps:**<br>audio/x-ac3<br>framed=(boolean)true,<br>rate=(int)48000,<br>channels=(int)6 | vts_av1_2160p_hlg_60.0f_BT2020_yuv420p_20M_ac3_48k_6ch_512k_a18750_v36000_600sec.mp4 |

### 4.2 Audio only

**Purpose:**
Validate the audio-only forward seek pipeline for correct seek and flush event handling, accurate landing position, clean audio resumption (no dropout, glitch, pop or repeat), buffer continuity, and callback reporting after each forward seek, through to a single EOS.

**Test case description:** Verify that audio-only playback can seek forward, covering seek and flush event handling, landing position accuracy, clean audio resumption (no dropout, glitch, pop, or repeat), buffer continuity, and callback reporting through to a single EOS. Compressed audio is verified in passthrough mode where applicable.

**Expected behaviour:** Audio resumes from the requested seek position within the accepted tolerance, with clean audio output after the seek.

| TC ID | Video Codec | Audio Codec | Validation Caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_AAC_1301_02 | N/A | AAC | **Audio Caps:**<br>audio/mpeg<br>mpegversion=(int)4<br>rate=(int)48000,<br>channels=(int)6 | vts_aac_48k_6ch_512k_a28126_v36000_600sec.mp4 |
| VTS_L4_AC3_1301_02 | N/A | AC3 | **Audio Caps:**<br>audio/x-ac3<br>framed=(boolean)true,<br>rate=(int)48000,<br>channels=(int)6 | vts_ac3_48k_6ch_512k_a28126_v36000_600sec.mp4 |
| VTS_L4_EAC3_1301_02 | N/A | EAC3 | **Audio Caps:**<br>audio/x-eac3<br>framed=(boolean)true,<br>rate=(int)48000,<br>channels=(int)6 | vts_eac3_48k_6ch_512k_a28126_v36000_600sec.mp4 |

### 4.3 Video only

**Purpose:**
Validate the video-only forward seek pipeline for correct seek and flush event handling, accurate landing position (including non-keyframe targets), a clean first rendered frame, preserved HDR10/container behaviour where applicable, frame flow, buffer management, and callback reporting after each forward seek, through to a single EOS.

**Test case description:** Verify that video-only playback can seek forward, covering seek and flush event handling, landing position accuracy (including non-keyframe targets), a clean first rendered frame, frame flow, buffer management, and callback reporting through to a single EOS. HDR metadata and container behaviour are checked where applicable.

**Expected behaviour:** Playback resumes from the requested seek position within the accepted tolerance, with a clean first rendered frame.

| TC ID | Video Codec | Audio Codec | Validation Caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_H264_1601_02 | H.264 | N/A | **Video Caps:**<br>video/x-h264<br>alignment=au<br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)60/1 | vts_h264_1080p_sdr_60.0f_BT709_yuv420p_12M_a0_v3600_60sec.mp4 |
| VTS_L4_HEVC_1601_02 | H.265 | N/A | **Video Caps:**<br>video/x-h265<br>alignment=au<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)24/1 | vts_h265_2160p_hdr10_24.0f_BT2020_yuv420p_25M_a0_v1440_60sec.mp4 |
| VTS_L4_HEVC_1602_02 | H.265 | N/A | **Video Caps:**<br>video/x-h265<br>alignment=au<br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)60/1 | vts_h265_1080p_sdr_60.0f_BT709_yuv420p_5M_a0_v3600_60sec.mp4 |
| VTS_L4_VP9_1601_02 | VP9 | N/A | **Video Caps:**<br>video/x-vp9<br>alignment=au<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)60/1 | vts_vp9_2160p_sdr_60.0f_BT709_yuv420p_15M_a0_v3600_60sec.webm |
| VTS_L4_AV1_1601_02 | AV1 | N/A | **Video Caps:**<br>video/x-av1<br>alignment=au<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)60/1 | vts_av1_2160p_hdr10_60.0f_BT2020_yuv420p_15M_a0_v3600_60sec.mp4 |

## 5.0 Backward seek

### 5.1 Audio + Video (combined)

**Purpose:**
Validate the combined audio+video backward seek pipeline for correct seek and flush event handling, accurate landing position, decoder continuity, frame flow, buffer management, callback reporting, and A/V sync after each backward seek.

**Test case description:** Verify that combined audio and video playback can seek backward, covering seek and flush event handling, landing position accuracy, decoder continuity, frame flow, buffer management, callback reporting, and A/V synchronization after each seek.

**Expected behaviour:** Playback resumes from the requested seek position within the accepted tolerance, with A/V synchronization maintained after the seek.

| TC ID | Video Codec | Audio Codec | Validation Caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_H264_AAC_7001_03 | H.264 | AAC | **Video Caps:**<br>video/x-h264<br>alignment=au<br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)60/1<br><br>**Audio Caps:**<br>audio/mpeg<br>mpegversion=(int)4<br>rate=(int)48000,<br>channels=(int)6 | vts_h264_1080p_sdr_60.0f_BT709_yuv420p_20M_aac_48k_6ch_512k_a28126_v36000_600sec.mp4 |
| VTS_L4_H264_AC3_7001_03 | H.264 | AC3 | **Video Caps:**<br>video/x-h264<br>alignment=au<br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)30000/1001<br><br>**Audio Caps:**<br>audio/x-ac3<br>framed=(boolean)true,<br>rate=(int)48000,<br>channels=(int)6 | vts_h264_1080i_sdr_29.97f_BT709_yuv420p_5M_ac3_48k_6ch_256k_a1875_v1797_60sec.mp4 |
| VTS_L4_H265_EAC3_7001_03 | H.265 | EAC3 | **Video Caps:**<br>video/x-h265<br>alignment=au<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)60/1<br><br>**Audio Caps:**<br>audio/x-eac3<br>framed=(boolean)true,<br>rate=(int)48000,<br>channels=(int)6 | vts_h265_2160p_hdr10_60.0f_BT2020_yuv420p_18M_eac3_48k_6ch_512k_a18750_v36000_600sec.mp4 |
| VTS_L4_VP9_OPUS_7001_03 | VP9 | OPUS | **Video Caps:**<br>video/x-vp9<br>alignment=au<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)60/1<br><br>**Audio Caps:**<br>audio/x-opus<br>rate=(int)48000,<br>channels=(int)8 | vts_vp9_2160p_sdr_60.0f_BT2020_yuv420p_18M_opus_48k_8ch_256k_a30001_v36000_601sec.webm |
| VTS_L4_AV1_AC3_7001_03 | AV1 | AC3 | **Video Caps:**<br>video/x-av1<br>alignment=au<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)60/1<br><br>**Audio Caps:**<br>audio/x-ac3<br>framed=(boolean)true,<br>rate=(int)48000,<br>channels=(int)6 | vts_av1_2160p_hlg_60.0f_BT2020_yuv420p_20M_ac3_48k_6ch_512k_a18750_v36000_600sec.mp4 |

### 5.2 Audio only

**Purpose:**
Validate the audio-only backward seek pipeline for correct seek and flush event handling, accurate landing position, clean audio resumption (no dropout, glitch, pop or repeat), buffer continuity, and callback reporting after each backward seek, through to a single EOS.

**Test case description:** Verify that audio-only playback can seek backward, covering seek and flush event handling, landing position accuracy, clean audio resumption (no dropout, glitch, pop, or repeat), buffer continuity, and callback reporting through to a single EOS. Compressed audio is verified in passthrough mode where applicable.

**Expected behaviour:** Audio resumes from the requested seek position within the accepted tolerance, with clean audio output after the seek.

| TC ID | Video Codec | Audio Codec | Validation Caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_AAC_1301_03 | N/A | AAC | **Audio Caps:**<br>audio/mpeg<br>mpegversion=(int)4<br>rate=(int)48000,<br>channels=(int)6 | vts_aac_48k_6ch_512k_a28126_v36000_600sec.mp4 |
| VTS_L4_AC3_1301_03 | N/A | AC3 | **Audio Caps:**<br>audio/x-ac3<br>framed=(boolean)true,<br>rate=(int)48000,<br>channels=(int)6 | vts_ac3_48k_6ch_512k_a28126_v36000_600sec.mp4 |
| VTS_L4_EAC3_1301_03 | N/A | EAC3 | **Audio Caps:**<br>audio/x-eac3<br>framed=(boolean)true,<br>rate=(int)48000,<br>channels=(int)6 | vts_eac3_48k_6ch_512k_a28126_v36000_600sec.mp4 |

### 5.3 Video only

**Purpose:**
Validate the video-only backward seek pipeline for correct seek and flush event handling, accurate landing position (including non-keyframe targets), a clean first rendered frame, preserved HDR10/container behaviour where applicable, frame flow, buffer management, and callback reporting after each backward seek, through to a single EOS.

**Test case description:** Verify that video-only playback can seek backward, covering seek and flush event handling, landing position accuracy (including non-keyframe targets), a clean first rendered frame, frame flow, buffer management, and callback reporting through to a single EOS. HDR metadata and container behaviour are checked where applicable.

**Expected behaviour:** Playback resumes from the requested seek position within the accepted tolerance, with a clean first rendered frame and HDR metadata unchanged where signalled.

| TC ID | Video Codec | Audio Codec | Validation Caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_H264_1601_03 | H.264 | N/A | **Video Caps:**<br>video/x-h264<br>alignment=au<br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)60/1 | vts_h264_1080p_sdr_60.0f_BT709_yuv420p_12M_a0_v3600_60sec.mp4 |
| VTS_L4_HEVC_1601_03 | H.265 | N/A | **Video Caps:**<br>video/x-h265<br>alignment=au<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)24/1 | vts_h265_2160p_hdr10_24.0f_BT2020_yuv420p_25M_a0_v1440_60sec.mp4 |
| VTS_L4_HEVC_1602_03 | H.265 | N/A | **Video Caps:**<br>video/x-h265<br>alignment=au<br>width=(int)1920,<br>height=(int)1080,<br>framerate=(fraction)60/1 | vts_h265_1080p_sdr_60.0f_BT709_yuv420p_5M_a0_v3600_60sec.mp4 |
| VTS_L4_VP9_1601_03 | VP9 | N/A | **Video Caps:**<br>video/x-vp9<br>alignment=au<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)60/1 | vts_vp9_2160p_sdr_60.0f_BT709_yuv420p_15M_a0_v3600_60sec.webm |
| VTS_L4_AV1_1601_03 | AV1 | N/A | **Video Caps:**<br>video/x-av1<br>alignment=au<br>width=(int)3840,<br>height=(int)2160,<br>framerate=(fraction)60/1 | vts_av1_2160p_hdr10_60.0f_BT2020_yuv420p_15M_a0_v3600_60sec.mp4 |

## 6.0 Adaptive Bitrate Resolution Switching

### 6.1 Low-to-High Bitrate

**Purpose:**
Validate the decoder lifecycle, frame pacing, scheduling health, buffer stability, timestamp continuity, and A/V synchronization while the stream switches from lower to higher quality steps under improving network conditions.

**Test case description:** Verify adaptive bitrate resolution switching from lower to higher representations, covering decoder lifecycle, frame pacing, scheduling health, buffer stability, timestamp continuity, and A/V synchronization as the stream steps up under improving network conditions. HDR metadata and audio channel layout are checked to be preserved where applicable.

**Expected behaviour:** Resolution transitions occur successfully in ascending order through the adaptive ladder, and playback continues at the selected representation without corruption, buffer starvation, or A/V drift.

| TC ID | Video Codec | Audio Codec | Validation caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_H264_AAC_6001_01 | H264 | AAC | Video Caps: video/x-h264 alignment=au, width=(int)854, height=(int)480, framerate=(fraction)30/1<br>Video Caps: video/x-h264 alignment=au, width=(int)1280, height=(int)720, framerate=(fraction)30/1<br>Video Caps: video/x-h264 alignment=au, width=(int)1920, height=(int)1080, framerate=(fraction)30/1<br>Audio Caps: audio/mpeg, channels=(int)2, rate=(int)48000 | vts_h264_abr_multi_bitrate_sdr_BT709_yuv420p_aac_48k_2ch_256k_300sec.mp4 |
| VTS_L4_H265_EAC3_6001_01 | H265 | EAC3 | Video Caps: video/x-h265 alignment=au, width=(int)854, height=(int)480, framerate=(fraction)30/1, color-transfer=smpte2084<br>Video Caps: video/x-h265 alignment=au, width=(int)1280, height=(int)720, framerate=(fraction)30/1, color-transfer=smpte2084<br>Video Caps: video/x-h265 alignment=au, width=(int)1920, height=(int)1080, framerate=(fraction)30/1, color-transfer=smpte2084<br>Audio Caps: audio/x-eac3, channels=(int)6, rate=(int)48000 | vts_h265_abr_multi_bitrate_hdr10_BT2020_yuv420p_eac3_48k_6ch_512k_300sec.mp4 |
| VTS_L4_VP9_OPUS_6001_01 | VP9 | Opus | Video Caps: video/x-vp9 alignment=tu, width=(int)854, height=(int)480, framerate=(fraction)30/1<br>Video Caps: video/x-vp9 alignment=tu, width=(int)1280, height=(int)720, framerate=(fraction)30/1<br>Video Caps: video/x-vp9 alignment=tu, width=(int)1920, height=(int)1080, framerate=(fraction)30/1<br>Audio Caps: audio/x-opus, channels=(int)2, rate=(int)48000 | vts_vp9_abr_multi_bitrate_sdr_BT709_yuv420p_opus_48k_2ch_256k_300sec.webm |

### 6.2 High-to-Low Bitrate

**Purpose:**
Validate the decoder lifecycle, frame pacing, scheduling health, buffer stability, timestamp continuity, and A/V synchronization while the stream switches from higher to lower quality steps under degrading network conditions.

**Test case description:** Verify adaptive bitrate resolution switching from higher to lower representations, covering decoder lifecycle, frame pacing, scheduling health, buffer stability, timestamp continuity, and A/V synchronization as the stream steps down under degrading network conditions. HDR metadata and audio channel layout are checked to be preserved where applicable.

**Expected behaviour:** Resolution transitions occur successfully in descending order through the adaptive ladder, and playback continues at the selected representation without buffer stalls or A/V drift.

| TC ID | Video Codec | Audio Codec | Validation caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_H264_AAC_6002_02 | H264 | AAC | Video Caps: video/x-h264 alignment=au, width=(int)2560, height=(int)1440, framerate=(fraction)30/1<br>Video Caps: video/x-h264 alignment=au, width=(int)1920, height=(int)1080, framerate=(fraction)30/1<br>Video Caps: video/x-h264 alignment=au, width=(int)1280, height=(int)720, framerate=(fraction)30/1<br>Video Caps: video/x-h264 alignment=au, width=(int)854, height=(int)480, framerate=(fraction)30/1<br>Audio Caps: audio/mpeg, channels=(int)2, rate=(int)48000 | vts_h264_abr_multi_bitrate_2k_BT709_yuv420p_aac_48k_2ch_256k_300sec.mp4 |
| VTS_L4_H265_EAC3_6002_02 | H265 | EAC3 | Video Caps: video/x-h265 alignment=au, width=(int)2560, height=(int)1440, framerate=(fraction)30/1, color-transfer=smpte2084<br>Video Caps: video/x-h265 alignment=au, width=(int)1920, height=(int)1080, framerate=(fraction)30/1, color-transfer=smpte2084<br>Video Caps: video/x-h265 alignment=au, width=(int)1280, height=(int)720, framerate=(fraction)30/1, color-transfer=smpte2084<br>Video Caps: video/x-h265 alignment=au, width=(int)854, height=(int)480, framerate=(fraction)30/1, color-transfer=smpte2084<br>Audio Caps: audio/x-eac3, channels=(int)6, rate=(int)48000 | vts_h265_abr_multi_bitrate_2k_BT709_yuv420p_eac3_48k_6ch_512k_300sec.mp4 |

## 7.0 Metadata Propagation

**Purpose:**
Validate that the stream reports the correct DynamicRange and color metadata for each frame across HDR10, HDR10+, HLG, SDR, and Dolby Vision streams, and that the metadata matches the bitstream without fallback to the wrong mode.

**Test case description:** Verify that the stream reports the correct dynamic range and color metadata for every frame across the supported HDR, SDR, and Dolby Vision formats, and that the metadata matches the bitstream without falling back to another mode. Resolution, frame rate, pixel format, and metadata consistency across repeated plays are also checked.
- `VTS_L4_DVISION_2001`, additionally verify that the dual-layer enhancement is applied and its metadata is propagated correctly.

**Expected behaviour:** Dynamic range and color metadata remain as signalled by the stream for every frame, are identical across the whole playback and across repeated plays, and no frame reports incorrect metadata.

| TC ID | Video Codec | Audio Codec | Validation caps | Stream |
| --- | --- | --- | --- | --- |
| VTS_L4_HDR10_2001 | H.265 (HEVC, HDR10, Main10) | EAC3 (5.1 layout, 6-ch) | Video Caps:<br>video/x-h265, stream-format=hvc1, alignment=au, profile=main10, colorimetry=bt2020-10, width=3840, height=2160, framerate=(fraction)60/1<br><br>Audio Caps (bitstream):<br>audio/x-eac3, rate=48000, channels=6 | vts_h265_2160p_hdr10_60.0f_BT2020_yuv420p_60M_eac3_48k_6ch_512k_a1875_v3600_60sec.mp4 |
| VTS_L4_HDR10P_2001 | H.265 (HEVC, HDR10+ dynamic, Main10) | EAC3 (5.1 layout, 6-ch) | Video Caps:<br>video/x-h265, stream-format=hvc1, alignment=au, profile=main10, colorimetry=bt2020-10, width=3840, height=2160<br><br>Audio Caps (bitstream):<br>audio/x-eac3, rate=48000, channels=6<br><br>HDR10+ dynamic metadata (ST 2094-40): per frame, not a caps field. Check method to be confirmed on target build. | vts_h265_2160p_hdr10plus_60.0f_BT2020_yuv420p_60M_eac3_48k_6ch_512k_a1875_v3600_60sec.mp4 |
| VTS_L4_HLG_2001 | H.265 (HEVC, HLG, 4K) | AC3 (5.1 layout, 6-ch) | Video Caps:<br>video/x-h265, stream-format=hvc1, alignment=au, colorimetry=bt2020-10 (HLG transfer, ARIB STD-B67), width=3840, height=2160<br><br>Audio Caps (bitstream):<br>audio/x-ac3, channels=6, rate=48000 | vts_h265_2160p_hlg_60.0f_BT2020_yuv420p_60M_ac3_48k_6ch_512k_a1875_v3600_60sec.mp4 |
| VTS_L4_SDR_2001 | VP9 (4K, SDR) | OPUS (6-ch) | Video Caps:<br>video/x-vp9, width=3840, height=2160, framerate=(fraction)60/1, colorimetry as per stream name<br><br>Audio Caps (bitstream):<br>audio/x-opus, channels=6, rate=48000 | vts_vp9_2160p_sdr_60.0f_BT2020_yuv420p_20M_opus_48k_6ch_512k_a3001_v3600_61sec.webm |
| VTS_L4_DVISION_2001 | H.265 (Dolby Vision, dual-layer) | EAC3 (5.1 layout, 6-ch) | Video Caps:<br>video/x-h265, stream-format=hvc1, alignment=au, colorimetry=bt2020-10, width=3840, height=2160 (base layer), mastering-display-info (if signalled), content-light-level (if signalled), Dolby Vision profile (to be confirmed by the team)<br><br>Audio Caps (bitstream):<br>audio/x-eac3, rate=48000, channels=6 | vts_h265_2160p_dolby_vision_60.0f_BT2020_yuv420p_20M_eac3_48k_6ch_512k_a3001_v3600_61sec.mp4 |
| VTS_L4_META_FIELDS_2001 | H.265 (HEVC, HDR10, Main10) | EAC3 (5.1 layout, 6-ch) | Video Caps:<br>video/x-h265, stream-format=hvc1, alignment=au, profile=main10, colorimetry=bt2020-10, width=3840, height=2160, framerate=(fraction)60/1<br><br>Audio Caps (bitstream):<br>audio/x-eac3, rate=48000, channels=6 | vts_h265_2160p_hdr10_60.0f_BT2020_yuv420p_60M_eac3_48k_6ch_512k_a1875_v3600_60sec.mp4 |
| VTS_L4_META_CONSISTENCY_2001 | H.265 (HEVC, HDR10, Main10) | EAC3 (5.1 layout, 6-ch) | Video Caps:<br>video/x-h265, stream-format=hvc1, alignment=au, profile=main10, colorimetry=bt2020-10, width=3840, height=2160, framerate=(fraction)60/1<br><br>Audio Caps (bitstream):<br>audio/x-eac3, rate=48000, channels=6 | vts_h265_2160p_hdr10_60.0f_BT2020_yuv420p_60M_eac3_48k_6ch_512k_a1875_v3600_60sec.mp4 |

## Validation Methods
**Validation Tool: gst-validate-1.0**

### Validation Pre-Conditions

#### Common Pass Criteria
The following criteria apply to all test cases unless explicitly stated otherwise:

1. No GST_MESSAGE_ERROR is reported during test execution
2. The requested operation completes successfully.
3. The pipeline reaches and maintains the expected state.
4. Playback continues without pipeline errors, decoder errors, or PTS-related errors.
5. Proper AV synchronization is maintained where audio and video streams are present.
6. Frame drops remain within the acceptable threshold defined for the platform.

#### Normal Playback

1. Start playback of the stream.
2. Monitor pipeline state transitions and playback progression.
3. Monitor that the expected GST_MESSAGE events are received during playback completion and EOS handling.
4. Verify successful first-frame rendering and ensure no buffer underrun occurs.
5. Check for video frame freeze.
6. Ensure no unintended audio silence is observed during playback.

#### Pause Resume

1. Start playback of the stream.
2. Play for 30 seconds, then pause.
3. Check that the pipeline transitions from PLAYING to PAUSED.
4. Check that no video or audio is rendered while paused.
5. Wait 5 seconds, then resume.
6. Check that the pipeline transitions from PAUSED to PLAYING upon resume without pipeline errors.
7. Check playback continues from the paused position.

#### Trick Modes (Fast-Forward & Rewind)

1. Start playback of the stream.
2. Trigger fast-forward and rewind playback (for example, 0.5x, 2x, -2x, and -4x).
3. Verify that the requested playback rate is applied successfully.
4. Ensure there is correct transition back to normal playback (1x) after the FF/RW transitions.

#### Forward and Backward Seek

1. Start playback of the stream.
2. Ensure Seek request is accepted successfully.
3. Ensure the playback position moves to the requested target timestamp within the acceptable tolerance.
4. Check that all applicable seek-related events are handled correctly and playback resumes from the expected position.

#### Adaptive Bitrate (ABR) Resolution Switching

1. Start playback of the stream.
2. Switch between lower and higher bitrate representations and verify the corresponding resolution changes.
3. Confirm the negotiated caps transition in sequence and ensure each step is reached before the next one begins.
4. Confirm the stream remains in the playing state while the output resumes on the expected resolution.

#### Metadata Propagation

1. Start playback of the stream.
2. Verify that video properties (resolution, frame rate, pixel format) match the expected stream characteristics.
3. Verify that audio properties (codec, channel count, sample rate) match the expected stream characteristics.
4. Check that the HDR mode and colour primaries stay the same from the first frame to the end.
5. Ensure metadata remains unchanged throughout playback (mastering-display-info, content-light-level).

### Additional validation methods
| TC ID | Validation method |
|---|---|
|VTS_L4_HEVC_1501 | Verify negotiated caps contain HDR-specific signalling (e.g. colorimetry=bt2020-*, transfer=smpte2084, mastering-display-info, content-light-level where present). |
|VTS_L4_AV1_1501  | Verify negotiated caps contain HDR-specific signalling (e.g. colorimetry=bt2020-*, HDR transfer characteristics, HDR metadata fields where present). |
|VTS_L4_AV1_1601_02 | After each seek, verify negotiated video sink caps retain HDR signalling (colorimetry, transfer characteristics, mastering-display-info, content-light-level) and do not renegotiate to SDR values.|
|VTS_L4_AV1_1601_03 | After each seek, verify negotiated video sink caps retain HDR signalling (colorimetry, transfer characteristics, mastering-display-info, content-light-level) and do not renegotiate to SDR values.|
|VTS_L4_HDR10P_2001| Verify HDR10+ dynamic metadata is present in the stream and remains available throughout playback.|
|VTS_L4_HLG_2001 | Verify negotiated caps indicate HLG signalling (transfer=arib-std-b67) and BT.2020 colour primaries throughout playback.|
|VTS_L4_SDR_2001 | Verify negotiated caps indicate SDR signalling and no HDR-specific metadata is present.|
|VTS_L4_DVISION_2001 | Verify Dolby Vision stream/profile signalling is detected consistently throughout playback. Verify BT.2020 colour primaries where applicable.|
|VTS_L4_META_CONSISTENCY_2001 | Play the stream from start to end 10 times, record HDR mode and colour primaries for every frame, and compare the records to verify consistency within and across all 10 plays. |

## Metrics to be validated
**Purpose:**
Provide a standardized set of metrics and validation parameters used to assess media pipeline health, decoder performance, playback quality, A/V synchronization, HDR behavior, buffering stability, and hardware acceleration across all L4 playback test cases.

| Category | Metric / Parameter | Type | Threshold / Value | Purpose |
| --- | --- | --- | --- | --- |
| Buffering | underflow | Generic / SoC | 0 occurrences during normal controlled playback | Indicates that a pipeline component ran out of data required for continuous playback. Generic event that may be further classified as audio/video underflow. |
| Audio Quality | silence | SoC | 0 unexpected occurrences; duration threshold configurable (e.g. >100 ms) | Detects unexpected absence of audible audio samples while playback is expected to contain audio. |
| Decoder | decode_error | Generic / SoC | 0 unrecovered/fatal errors | Indicates that the decoder failed to correctly decode an input frame/access unit. |
| Timing | pts_error | Generic | 0 unexpected occurrences | Detects missing, invalid, non-monotonic, or discontinuous timestamps. |
| Startup | first_frame_presented | SoC | Required; startup time measured against requirement (e.g. <2 s) | Marks successful presentation of the first decoded video frame. |
| Pipeline | state_changed | Generic | Expected transitions completed within configured timeout | Tracks pipeline lifecycle transitions such as NULL→READY→PAUSED→PLAYING. |
| Video Quality | video_frame_drop | Generic / SoC | Nominal: 0 desirable; acceptance threshold e.g. <0.1% | Counts frames dropped due to decode, scheduling, rendering, or QoS constraints. |
| Video Quality | video_frame_freeze | SoC | 0 unexpected freezes | Detects periods where displayed video stops updating while playback continues. |
| Audio Quality | audio_gap | SoC | 0 unexpected gaps; duration tolerance configurable | Detects interruption to continuous audio playback. |
| FRC / Display | frc_frame_drop | SoC | 0 unexpected drops | Counts frames dropped by frame-rate conversion/display processing. |
| Video Quality | video_frame_duplicate | Generic / SoC | 0 unexpected | Detects repeated frames that may cause visible judder. |
| Video Timing | video_frame_late | Generic | 0 desirable | Frame arrived too late for intended presentation time. |
| Video Timing | video_discontinuity | Generic | 0 unexpected | Detects abnormal discontinuity in video timeline. |
| Video Quality | corrupted_frame | SoC | 0 | Detects visually corrupted decoded/rendered frames. |
| Audio Timing | audio_discontinuity | Generic | 0 unexpected | Detects audio timestamp/sample discontinuities. |
| A/V Sync | av_sync_error | SoC | Product-specific (e.g. ±80 ms) | Detects audio/video synchronization outside acceptance limits. |
| QoS | qos_event | Generic | Monitor/count | Captures GStreamer QoS events for diagnosis and correlation. |
| Startup | time_to_first_frame | Generic | Product-specific (e.g. <2 s) | Quantitative startup performance measurement. |
| Hardware | hardware_decode_active | SoC | TRUE | Ensures hardware decoder is being used. |
| Hardware | dmabuf_active | SoC | Required where zero-copy is expected | Verifies DMABUF/zero-copy video path. |
| HDR Detection | hdr_format_detected | Generic | Must match source (HDR10 / HDR10+ / HLG / Dolby Vision) | Verifies correct HDR format detection. |
| HDR Output | hdr_output_mode | SoC | Must match expected HDR mode | Verifies display switches to correct HDR mode. |
| Video Format | output_bit_depth | Generic / SoC | Expected 10-bit for applicable HDR formats | Prevents unintended 10-bit → 8-bit conversion. |
| Video Format | output_pixel_format | Generic / SoC | Expected format (e.g. P010) | Verifies decoder/display HDR buffer format. |

### Metrics to be discussed with SKY Team

| Category | Metric / Parameter | Type | Is currently available in RDK |
| --- | --- | --- |---|
| Buffering | underflow | Generic / SoC | Yes |
| Audio Quality | silence | SoC | No |
| Decoder | decode_error | Generic / SoC | Yes |
| Startup | first_frame_presented | SoC | Yes |
| Video Quality | video_frame_drop | Generic / SoC | Yes |
| Video Quality | video_frame_freeze | SoC | No |
| Audio Quality | audio_gap | SoC | No |
| FRC / Display | frc_frame_drop | SoC | No | 
| Video Quality | video_frame_duplicate | Generic / SoC | No |
| Video Quality | corrupted_frame | SoC | No |
| A/V Sync | av_sync_error | SoC | No |
| Hardware | hardware_decode_active | SoC | No |
| Hardware | dmabuf_active | SoC | No |
| HDR Output | hdr_output_mode | SoC | No |
| Video Format | output_bit_depth | Generic / SoC | No |
| Video Format | output_pixel_format | Generic / SoC | No |

## Gst-validate-launcher Metrics being validated

**Purpose:**
Define the common validation metrics, protocol checks, runtime monitors, and compliance criteria used to assess media pipeline correctness, playback stability, event sequencing, buffer handling, caps negotiation, error reporting, seeking behavior, timing accuracy, and overall framework compliance across all L4 playback test scenarios.

| Category | Metric/Parameter | Type | Generic / SoC Dependent | Threshold/Value | Purpose |
| --- | --- | --- | --- | --- | --- |
| Buffers | Buffer received before segment | Automatic: pad monitor | Generic | 0 violations in applicable push-mode flow | Verify segment setup precedes data |
| Buffers | Buffer outside segment range | Automatic: pad monitor | Generic | No unexplained violations; encoded seek preroll may be legitimate | Detect data outside the intended playback range |
| Buffers | Missing expected DISCONT flag | Automatic where applicable | Generic | Expected discontinuities correctly marked | Verify discontinuity signaling |
| Buffers | Buffer received after EOS | Automatic: pad monitor | Generic | 0 violations before stream reset | Verify end-of-stream protocol |
| Caps | Required caps fields and field types | Automatic: pad monitor | Generic | Recognized media caps contain required fields with valid types | Detect malformed format descriptions |
| Caps | Caps propagation and downstream restriction proxying | Automatic where applicable | Generic | Preserve applicable fields and respect downstream restrictions | Detect element negotiation-contract violations |
| Error Reporting | GST_FLOW_ERROR without bus error | Automatic: pad monitor | Generic | Every applicable flow error accompanied by an error message | Verify error-reporting contract |
| Events | Segment propagation and equivalence | Automatic where applicable | Generic | Applicable segment forwarded correctly | Verify playback timeline propagation |
| Events | Serialized-event order and placement | Automatic where applicable | Generic | Events preserve required ordering relative to events/buffers | Detect stream-ordering defects |
| Events | Unexpected flush sequencing | Automatic where applicable | Generic | Valid flush-start/flush-stop sequence | Detect incorrect stream reset behavior |
| Flow Control | Incorrect flow-return propagation | Automatic where applicable | Generic | Return/combination agrees with downstream flow result | Detect hidden downstream failures |
| Lifecycle | state_changed / requested state completion | Scenario/action check | Generic | Requested state reached successfully within action timeout | Verify exercised state transitions |
| Negotiation | Missing required plugins / negotiation failure | Automatic: runtime reporting | Generic | Required plugins available; no unexpected not-negotiated error | Verify pipeline can operate with selected elements |
| Runtime | Errors posted on bus | Automatic: monitor | Generic | 0 unexpected GST_MESSAGE_ERROR | Detect errors reported by elements, including decode errors |
| Runtime | Warnings posted on bus | Automatic: monitor | Generic | Review all unexpected GST_MESSAGE_WARNING; failure policy configurable | Identify reported nonfatal problems |
| Seeking | Seek handling, resulting segment and position | Scenario plus monitors | Generic | Accepted seek produces expected result; accuracy/tolerance depends on action | Verify exercised seek operations |
| Timeline | Queried position versus duration/segment | Scenario/query check | Generic | Position consistent with known duration and expected segment | Detect incorrect position reporting |
| Timing | Output timestamp outside received input range | Automatic where applicable | Generic | Output timestamps within the permitted input-derived range | Detect timestamp propagation defects |
