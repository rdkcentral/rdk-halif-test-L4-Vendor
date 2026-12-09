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

/** @file vts_verification.h
 * @brief Declares audio and video stream detection for media files.
 */
#ifndef VTS_VERIFICATION_H
#define VTS_VERIFICATION_H

#include "vts_configuration.h"
#include <gst/gst.h>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

/** Audio and video stream presence, and the first video stream's codec and size, of a media file. */
struct DetectedVideoInfo {
    /** True when the file contains at least one audio stream. */
    bool hasAudio = false;
    /** True when the file contains at least one video stream. */
    bool hasVideo = false;
    /** GStreamer encoded caps name of the first video stream; empty when the codec is unsupported. */
    std::string capsName;
    /** Coded width of the first video stream in pixels. */
    int width = 0;
    /** Coded height of the first video stream in pixels. */
    int height = 0;
    /** Frame rate numerator of the first video stream. */
    int frameRateNumerator = 0;
    /** Frame rate denominator of the first video stream. */
    int frameRateDenominator = 1;
    /** Sample rate in Hz of the first audio stream; 0 when the file has no audio. */
    int audioSampleRate = 0;
};

/** Media details passed to platform pipeline builders and to the normal-playback checks. */
using MediaInfo = DetectedVideoInfo;

/** Detects which audio and video streams a media file contains. */
class MediaStreamDetector {
public:
    /**
     * Uses libavformat to check the streams in a media file.
     * @param mediaPath Path to the input media.
     * @return Audio and video presence, and the first video stream's details, for the file.
     * @throws std::runtime_error If FFmpeg cannot open or read the file.
     */
    static DetectedVideoInfo detect(const std::string& mediaPath);
};

/**
 * Checks the sink's static pad templates accept the codec caps of the media.
 * @throws std::runtime_error If the sink is missing, not a sink, or does not accept the caps.
 */
void verifySinkSupportsCodec(const std::string& sinkName, const MediaInfo& media);

/** Outcome and detail of one normal-playback check. */
struct NormalPlaybackCheck {
    bool passed = false;
    std::string detail;
    /** True when the check was not run or does not apply. It counts as passed and is logged as SKIPPED. */
    bool skipped = false;
};

/** The six normal-playback checks of one run. */
struct NormalPlaybackResult {
    NormalPlaybackCheck decoderLifecycle;
    NormalPlaybackCheck decoderDimensions;
    NormalPlaybackCheck decoderDropCount;
    NormalPlaybackCheck decoderFrameErrorCount;
    NormalPlaybackCheck decoderHardwareErrorCount;
    NormalPlaybackCheck caps;
    NormalPlaybackCheck bufferFlow;
    NormalPlaybackCheck bufferStatus;
    NormalPlaybackCheck avSync;
    NormalPlaybackCheck completion;
    NormalPlaybackCheck pipelineState;
    NormalPlaybackCheck audioCaps;
    NormalPlaybackCheck audioDuration;

    /** @return True when all six checks passed. */
    bool overallPass() const
    {
         return decoderLifecycle.passed && decoderDimensions.passed && decoderDropCount.passed &&
             decoderFrameErrorCount.passed && decoderHardwareErrorCount.passed && caps.passed && bufferFlow.passed &&
               bufferStatus.passed && avSync.passed && completion.passed && pipelineState.passed &&
             audioCaps.passed && audioDuration.passed;
    }
};

/** Values observed while one scenario run plays. */
struct PlaybackObservations {
    bool failed = false;
    bool decoderDimensionsObserved = false;
    NormalPlaybackCheck decoderDimensions{false, "Decoder frame dimensions were not obtained during playback"};
    bool decoderDropCountObserved = false;
    NormalPlaybackCheck decoderDropCount{false, "Decoder drop count was not obtained during playback"};
    bool decoderFrameErrorCountObserved = false;
    NormalPlaybackCheck decoderFrameErrorCount{false, "Decoder frame error count was not obtained during playback"};
    bool decoderHardwareErrorCountObserved = false;
    NormalPlaybackCheck decoderHardwareErrorCount{false, "Decoder hardware error count was not obtained during playback"};
    bool reachedEos = false;
    bool pipelineReachedPlaying = false;
    std::vector<GstState> sinkStateHistory;
    /** Pipeline state changes (old, new) in arrival order. Recording stops when the run ends. */
    std::vector<std::pair<GstState, GstState>> pipelineStateChanges;
    /** False once the run has ended, so teardown transitions are not counted. */
    bool recordStateChanges = true;
    bool firstFrameSeen = false;
    bool sinkDecodeErrorSignalConnected = false;
    bool sinkDecodeErrorDetected = false;
    unsigned int sinkDecodeErrorCode = 0;
    bool sinkPtsErrorSignalConnected = false;
    bool sinkPtsErrorDetected = false;
    unsigned int sinkPtsErrorCode = 0;
    std::uint64_t sinkBufferUnderflowCount = 0;
    bool sinkBufferUnderflowSignalConnected = false;
    bool sinkStatsAvailable = false;
    std::uint64_t sinkStatsDroppedFrames = 0;
    std::uint64_t sinkStatsRenderedFrames = 0;
    std::uint64_t qosDroppedFrames = 0;
    std::string qosDroppedSource;
    bool capsSeen = false;
    std::string negotiatedCaps;
    int capsWidth = 0;
    int capsHeight = 0;
    int capsFrameRateNumerator = 0;
    int capsFrameRateDenominator = 0;
    std::uint64_t playbackBuffers = 0;
    /** Audio sink caps, whether they are raw PCM, and the rate when raw. */
    bool audioCapsSeen = false;
    std::string audioNegotiatedCaps;
    bool audioCapsRaw = false;
    int audioCapsRate = 0;
    /** Buffers reaching the audio sink, and first and last PTS in seconds (-1 when none). */
    std::uint64_t audioPlaybackBuffers = 0;
    double audioFirstPtsS = -1.0;
    double audioLastPtsS = -1.0;
    /** True for NormalPlayback runs, where the audio duration check applies. */
    bool timingChecksApply = false;
    /** Stream duration from the stream configuration in seconds; 0 when unknown. */
    std::uint32_t expectedDurationS = 0;
    std::uint64_t validateCriticalReportCount = 0;
};

/** Evaluates the playback checks from one run's observations. */
class NormalPlaybackChecks {
public:
    /**
     * Evaluates all normal-playback checks. Checks that need a video sink pass as not applicable when the file has no video.
     * @param observations Values observed during the run.
     * @param configuration Platform configuration with the allowed frame drops.
     * @param expected Stream details of the media file.
     * @param expectedVideoFrames Total video frames of the stream from the stream configuration; 0 when unknown.
     */
    static NormalPlaybackResult evaluate(const PlaybackObservations& observations,
                                         const L4Configuration& configuration,
                                         const MediaInfo& expected,
                                         std::uint32_t expectedVideoFrames);

    /** Checks the video sink went PAUSED to PLAYING, the pipeline reached PLAYING, and no decode error was reported. */
    static NormalPlaybackCheck checkDecoderLifecycle(const PlaybackObservations& observations);

    /** Checks negotiated caps, H.264 alignment, and resolution and frame rate against the file. */
    static NormalPlaybackCheck checkCaps(const PlaybackObservations& observations, const MediaInfo& expected);

    /** Checks buffers flowed into the video sink pad. */
    static NormalPlaybackCheck checkBufferFlow(const PlaybackObservations& observations);

    /**
     * Checks dropped frames against the threshold and underflows against zero.
     * Drops are judged as a percentage of expectedVideoFrames; the check fails only when the percentage is above
     * frameDropThresholdPercent. When expectedVideoFrames is 0, the absolute allowedFrameDrops limit applies.
     */
    static NormalPlaybackCheck checkBufferStatus(const PlaybackObservations& observations,
                                                 const L4Configuration& configuration,
                                                 std::uint32_t expectedVideoFrames);

    /** Checks the sink's pts-error-callback for A/V sync errors. */
    static NormalPlaybackCheck checkAvSync(const PlaybackObservations& observations);

    /** Checks the run reached EOS without an error or a GstValidate report. */
    static NormalPlaybackCheck checkCompletion(const PlaybackObservations& observations);

    /** Checks the pipeline's state changes: the expected preroll, no unexpected changes, and PLAYING at the end. */
    static NormalPlaybackCheck checkPipelineState(const PlaybackObservations& observations);

    /** Checks the audio sink caps: raw PCM rate matches the file. Encoded (passthrough) caps are accepted. */
    static NormalPlaybackCheck checkAudioCaps(const PlaybackObservations& observations, const MediaInfo& expected);

    /** Checks the audio first-to-last PTS span matches the stream duration from the configuration. */
    static NormalPlaybackCheck checkAudioDuration(const PlaybackObservations& observations, const MediaInfo& expected);
};

/** One buffer seen at the audio sink pad: its PTS and arrival time. */
struct SinkTimelineEntry {
    enum class Kind { Buffer };

    Kind kind = Kind::Buffer;
    /** Monotonic wall-clock time of arrival, microseconds. */
    std::int64_t wallUs = 0;
    /** Buffer PTS in seconds (-1 when invalid). */
    double timeS = -1.0;
};

/** Timeline of one run used by the audio duration check. Filled by the audio sink pad probe. */
struct ScenarioTimeline {
    /** Guards sink: the streaming thread and the GstValidate thread both write it. */
    std::mutex sinkMutex;
    std::vector<SinkTimelineEntry> sink;
};

/** Bus, pad probe, signal and timer callbacks of a scenario run, defined in vts_media_framework.cpp. */
gboolean handle_bus_message(GstBus* bus, GstMessage* message, gpointer data);
gboolean handle_watchdog(gpointer data);
GstPadProbeReturn inspect_sink_pad(GstPad* pad, GstPadProbeInfo* info, gpointer data);
void on_first_video_frame(GstElement* sink, guint frame, gpointer unused, gpointer data);
void on_pts_error(GstElement* sink, guint errorCode, gpointer unused, gpointer data);
void on_decode_error(GstElement* sink, guint errorCode, gpointer unused, gpointer data);
void on_buffer_underflow(GstElement* sink, guint count, gpointer unused, gpointer data);
gboolean sample_sink_stats(gpointer data);

#endif
