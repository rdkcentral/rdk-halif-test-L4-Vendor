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
 * @brief Checks that the sink received the caps declared for the
 *        platform in platform.yaml.
 *
 * Both strings are parsed into GstCaps. The check passes when they
 * share at least one format. An empty declared value skips the check.
 * Runs after playback, because the negotiated caps are only known then.
 *
 * @param observations Observations recorded during playback.
 * @param declaredCaps Declared sink input caps; empty skips the check.
 * @return Check result.
 */
NormalPlaybackCheck_t verifySinkSupportsCodec(
    const PlaybackObservations_t &observations,
    const std::string &declaredCaps)
{
    if (declaredCaps.empty() == true) {
        return {true,
                "Not applicable: no sink input caps declared for this "
                "platform",
                true};
    } // end if
    if (observations.bCapsSeen == false ||
        observations.negotiatedCaps.empty() == true) {
        return {false, "No caps event observed at the video sink pad"};
    } // end if
    GstCaps *pDeclared = gst_caps_from_string(declaredCaps.c_str());
    GstCaps *pNegotiated =
        gst_caps_from_string(observations.negotiatedCaps.c_str());
    if (pDeclared == nullptr || pNegotiated == nullptr) {
        if (pDeclared != nullptr) {
            gst_caps_unref(pDeclared);
        } // end if
        if (pNegotiated != nullptr) {
            gst_caps_unref(pNegotiated);
        } // end if
        return {false, "Cannot parse declared caps '" + declaredCaps +
                           "' or negotiated caps '" +
                           observations.negotiatedCaps + "'"};
    } // end if
    const bool bMatch =
        gst_caps_can_intersect(pDeclared, pNegotiated) == TRUE;
    gst_caps_unref(pDeclared);
    gst_caps_unref(pNegotiated);
    if (bMatch == false) {
        return {false, "Sink input caps '" + observations.negotiatedCaps +
                           "' do not match platform caps '" +
                           declaredCaps + "'"};
    } // end if
    return {true, "Sink input caps '" + observations.negotiatedCaps +
                      "' match platform caps '" + declaredCaps + "'"};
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
        result.decoderDrops = notApplicable;
        result.decoderErrors = notApplicable;
        result.decoderOverflows = notApplicable;
        result.decoderInputErrors = notApplicable;
        result.realtekDecoderDropped = notApplicable;
        result.realtekDecoderErrors = notApplicable;
        result.realtekDecoderOverflows = notApplicable;
        result.decoderLifecycle = notApplicable;
        result.caps = notApplicable;
        result.bufferFlow = notApplicable;
        result.bufferStatus = notApplicable;
        result.avSync = notApplicable;
        result.sinkInputCaps = notApplicable;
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
    result.sinkInputCaps =
        verifySinkSupportsCodec(observations, configuration.videoSinkCaps);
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

#ifdef L4_BROADCOM_PLATFORM
    result.decoderDrops = observations.decoderDrops;
    result.decoderErrors = observations.decoderErrors;
    result.decoderOverflows = observations.decoderOverflows;
    result.decoderInputErrors = observations.decoderInputErrors;
#else
    result.decoderDrops = {
        true,
        "Not applicable: Broadcom decoder drops check is not "
        "implemented for this platform",
        true};
    result.decoderErrors = {
        true,
        "Not applicable: Broadcom decoder errors check is not "
        "implemented for this platform",
        true};
    result.decoderOverflows = {
        true,
        "Not applicable: Broadcom decoder overflows check is not "
        "implemented for this platform",
        true};
    result.decoderInputErrors = {
        true,
        "Not applicable: Broadcom decoder input errors check is not "
        "implemented for this platform",
        true};
#endif

#ifdef L4_REALTEK_PLATFORM
    result.realtekDecoderDropped = observations.realtekDecoderDropped;
    result.realtekDecoderErrors = observations.realtekDecoderErrors;
    result.realtekDecoderOverflows = observations.realtekDecoderOverflows;
#else
    result.realtekDecoderDropped = {
        true,
        "Not applicable: Realtek decoder dropped check is not "
        "implemented for this platform",
        true};
    result.realtekDecoderErrors = {
        true,
        "Not applicable: Realtek decoder errors check is not "
        "implemented for this platform",
        true};
    result.realtekDecoderOverflows = {
        true,
        "Not applicable: Realtek decoder overflows check is not "
        "implemented for this platform",
        true};
#endif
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

#ifdef L4_REALTEK_PLATFORM
    // The Realtek sink does not expose decode-error-callback.
    if (observations.bSinkDecodeErrorSignalConnected == false) {
        return {true,
                "Not applicable: decode-error-callback signal is not "
                "present in the platform",
                true};
    } // end if
#else
    if (observations.bSinkDecodeErrorSignalConnected == false) {
        return {false, "Sink does not expose a decode-error-callback "
                       "signal; cannot verify decoder errors"};
    } // end if
#endif

    if (observations.bSinkDecodeErrorDetected == true) {
        return {false,
                "Sink reported a decode error (decode-error-callback "
                "code=" +
                    std::to_string(observations.uiSinkDecodeErrorCode) +
                    ", count=" +
                    std::to_string(observations.uiSinkDecodeErrorCount) +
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
                    ", count=" +
                    std::to_string(observations.uiSinkPtsErrorCount) +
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


/**
 * @brief Gets the total number of video frames in a media file using
 *        libavformat (FFmpeg library).
 *
 * @param mediaPath Path to the media file.
 * @return Total video frames, or 0 if unavailable or on error.
 */
std::uint64_t getVideoFrameCount(const std::string &mediaPath)
{
    AVFormatContext *pFormatContext = nullptr;
    const int openResult = avformat_open_input(
        &pFormatContext, mediaPath.c_str(), nullptr, nullptr);
    if (openResult < 0) {
        UT_LOG("WARNING: Could not open media file to get frame count");
        return 0;
    } // end if
    const auto closeInput = [](AVFormatContext *context) {
        avformat_close_input(&context);
    };
    std::unique_ptr<AVFormatContext, decltype(closeInput)> input(
        pFormatContext, closeInput);

    const int streamResult =
        avformat_find_stream_info(input.get(), nullptr);
    if (streamResult < 0) {
        UT_LOG("WARNING: Could not read media streams to get frame count");
        return 0;
    } // end if

    // Find the first video stream
    int videoStreamIndex = -1;  // Index of the first video stream
    for (unsigned int index = 0; index < input->nb_streams; ++index) {
        const AVStream *stream = input->streams[index];
        // Skip attached pictures (cover art)
        if ((stream->disposition & AV_DISPOSITION_ATTACHED_PIC) != 0) {
            continue;
        } // end if
        if (stream->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            videoStreamIndex = index;
            break;
        } // end if
    } // end for

    if (videoStreamIndex < 0) {
        UT_LOG("WARNING: No video stream found in media file");
        return 0;
    } // end if

    const AVStream *videoStream = input->streams[videoStreamIndex];
    
    // Try to get frame count from stream metadata
    if (videoStream->nb_frames > 0) {
        return static_cast<std::uint64_t>(videoStream->nb_frames);
    } // end if

    // Fallback: calculate from duration and framerate
    if (videoStream->duration > 0 &&
        videoStream->time_base.num > 0 &&
        videoStream->time_base.den > 0) {
        const double durationS =
            static_cast<double>(videoStream->duration) *
            static_cast<double>(videoStream->time_base.num) /
            static_cast<double>(videoStream->time_base.den);
        const AVRational rate = videoStream->avg_frame_rate.num > 0
                                    ? videoStream->avg_frame_rate
                                    : videoStream->r_frame_rate;
        if (rate.num > 0 && rate.den > 0) {
            const double framerate = static_cast<double>(rate.num) /
                                     static_cast<double>(rate.den);
            const std::uint64_t frameCount =
                static_cast<std::uint64_t>(durationS * framerate + 0.5);
            return frameCount;
        } // end if
    } // end if

    UT_LOG("WARNING: Could not determine total frame count from media file");
    return 0;
} // end getVideoFrameCount
// End vts_verification.cpp
