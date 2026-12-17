# Driver Metric Coverage: Sky Platform Metrics against PRCTL

Status: draft for discussion with the Sky platform team. Reflects the agreed points from the Sky platform review.

Scope: the 16 platform-specific metrics in the Sky platform team table, updated with the agreed points. Table 1 is the mapping. Table 2 is our proposal for the metrics PRCTL does not cover.

Source of the PRCTL counters: `gstreamerTestApp.c` (Realtek player app). The counter structs are defined in headers that are not in that file, so each PRCTL field meaning is inferred from its name and must be confirmed by the Sky platform team.

## Table 1. Proposed metrics mapped to platform and PRCTL

| Proposed metrics | Available in platform (Sky) | If not supported, PRCTL | What requirement covers | Approach taken |
|---|---|---|---|---|
| underflow (video and audio reported as separate counts) | Yes | Video: `Qunderflow`, `gapUnderflow`, `underruns`. Audio: `underrunCount`. Definitions to confirm. | Buffering: underflow per sink (agreed point 1) | westerossink underflow event for video, audio sink underflow event for audio. PRCTL is a cross-check. |
| silence | No | None | None | Withdrawn. Decoded silence is out of scope (see section 12 of `SoC_Metric_Requirements.md`). |
| decode_error | Yes | `decodeErrorCount` ("Aamp" label) | Decoder: decode errors | westerossink decode-error event. PRCTL is a cross-check. |
| first_frame_presented | Yes | None | Startup | westerossink `first-video-frame-callback` signal. |
| video_frame_drop (sync and display drops) and video_decode_drop (decoder drops, new) | Yes (video_frame_drop) | Sync and display: `framesQDropped`, `framesPTSLateDropped`, `framesSyncFreeDropped`, summed. Decoder drops: none. | Video quality: drops by cause (agreed point 3) | Sync and display: PRCTL path. |
| video_frame_freeze | No | None | Video quality: freeze (R2-01) | Not covered by PRCTL. Proposal P-02. |
| audio_gap (count, with duration where provided) | No | Output `underrunCount`, `underrunTime`, `minUnderrunTime`, `maxUnderrunTime` | Audio quality: count of underflow or discontinuity events, duration where provided (agreed point 5) | PRCTL path for count and time. Audio sink event is a cross-check. |
| frc_frame_drop | No | `framesFRC` counts conversions only | Withdrawn (agreed point 6) | Withdrawn. Derive FRC drops from display frames, presented frames and repeats. Sky asked what question the metric answers. |
| video_frame_repeat (replaces video_frame_duplicate) | No | `framesRepeats`, `maxConsecRepeats` | Video quality: repeat (agreed points 4 and 7). Hidden superframe frames are not counted. | PRCTL path. Realtek and Amlogic map their existing repeat counts. |
| corrupted_frame | No | `decodeErrorCount` as a proxy only | Video quality: corrupted frames | Partial. Proxy only until the definition is confirmed. Proposal P-09. |
| av_sync_error | No | None | A/V sync: measured offset outside ±X ms for N consecutive frames. Cadence adjustments are not errors (agreed point 8). X and N are open. | Not covered by PRCTL. Proposal P-03. Engine corrections are reported separately as `sync_adjustments` (information only, not an error). |
| video_decoder_path (replaces hardware_decode_active) | No | None | Hardware: `hardware`, `software` or `none` (agreed point 9) | Not covered by PRCTL. Proposal P-04. |
| output_buffer_memory (replaces dmabuf_active) | No | None | Hardware: `mmap`, `dmabuf` or `surface`, plus buffer count. No file descriptors (agreed point 10). | Not covered by PRCTL. Proposal P-05. |
| hdr_output_mode | No | None | HDR output | Not covered by PRCTL. Proposal P-06. |
| output_bit_depth | No | None | Video format | Not covered by PRCTL. Proposal P-07. |
| output_pixel_format | No | None | Video format | Not covered by PRCTL. Proposal P-08. |

## Table 2. Proposal for metrics not covered by PRCTL

Each proposal is a westerossink change, not a PRCTL change. The Sky platform team must confirm the channel, the name and the definition. The rules from the SoC requirement document apply: a missing field means "not supported", never zero, and counters never decrease within a run.

| ID | Metric (Sky) | Proposed channel | Proposed name | Definition and trigger | Unit | Ask to the Sky platform team |
|---|---|---|---|---|---|---|
| P-02 | video_frame_freeze | Bus message `westeros-metric` (R2-01) | `metric = video_frame_freeze`, `pts`, `duration` | The same picture is shown for longer than the freeze threshold. `pts` is the start, `duration` is the length. | ms | Agree the freeze threshold (no value is agreed yet). Confirm the platform can detect a freeze. |
| P-03 | av_sync_error | Bus message `westeros-metric` (R2-04) | `metric = av_sync_error`, `pts`, `value` | The audio-video offset is outside ±X ms for N consecutive frames. A cadence adjustment is not an error. | ms, signed | Agree X and N. Confirm which clock the offset is measured against. Confirm whether the offset can be exposed. |
| P-04 | hardware_decode_active (replaced by video_decoder_path) | Property `stats` (R1-04) | `stats.video_decoder_path` | `hardware`, `software` or `none`: the decoder allocated to this pipeline. | string | Confirm the value per backend. Confirm it is known after the first frame. |
| P-05 | dmabuf_active (replaced by output_buffer_memory) | Property `stats` (R1-05) | `stats.output_buffer_memory`, `stats.output_buffer_count` | `mmap`, `dmabuf` or `surface`, and the number of output buffers. File descriptors are not reported. | string, uint | Confirm the mode for normal and protected streams. |
| P-06 | hdr_output_mode | Property `stats` (R1-06) | `stats.hdr_output_mode` | `sdr`, `hdr10`, `hlg` or `dolby_vision`: the mode sent to the display, not the input format. | string | Confirm which modes each platform supports. |
| P-07 | output_bit_depth | Property `stats` (R1-07) | `stats.output_bit_depth` | Bit depth of the frames sent to the display: 8, 10 or 12. | uint | Confirm the value per platform. |
| P-08 | output_pixel_format | Property `stats` (R1-08) | `stats.output_pixel_format` | GStreamer format name of the output frames, for example `NV12` or `P010_10LE`. | string | Confirm the value per platform. |
| P-09 | corrupted_frame | Property `stats` (R1-03), optional bus message (R2-05) | `stats.corrupted`, optional `metric = corrupted_frame` | Count of decoded frames flagged corrupt by the decoder. The per-frame message is sent only where the frame position is known. | uint, 0 | Confirm whether Broadcom's count (decode errors plus display errors) is the same as corrupted frames. Provide a count on v4l2, which has no query today. |

## Table 3. E2E test proposal using our test app and custom streams

Our test app is the L4 suite: playbin fed by appsrc through the `vts://` source. The streams are generated with `ffmpeg` and their frame counts, durations and PTS are checked with `ffprobe` before each run, so the expected values are known. Each case runs three times on each platform.

Base clip used where a case says "base clip" (1920x1080, 24 fps, 10 s, with a 1 kHz tone so audio is present):

```
ffmpeg -f lavfi -i testsrc2=size=1920x1080:rate=24 -f lavfi -i sine=frequency=1000:duration=10 -t 10 -c:v libx264 -pix_fmt yuv420p -c:a aac e2e_base_24fps.mp4
```

| ID | Purpose | Custom stream (how it is made) | Steps in our test app | Expected result | Table 1 metric | Needed before it can run |
|---|---|---|---|---|---|---|
| E2E-01 | Frame accounting | Base clip, video only | Play to EOS with no pause or seek. Read the counters at EOS. | Displayed + repeated + sync drops = source frames, within ±2 | video_frame_drop, video_frame_repeat | Sky confirms the PRCTL definitions, including whether displayed includes repeats (ask 1) |
| E2E-02 | Video freeze | Motion 5 s, still image 3 s, motion 5 s, joined with `ffmpeg -f concat` | Play to EOS. Read the freeze events. | One freeze starting at 5.0 s, lasting 3.0 s, within ±200 ms. A motion-only clip reports none. | video_frame_freeze (P-02) | Freeze events from the platform, and an agreed threshold (ask 5) |
| E2E-03 | A/V sync offset | Base clip, and a copy with audio delayed: `ffmpeg -i e2e_base_24fps.mp4 -itsoffset 0.1 -i e2e_base_24fps.mp4 -map 0:v -map 1:a -c copy e2e_av_offset_100ms.mp4` | Play each clip to EOS. Read the offset. | +100 ms ±10 ms on the offset clip, 0 ±10 ms on the base clip | av_sync_error (P-03) | Offset exposed by the platform, and X and N agreed (ask 4) |
| E2E-04 | Sync cadence | 24 fps clip and 60 fps clip, both made from the base clip source | Play both on a 60 Hz display. Read the sync adjustments. | 24 fps shows cadence adjustments, reported as `sync_adjustments` and not as errors. 60 fps shows none. | sync_adjustments (derived), av_sync_error must stay clear | Sync counters confirmed (ask 1) |
| E2E-05 | Decoder path | Base clip, default configuration | Play the clip. Read the decoder path. | `hardware` | video_decoder_path (P-04) | Platform reports the decoder path (ask 6) |
| E2E-06 | Output buffer memory | Base clip for the normal case. A protected stream, if the platform has one | Play each stream. Read the buffer memory type. | `mmap` or `surface` for the normal clip, `dmabuf` for the protected stream | output_buffer_memory (P-05) | Platform reports the buffer memory (ask 6) |
| E2E-07 | Corrupted frames | Base clip copy with bytes changed inside one GOP. Record the byte range, then map it to frame numbers with `ffprobe -show_packets` | Play the clean and corrupted copies. Read the corrupted count. | 0 on the clean clip. Above 0 inside the recorded frame range on the corrupted clip. | corrupted_frame (P-09) | True corrupted count (ask 7) |
| E2E-08 | HDR and output format | HDR10 clip: `-pix_fmt yuv420p10le -color_primaries bt2020 -color_trc smpte2084 -colorspace bt2020nc`. SDR clip: `-pix_fmt yuv420p` | Play each clip. Read the HDR mode, bit depth and pixel format. | HDR10: `hdr10`, 10-bit, a 10-bit format. SDR: `sdr`, 8-bit, an 8-bit format. Both match `ffprobe`. | hdr_output_mode (P-06), output_bit_depth (P-07), output_pixel_format (P-08) | Platform reports the three values (ask 6) |
| E2E-09 | First and last PTS | Base clip. Its first PTS and duration are read with `ffprobe` | Play to EOS. Read the first presented frame and the last rendered PTS. | First frame within one frame of the first PTS. Last rendered PTS at least the duration minus one frame. | first_frame_presented (existing signal). Last rendered PTS is not available. | First-frame signal fixed (F-02 in `SoC_Metric_Requirements.md`) and a last-PTS value from the platform |

## Summary

- **Covered by PRCTL or existing westerossink events:** underflow, decode_error, video_frame_drop (sync and display), audio_gap, video_frame_repeat.
- **Derived in the test:** sync_adjustments (information only).
- **Partial:** corrupted_frame.
- **Withdrawn:** silence, frc_frame_drop.
- **Not covered by PRCTL:** first_frame_presented (westerossink signal exists), video_decode_drop, video_frame_freeze, av_sync_error, video_decoder_path, output_buffer_memory, hdr_output_mode, output_bit_depth, output_pixel_format.

## Questions for the Sky platform team

1. Confirm the meaning of `Qunderflow`, `gapUnderflow` and `underruns`, and whether `underrunCount` is the audio-sink count.
2. Provide a decoder discard count and a decoded frame count (video_decode_drop).
3. Confirm what `decodeErrorCount` counts, and whether it can stand in for corrupted frames.
4. Provide an audio-video offset (av_sync_error), and agree X and N.
5. Provide freeze events (video_frame_freeze), and agree the threshold.
6. Provide decoder path, output buffer memory, HDR mode, bit depth and pixel format per channel.
7. Provide a true corrupted-frame count.
