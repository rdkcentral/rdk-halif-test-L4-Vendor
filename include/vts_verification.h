/*
 * If not stated otherwise in this file or this component's Licenses.txt
 * file the following copyright and licenses apply:
 *
 * Copyright 2026 RDK Management
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or
 * implied. See the License for the specific language governing
 * permissions and limitations under the License.
 */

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

/** Audio and video stream presence, and the first video stream's codec
 * and size, of a media file. */
struct DetectedVideoInfo_t {
    /** True when the file contains at least one audio stream. */
    bool bHasAudio = false;  // True when the file has an audio stream
    /** True when the file contains at least one video stream. */
    bool bHasVideo = false;  // True when the file has a video stream
    /** Coded width of the first video stream in pixels. */
    int width = 0;  // Video width in pixels
    /** Coded height of the first video stream in pixels. */
    int height = 0;  // Video height in pixels
    /** Frame rate numerator of the first video stream. */
    int iFrameRateNumerator = 0;  // Frame rate numerator
    /** Frame rate denominator of the first video stream. */
    int iFrameRateDenominator = 1;  // Frame rate denominator
    /** Sample rate in Hz of the first audio stream; 0 when the file has
     * no audio. */
    int iAudioSampleRate = 0;  // Audio sample rate in Hz
};

/** Media details passed to platform pipeline builders and to the
 * normal-playback checks. */
using MediaInfo_t = DetectedVideoInfo_t;

/** Detects which audio and video streams a media file contains. */
class MediaStreamDetector_t {
  public:
    /**
     * Uses libavformat to check the streams in a media file.
     * @param mediaPath Path to the input media.
     * @return Audio and video presence, and the first video stream's
     * details, for the file.
     * @throws std::runtime_error If FFmpeg cannot open or read the
     * file.
     */
    static DetectedVideoInfo_t detect(const std::string &mediaPath);
};


/** Outcome and detail of one normal-playback check. */
struct NormalPlaybackCheck_t {
    bool bPassed = false;  // True when the check passed
    std::string detail;  // Detail text for the check result
    /** True when the check was not run or does not apply. It counts as
     * passed and is logged as SKIPPED. */
    bool bSkipped = false;  // True when the check was skipped
};

/** The six normal-playback checks of one run. */
struct NormalPlaybackResult_t {
    NormalPlaybackCheck_t decoderLifecycle;  // Decoder lifecycle result
    NormalPlaybackCheck_t decoderDimensions;  // Dimensions check
    NormalPlaybackCheck_t decoderDropCount;  // Decoder drop result
    NormalPlaybackCheck_t decoderFrameErrorCount;  // Frame error result
    NormalPlaybackCheck_t decoderHardwareErrorCount;  // HW error result
    NormalPlaybackCheck_t decoderDrops;  // Broadcom decoder drops
    NormalPlaybackCheck_t decoderErrors;  // Broadcom decoder errors
    NormalPlaybackCheck_t decoderOverflows;  // Broadcom decoder overflows
    NormalPlaybackCheck_t decoderInputErrors;  // Broadcom input errors
    NormalPlaybackCheck_t realtekDecoderDropped;  // Realtek decoder dropped
    NormalPlaybackCheck_t realtekDecoderErrors;  // Realtek decoder errors
    NormalPlaybackCheck_t realtekDecoderOverflows;  // Realtek decoder overflows
    NormalPlaybackCheck_t caps;  // Negotiated caps check result
    NormalPlaybackCheck_t sinkInputCaps;  // Sink input vs platform caps
    NormalPlaybackCheck_t bufferFlow;  // Buffer flow check result
    NormalPlaybackCheck_t bufferStatus;  // Buffer status check result
    NormalPlaybackCheck_t avSync;  // Audio/video sync check result
    NormalPlaybackCheck_t completion;  // Playback completion result
    NormalPlaybackCheck_t pipelineState;  // Pipeline state check result
    NormalPlaybackCheck_t audioCaps;  // Audio caps check result
    NormalPlaybackCheck_t audioDuration;  // Audio duration check result

    /**
     * @brief Returns true when every check passed.
     *
     * @return True when all checks passed.
     */
    bool overallPass() const
    {
        return decoderLifecycle.bPassed && decoderDimensions.bPassed &&
               decoderDropCount.bPassed &&
               decoderFrameErrorCount.bPassed &&
               decoderHardwareErrorCount.bPassed && decoderDrops.bPassed &&
               decoderErrors.bPassed && decoderOverflows.bPassed &&
               decoderInputErrors.bPassed &&
               realtekDecoderDropped.bPassed &&
               realtekDecoderErrors.bPassed &&
               realtekDecoderOverflows.bPassed &&
               caps.bPassed &&
               bufferFlow.bPassed && bufferStatus.bPassed &&
               avSync.bPassed && completion.bPassed &&
               pipelineState.bPassed && audioCaps.bPassed &&
               audioDuration.bPassed && sinkInputCaps.bPassed;
    } // end overallPass
};

/** Values observed while one scenario run plays. */
struct PlaybackObservations_t {
    bool bFailed = false;  // True when the observation failed
    bool bDecoderDimensionsObserved = false;  // Decoder dims observed
    NormalPlaybackCheck_t decoderDimensions{
        false,
        "Decoder frame dimensions were not obtained during playback"};
    bool bDecoderDropCountObserved = false;  // Drop count observed
    NormalPlaybackCheck_t decoderDropCount{
        false, "Decoder drop count was not obtained during playback"};
    bool bDecoderFrameErrorCountObserved = false;  // Frame errors seen
    NormalPlaybackCheck_t decoderFrameErrorCount{
        false,
        "Decoder frame error count was not obtained during playback"};
    bool bDecoderHwErrorCountSeen = false;  // HW decoder error seen
    NormalPlaybackCheck_t decoderHardwareErrorCount{
        false, "Decoder hardware error count was not obtained during "
               "playback"};
    bool bDecoderDropsObserved = false;  // Broadcom drops observed
    NormalPlaybackCheck_t decoderDrops{
        false, "Broadcom decoder drop count was not obtained during playback"};
    bool bDecoderErrorsObserved = false;  // Broadcom errors observed
    NormalPlaybackCheck_t decoderErrors{
        false, "Broadcom decoder error count was not obtained during playback"};
    bool bDecoderOverflowsObserved = false;  // Broadcom overflows observed
    NormalPlaybackCheck_t decoderOverflows{
        false, "Broadcom decoder overflow count was not obtained during playback"};
    bool bDecoderInputErrorsObserved = false;  // Broadcom input errors observed
    NormalPlaybackCheck_t decoderInputErrors{
        false, "Broadcom decoder input error count was not obtained during playback"};
    bool bRealtekDecoderDroppedObserved = false;  // Realtek dropped observed
    NormalPlaybackCheck_t realtekDecoderDropped{
        false, "Realtek decoder dropped count was not obtained during playback"};
    bool bRealtekDecoderErrorsObserved = false;  // Realtek errors observed
    NormalPlaybackCheck_t realtekDecoderErrors{
        false, "Realtek decoder error count was not obtained during playback"};
    bool bRealtekDecoderOverflowsObserved = false;  // Realtek overflows observed
    NormalPlaybackCheck_t realtekDecoderOverflows{
        false, "Realtek decoder overflow count was not obtained during playback"};
    bool bReachedEos = false;  // True when end of stream was reached
    bool bPipelineReachedPlaying = false;  // Pipeline reached PLAYING
    std::vector<GstState> sinkStateHistory;
    /** Pipeline state changes (old, new) in arrival order. Recording
     * stops when the run ends. */
    std::vector<std::pair<GstState, GstState>> pipelineStateChanges;
    /** False once the run has ended, so teardown transitions are not
     * counted. */
    bool bRecordStateChanges = true;  // State changes recorded
    bool bFirstFrameSeen = false;  // True when the first frame was seen
    bool bSinkDecodeErrorSignalConnected = false;  // Error signal set
    bool bSinkDecodeErrorDetected = false;  // Sink decode error seen
    unsigned int uiSinkDecodeErrorCode = 0;  // Sink decode error code (first)
    unsigned int uiSinkDecodeErrorCount = 0;  // Sink decode error count
    bool bSinkPtsErrorSignalConnected = false;  // PTS-error signal set
    bool bSinkPtsErrorDetected = false;  // Sink PTS error seen
    unsigned int uiSinkPtsErrorCode = 0;  // Sink PTS error code (first)
    unsigned int uiSinkPtsErrorCount = 0;  // Sink PTS error count
    std::uint64_t sinkBufferUnderflowCount = 0;  // Sink underflow count
    bool bUnderflowSignalConnected = false;  // Underflow signal set
    bool bSinkStatsAvailable = false;  // Sink statistics available
    std::uint64_t sinkStatsDroppedFrames = 0;  // Sink dropped frames
    std::uint64_t sinkStatsRenderedFrames = 0;  // Sink rendered frames
    std::uint64_t qosDroppedFrames = 0;  // QoS dropped frames
    std::string qosDroppedSource;  // Element that reported QoS drops
    bool bCapsSeen = false;  // True when caps were negotiated
    std::string negotiatedCaps;  // Negotiated caps string
    int iCapsWidth = 0;  // Negotiated caps width
    int iCapsHeight = 0;  // Negotiated caps height
    int iCapsFrameRateNumerator = 0;  // Caps frame rate numerator
    int iCapsFrameRateDenominator = 0;  // Caps frame rate denominator
    std::uint64_t playbackBuffers = 0;  // Buffers that reached the sink
    /** Audio sink caps, whether they are raw PCM, and the rate when
     * raw. */
    bool bAudioCapsSeen = false;  // Audio caps negotiated
    std::string audioNegotiatedCaps;  // Negotiated audio caps string
    bool bAudioCapsRaw = false;  // True when the audio caps are raw
    int iAudioCapsRate = 0;  // Negotiated audio sample rate
    /** Buffers reaching the audio sink, and first and last PTS in
     * seconds (-1 when none). */
    std::uint64_t audioPlaybackBuffers = 0;  // Audio buffers at sink
    double audioFirstPtsS = -1.0;  // First audio PTS in seconds
    double audioLastPtsS = -1.0;  // Last audio PTS in seconds
    /** True for NormalPlayback runs, where the audio duration check
     * applies. */
    bool bTimingChecksApply = false;  // True when timing checks apply
    /** Stream duration from the stream configuration in seconds; 0 when
     * unknown. */
    std::uint32_t expectedDurationS = 0;  // Expected duration (s)
    std::uint64_t validateCriticalReportCount = 0;  // Critical reports
};

/**
 * @brief Checks that the sink received the caps declared for the
 *        platform in platform.yaml. Runs after playback.
 *
 * @param observations Observations recorded during playback.
 * @param declaredCaps Declared sink input caps; empty skips the check.
 * @return Check result.
 */
NormalPlaybackCheck_t verifySinkSupportsCodec(
    const PlaybackObservations_t &observations,
    const std::string &declaredCaps);

/** Evaluates the playback checks from one run's observations. */
class NormalPlaybackChecks_t {
  public:
    /**
     * Evaluates all normal-playback checks. Checks that need a video
     * sink pass as not applicable when the file has no video.
     * @param observations Values observed during the run.
     * @param configuration Platform configuration with the allowed
     * frame drops.
     * @param expected Stream details of the media file.
     * @param expectedVideoFrames Total video frames of the stream from
     * the stream configuration; 0 when unknown.
     */
    static NormalPlaybackResult_t
    evaluate(const PlaybackObservations_t &observations,
             const L4Configuration_t &configuration,
             const MediaInfo_t &expected,
             std::uint32_t expectedVideoFrames);

    /**
     * @brief Checks that the decoder reached the expected lifecycle
     *        states.
     *
     * @param observations Observations recorded during playback.
     * @return Check result.
     */
    static NormalPlaybackCheck_t
    checkDecoderLifecycle(const PlaybackObservations_t &observations);

    /**
     * @brief Checks the negotiated caps against the media information.
     *
     * @param observations Observations recorded during playback.
     * @param expected Media information the run expects.
     * @return Check result.
     */
    static NormalPlaybackCheck_t
    checkCaps(const PlaybackObservations_t &observations,
              const MediaInfo_t &expected);

    /**
     * @brief Checks that buffers flowed through the sink.
     *
     * @param observations Observations recorded during playback.
     * @return Check result.
     */
    static NormalPlaybackCheck_t
    checkBufferFlow(const PlaybackObservations_t &observations);

    /**
     * @brief Checks buffer counts and dropped frames against the
     *        configured limits.
     *
     * @param observations Observations recorded during playback.
     * @param configuration Test configuration for the run.
     * @param expectedVideoFrames Expected number of video frames.
     * @return Check result.
     */
    static NormalPlaybackCheck_t
    checkBufferStatus(const PlaybackObservations_t &observations,
                      const L4Configuration_t &configuration,
                      std::uint32_t expectedVideoFrames);

    /**
     * @brief Checks audio and video synchronisation from the PTS
     *        errors.
     *
     * @param observations Observations recorded during playback.
     * @return Check result.
     */
    static NormalPlaybackCheck_t
    checkAvSync(const PlaybackObservations_t &observations);

    /**
     * @brief Checks that playback completed.
     *
     * @param observations Observations recorded during playback.
     * @return Check result.
     */
    static NormalPlaybackCheck_t
    checkCompletion(const PlaybackObservations_t &observations);

    /**
     * @brief Checks that the pipeline reached the expected states.
     *
     * @param observations Observations recorded during playback.
     * @return Check result.
     */
    static NormalPlaybackCheck_t
    checkPipelineState(const PlaybackObservations_t &observations);

    /**
     * @brief Checks the audio caps against the media information.
     *
     * @param observations Observations recorded during playback.
     * @param expected Media information the run expects.
     * @return Check result.
     */
    static NormalPlaybackCheck_t
    checkAudioCaps(const PlaybackObservations_t &observations,
                   const MediaInfo_t &expected);

    /**
     * @brief Checks the audio duration against the expected duration.
     *
     * @param observations Observations recorded during playback.
     * @param expected Media information the run expects.
     * @return Check result.
     */
    static NormalPlaybackCheck_t
    checkAudioDuration(const PlaybackObservations_t &observations,
                       const MediaInfo_t &expected);
};

/** One buffer seen at the audio sink pad: its PTS and arrival time. */
struct SinkTimelineEntry_t {
    enum class Kind_t { Buffer };

    Kind_t kind = Kind_t::Buffer;  // Kind of timeline entry
    /** Monotonic wall-clock time of arrival, microseconds. */
    std::int64_t wallUs = 0;  // Wall-clock time in microseconds
    /** Buffer PTS in seconds (-1 when invalid). */
    double timeS = -1.0;  // Stream time in seconds
};

/** Timeline of one run used by the audio duration check. Filled by the
 * audio sink pad probe. */
struct ScenarioTimeline_t {
    /** Guards sink: the streaming thread and the GstValidate thread
     * both write it. */
    std::mutex sinkMutex;  // Guards the sink state
    std::vector<SinkTimelineEntry_t> sink;
};


/**
 * @brief Bus watch callback that handles GStreamer messages for the
 *        run.
 *
 * @param bus Bus that delivered the message.
 * @param message GStreamer bus message.
 * @param data User data passed by GLib.
 * @return TRUE to keep the watch.
 */
gboolean handle_bus_message(GstBus *bus, GstMessage *message,
                            gpointer data);


/**
 * @brief Timeout callback that ends the run when the watchdog expires.
 *
 * @param data User data passed by GLib.
 * @return TRUE to keep the timeout.
 */
gboolean handle_watchdog(gpointer data);


/**
 * @brief Probe callback that inspects video sink pad caps and buffers.
 *
 * @param pad Pad that was probed.
 * @param info Probe information for the buffer or event.
 * @param data User data passed by GLib.
 * @return Probe return value.
 */
GstPadProbeReturn inspect_sink_pad(GstPad *pad, GstPadProbeInfo *info,
                                   gpointer data);


/**
 * @brief Signal handler that records the first video frame.
 *
 * @param sink Sink element that emitted the signal.
 * @param frame Frame number reported by the sink.
 * @param unused Unused signal argument.
 * @param data User data passed by GLib.
 */
void on_first_video_frame(GstElement *sink, guint frame,
                          gpointer unused, gpointer data);


/**
 * @brief Signal handler that records a PTS error from the sink.
 *
 * @param sink Sink element that emitted the signal.
 * @param errorCode Error code reported by the sink.
 * @param unused Unused signal argument.
 * @param data User data passed by GLib.
 */
void on_pts_error(GstElement *sink, guint errorCode, gpointer unused,
                  gpointer data);


/**
 * @brief Signal handler that records a decode error from the sink.
 *
 * @param sink Sink element that emitted the signal.
 * @param errorCode Error code reported by the sink.
 * @param unused Unused signal argument.
 * @param data User data passed by GLib.
 */
void on_decode_error(GstElement *sink, guint errorCode, gpointer unused,
                     gpointer data);


/**
 * @brief Signal handler that records a buffer underflow from the sink.
 *
 * @param sink Sink element that emitted the signal.
 * @param count Number of events or buffers.
 * @param unused Unused signal argument.
 * @param data User data passed by GLib.
 */
void on_buffer_underflow(GstElement *sink, guint count, gpointer unused,
                         gpointer data);


/**
 * @brief Timeout callback that samples sink statistics periodically.
 *
 * @param data User data passed by GLib.
 * @return TRUE to keep sampling.
 */
gboolean sample_sink_stats(gpointer data);


/**
 * @brief Gets the total number of video frames in a media file using
 *        libavformat (FFmpeg library).
 *
 * @param mediaPath Path to the media file.
 * @return Total video frames, or 0 if unavailable or on error.
 */
std::uint64_t getVideoFrameCount(const std::string &mediaPath);

#endif // VTS_VERIFICATION_H
// End vts_verification.h
