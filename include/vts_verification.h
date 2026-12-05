/** @file vts_verification.h
 * @brief Declares audio and video stream detection for media files.
 */
#ifndef VTS_VERIFICATION_H
#define VTS_VERIFICATION_H

#include "vts_configuration.h"
#include <gst/gst.h>
#include <cstdint>
#include <string>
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

/** Limits used by the normal-playback timing and position checks. */
namespace NormalPlaybackLimits {
/** Maximum time from the PLAYING request to the first video frame (PLAYING for audio-only files). */
constexpr std::int64_t kMaxStartupMs = 2000;
/** Maximum time a pipeline state change may stay asynchronous before it is reported. */
constexpr std::int64_t kStateTransitionTimeoutMs = 10000;
/** Maximum difference between the pipeline position and duration at EOS. */
constexpr std::int64_t kEosPositionToleranceMs = 500;
} // namespace NormalPlaybackLimits

/** Outcome and detail of one normal-playback check. */
struct NormalPlaybackCheck {
    /** True when the check was made and the value is within its limit. */
    bool passed = false;
    /** Human-readable result or reason. */
    std::string detail;
    /** True when the value could not be obtained on this platform or run (unknown). Counts as not passed. */
    bool notAvailable = false;
};

/** Builds a check whose value could not be obtained (unknown). */
inline NormalPlaybackCheck unknownCheck(const std::string& detail)
{
    return {false, detail, true};
}

/** The normal-playback checks of one run. */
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
    NormalPlaybackCheck stateTransitions;
    NormalPlaybackCheck busWarnings;
    NormalPlaybackCheck startupTime;
    NormalPlaybackCheck eosPosition;

    /** @return True when every check passed; unknown values count as not passed. */
    bool overallPass() const
    {
         return decoderLifecycle.passed && decoderDimensions.passed && decoderDropCount.passed &&
            decoderFrameErrorCount.passed && decoderHardwareErrorCount.passed && caps.passed && bufferFlow.passed &&
            bufferStatus.passed && avSync.passed && completion.passed && stateTransitions.passed && 
            busWarnings.passed && startupTime.passed && eosPosition.passed;;
    }
};

/** Values observed while one scenario run plays. */
struct PlaybackObservations {
    bool failed = false;
    bool decoderDimensionsObserved = false;
    NormalPlaybackCheck decoderDimensions{false, "Decoder frame dimensions were not obtained during playback", true};
    bool decoderDropCountObserved = false;
    NormalPlaybackCheck decoderDropCount{false, "Decoder drop count was not obtained during playback", true};
    bool decoderFrameErrorCountObserved = false;
    NormalPlaybackCheck decoderFrameErrorCount{false, "Decoder frame error count was not obtained during playback", true};
    bool decoderHardwareErrorCountObserved = false;
    NormalPlaybackCheck decoderHardwareErrorCount{false, "Decoder hardware error count was not obtained during playback", true};
    bool reachedEos = false;
    /** True when the pipeline reached NULL, which ends a run whose scenario stops it. */
    bool reachedNullState = false;
    /** True when the scenario file ends with a stop action, so an intentional stop completes the run. */
    bool scenarioEndsWithStop = false;
    bool pipelineReachedPlaying = false;
    std::vector<GstState> sinkStateHistory;
    bool firstFrameSeen = false;
    bool sinkDecodeErrorSignalConnected = false;
    bool sinkDecodeErrorDetected = false;
    unsigned int sinkDecodeErrorCode = 0;
    bool sinkPtsErrorSignalConnected = false;
    bool sinkPtsErrorDetected = false;
    unsigned int sinkPtsErrorCode = 0;
    std::uint64_t sinkBufferUnderflowCount = 0;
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
    std::uint64_t validateReportCount = 0;
    
    /** Monotonic time (microseconds) when PLAYING was requested; 0 when not requested. */
    std::int64_t playRequestedUs = 0;
    /** Monotonic time (microseconds) when the pipeline first reached PLAYING; 0 when never. */
    std::int64_t pipelinePlayingUs = 0;
    /** Monotonic time (microseconds) of the first video frame at the sink; 0 when never. */
    std::int64_t firstFrameUs = 0;
    /** Monotonic time (microseconds) of the pending ASYNC_START; 0 when no transition is pending. */
    std::int64_t asyncStartUs = 0;
    /** True when a pipeline state change stayed asynchronous past the transition timeout. */
    bool stateTransitionTimedOut = false;
    /** Number of GST_MESSAGE_WARNING messages posted on the bus. */
    std::uint64_t busWarningCount = 0;
    /** Text of the first bus warning, for the report. */
    std::string firstBusWarning;
    /** True when the position query succeeded at EOS. */
    bool eosPositionKnown = false;
    /** Pipeline position at EOS in milliseconds. */
    std::int64_t eosPositionMs = 0;
    /** True when the duration query succeeded at EOS. */
    bool eosDurationKnown = false;
    /** Pipeline duration at EOS in milliseconds. */
    std::int64_t eosDurationMs = 0;
};

/** Evaluates the playback checks from one run's observations. */
class NormalPlaybackChecks {
public:
    /**
     * Evaluates all checks. Checks that need a video sink pass as not applicable when the file has no video.
     * @param observations Values observed during the run.
     * @param configuration Platform configuration with the allowed frame drops.
     * @param expected Stream details of the media file.
     */
    static NormalPlaybackResult evaluate(const PlaybackObservations& observations,
                                         const L4Configuration& configuration,
                                         const MediaInfo& expected);

    /** Checks the video sink went PAUSED to PLAYING, the pipeline reached PLAYING, and no decode error was reported. */
    static NormalPlaybackCheck checkDecoderLifecycle(const PlaybackObservations& observations);

    /** Checks negotiated caps, H.264 alignment, and resolution and frame rate against the file. */
    static NormalPlaybackCheck checkCaps(const PlaybackObservations& observations, const MediaInfo& expected);

    /** Checks buffers flowed into the video sink pad. */
    static NormalPlaybackCheck checkBufferFlow(const PlaybackObservations& observations);

    /** Checks dropped frames and underflows against the configured limits. */
    static NormalPlaybackCheck checkBufferStatus(const PlaybackObservations& observations,
                                                 const L4Configuration& configuration);

    /** Checks the sink's pts-error-callback for A/V sync errors. */
    static NormalPlaybackCheck checkAvSync(const PlaybackObservations& observations);

    /** Checks the run reached EOS without an error or a GstValidate report. */
    static NormalPlaybackCheck checkCompletion(const PlaybackObservations& observations);

    /** Checks every pipeline state change completed within the transition timeout. */
    static NormalPlaybackCheck checkStateTransitions(const PlaybackObservations& observations);

    /** Checks the bus posted no GST_MESSAGE_WARNING. */
    static NormalPlaybackCheck checkBusWarnings(const PlaybackObservations& observations);

    /** Checks PLAYING request to first video frame (or to PLAYING for audio-only) is within the startup limit. */
    static NormalPlaybackCheck checkStartupTime(const PlaybackObservations& observations, const MediaInfo& expected);

    /** Checks the pipeline position at EOS matches its duration within the tolerance. */
    static NormalPlaybackCheck checkEosPosition(const PlaybackObservations& observations);

    /** Checks no underflow was reported by the video or audio sink. */
    static NormalPlaybackCheck checkUnderflows(const PlaybackObservations& observations);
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
