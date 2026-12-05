/** @file vts_verification.cpp
 * @brief Uses libavformat to detect the audio and video streams in a media file.
 */
#include "vts_verification.h"
#include <ut_log.h>


extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
}

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {

/** Converts an FFmpeg error code into its diagnostic text. */
std::string ffmpegError(int code)
{
    char message[AV_ERROR_MAX_STRING_SIZE];
    av_strerror(code, message, sizeof(message));
    return message;
}
}

namespace {
/** Maps libavcodec codec names to the encoded caps GStreamer negotiates; empty when unsupported. */
std::string capsForCodec(const std::string& codec)
{
    if (codec == "h264") {
        return "video/x-h264";
    }
    if (codec == "hevc" || codec == "h265") {
        return "video/x-h265";
    }
    if (codec == "mpeg2video") {
        return "video/mpeg";
    }
    if (codec == "vp9") {
        return "video/x-vp9";
    }
    if (codec == "av1") {
        return "video/x-av1";
    }
    return "";
}

/** Returns "N/D" for a frame-rate fraction. */
std::string framerateText(int numerator, int denominator)
{
    return std::to_string(numerator) + "/" + std::to_string(denominator);
}
} // namespace

/** Opens the input with libavformat and records stream presence and the first video stream's codec and size. */
DetectedVideoInfo MediaStreamDetector::detect(const std::string& mediaPath)
{
    AVFormatContext* formatContext = nullptr;
    const int openResult = avformat_open_input(&formatContext, mediaPath.c_str(), nullptr, nullptr);
    if (openResult < 0) {
        throw std::runtime_error("FFmpeg could not open media: " + mediaPath +
                                 " (" + ffmpegError(openResult) + ", code " +
                                 std::to_string(openResult) + ")");
    }
    const auto closeInput = [](AVFormatContext* context) { avformat_close_input(&context); };
    std::unique_ptr<AVFormatContext, decltype(closeInput)> input(formatContext, closeInput);

    const int streamResult = avformat_find_stream_info(input.get(), nullptr);
    if (streamResult < 0) {
        throw std::runtime_error("FFmpeg could not read media streams: " + mediaPath +
                                 " (" + ffmpegError(streamResult) + ", code " +
                                 std::to_string(streamResult) + ")");
    }

    DetectedVideoInfo info;
    for (unsigned int index = 0; index < input->nb_streams; ++index) {
        const AVStream* stream = input->streams[index];
        // Cover art is reported as a video stream but is not playable video.
        if (stream->disposition & AV_DISPOSITION_ATTACHED_PIC) {
            continue;
        }
        if (stream->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
            if (!info.hasAudio) {
                info.audioSampleRate = stream->codecpar->sample_rate;
            }
            info.hasAudio = true;
        } else if (stream->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            if (!info.hasVideo) {
                info.capsName = capsForCodec(avcodec_get_name(stream->codecpar->codec_id));
                info.width = stream->codecpar->width;
                info.height = stream->codecpar->height;
                const AVRational rate = stream->avg_frame_rate.num > 0 ? stream->avg_frame_rate : stream->r_frame_rate;
                info.frameRateNumerator = rate.num;
                info.frameRateDenominator = rate.den > 0 ? rate.den : 1;
            }
            info.hasVideo = true;
        }
    }
    return info;
}

/** Checks the sink's static pad templates accept the codec caps of the media. */
void verifySinkSupportsCodec(const std::string& sinkName, const MediaInfo& media)
{
    UT_LOG("DEBUG verifySinkSupportsCodec invoked: sink=%s caps=%s", sinkName.c_str(), media.capsName.c_str());
    GstElementFactory* factory = gst_element_factory_find(sinkName.c_str());
    if (!factory) {
        throw std::runtime_error("Video sink factory not found: " + sinkName);
    }
    if (!gst_element_factory_list_is_type(factory, GST_ELEMENT_FACTORY_TYPE_SINK)) {
        gst_object_unref(factory);
        throw std::runtime_error("Configured video sink is not a sink: " + sinkName);
    }
    if (media.capsName.empty()) {
        gst_object_unref(factory);
        throw std::runtime_error("Video codec is not supported by the checks for sink " + sinkName);
    }
    GstCaps* codecCaps = gst_caps_from_string(media.capsName.c_str());
    if (!codecCaps) {
        gst_object_unref(factory);
        throw std::runtime_error("Cannot build caps " + media.capsName + " for sink " + sinkName);
    }
    bool supported = false;
    for (const GList* pad = gst_element_factory_get_static_pad_templates(factory); pad; pad = pad->next) {
        auto* padTemplate = static_cast<GstStaticPadTemplate*>(pad->data);
        if (padTemplate->direction != GST_PAD_SINK) {
            continue;
        }
        GstCaps* sinkCaps = gst_static_pad_template_get_caps(padTemplate);
        supported = gst_caps_can_intersect(codecCaps, sinkCaps);
        gst_caps_unref(sinkCaps);
        if (supported) {
            break;
        }
    }
    gst_caps_unref(codecCaps);
    gst_object_unref(factory);
    if (!supported) {
        throw std::runtime_error("Video sink '" + sinkName + "' does not advertise support for " + media.capsName);
    }
}

/** Evaluates the six normal-playback checks; video checks are not applicable to audio-only files. */
NormalPlaybackResult NormalPlaybackChecks::evaluate(const PlaybackObservations& observations,
                                                    const L4Configuration& configuration,
                                                    const MediaInfo& expected,
                                                    std::uint32_t expectedVideoFrames)
{
    UT_LOG("DEBUG evaluate invoked: hasVideo=%d", expected.hasVideo ? 1 : 0);
    NormalPlaybackResult result;
    result.completion = checkCompletion(observations);
    result.pipelineState = checkPipelineState(observations);
    result.audioCaps = checkAudioCaps(observations, expected);
    result.audioDuration = checkAudioDuration(observations, expected);
    if (!expected.hasVideo) {
        const NormalPlaybackCheck notApplicable{true, "Not applicable: file has no video stream", true};
        result.decoderDimensions = notApplicable;
        result.decoderDropCount = notApplicable;
        result.decoderFrameErrorCount = notApplicable;
        result.decoderHardwareErrorCount = notApplicable;
        result.decoderLifecycle = notApplicable;
        result.caps = notApplicable;
        result.bufferFlow = notApplicable;
        result.bufferStatus = notApplicable;
        result.avSync = notApplicable;
        return result;
    }
#ifdef L4_AMLOGIC_PLATFORM
    result.decoderDimensions = observations.decoderDimensions;
    result.decoderDropCount = observations.decoderDropCount;
    result.decoderFrameErrorCount = observations.decoderFrameErrorCount;
    result.decoderHardwareErrorCount = observations.decoderHardwareErrorCount;
#else
    result.decoderDimensions = {true, "Not applicable: decoder dimensions check is not implemented for this platform", true};
    result.decoderDropCount = {true, "Not applicable: decoder drop count check is not implemented for this platform", true};
    result.decoderFrameErrorCount = {true, "Not applicable: decoder frame error count check is not implemented for this platform", true};
    result.decoderHardwareErrorCount = {true, "Not applicable: decoder hardware error count check is not implemented for this platform", true};
#endif
    result.decoderLifecycle = checkDecoderLifecycle(observations);
    result.caps = checkCaps(observations, expected);
    result.bufferFlow = checkBufferFlow(observations);
    result.bufferStatus = checkBufferStatus(observations, configuration, expectedVideoFrames);
    // A/V sync compares audio with video, so it does not apply to a video-only file.
    result.avSync = expected.hasAudio
        ? checkAvSync(observations)
        : NormalPlaybackCheck{true, "Not applicable: file has no audio stream; A/V sync not checked", true};
    return result;
}

/** Checks the video sink went PAUSED to PLAYING, the pipeline reached PLAYING, and a first frame was rendered. */
NormalPlaybackCheck NormalPlaybackChecks::checkDecoderLifecycle(const PlaybackObservations& observations)
{
    UT_LOG("DEBUG checkDecoderLifecycle invoked: sinkStates=%lu", static_cast<unsigned long>(observations.sinkStateHistory.size()));
    if (!observations.sinkDecodeErrorSignalConnected) {
        return {false, "Sink does not expose a decode-error-callback signal; cannot verify decoder errors"};
    }
    if (observations.sinkDecodeErrorDetected) {
        return {false, "Sink reported a decode error (decode-error-callback code=" +
                           std::to_string(observations.sinkDecodeErrorCode) + ")"};
    }
    const auto& states = observations.sinkStateHistory;
    const auto paused = std::find(states.begin(), states.end(), GST_STATE_PAUSED);
    if (paused == states.end()) {
        return {false, "Video sink never reached PAUSED"};
    }
    if (std::find(paused, states.end(), GST_STATE_PLAYING) == states.end()) {
        return {false, "Video sink did not reach PLAYING after PAUSED"};
    }
    if (!observations.pipelineReachedPlaying) {
        return {false, "Pipeline never reached PLAYING"};
    }
    if (!observations.firstFrameSeen) {
        return {false, "No first video frame observed at the sink"};
    }
    return {true, "Video sink went PAUSED to PLAYING; pipeline reached PLAYING and rendered a first frame"};
}

/** Checks caps are present, H.264 has access-unit alignment, and resolution and frame rate match the file. */
NormalPlaybackCheck NormalPlaybackChecks::checkCaps(const PlaybackObservations& observations, const MediaInfo& expected)
{
    UT_LOG("DEBUG checkCaps invoked: capsSeen=%d", observations.capsSeen ? 1 : 0);
    if (!observations.capsSeen || observations.negotiatedCaps.empty()) {
        return {false, "No caps event observed at the video sink pad"};
    }
    if (observations.negotiatedCaps.find("video/x-h264") != std::string::npos &&
        observations.negotiatedCaps.find("alignment=(string)au") == std::string::npos) {
        return {false, "H.264 caps missing alignment=au: " + observations.negotiatedCaps};
    }
    if (expected.width > 0 &&
        (observations.capsWidth != expected.width || observations.capsHeight != expected.height)) {
        return {false, "Caps resolution " + std::to_string(observations.capsWidth) + "x" +
                           std::to_string(observations.capsHeight) + " differs from file " +
                           std::to_string(expected.width) + "x" + std::to_string(expected.height)};
    }
    if (expected.frameRateNumerator > 0) {
        const std::string expectedRate = framerateText(expected.frameRateNumerator, expected.frameRateDenominator);
        if (observations.capsFrameRateNumerator == 0) {
            return {false, "Caps have no framerate; file is " + expectedRate};
        }
        if (gst_util_fraction_compare(observations.capsFrameRateNumerator, observations.capsFrameRateDenominator,
                                      expected.frameRateNumerator, expected.frameRateDenominator) != 0) {
            return {false, "Caps framerate " +
                               framerateText(observations.capsFrameRateNumerator,
                                             observations.capsFrameRateDenominator) +
                               " differs from file " + expectedRate};
        }
    }
    return {true, "Negotiated caps: " + observations.negotiatedCaps};
}

/** Checks that buffers actually flowed into the video sink pad. */
NormalPlaybackCheck NormalPlaybackChecks::checkBufferFlow(const PlaybackObservations& observations)
{
    UT_LOG("DEBUG checkBufferFlow invoked: buffers=%llu", static_cast<unsigned long long>(observations.playbackBuffers));
    if (observations.playbackBuffers == 0) {
        return {false, "No buffers observed at the video sink pad"};
    }
    return {true, std::to_string(observations.playbackBuffers) + " buffers observed"};
}

/** Checks dropped frames and the sink's underflow callback against the configured limits. */
NormalPlaybackCheck NormalPlaybackChecks::checkBufferStatus(const PlaybackObservations& observations,
                                                            const L4Configuration& configuration,
                                                            std::uint32_t expectedVideoFrames)
{
    UT_LOG("DEBUG checkBufferStatus invoked: thresholdPercent=%.4f allowedFrameDrops=%u expectedVideoFrames=%u",
           configuration.frameDropThresholdPercent, configuration.allowedFrameDrops, expectedVideoFrames);
    const std::uint64_t droppedFrames = observations.sinkStatsAvailable ? observations.sinkStatsDroppedFrames
                                                                        : observations.qosDroppedFrames;
    const std::string droppedSource = observations.sinkStatsAvailable
                                          ? "sink stats property"
                                          : "QOS from '" + observations.qosDroppedSource + "'";
    const bool judgedByPercent = expectedVideoFrames > 0;
    const double droppedPercent = judgedByPercent
                                      ? 100.0 * static_cast<double>(droppedFrames) / static_cast<double>(expectedVideoFrames)
                                      : 0.0;
    if (judgedByPercent) {
        if (droppedPercent > configuration.frameDropThresholdPercent) {
            return {false, "Dropped " + std::to_string(droppedFrames) + " of " + std::to_string(expectedVideoFrames) +
                               " frames (" + std::to_string(droppedPercent) + "%, source: " + droppedSource +
                               "), exceeding threshold " + std::to_string(configuration.frameDropThresholdPercent) + "%"};
        }
    } else if (droppedFrames > configuration.allowedFrameDrops) {
        return {false, "Dropped " + std::to_string(droppedFrames) + " frames (source: " + droppedSource +
                           "), exceeding allowed " + std::to_string(configuration.allowedFrameDrops)};
    }
    if (!observations.sinkBufferUnderflowSignalConnected) {
        return {false, "Sink does not expose a buffer-underflow-callback signal; cannot verify buffer underrun"};
    }
    if (observations.sinkBufferUnderflowCount > 0) {
        return {false, "Sink reported " + std::to_string(observations.sinkBufferUnderflowCount) +
                           " buffer-underflow-callback event(s)"};
    }
    std::string detail;
    if (judgedByPercent) {
        detail = std::to_string(droppedFrames) + " of " + std::to_string(expectedVideoFrames) + " frames dropped (" +
                 std::to_string(droppedPercent) + "%, source: " + droppedSource + "; threshold " +
                 std::to_string(configuration.frameDropThresholdPercent) + "%)";
    } else {
        detail = std::to_string(droppedFrames) + " frames dropped (source: " + droppedSource +
                 "; allowed " + std::to_string(configuration.allowedFrameDrops) + ")";
    }
    if (observations.sinkStatsAvailable) {
        detail += "; sink rendered_frames=" + std::to_string(observations.sinkStatsRenderedFrames);
    }
    detail += "; sink buffer_underflows=" + std::to_string(observations.sinkBufferUnderflowCount);
    return {true, detail};
}

/** Checks the sink's pts-error-callback signal for A/V sync errors. */
NormalPlaybackCheck NormalPlaybackChecks::checkAvSync(const PlaybackObservations& observations)
{
    UT_LOG("DEBUG checkAvSync invoked: ptsSignalConnected=%d", observations.sinkPtsErrorSignalConnected ? 1 : 0);
    if (!observations.sinkPtsErrorSignalConnected) {
        return {false, "Sink does not expose a pts-error-callback signal; cannot verify A/V sync"};
    }
    if (observations.sinkPtsErrorDetected) {
        return {false, "Sink reported a PTS error (pts-error-callback code=" +
                           std::to_string(observations.sinkPtsErrorCode) + ")"};
    }
    return {true, "No PTS errors reported by the sink's pts-error-callback"};
}

/** Checks the audio sink caps: raw PCM rate matches the file. Encoded (passthrough) caps are accepted. */
NormalPlaybackCheck NormalPlaybackChecks::checkAudioCaps(const PlaybackObservations& observations, const MediaInfo& expected)
{
    if (!expected.hasAudio) {
        return {true, "Not applicable: file has no audio stream", true};
    }
    if (!observations.audioCapsSeen || observations.audioNegotiatedCaps.empty()) {
        return {false, "No caps event observed at the audio sink pad"};
    }
    if (!observations.audioCapsRaw) {
        return {true, "Encoded audio caps at the sink (passthrough): " + observations.audioNegotiatedCaps};
    }
    if (expected.audioSampleRate > 0 && observations.audioCapsRate != expected.audioSampleRate) {
        return {false, "Audio caps sample rate " + std::to_string(observations.audioCapsRate) +
                           " Hz differs from file " + std::to_string(expected.audioSampleRate) + " Hz"};
    }
    return {true, "Negotiated audio caps: " + observations.audioNegotiatedCaps};
}

/** Allowed difference between the audio PTS span and the configured stream duration, in seconds. */
constexpr double kAudioDurationToleranceS = 0.25;

/** Checks the audio first-to-last PTS span matches the stream duration from the configuration. */
NormalPlaybackCheck NormalPlaybackChecks::checkAudioDuration(const PlaybackObservations& observations, const MediaInfo& expected)
{
    if (!expected.hasAudio || !observations.timingChecksApply) {
        return {true, "Not applicable: audio duration is checked in NormalPlayback runs only", true};
    }
    if (observations.expectedDurationS == 0) {
        return {true, "Not applicable: stream configuration has no duration", true};
    }
    if (observations.audioPlaybackBuffers == 0 || observations.audioFirstPtsS < 0.0 || observations.audioLastPtsS < 0.0) {
        return {false, "No audio buffers with timestamps observed at the audio sink"};
    }
    const double spanS = observations.audioLastPtsS - observations.audioFirstPtsS;
    const double durationS = static_cast<double>(observations.expectedDurationS);
    if (std::fabs(spanS - durationS) > kAudioDurationToleranceS) {
        return {false, "Audio spans " + std::to_string(spanS) + " s, expected " + std::to_string(durationS) +
                           " s (tolerance " + std::to_string(kAudioDurationToleranceS) + " s)"};
    }
    return {true, "Audio spans " + std::to_string(spanS) + " s, matching the " + std::to_string(durationS) +
                      " s stream duration"};
}

/** Checks the pipeline's state changes: the expected preroll, no unexpected changes, and PLAYING at the end. */
NormalPlaybackCheck NormalPlaybackChecks::checkPipelineState(const PlaybackObservations& observations)
{
    const auto& changes = observations.pipelineStateChanges;
    auto describe = [](const std::pair<GstState, GstState>& change) {
        return std::string(gst_element_state_get_name(change.first)) + " to " +
               gst_element_state_get_name(change.second);
    };
    const std::vector<std::pair<GstState, GstState>> preroll = {
        {GST_STATE_NULL, GST_STATE_READY},
        {GST_STATE_READY, GST_STATE_PAUSED},
        {GST_STATE_PAUSED, GST_STATE_PLAYING},
    };
    if (changes.size() < preroll.size()) {
        return {false, "Pipeline did not complete preroll to PLAYING; observed " + std::to_string(changes.size()) +
                           " state change(s)"};
    }
    for (std::size_t i = 0; i < preroll.size(); ++i) {
        if (changes[i] != preroll[i]) {
            return {false, "Unexpected pipeline state change during preroll: " + describe(changes[i])};
        }
    }
    // After preroll, the only expected changes are PLAYING to PAUSED and PAUSED to PLAYING pairs, and only for PauseResume.
    for (std::size_t i = preroll.size(); i < changes.size(); ++i) {
        if (!observations.pauseTransitionsExpected) {
            return {false, "Unexpected pipeline state change: " + describe(changes[i])};
        }
        const bool pauseStep = (i - preroll.size()) % 2 == 0;
        const std::pair<GstState, GstState> expected = pauseStep
            ? std::make_pair(GST_STATE_PLAYING, GST_STATE_PAUSED)
            : std::make_pair(GST_STATE_PAUSED, GST_STATE_PLAYING);
        if (changes[i] != expected) {
            return {false, "Unexpected pipeline state change: " + describe(changes[i])};
        }
    }
    const GstState last = changes.back().second;
    if (last != GST_STATE_PLAYING) {
        return {false, std::string("Pipeline ended in ") + gst_element_state_get_name(last) + ", expected PLAYING"};
    }
    const std::size_t pauses = (changes.size() - preroll.size()) / 2;
    return {true, "Pipeline reached PLAYING with " + std::to_string(pauses) +
                      " pause(s) and no unexpected state changes"};
}

/** Checks the run reached EOS without an error or a GstValidate report. */
NormalPlaybackCheck NormalPlaybackChecks::checkCompletion(const PlaybackObservations& observations)
{
    UT_LOG("DEBUG checkCompletion invoked: reachedEos=%d", observations.reachedEos ? 1 : 0);
    if (observations.failed) {
        return {false, "Pipeline reported an error"};
    }
    if (observations.validateReportCount > 0) {
        return {false, "GstValidate reported " + std::to_string(observations.validateReportCount) + " issue(s)"};
    }
    if (!observations.reachedEos) {
        return {false, "Run stopped without reaching EOS"};
    }
    return {true, "Reached EOS"};
}

/* ---- Scenario-specific checks ---- */

namespace scenario_detail {

/** Seek landing and pause/resume positions: +/- 250 ms. */
constexpr double kPositionToleranceS = 0.25;
/** Allowed difference between the wall-clock pause length and the scenario duration. */
constexpr double kPauseDurationToleranceS = 0.5;
/** Wall-clock margin after a pause or resume before frames are counted, so state changes can settle. */
constexpr std::int64_t kPauseSettleUs = 500000;
/** Share of frame steps that must follow the playback direction. */
constexpr double kDirectionMajority = 0.8;
constexpr double kRateTolerance = 1e-3;
/** Problems listed per check before the rest are counted. */
constexpr std::size_t kMaxProblemsListed = 3;

using Kind = SinkTimelineEntry::Kind;

template <typename Check>
Check makeCheck(bool passed, const std::string& detail, bool implemented = true)
{
    Check check;
    check.passed = passed;
    check.implemented = implemented;
    check.detail = detail;
    return check;
}

/** A check that was not run or does not apply: it counts as passed and is logged as SKIPPED. */
template <typename Check>
Check makeSkipped(const std::string& detail)
{
    Check check;
    check.passed = true;
    check.skipped = true;
    check.detail = detail;
    return check;
}

template <typename Check>
Check notApplicable(const std::string& reason)
{
    return makeCheck<Check>(true, "Not applicable: " + reason);
}

template <typename Check>
Check notImplemented(const std::string& reason)
{
    return makeCheck<Check>(true, reason, false);
}

std::string trim(const std::string& text)
{
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return "";
    }
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

std::string lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

bool contains(const std::string& text, const std::string& token)
{
    return text.find(token) != std::string::npos;
}

std::string fmt(double value)
{
    std::ostringstream stream;
    stream.setf(std::ios::fixed);
    stream.precision(3);
    stream << value;
    return stream.str();
}

std::string resolutionName(int width, int height)
{
    return std::to_string(width) + "x" + std::to_string(height);
}

std::string seekCountDetail(std::size_t expected, std::size_t observed)
{
    return "expected " + std::to_string(expected) + " seek(s), observed " + std::to_string(observed) +
           " flush(es) after the first frame";
}

/** Joins the first few problems of one check into one line. */
std::string joinProblems(const std::vector<std::string>& problems)
{
    std::string text;
    for (std::size_t i = 0; i < problems.size() && i < kMaxProblemsListed; ++i) {
        text += problems[i] + "; ";
    }
    if (problems.size() > kMaxProblemsListed) {
        text += "and " + std::to_string(problems.size() - kMaxProblemsListed) + " more; ";
    }
    return text;
}

/** Reads the actions of a GstValidate scenario file. Blank lines and lines starting with '#' are skipped. */
std::vector<ScenarioAction> readScenario(const std::string& path)
{
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("cannot open scenario " + path);
    }
    std::vector<ScenarioAction> actions;
    std::string line;
    while (std::getline(file, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') {
            continue;
        }
        std::vector<std::string> parts;
        std::istringstream fields(line);
        std::string part;
        while (std::getline(fields, part, ',')) {
            parts.push_back(trim(part));
        }
        ScenarioAction action;
        action.name = parts.empty() ? "" : parts[0];
        for (std::size_t i = 1; i < parts.size(); ++i) {
            const auto equals = parts[i].find('=');
            if (equals != std::string::npos) {
                action.params[trim(parts[i].substr(0, equals))] = trim(parts[i].substr(equals + 1));
            }
        }
        actions.push_back(action);
    }
    return actions;
}

/** The inputs every suite's checks read: a copy of the run's timeline and the scenario's actions. */
struct ScenarioRun {
    std::vector<SinkTimelineEntry> sink;
    std::vector<PipelineTransition> transitions;
    std::vector<ScenarioAction> actions;
    std::string scenarioName;
    std::string mediaName;
};

ScenarioRun loadScenarioRun(ScenarioTimeline& timeline, const std::string& scenarioPath, const std::string& mediaPath)
{
    ScenarioRun run;
    {
        std::lock_guard<std::mutex> lock(timeline.sinkMutex);
        run.sink = timeline.sink;
    }
    run.transitions = timeline.transitions;
    run.actions = readScenario(scenarioPath);
    run.scenarioName = std::filesystem::path(scenarioPath).filename().string();
    run.mediaName = lower(std::filesystem::path(mediaPath).filename().string());
    return run;
}

std::vector<ScenarioAction> actionsNamed(const std::vector<ScenarioAction>& actions, const std::string& name)
{
    std::vector<ScenarioAction> matches;
    for (const ScenarioAction& action : actions) {
        if (action.name == name) {
            matches.push_back(action);
        }
    }
    return matches;
}

/** A PLAYING to PAUSED transition and the PAUSED to PLAYING transition that ends it. */
struct PausePair {
    PipelineTransition pause;
    PipelineTransition resume;
};

std::vector<PausePair> pairPauses(const std::vector<PipelineTransition>& transitions)
{
    std::vector<PausePair> pairs;
    for (std::size_t i = 0; i < transitions.size(); ++i) {
        if (!transitions[i].toPaused) {
            continue;
        }
        for (std::size_t j = i + 1; j < transitions.size(); ++j) {
            if (!transitions[j].toPaused) {
                pairs.push_back({transitions[i], transitions[j]});
                i = j;
                break;
            }
        }
    }
    return pairs;
}

/** One seek as seen at the video sink: the flush that starts it, its segment, and its first frame. */
struct SeekRecord {
    std::size_t flushIndex = 0;
    std::size_t endIndex = 0;
    bool segmentSeen = false;
    double rate = 1.0;
    bool landingSeen = false;
    double landingS = -1.0;
};

/** Groups the timeline into seeks. A flush before the first frame is the start of play, not a seek, and is skipped. */
std::vector<SeekRecord> buildSeekRecords(const std::vector<SinkTimelineEntry>& sink)
{
    std::vector<SeekRecord> records;
    bool buffersSeen = false;
    for (std::size_t i = 0; i < sink.size(); ++i) {
        const SinkTimelineEntry& entry = sink[i];
        if (entry.kind == Kind::FlushStop) {
            if (!buffersSeen) {
                continue;
            }
            if (!records.empty()) {
                records.back().endIndex = i;
            }
            SeekRecord record;
            record.flushIndex = i;
            record.endIndex = sink.size();
            records.push_back(record);
            continue;
        }
        if (entry.kind == Kind::Buffer) {
            buffersSeen = true;
        }
        if (records.empty()) {
            continue;
        }
        SeekRecord& record = records.back();
        if (entry.kind == Kind::Segment && !record.segmentSeen) {
            record.segmentSeen = true;
            record.rate = entry.rate;
        }
        if (entry.kind == Kind::Buffer && !record.landingSeen && entry.timeS >= 0.0) {
            record.landingSeen = true;
            record.landingS = entry.timeS;
        }
    }
    return records;
}

/** The last caps event before the given index, or null when there is none. */
const SinkTimelineEntry* capsBefore(const std::vector<SinkTimelineEntry>& sink, std::size_t index)
{
    for (std::size_t i = index; i-- > 0;) {
        if (sink[i].kind == Kind::Caps) {
            return &sink[i];
        }
    }
    return nullptr;
}

bool hasRateSeek(const std::vector<ScenarioAction>& seeks)
{
    return std::any_of(seeks.begin(), seeks.end(), [](const ScenarioAction& a) { return a.has("rate"); });
}

bool hasLandingSeek(const std::vector<ScenarioAction>& seeks)
{
    return std::any_of(seeks.begin(), seeks.end(), [](const ScenarioAction& a) { return !a.has("rate"); });
}

} // namespace scenario_detail

using namespace scenario_detail;

/* ---- Results for tests of other suites ---- */

PauseResumeResult PauseResumeChecks::notRun(const std::string& reason)
{
    PauseResumeResult result;
    result.pauseBehaviour = makeSkipped<PauseResumeCheck>("Not run: " + reason);
    return result;
}

SeekResult SeekChecks::notRun(const std::string& reason)
{
    SeekResult result;
    result.seekLanding = makeSkipped<SeekCheck>("Not run: " + reason);
    result.seekCapsPreserved = makeSkipped<SeekCheck>("Not run: " + reason);
    return result;
}

TrickModesResult TrickModesChecks::notRun(const std::string& reason)
{
    TrickModesResult result;
    result.trickRate = makeSkipped<TrickModesCheck>("Not run: " + reason);
    result.trickDirection = makeSkipped<TrickModesCheck>("Not run: " + reason);
    return result;
}

AdaptiveBitrateResult AdaptiveBitrateChecks::notRun(const std::string& reason)
{
    AdaptiveBitrateResult result;
    result.abrResolutionLadder = makeSkipped<AdaptiveBitrateCheck>("Not run: " + reason);
    return result;
}

MetadataPropagationResult MetadataPropagationChecks::notRun(const std::string& reason)
{
    MetadataPropagationResult result;
    result.metadataDynamicRange = makeSkipped<MetadataPropagationCheck>("Not run: " + reason);
    result.metadataPixelFormat = makeSkipped<MetadataPropagationCheck>("Not run: " + reason);
    result.metadataConsistency = makeSkipped<MetadataPropagationCheck>("Not run: " + reason);
    return result;
}

/* ---- PauseResumeChecks ---- */

PauseResumeResult PauseResumeChecks::evaluate(ScenarioTimeline& timeline,
                                              const std::string& scenarioPath,
                                              const std::string& mediaPath)
{
    PauseResumeResult result;
    try {
        const ScenarioRun run = loadScenarioRun(timeline, scenarioPath, mediaPath);
        result.pauseBehaviour = checkPauseBehaviour(actionsNamed(run.actions, "pause"), run.sink, run.transitions);
    } catch (const std::exception& error) {
        result.pauseBehaviour = makeCheck<PauseResumeCheck>(false, std::string("scenario could not be read: ") + error.what());
    }
    return result;
}

PauseResumeCheck PauseResumeChecks::checkPauseBehaviour(const std::vector<ScenarioAction>& pauses,
                                                        const std::vector<SinkTimelineEntry>& sink,
                                                        const std::vector<PipelineTransition>& transitions)
{
    if (pauses.empty()) {
        return makeCheck<PauseResumeCheck>(false, "scenario has no pause action");
    }
    const auto pairs = pairPauses(transitions);
    if (pairs.size() != pauses.size()) {
        return makeCheck<PauseResumeCheck>(false, "expected " + std::to_string(pauses.size()) + " pause(s), observed " +
                                                      std::to_string(pairs.size()));
    }

    std::vector<std::string> problems;
    for (std::size_t k = 0; k < pauses.size(); ++k) {
        const ScenarioAction& action = pauses[k];
        const PausePair& pair = pairs[k];
        const std::string label = "pause " + std::to_string(k + 1) + ": ";

        if (action.has("playback-time")) {
            const double at = action.number("playback-time");
            if (pair.pause.positionS < 0.0 || std::fabs(pair.pause.positionS - at) > kPositionToleranceS) {
                problems.push_back(label + "paused at " + fmt(pair.pause.positionS) + "s, expected " + fmt(at) + "s");
            }
        }
        if (action.has("duration")) {
            const double expected = action.number("duration");
            const double wall = static_cast<double>(pair.resume.wallUs - pair.pause.wallUs) / 1e6;
            if (std::fabs(wall - expected) > kPauseDurationToleranceS) {
                problems.push_back(label + "paused for " + fmt(wall) + "s, expected " + fmt(expected) + "s");
            }
        }
        if (pair.pause.positionS < 0.0 || pair.resume.positionS < 0.0 ||
            std::fabs(pair.resume.positionS - pair.pause.positionS) > kPositionToleranceS) {
            problems.push_back(label + "resumed at " + fmt(pair.resume.positionS) + "s, expected " +
                               fmt(pair.pause.positionS) + "s");
        }
        const std::int64_t from = pair.pause.wallUs + kPauseSettleUs;
        const std::int64_t to = pair.resume.wallUs - kPauseSettleUs;
        std::size_t buffers = 0;
        for (const SinkTimelineEntry& entry : sink) {
            if (entry.kind == Kind::Buffer && entry.wallUs > from && entry.wallUs < to) {
                ++buffers;
            }
        }
        if (buffers > 0) {
            problems.push_back(label + std::to_string(buffers) + " buffer(s) reached the sink while paused");
        }
    }

    if (!problems.empty()) {
        return makeCheck<PauseResumeCheck>(false, joinProblems(problems));
    }
    std::string detail = std::to_string(pauses.size()) + " pause(s): position, length and resume position ok";
    detail += ", no buffers while paused";
    return makeCheck<PauseResumeCheck>(true, detail);
}

/* ---- SeekChecks ---- */

SeekResult SeekChecks::evaluate(ScenarioTimeline& timeline,
                                const std::string& scenarioPath,
                                const std::string& mediaPath)
{
    SeekResult result;
    try {
        const ScenarioRun run = loadScenarioRun(timeline, scenarioPath, mediaPath);
        const auto seeks = actionsNamed(run.actions, "seek");
        result.seekLanding = checkSeekLanding(seeks, run.sink);
        result.seekCapsPreserved = checkSeekCapsPreserved(seeks, run.sink);
    } catch (const std::exception& error) {
        const std::string reason = std::string("scenario could not be read: ") + error.what();
        result.seekLanding = makeCheck<SeekCheck>(false, reason);
        result.seekCapsPreserved = makeCheck<SeekCheck>(false, reason);
    }
    return result;
}

SeekCheck SeekChecks::checkSeekLanding(const std::vector<ScenarioAction>& seeks,
                                       const std::vector<SinkTimelineEntry>& sink)
{
    if (!hasLandingSeek(seeks)) {
        return makeCheck<SeekCheck>(false, "scenario has no seek without a rate");
    }
    const auto records = buildSeekRecords(sink);
    if (records.size() != seeks.size()) {
        return makeCheck<SeekCheck>(false, seekCountDetail(seeks.size(), records.size()));
    }

    std::vector<std::string> problems;
    for (std::size_t k = 0; k < seeks.size(); ++k) {
        const ScenarioAction& action = seeks[k];
        if (action.has("rate")) {
            continue;
        }
        const SeekRecord& record = records[k];
        const double target = action.number("start");
        if (!record.landingSeen || std::fabs(record.landingS - target) > kPositionToleranceS) {
            problems.push_back("seek " + std::to_string(k + 1) + ": " +
                               (record.landingSeen ? "landed at " + fmt(record.landingS) + "s"
                                                   : std::string("no frame after the seek")) +
                               ", expected " + fmt(target) + "s");
        }
    }
    if (!problems.empty()) {
        return makeCheck<SeekCheck>(false, joinProblems(problems));
    }
    return makeCheck<SeekCheck>(true, "all landings within 250 ms of target");
}

SeekCheck SeekChecks::checkSeekCapsPreserved(const std::vector<ScenarioAction>& seeks,
                                             const std::vector<SinkTimelineEntry>& sink)
{
    if (seeks.empty()) {
        return makeCheck<SeekCheck>(false, "scenario has no seek action");
    }
    const auto records = buildSeekRecords(sink);
    if (records.size() != seeks.size()) {
        return makeCheck<SeekCheck>(false, seekCountDetail(seeks.size(), records.size()));
    }

    std::vector<std::string> problems;
    for (std::size_t k = 0; k < records.size(); ++k) {
        const SeekRecord& record = records[k];
        const SinkTimelineEntry* before = capsBefore(sink, record.flushIndex);
        if (!before) {
            continue;
        }
        for (std::size_t i = record.flushIndex; i < record.endIndex; ++i) {
            const SinkTimelineEntry& entry = sink[i];
            if (entry.kind == Kind::Caps &&
                (entry.colorimetry != before->colorimetry || entry.transfer != before->transfer)) {
                problems.push_back("seek " + std::to_string(k + 1) + ": caps changed from '" + before->colorimetry +
                                   "' to '" + entry.colorimetry + "'");
                break;
            }
        }
    }
    if (!problems.empty()) {
        return makeCheck<SeekCheck>(false, joinProblems(problems));
    }
    return makeCheck<SeekCheck>(true, "colorimetry and transfer unchanged across all seeks");
}

/* ---- TrickModesChecks ---- */

TrickModesResult TrickModesChecks::evaluate(ScenarioTimeline& timeline,
                                            const std::string& scenarioPath,
                                            const std::string& mediaPath)
{
    TrickModesResult result;
    try {
        const ScenarioRun run = loadScenarioRun(timeline, scenarioPath, mediaPath);
        const auto seeks = actionsNamed(run.actions, "seek");
        result.trickRate = checkTrickRate(seeks, run.sink);
        result.trickDirection = checkTrickDirection(seeks, run.sink);
    } catch (const std::exception& error) {
        const std::string reason = std::string("scenario could not be read: ") + error.what();
        result.trickRate = makeCheck<TrickModesCheck>(false, reason);
        result.trickDirection = makeCheck<TrickModesCheck>(false, reason);
    }
    return result;
}

TrickModesCheck TrickModesChecks::checkTrickRate(const std::vector<ScenarioAction>& seeks,
                                                 const std::vector<SinkTimelineEntry>& sink)
{
    if (!hasRateSeek(seeks)) {
        return makeCheck<TrickModesCheck>(false, "scenario has no seek with a rate");
    }
    const auto records = buildSeekRecords(sink);
    if (records.size() != seeks.size()) {
        return makeCheck<TrickModesCheck>(false, seekCountDetail(seeks.size(), records.size()));
    }

    std::vector<std::string> problems;
    for (std::size_t k = 0; k < seeks.size(); ++k) {
        const ScenarioAction& action = seeks[k];
        if (!action.has("rate")) {
            continue;
        }
        const SeekRecord& record = records[k];
        const double rate = action.number("rate");
        if (!record.segmentSeen || std::fabs(record.rate - rate) > kRateTolerance) {
            problems.push_back("seek " + std::to_string(k + 1) + ": segment rate " +
                               (record.segmentSeen ? fmt(record.rate) : std::string("missing")) + ", expected " +
                               fmt(rate));
        }
    }
    if (!problems.empty()) {
        return makeCheck<TrickModesCheck>(false, joinProblems(problems));
    }
    return makeCheck<TrickModesCheck>(true, "segment rate matches every rate seek");
}

TrickModesCheck TrickModesChecks::checkTrickDirection(const std::vector<ScenarioAction>& seeks,
                                                      const std::vector<SinkTimelineEntry>& sink)
{
    if (!hasRateSeek(seeks)) {
        return makeCheck<TrickModesCheck>(false, "scenario has no seek with a rate");
    }
    const auto records = buildSeekRecords(sink);
    if (records.size() != seeks.size()) {
        return makeCheck<TrickModesCheck>(false, seekCountDetail(seeks.size(), records.size()));
    }

    std::vector<std::string> problems;
    for (std::size_t k = 0; k < seeks.size(); ++k) {
        const ScenarioAction& action = seeks[k];
        if (!action.has("rate")) {
            continue;
        }
        const double rate = action.number("rate");
        if (std::fabs(rate - 1.0) <= kRateTolerance) {
            continue;
        }
        const SeekRecord& record = records[k];
        int increasing = 0;
        int decreasing = 0;
        bool havePrevious = false;
        double previous = 0.0;
        for (std::size_t i = record.flushIndex; i < record.endIndex; ++i) {
            const SinkTimelineEntry& entry = sink[i];
            if (entry.kind != Kind::Buffer || entry.timeS < 0.0) {
                continue;
            }
            if (havePrevious) {
                if (entry.timeS > previous) {
                    ++increasing;
                } else if (entry.timeS < previous) {
                    ++decreasing;
                }
            }
            previous = entry.timeS;
            havePrevious = true;
        }
        const int steps = increasing + decreasing;
        const bool forward = rate > 0.0;
        const int agreeing = forward ? increasing : decreasing;
        if (steps < 2 || agreeing < kDirectionMajority * steps) {
            problems.push_back("seek " + std::to_string(k + 1) + ": frames " + (forward ? "increasing" : "decreasing") +
                               " in " + std::to_string(agreeing) + " of " + std::to_string(steps) + " steps");
        }
    }
    if (!problems.empty()) {
        return makeCheck<TrickModesCheck>(false, joinProblems(problems));
    }
    return makeCheck<TrickModesCheck>(true, "frame order follows the requested direction");
}

/* ---- AdaptiveBitrateChecks ---- */

AdaptiveBitrateResult AdaptiveBitrateChecks::evaluate(ScenarioTimeline& timeline,
                                                      const std::string& scenarioPath,
                                                      const std::string& mediaPath,
                                                      bool mediaHasVideo)
{
    AdaptiveBitrateResult result;
    try {
        const ScenarioRun run = loadScenarioRun(timeline, scenarioPath, mediaPath);
        if (!mediaHasVideo) {
            result.abrResolutionLadder = notApplicable<AdaptiveBitrateCheck>("file has no video stream");
        } else {
            result.abrResolutionLadder = checkAbrLadder(run.sink, run.mediaName);
        }
    } catch (const std::exception& error) {
        result.abrResolutionLadder =
            makeCheck<AdaptiveBitrateCheck>(false, std::string("scenario could not be read: ") + error.what());
    }
    return result;
}

AdaptiveBitrateCheck AdaptiveBitrateChecks::checkAbrLadder(const std::vector<SinkTimelineEntry>& sink, const std::string& mediaName)
{
    // Ladder rungs from the lowest: 854x480, 1280x720, 1920x1080, 2560x1440.
    // Streams named with _2k_ (test 6002) step down from the top; the others step up from the bottom.
    static const std::vector<std::pair<int, int>> ladder = {{854, 480}, {1280, 720}, {1920, 1080}, {2560, 1440}};
    const bool descending = contains(mediaName, "_2k_");
    const std::vector<int> expected = descending ? std::vector<int>{3, 2, 1, 0} : std::vector<int>{0, 1, 2};

    std::vector<int> visited;
    std::string unknown;
    for (const SinkTimelineEntry& entry : sink) {
        if (entry.kind != Kind::Caps) {
            continue;
        }
        int rung = -1;
        for (std::size_t i = 0; i < ladder.size(); ++i) {
            if (ladder[i].first == entry.width && ladder[i].second == entry.height) {
                rung = static_cast<int>(i);
            }
        }
        if (rung < 0) {
            unknown += resolutionName(entry.width, entry.height) + " ";
            continue;
        }
        if (visited.empty() || visited.back() != rung) {
            visited.push_back(rung);
        }
    }

    auto rungNames = [](const std::vector<int>& rungs) {
        std::string text;
        for (int rung : rungs) {
            const auto& step = ladder[static_cast<std::size_t>(rung)];
            text += resolutionName(step.first, step.second) + " ";
        }
        return text;
    };

    if (!unknown.empty() || visited != expected) {
        std::string detail = "visited [" + rungNames(visited) + "], expected [" + rungNames(expected) + "]";
        if (!unknown.empty()) {
            detail += ", unexpected resolution(s) [" + unknown + "]";
        }
        return makeCheck<AdaptiveBitrateCheck>(false, detail);
    }
    return makeCheck<AdaptiveBitrateCheck>(true, "steps " + rungNames(visited));
}

/* ---- MetadataPropagationChecks ---- */

MetadataPropagationResult MetadataPropagationChecks::evaluate(ScenarioTimeline& timeline,
                                                              const std::string& scenarioPath,
                                                              const std::string& mediaPath,
                                                              bool mediaHasVideo)
{
    MetadataPropagationResult result;
    try {
        const ScenarioRun run = loadScenarioRun(timeline, scenarioPath, mediaPath);
        result.metadataDynamicRange = mediaHasVideo
            ? checkMetadataDynamicRange(run.sink, run.mediaName)
            : notApplicable<MetadataPropagationCheck>("file has no video stream");
        result.metadataPixelFormat = checkMetadataPixelFormat();
        result.metadataConsistency = checkMetadataConsistency();
    } catch (const std::exception& error) {
        const std::string reason = std::string("scenario could not be read: ") + error.what();
        result.metadataDynamicRange = makeCheck<MetadataPropagationCheck>(false, reason);
        result.metadataPixelFormat = makeCheck<MetadataPropagationCheck>(false, reason);
        result.metadataConsistency = makeCheck<MetadataPropagationCheck>(false, reason);
    }
    return result;
}

MetadataPropagationCheck MetadataPropagationChecks::checkMetadataDynamicRange(const std::vector<SinkTimelineEntry>& sink,
                                                                              const std::string& mediaName)
{
    if (contains(mediaName, "dolby_vision")) {
        return notImplemented<MetadataPropagationCheck>(
            "Dolby Vision profile check not implemented (profile to be confirmed by the team)");
    }
    if (contains(mediaName, "hdr10plus")) {
        return notImplemented<MetadataPropagationCheck>(
            "HDR10+ dynamic metadata check not implemented (method to be confirmed on target build)");
    }
    const bool hlg = contains(mediaName, "hlg");
    const bool hdr10 = !hlg && contains(mediaName, "hdr10");
    const bool sdr = !hlg && !hdr10 && contains(mediaName, "sdr");
    if (!hlg && !hdr10 && !sdr) {
        return notImplemented<MetadataPropagationCheck>("stream name does not say hdr10, hlg or sdr");
    }

    const std::string primaries = contains(mediaName, "bt2020") ? "bt2020" : "bt709";
    const std::string expectedName = hlg ? "HLG" : (hdr10 ? "HDR10" : "SDR");
    std::vector<std::string> problems;
    std::size_t capsEvents = 0;
    for (const SinkTimelineEntry& entry : sink) {
        if (entry.kind != Kind::Caps) {
            continue;
        }
        ++capsEvents;
        const std::string colorimetry = lower(entry.colorimetry);
        const std::string transfer = lower(entry.transfer) + " " + colorimetry;
        bool ok = contains(colorimetry, primaries);
        if (hlg) {
            ok = ok && contains(transfer, "arib-std-b67");
        }
        if (hdr10) {
            ok = ok && contains(transfer, "smpte2084");
        }
        if (sdr) {
            ok = ok && !contains(transfer, "smpte2084") && !contains(transfer, "arib-std-b67");
        }
        if (!ok) {
            problems.push_back(resolutionName(entry.width, entry.height) + " colorimetry='" + entry.colorimetry +
                               "' transfer='" + entry.transfer + "'");
        }
    }
    if (capsEvents == 0) {
        return makeCheck<MetadataPropagationCheck>(false, "no caps event reached the sink");
    }
    if (!problems.empty()) {
        return makeCheck<MetadataPropagationCheck>(false, joinProblems(problems));
    }
    return makeCheck<MetadataPropagationCheck>(
        true, expectedName + " with " + primaries + " on every caps event (" + std::to_string(capsEvents) + ")");
}

MetadataPropagationCheck MetadataPropagationChecks::checkMetadataPixelFormat()
{
    return notImplemented<MetadataPropagationCheck>("encoded caps carry no pixel format; needs the decoder output check");
}

MetadataPropagationCheck MetadataPropagationChecks::checkMetadataConsistency()
{
    return notImplemented<MetadataPropagationCheck>("needs 10 plays and a comparison across runs");
}
