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

/** @file vts_verification.cpp
 * @brief Uses libavformat to detect the audio and video streams in a
 * media file.
 */
#include "vts_verification.h"
#include <ut_log.h>


extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
} // end extern "C"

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

static constexpr double kPercentScale = 100.0;  // percent scale

namespace {

/**
 * @brief Converts an FFmpeg error code to a readable message.
 *
 * @param code FFmpeg error code.
 * @return Message text.
 */
std::string ffmpegError(int code)
{
    char message[AV_ERROR_MAX_STRING_SIZE];
    av_strerror(code, message, sizeof(message));
    return message;
} // end ffmpegError
} // namespace

namespace {
/**
 * @brief Maps an FFmpeg codec name to a GStreamer caps name.
 *
 * @param codec Codec name from avcodec_get_name().
 * @return GStreamer caps name.
 */
std::string capsForCodec(const std::string &codec)
{
    if (codec == "h264") {
        return "video/x-h264";
    } // end if
    if (codec == "hevc" || codec == "h265") {
        return "video/x-h265";
    } // end if
    if (codec == "mpeg2video") {
        return "video/mpeg";
    } // end if
    if (codec == "vp9") {
        return "video/x-vp9";
    } // end if
    if (codec == "av1") {
        return "video/x-av1";
    } // end if
    return "";
} // end capsForCodec


/**
 * @brief Formats a frame rate as text.
 *
 * @param numerator Frame rate numerator.
 * @param denominator Frame rate denominator.
 * @return Frame rate text.
 */
std::string framerateText(int numerator, int denominator)
{
    return std::to_string(numerator) + "/" +
           std::to_string(denominator);
} // end framerateText
} // namespace


/**
 * @brief Reads the container and stream information of a media file.
 *
 * @param mediaPath Media file path.
 * @return Detected video and audio information.
 */
DetectedVideoInfo_t
MediaStreamDetector_t::detect(const std::string &mediaPath)
{
    AVFormatContext *pFormatContext = nullptr;
    const int openResult = avformat_open_input(
        &pFormatContext, mediaPath.c_str(), nullptr, nullptr);
    if (openResult < 0) {
        throw std::runtime_error(
            "FFmpeg could not open media: " + mediaPath + " (" +
            ffmpegError(openResult) + ", code " +
            std::to_string(openResult) + ")");
    } // end if
    const auto closeInput = [](AVFormatContext *context) {
        avformat_close_input(&context);
    };
    std::unique_ptr<AVFormatContext, decltype(closeInput)> input(
        pFormatContext, closeInput);

    const int streamResult =
        avformat_find_stream_info(input.get(), nullptr);
    if (streamResult < 0) {
        throw std::runtime_error(
            "FFmpeg could not read media streams: " + mediaPath + " (" +
            ffmpegError(streamResult) + ", code " +
            std::to_string(streamResult) + ")");
    } // end if

    DetectedVideoInfo_t info;  // Detected video information
    for (unsigned int index = 0; index < input->nb_streams; ++index) {
        const AVStream *stream = input->streams[index];
        // Cover art is reported as a video stream but is not playable
        // video.
        if ((stream->disposition & AV_DISPOSITION_ATTACHED_PIC) != 0) {
            continue;
        } // end if
        if (stream->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
            if (info.bHasAudio == false) {
                info.iAudioSampleRate = stream->codecpar->sample_rate;
            } // end if
            info.bHasAudio = true;
        } else if (stream->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            if (info.bHasVideo == false) {
                info.capsName = capsForCodec(
                    avcodec_get_name(stream->codecpar->codec_id));
                info.width = stream->codecpar->width;
                info.height = stream->codecpar->height;
                const AVRational rate = stream->avg_frame_rate.num > 0
                                            ? stream->avg_frame_rate
                                            : stream->r_frame_rate;
                info.iFrameRateNumerator = rate.num;
                info.iFrameRateDenominator =
                    rate.den > 0 ? rate.den : 1;
            } // end if
            info.bHasVideo = true;
        } // end if
    } // end for
    return info;
} // end detect


/**
 * @brief Checks that the sink element accepts the caps of the media
 *        codec.
 *
 * @param sinkName Sink element name.
 * @param media Media information from the probe.
 */
void verifySinkSupportsCodec(const std::string &sinkName,
                             const MediaInfo_t &media)
{
    UT_LOG("DEBUG verifySinkSupportsCodec invoked: sink=%s caps=%s",
           sinkName.c_str(), media.capsName.c_str());
    GstElementFactory *pFactory =
        gst_element_factory_find(sinkName.c_str());
    if (pFactory == nullptr) {
        throw std::runtime_error("Video sink factory not found: " +
                                 sinkName);
    } // end if
    if (gst_element_factory_list_is_type(
            pFactory, GST_ELEMENT_FACTORY_TYPE_SINK) == FALSE) {
        gst_object_unref(pFactory);
        throw std::runtime_error(
            "Configured video sink is not a sink: " + sinkName);
    } // end if
    if (media.capsName.empty() == true) {
        gst_object_unref(pFactory);
        throw std::runtime_error(
            "Video codec is not supported by the checks for sink " +
            sinkName);
    } // end if
    GstCaps *pCodecCaps = gst_caps_from_string(media.capsName.c_str());
    if (pCodecCaps == nullptr) {
        gst_object_unref(pFactory);
        throw std::runtime_error("Cannot build caps " + media.capsName +
                                 " for sink " + sinkName);
    } // end if
    bool bSupported = false;  // True when the caps are supported
    for (const GList *pad =
             gst_element_factory_get_static_pad_templates(pFactory);
         pad; pad = pad->next) {
        auto *padTemplate =
            static_cast<GstStaticPadTemplate *>(pad->data);
        if (padTemplate->direction != GST_PAD_SINK) {
            continue;
        } // end if
        GstCaps *pSinkCaps =
            gst_static_pad_template_get_caps(padTemplate);
        bSupported = gst_caps_can_intersect(pCodecCaps, pSinkCaps);
        gst_caps_unref(pSinkCaps);
        if (bSupported == true) {
            break;
        } // end if
    }
    gst_caps_unref(pCodecCaps);
    gst_object_unref(pFactory);
    if (bSupported == false) {
        throw std::runtime_error("Video sink '" + sinkName +
                                 "' does not advertise support for " +
                                 media.capsName);
    } // end if
} // end verifySinkSupportsCodec


/**
 * @brief Evaluates all normal-playback checks against the recorded
 *        observations.
 *
 * @param observations Observations recorded during playback.
 * @param configuration Test configuration for the run.
 * @param expected Media information the run expects.
 * @param expectedVideoFrames Expected number of video frames.
 * @return Overall playback result.
 */
NormalPlaybackResult_t NormalPlaybackChecks_t::evaluate(
    const PlaybackObservations_t &observations,
    const L4Configuration_t &configuration, const MediaInfo_t &expected,
    std::uint32_t expectedVideoFrames)
{
    UT_LOG("DEBUG evaluate invoked: hasVideo=%d",
           expected.bHasVideo ? 1 : 0);
    NormalPlaybackResult_t result;  // Normal playback check result
    result.completion = checkCompletion(observations);
    result.pipelineState = checkPipelineState(observations);
    result.audioCaps = checkAudioCaps(observations, expected);
    result.audioDuration = checkAudioDuration(observations, expected);
    if (expected.bHasVideo == false) {
        const NormalPlaybackCheck_t notApplicable{
            true, "Not applicable: file has no video stream", true};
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
    } // end if
#ifdef L4_AMLOGIC_PLATFORM
    result.decoderDimensions = observations.decoderDimensions;
    result.decoderDropCount = observations.decoderDropCount;
    result.decoderFrameErrorCount = observations.decoderFrameErrorCount;
    result.decoderHardwareErrorCount =
        observations.decoderHardwareErrorCount;
#else
    result.decoderDimensions = {
        true,
        "Not applicable: decoder dimensions check is not implemented "
        "for this platform",
        true};
    result.decoderDropCount = {
        true,
        "Not applicable: decoder drop count check is not implemented "
        "for this platform",
        true};
    result.decoderFrameErrorCount = {
        true,
        "Not applicable: decoder frame error count check is not "
        "implemented for this platform",
        true};
    result.decoderHardwareErrorCount = {
        true,
        "Not applicable: decoder hardware error count check is not "
        "implemented for this platform",
        true};
#endif
    result.decoderLifecycle = checkDecoderLifecycle(observations);
    result.caps = checkCaps(observations, expected);
    result.bufferFlow = checkBufferFlow(observations);
    result.bufferStatus = checkBufferStatus(observations, configuration,
                                            expectedVideoFrames);
    // A/V sync compares audio with video, so it does not apply to a
    // video-only file.
    result.avSync =
        expected.bHasAudio
            ? checkAvSync(observations)
            : NormalPlaybackCheck_t{true,
                                    "Not applicable: file has no audio "
                                    "stream; A/V sync not checked",
                                    true};
    return result;
} // end evaluate


/**
 * @brief Checks that the decoder reached the expected lifecycle states.
 *
 * @param observations Observations recorded during playback.
 * @return Check result.
 */
NormalPlaybackCheck_t NormalPlaybackChecks_t::checkDecoderLifecycle(
    const PlaybackObservations_t &observations)
{
    UT_LOG("DEBUG checkDecoderLifecycle invoked: sinkStates=%lu",
           static_cast<unsigned long>(
               observations.sinkStateHistory.size()));
    if (observations.bSinkDecodeErrorSignalConnected == false) {
        return {false, "Sink does not expose a decode-error-callback "
                       "signal; cannot verify decoder errors"};
    } // end if
    if (observations.bSinkDecodeErrorDetected == true) {
        return {false,
                "Sink reported a decode error (decode-error-callback "
                "code=" +
                    std::to_string(observations.uiSinkDecodeErrorCode) +
                    ")"};
    } // end if
    const auto &states = observations.sinkStateHistory;
    const auto paused =
        std::find(states.begin(), states.end(), GST_STATE_PAUSED);
    if (paused == states.end()) {
        return {false, "Video sink never reached PAUSED"};
    } // end if
    if (std::find(paused, states.end(), GST_STATE_PLAYING) ==
        states.end()) {
        return {false, "Video sink did not reach PLAYING after PAUSED"};
    } // end if
    if (observations.bPipelineReachedPlaying == false) {
        return {false, "Pipeline never reached PLAYING"};
    } // end if
    if (observations.bFirstFrameSeen == false) {
        return {false, "No first video frame observed at the sink"};
    } // end if
    return {true, "Video sink went PAUSED to PLAYING; pipeline reached "
                  "PLAYING and rendered a first frame"};
} // end checkDecoderLifecycle


/**
 * @brief Checks the negotiated caps against the media information.
 *
 * @param observations Observations recorded during playback.
 * @param expected Media information the run expects.
 * @return Check result.
 */
NormalPlaybackCheck_t NormalPlaybackChecks_t::checkCaps(
    const PlaybackObservations_t &observations,
    const MediaInfo_t &expected)
{
    UT_LOG("DEBUG checkCaps invoked: capsSeen=%d",
           observations.bCapsSeen ? 1 : 0);
    if (observations.bCapsSeen == false ||
        observations.negotiatedCaps.empty() == true) {
        return {false, "No caps event observed at the video sink pad"};
    } // end if
    if (observations.negotiatedCaps.find("video/x-h264") !=
            std::string::npos &&
        observations.negotiatedCaps.find("alignment=(string)au") ==
            std::string::npos) {
        return {false, "H.264 caps missing alignment=au: " +
                           observations.negotiatedCaps};
    } // end if
    if (expected.width > 0 &&
        (observations.iCapsWidth != expected.width ||
         observations.iCapsHeight != expected.height)) {
        return {false, "Caps resolution " +
                           std::to_string(observations.iCapsWidth) +
                           "x" +
                           std::to_string(observations.iCapsHeight) +
                           " differs from file " +
                           std::to_string(expected.width) + "x" +
                           std::to_string(expected.height)};
    } // end if
    if (expected.iFrameRateNumerator > 0) {
        const std::string expectedRate =
            framerateText(expected.iFrameRateNumerator,
                          expected.iFrameRateDenominator);
        if (observations.iCapsFrameRateNumerator == 0) {
            return {false,
                    "Caps have no framerate; file is " + expectedRate};
        } // end if
        if (gst_util_fraction_compare(
                observations.iCapsFrameRateNumerator,
                observations.iCapsFrameRateDenominator,
                expected.iFrameRateNumerator,
                expected.iFrameRateDenominator) != 0) {
            return {false,
                    "Caps framerate " +
                        framerateText(
                            observations.iCapsFrameRateNumerator,
                            observations.iCapsFrameRateDenominator) +
                        " differs from file " + expectedRate};
        } // end if
    } // end if
    return {true, "Negotiated caps: " + observations.negotiatedCaps};
} // end checkCaps


/**
 * @brief Checks that buffers flowed through the sink.
 *
 * @param observations Observations recorded during playback.
 * @return Check result.
 */
NormalPlaybackCheck_t NormalPlaybackChecks_t::checkBufferFlow(
    const PlaybackObservations_t &observations)
{
    UT_LOG(
        "DEBUG checkBufferFlow invoked: buffers=%llu",
        static_cast<unsigned long long>(observations.playbackBuffers));
    if (observations.playbackBuffers == 0) {
        return {false, "No buffers observed at the video sink pad"};
    } // end if
    return {true, std::to_string(observations.playbackBuffers) +
                      " buffers observed"};
} // end checkBufferFlow


/**
 * @brief Checks buffer counts and dropped frames against the configured
 *        limits.
 *
 * @param observations Observations recorded during playback.
 * @param configuration Test configuration for the run.
 * @param expectedVideoFrames Expected number of video frames.
 * @return Check result.
 */
NormalPlaybackCheck_t NormalPlaybackChecks_t::checkBufferStatus(
    const PlaybackObservations_t &observations,
    const L4Configuration_t &configuration,
    std::uint32_t expectedVideoFrames)
{
    UT_LOG("DEBUG checkBufferStatus invoked: thresholdPercent=%.4f "
           "allowedFrameDrops=%u expectedVideoFrames=%u",
           configuration.frameDropThresholdPercent,
           configuration.uiAllowedFrameDrops, expectedVideoFrames);
    const bool bUseSinkStats =
        observations.bSinkStatsAvailable &&
        observations.sinkStatsDroppedFrames >=
            observations.qosDroppedFrames;
    const std::uint64_t droppedFrames =
        bUseSinkStats ? observations.sinkStatsDroppedFrames
                      : observations.qosDroppedFrames;
    const std::string droppedSource =
        bUseSinkStats
            ? "sink stats property"
            : "QOS from '" + observations.qosDroppedSource + "'";
    const bool judgedByPercent = expectedVideoFrames > 0;
    const double droppedPercent =
        judgedByPercent
            ? kPercentScale * static_cast<double>(droppedFrames) /
                  static_cast<double>(expectedVideoFrames)
            : 0.0;
    if (judgedByPercent == true) {
        if (droppedPercent > configuration.frameDropThresholdPercent) {
            return {false,
                    "Dropped " + std::to_string(droppedFrames) +
                        " of " + std::to_string(expectedVideoFrames) +
                        " frames (" + std::to_string(droppedPercent) +
                        "%, source: " + droppedSource +
                        "), exceeding threshold " +
                        std::to_string(
                            configuration.frameDropThresholdPercent) +
                        "%"};
        } // end if
    } else if (droppedFrames > configuration.uiAllowedFrameDrops) {
        return {false,
                "Dropped " + std::to_string(droppedFrames) +
                    " frames (source: " + droppedSource +
                    "), exceeding allowed " +
                    std::to_string(configuration.uiAllowedFrameDrops)};
    } // end if
    if (observations.bUnderflowSignalConnected == false) {
        return {false,
                "Sink does not expose a buffer-underflow-callback "
                "signal; cannot verify buffer underrun"};
    } // end if
    if (observations.sinkBufferUnderflowCount > 0) {
        return {false, "Sink reported " +
                           std::to_string(
                               observations.sinkBufferUnderflowCount) +
                           " buffer-underflow-callback event(s)"};
    } // end if
    std::string detail;  // Detail text
    if (judgedByPercent == true) {
        detail =
            std::to_string(droppedFrames) + " of " +
            std::to_string(expectedVideoFrames) + " frames dropped (" +
            std::to_string(droppedPercent) +
            "%, source: " + droppedSource + "; threshold " +
            std::to_string(configuration.frameDropThresholdPercent) +
            "%)";
    } else {
        detail =
            std::to_string(droppedFrames) +
            " frames dropped (source: " + droppedSource + "; allowed " +
            std::to_string(configuration.uiAllowedFrameDrops) + ")";
    } // end if
    if (observations.bSinkStatsAvailable == true) {
        detail += "; sink rendered_frames=" +
                  std::to_string(observations.sinkStatsRenderedFrames);
    } // end if
    detail += "; sink buffer_underflows=" +
              std::to_string(observations.sinkBufferUnderflowCount);
    return {true, detail};
} // end checkBufferStatus


/**
 * @brief Checks audio and video synchronisation from the PTS errors.
 *
 * @param observations Observations recorded during playback.
 * @return Check result.
 */
NormalPlaybackCheck_t NormalPlaybackChecks_t::checkAvSync(
    const PlaybackObservations_t &observations)
{
    UT_LOG("DEBUG checkAvSync invoked: ptsSignalConnected=%d",
           observations.bSinkPtsErrorSignalConnected ? 1 : 0);
    if (observations.bSinkPtsErrorSignalConnected == false) {
        return {false, "Sink does not expose a pts-error-callback "
                       "signal; cannot verify A/V sync"};
    } // end if
    if (observations.bSinkPtsErrorDetected == true) {
        return {false,
                "Sink reported a PTS error (pts-error-callback code=" +
                    std::to_string(observations.uiSinkPtsErrorCode) +
                    ")"};
    } // end if
    return {true,
            "No PTS errors reported by the sink's pts-error-callback"};
} // end checkAvSync


/**
 * @brief Checks the audio caps against the media information.
 *
 * @param observations Observations recorded during playback.
 * @param expected Media information the run expects.
 * @return Check result.
 */
NormalPlaybackCheck_t NormalPlaybackChecks_t::checkAudioCaps(
    const PlaybackObservations_t &observations,
    const MediaInfo_t &expected)
{
    if (expected.bHasAudio == false) {
        return {true, "Not applicable: file has no audio stream", true};
    } // end if
    if (observations.bAudioCapsSeen == false ||
        observations.audioNegotiatedCaps.empty() == true) {
        return {false, "No caps event observed at the audio sink pad"};
    } // end if
    if (observations.bAudioCapsRaw == false) {
        return {true, "Encoded audio caps at the sink (passthrough): " +
                          observations.audioNegotiatedCaps};
    } // end if
    if (expected.iAudioSampleRate > 0 &&
        observations.iAudioCapsRate != expected.iAudioSampleRate) {
        return {false, "Audio caps sample rate " +
                           std::to_string(observations.iAudioCapsRate) +
                           " Hz differs from file " +
                           std::to_string(expected.iAudioSampleRate) +
                           " Hz"};
    } // end if
    return {true, "Negotiated audio caps: " +
                      observations.audioNegotiatedCaps};
} // end checkAudioCaps

/** Allowed difference between the audio PTS span and the configured
 * stream duration, in seconds. */
constexpr double gAudioDurationToleranceS = 0.25;


/**
 * @brief Checks the audio duration against the expected duration.
 *
 * @param observations Observations recorded during playback.
 * @param expected Media information the run expects.
 * @return Check result.
 */
NormalPlaybackCheck_t NormalPlaybackChecks_t::checkAudioDuration(
    const PlaybackObservations_t &observations,
    const MediaInfo_t &expected)
{
    if (expected.bHasAudio == false ||
        observations.bTimingChecksApply == false) {
        return {true,
                "Not applicable: audio duration is checked in "
                "NormalPlayback runs only",
                true};
    } // end if
    if (observations.expectedDurationS == 0) {
        return {true,
                "Not applicable: stream configuration has no duration",
                true};
    } // end if
    if (observations.audioPlaybackBuffers == 0 ||
        observations.audioFirstPtsS < 0.0 ||
        observations.audioLastPtsS < 0.0) {
        return {false, "No audio buffers with timestamps observed at "
                       "the audio sink"};
    } // end if
    const double spanS =
        observations.audioLastPtsS - observations.audioFirstPtsS;
    const double uiDurationS =
        static_cast<double>(observations.expectedDurationS);
    if (std::fabs(spanS - uiDurationS) > gAudioDurationToleranceS) {
        return {false,
                "Audio spans " + std::to_string(spanS) +
                    " s, expected " + std::to_string(uiDurationS) +
                    " s (tolerance " +
                    std::to_string(gAudioDurationToleranceS) + " s)"};
    } // end if
    return {true, "Audio spans " + std::to_string(spanS) +
                      " s, matching the " +
                      std::to_string(uiDurationS) +
                      " s stream duration"};
} // end checkAudioDuration


/**
 * @brief Checks that the pipeline reached the expected states.
 *
 * @param observations Observations recorded during playback.
 * @return Check result.
 */
NormalPlaybackCheck_t NormalPlaybackChecks_t::checkPipelineState(
    const PlaybackObservations_t &observations)
{
    const auto &changes = observations.pipelineStateChanges;
    auto describe = [](const std::pair<GstState, GstState> &change) {
        return std::string(gst_element_state_get_name(change.first)) +
               " to " + gst_element_state_get_name(change.second);
    };
    const std::vector<std::pair<GstState, GstState>> preroll = {
        {GST_STATE_NULL, GST_STATE_READY},
        {GST_STATE_READY, GST_STATE_PAUSED},
        {GST_STATE_PAUSED, GST_STATE_PLAYING},
    };
    if (changes.size() < preroll.size()) {
        return {
            false,
            "Pipeline did not complete preroll to PLAYING; observed " +
                std::to_string(changes.size()) + " state change(s)"};
    } // end if
    for (std::size_t i = 0; i < preroll.size(); ++i) {
        if (changes[i] != preroll[i]) {
            return {
                false,
                "Unexpected pipeline state change during preroll: " +
                    describe(changes[i])};
        } // end if
    } // end for
    if (changes.size() > preroll.size()) {
        return {false, "Unexpected pipeline state change: " +
                           describe(changes[preroll.size()])};
    } // end if
    return {
        true,
        "Pipeline reached PLAYING with no unexpected state changes"};
} // end checkPipelineState


/**
 * @brief Checks that playback completed.
 *
 * @param observations Observations recorded during playback.
 * @return Check result.
 */
NormalPlaybackCheck_t NormalPlaybackChecks_t::checkCompletion(
    const PlaybackObservations_t &observations)
{
    UT_LOG("DEBUG checkCompletion invoked: reachedEos=%d",
           observations.bReachedEos ? 1 : 0);
    if (observations.bFailed == true) {
        return {false, "Pipeline reported an error"};
    } // end if
    if (observations.validateCriticalReportCount > 0) {
        return {false,
                "GstValidate reported " +
                    std::to_string(
                        observations.validateCriticalReportCount) +
                    " critical report(s)"};
    } // end if
    if (observations.bReachedEos == false) {
        return {false, "Run stopped without reaching EOS"};
    } // end if
    return {true, "Reached EOS"};
} // end checkCompletion
// End vts_verification.cpp
