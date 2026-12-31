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

/** @file vts_media_framework.cpp
 * @brief Runs a GstValidate scenario file on the platform pipeline and
 * evaluates the run.
 *
 * The scenario file is read by GstValidate from the device
 * (scenario_dir in the AV test configuration). The platform pipeline is
 * created by PipelineManagementLayer_t; GstValidate monitors are
 * attached to it.
 */
#include "vts_audio_video.h"

#include <ut.h>
#include <ut_log.h>

#include <cstring>

#include "vts_configuration.h"
#include "vts_pipeline_management.h"
#include "vts_verification.h"

#ifdef L4_AMLOGIC_PLATFORM
#include "vts_amlogic_verification.h"
#endif

#ifdef L4_BROADCOM_PLATFORM
#include "vts_broadcom_verification.h"
#endif

#ifdef L4_REALTEK_PLATFORM
#include "vts_realtek_verification.h"
#endif

#include <gst/gst.h>
#include <gst/validate/validate.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>

static constexpr unsigned int uiSinkStatsIntervalMs = 250;  // period ms

namespace {

namespace fs = std::filesystem;


/**
 * @brief Initializes GStreamer and GstValidate once per process and
 *        returns the shared runner.
 *
 * @return Shared runner, or nullptr when it cannot be created.
 */
GstValidateRunner *ensureGstValidateInitialized()
{
    static GstValidateRunner *runner = nullptr;
    static std::once_flag once;
    std::call_once(once, [] {
        gst_init(nullptr, nullptr);
        gst_validate_init();
        runner = gst_validate_runner_new();
    });
    return runner;
} // end ensureGstValidateInitialized

struct GstObjectDeleter_t {
    /**
     * @brief Releases one reference to a GStreamer object or GLib main
     *        loop when it is not null.
     *
     * @param object Object to release.
     */
    void operator()(gpointer object) const
    {
        if (object != nullptr) {
            gst_object_unref(object);
        } // end if
    } // end operator()
};

template <typename T>
using GstObjectPtr_t = std::unique_ptr<T, GstObjectDeleter_t>;

struct MainLoopDeleter_t {
    /**
     * @brief Releases one reference to a GStreamer object or GLib main
     *        loop when it is not null.
     *
     * @param loop GLib main loop to release.
     */
    void operator()(GMainLoop *loop) const
    {
        if (loop != nullptr) {
            g_main_loop_unref(loop);
        } // end if
    } // end operator()
};

using MainLoopPtr_t = std::unique_ptr<GMainLoop, MainLoopDeleter_t>;

struct RunContext_t {
    GMainLoop *loop = nullptr;
    GstElement *pipeline = nullptr;
    GstElement *sink = nullptr;
    PlaybackObservations_t observations;  // Playback observations
    MediaInfo_t expectedMedia;  // Expected media information
    unsigned int uiAllowedDecoderDrops = 0;  // Allowed decoder drops
    /** Audio sink buffers and their PTS, used by the audio duration
     * check. */
    ScenarioTimeline_t audioTimeline;  // Timeline of audio events
    bool bWatchdogFired = false;  // True when watchdog timeout fired
};


/**
 * @brief Records the decoder output dimensions check on Amlogic builds.
 *        Does nothing on other platforms.
 *
 * @param context Run state, updated in place.
 */
void poll_decoder_dimensions(RunContext_t *context)
{
#ifdef L4_AMLOGIC_PLATFORM
    if (context->expectedMedia.bHasVideo == false ||
        context->observations.bPipelineReachedPlaying == false) {
        return;
    } // end if
    const auto check = validateAmlogicFrameDimensions(
        context->expectedMedia.width, context->expectedMedia.height);
    auto &observations = context->observations;
    if (observations.bDecoderDimensionsObserved == false ||
        observations.decoderDimensions.bPassed == true) {
        if (check.bAvailable == true ||
            observations.bDecoderDimensionsObserved == false) {
            observations.decoderDimensions = {check.bPassed,
                                              check.detail};
        } // end if
    } // end if
    observations.bDecoderDimensionsObserved =
        observations.bDecoderDimensionsObserved || check.bAvailable;
#else
    (void)context;
#endif
} // end poll_decoder_dimensions


/**
 * @brief Records the decoder dropped-frame check on Amlogic builds.
 *        Does nothing on other platforms.
 *
 * @param context Run state, updated in place.
 */
void poll_decoder_drop_count(RunContext_t *context)
{
#ifdef L4_AMLOGIC_PLATFORM
    if (context->expectedMedia.bHasVideo == false ||
        context->observations.bPipelineReachedPlaying == false) {
        return;
    } // end if
    const auto check =
        validateAmlogicDropCount(context->uiAllowedDecoderDrops);
    auto &observations = context->observations;
    if (observations.bDecoderDropCountObserved == false ||
        observations.decoderDropCount.bPassed == true) {
        if (check.bAvailable == true ||
            observations.bDecoderDropCountObserved == false) {
            observations.decoderDropCount = {check.bPassed,
                                             check.detail};
        } // end if
    } // end if
    observations.bDecoderDropCountObserved =
        observations.bDecoderDropCountObserved || check.bAvailable;
#else
    (void)context;
#endif
} // end poll_decoder_drop_count


/**
 * @brief Records the decoder error count checks on Amlogic builds. Does
 *        nothing on other platforms.
 *
 * @param context Run state, updated in place.
 */
void poll_decoder_error_counts(RunContext_t *context)
{
#ifdef L4_AMLOGIC_PLATFORM
    if (context->expectedMedia.bHasVideo == false ||
        context->observations.bPipelineReachedPlaying == false) {
        return;
    } // end if
    auto retainCheck = [](const AmlogicErrorCountCheck_t &check,
                          bool &observed,
                          NormalPlaybackCheck_t &result) {
        if ((observed == false || result.bPassed == true) &&
            (check.bAvailable == true || observed == false)) {
            result = {check.bPassed, check.detail};
        } // end if
        observed = observed || check.bAvailable;
    };
    auto &observations = context->observations;
    retainCheck(validateAmlogicFrameErrorCount(),
                observations.bDecoderFrameErrorCountObserved,
                observations.decoderFrameErrorCount);
    retainCheck(validateAmlogicHardwareErrorCount(),
                observations.bDecoderHwErrorCountSeen,
                observations.decoderHardwareErrorCount);
#else
    (void)context;
#endif
} // end poll_decoder_error_counts


/**
 * @brief Records the decoder drop check on Broadcom builds.
 *        Does nothing on other platforms.
 *
 * @param context Run state, updated in place.
 */
void poll_broadcom_decoder_drops(RunContext_t *context)
{
#ifdef L4_BROADCOM_PLATFORM
    if (context->expectedMedia.bHasVideo == false ||
        context->observations.bPipelineReachedPlaying == false) {
        return;
    } // end if
    const auto check =
        validateBroadcomDecoderDrops(context->uiAllowedDecoderDrops);
    auto &observations = context->observations;
    if (observations.bDecoderDropsObserved == false ||
        observations.decoderDrops.bPassed == true) {
        if (check.bAvailable == true ||
            observations.bDecoderDropsObserved == false) {
            observations.decoderDrops = {check.bPassed,
                                         check.detail};
        } // end if
    } // end if
    observations.bDecoderDropsObserved =
        observations.bDecoderDropsObserved || check.bAvailable;
#else
    (void)context;
#endif
} // end poll_broadcom_decoder_drops


/**
 * @brief Records the decoder error checks on Broadcom builds.
 *        Does nothing on other platforms.
 *
 * @param context Run state, updated in place.
 */
void poll_broadcom_decoder_errors(RunContext_t *context)
{
#ifdef L4_BROADCOM_PLATFORM
    if (context->expectedMedia.bHasVideo == false ||
        context->observations.bPipelineReachedPlaying == false) {
        return;
    } // end if
    auto &observations = context->observations;
    
    // Validate decoder errors
    const auto errorsCheck = validateBroadcomDecoderErrors();
    if ((observations.bDecoderErrorsObserved == false ||
         observations.decoderErrors.bPassed == true) &&
        (errorsCheck.bAvailable == true ||
         observations.bDecoderErrorsObserved == false)) {
        observations.decoderErrors = {errorsCheck.bPassed,
                                      errorsCheck.detail};
    } // end if
    observations.bDecoderErrorsObserved =
        observations.bDecoderErrorsObserved || errorsCheck.bAvailable;
    
    // Validate decoder overflows
    const auto overflowsCheck = validateBroadcomDecoderOverflows();
    if ((observations.bDecoderOverflowsObserved == false ||
         observations.decoderOverflows.bPassed == true) &&
        (overflowsCheck.bAvailable == true ||
         observations.bDecoderOverflowsObserved == false)) {
        observations.decoderOverflows = {overflowsCheck.bPassed,
                                         overflowsCheck.detail};
    } // end if
    observations.bDecoderOverflowsObserved =
        observations.bDecoderOverflowsObserved || overflowsCheck.bAvailable;
    
    // Validate decoder input errors
    const auto inputErrorsCheck = validateBroadcomDecoderInputErrors();
    if ((observations.bDecoderInputErrorsObserved == false ||
         observations.decoderInputErrors.bPassed == true) &&
        (inputErrorsCheck.bAvailable == true ||
         observations.bDecoderInputErrorsObserved == false)) {
        observations.decoderInputErrors = {inputErrorsCheck.bPassed,
                                           inputErrorsCheck.detail};
    } // end if
    observations.bDecoderInputErrorsObserved =
        observations.bDecoderInputErrorsObserved || inputErrorsCheck.bAvailable;
#else
    (void)context;
#endif
} // end poll_broadcom_decoder_errors


/**
 * @brief Records the decoder dropped-frame check on Realtek builds.
 *        Does nothing on other platforms.
 *
 * @param context Run state, updated in place.
 */
void poll_realtek_decoder_dropped(RunContext_t *context)
{
#ifdef L4_REALTEK_PLATFORM
    if (context->expectedMedia.bHasVideo == false ||
        context->observations.bPipelineReachedPlaying == false) {
        return;
    } // end if
    const auto check =
        validateRealtekDecoderDropped(context->uiAllowedDecoderDrops);
    auto &observations = context->observations;
    if (observations.bRealtekDecoderDroppedObserved == false ||
        observations.realtekDecoderDropped.bPassed == true) {
        if (check.bAvailable == true ||
            observations.bRealtekDecoderDroppedObserved == false) {
            observations.realtekDecoderDropped = {check.bPassed,
                                                  check.detail};
        } // end if
    } // end if
    observations.bRealtekDecoderDroppedObserved =
        observations.bRealtekDecoderDroppedObserved || check.bAvailable;
#else
    (void)context;
#endif
} // end poll_realtek_decoder_dropped


/**
 * @brief Records the decoder error and overflow checks on Realtek builds.
 *        Does nothing on other platforms.
 *
 * @param context Run state, updated in place.
 */
void poll_realtek_decoder_errors_and_overflows(RunContext_t *context)
{
#ifdef L4_REALTEK_PLATFORM
    if (context->expectedMedia.bHasVideo == false ||
        context->observations.bPipelineReachedPlaying == false) {
        return;
    } // end if
    auto &observations = context->observations;
    
    // Validate decoder errors
    const auto errorsCheck = validateRealtekDecoderErrors();
    if ((observations.bRealtekDecoderErrorsObserved == false ||
         observations.realtekDecoderErrors.bPassed == true) &&
        (errorsCheck.bAvailable == true ||
         observations.bRealtekDecoderErrorsObserved == false)) {
        observations.realtekDecoderErrors = {errorsCheck.bPassed,
                                             errorsCheck.detail};
    } // end if
    observations.bRealtekDecoderErrorsObserved =
        observations.bRealtekDecoderErrorsObserved || errorsCheck.bAvailable;
    
    // Validate decoder overflows
    const auto overflowsCheck = validateRealtekDecoderOverflows();
    if ((observations.bRealtekDecoderOverflowsObserved == false ||
         observations.realtekDecoderOverflows.bPassed == true) &&
        (overflowsCheck.bAvailable == true ||
         observations.bRealtekDecoderOverflowsObserved == false)) {
        observations.realtekDecoderOverflows = {overflowsCheck.bPassed,
                                                overflowsCheck.detail};
    } // end if
    observations.bRealtekDecoderOverflowsObserved =
        observations.bRealtekDecoderOverflowsObserved || overflowsCheck.bAvailable;
#else
    (void)context;
#endif
} // end poll_realtek_decoder_errors_and_overflows

} // namespace

namespace {

/**
 * @brief Appends one sink event to the timeline.
 *
 * @param timeline Sink timeline to update.
 * @param entry Entry to process.
 */
void push_sink_entry(ScenarioTimeline_t &timeline,
                     const SinkTimelineEntry_t &entry)
{
    std::lock_guard<std::mutex> lock(timeline.sinkMutex);
    timeline.sink.push_back(entry);
} // end push_sink_entry


/**
 * @brief Records a buffer seen at the sink in the timeline.
 *
 * @param timeline Sink timeline to update.
 * @param buffer Buffer seen at the sink.
 */
void record_sink_buffer(ScenarioTimeline_t &timeline, GstBuffer *buffer)
{
    SinkTimelineEntry_t entry;  // Timeline entry being built
    entry.kind = SinkTimelineEntry_t::Kind_t::Buffer;
    entry.wallUs = g_get_monotonic_time();
    const GstClockTime pts =
        buffer ? GST_BUFFER_PTS(buffer) : GST_CLOCK_TIME_NONE;
    entry.timeS = GST_CLOCK_TIME_IS_VALID(pts)
                      ? static_cast<double>(pts) / GST_SECOND
                      : -1.0;
    push_sink_entry(timeline, entry);
} // end record_sink_buffer


/**
 * @brief Reports the first and last PTS and the buffer count from the
 *        timeline.
 *
 * @param timeline Sink timeline to update.
 * @param first Receives the first PTS in seconds.
 * @param last Receives the last PTS in seconds.
 * @param count Number of events or buffers.
 */
void buffer_pts_span(ScenarioTimeline_t &timeline, double &first,
                     double &last, std::uint64_t &count)
{
    std::lock_guard<std::mutex> lock(timeline.sinkMutex);
    first = -1.0;
    last = -1.0;
    count = 0;
    for (const SinkTimelineEntry_t &entry : timeline.sink) {
        if (entry.kind != SinkTimelineEntry_t::Kind_t::Buffer) {
            continue;
        } // end if
        ++count;
        if (entry.timeS < 0.0) {
            continue;
        } // end if
        if (first < 0.0) {
            first = entry.timeS;
        } // end if
        last = entry.timeS;
    } // end for
} // end buffer_pts_span


/**
 * @brief Probe callback that inspects audio sink pad caps and buffers.
 *
 * @param info Probe information for the buffer or event.
 * @param data User data passed by GLib.
 * @return Probe return value.
 */
GstPadProbeReturn
inspect_audio_sink_pad(GstPad *, GstPadProbeInfo *info, gpointer data)
{
    auto *context = static_cast<RunContext_t *>(data);
    if ((GST_PAD_PROBE_INFO_TYPE(info) &
         (GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM |
          GST_PAD_PROBE_TYPE_EVENT_FLUSH)) != 0) {
        GstEvent *pEvent = GST_PAD_PROBE_INFO_EVENT(info);
        if (GST_EVENT_TYPE(pEvent) == GST_EVENT_CAPS &&
            context->observations.bAudioCapsSeen == false) {
            GstCaps *caps = nullptr;
            gst_event_parse_caps(pEvent, &caps);
            if (caps != nullptr && gst_caps_is_empty(caps) == FALSE) {
                gchar *pCapsString = gst_caps_to_string(caps);
                context->observations.audioNegotiatedCaps =
                    pCapsString ? pCapsString : "";
                g_free(pCapsString);
                const GstStructure *structure =
                    gst_caps_get_structure(caps, 0);
                context->observations.bAudioCapsRaw =
                    gst_structure_has_name(structure, "audio/x-raw");
                gst_structure_get_int(
                    structure, "rate",
                    &context->observations.iAudioCapsRate);
                context->observations.bAudioCapsSeen = true;
                UT_LOG(
                    "DEBUG probe: audio caps negotiated: %s",
                    context->observations.audioNegotiatedCaps.c_str());
            } // end if
        } // end if
    } else if ((GST_PAD_PROBE_INFO_TYPE(info) &
                GST_PAD_PROBE_TYPE_BUFFER) != 0) {
        record_sink_buffer(context->audioTimeline,
                           GST_PAD_PROBE_INFO_BUFFER(info));
    } // end if
    return GST_PAD_PROBE_OK;
} // end inspect_audio_sink_pad

} // namespace


/**
 * @brief Bus watch callback that handles GStreamer messages for the
 *        run.
 *
 * @param message GStreamer bus message.
 * @param data User data passed by GLib.
 * @return TRUE to keep the watch.
 */
gboolean handle_bus_message(GstBus *, GstMessage *message,
                            gpointer data)
{
    auto *context = static_cast<RunContext_t *>(data);
    PlaybackObservations_t &observations = context->observations;

    switch (GST_MESSAGE_TYPE(message)) {
    case GST_MESSAGE_ERROR: {
        GError *error = nullptr;
        gchar *debug = nullptr;
        gst_message_parse_error(message, &error, &debug);
        UT_LOG_ERROR("Pipeline error: %s",
                     error ? error->message : "unknown");
        g_clear_error(&error);
        g_free(debug);
        observations.bFailed = true;
        g_main_loop_quit(context->loop);
        break;
    }
    case GST_MESSAGE_EOS:
        UT_LOG("DEBUG bus: EOS received");
        poll_decoder_dimensions(context);
        poll_decoder_drop_count(context);
        poll_decoder_error_counts(context);
        poll_broadcom_decoder_drops(context);
        poll_broadcom_decoder_errors(context);
        poll_realtek_decoder_dropped(context);
        poll_realtek_decoder_errors_and_overflows(context);
        observations.bReachedEos = true;
        g_main_loop_quit(context->loop);
        break;
    case GST_MESSAGE_QOS: {
        guint64 dropped = 0;
        gst_message_parse_qos_stats(message, nullptr, nullptr,
                                    &dropped);
        UT_LOG("DEBUG bus: QOS message, dropped=%llu",
               static_cast<unsigned long long>(dropped));
        if (dropped > observations.qosDroppedFrames) {
            observations.qosDroppedFrames = dropped;
            observations.qosDroppedSource =
                GST_MESSAGE_SRC(message)
                    ? GST_OBJECT_NAME(GST_MESSAGE_SRC(message))
                    : "unknown";
        } // end if
        break;
    }
    case GST_MESSAGE_REQUEST_STATE: {
        GstState requested_state;
        gst_message_parse_request_state(message, &requested_state);
        poll_decoder_dimensions(context);
        poll_decoder_drop_count(context);
        poll_decoder_error_counts(context);
        poll_broadcom_decoder_drops(context);
        poll_broadcom_decoder_errors(context);
        poll_realtek_decoder_dropped(context);
        poll_realtek_decoder_errors_and_overflows(context);
        gst_element_set_state(context->pipeline, requested_state);
        if (requested_state == GST_STATE_NULL) {
            g_main_loop_quit(context->loop);
        } // end if
        break;
    }
    case GST_MESSAGE_STATE_CHANGED:
        if (GST_MESSAGE_SRC(message) == GST_OBJECT(context->pipeline)) {
            GstState old_state;
            GstState new_state;
            GstState pending;
            gst_message_parse_state_changed(message, &old_state,
                                            &new_state, &pending);
            if (observations.bRecordStateChanges == true &&
                old_state != new_state) {
                observations.pipelineStateChanges.emplace_back(
                    old_state, new_state);
            } // end if
            if (new_state == GST_STATE_PLAYING) {
                UT_LOG("DEBUG bus: pipeline state -> PLAYING");
                observations.bPipelineReachedPlaying = true;
            } // end if
            if (new_state == GST_STATE_NULL) {
                g_main_loop_quit(context->loop);
            } // end if
        } else if (context->sink != nullptr &&
                   GST_MESSAGE_SRC(message) ==
                       GST_OBJECT(context->sink)) {
            GstState old_state;
            GstState new_state;
            GstState pending;
            gst_message_parse_state_changed(message, &old_state,
                                            &new_state, &pending);
            UT_LOG("DEBUG bus: video sink state -> %s",
                   gst_element_state_get_name(new_state));
            observations.sinkStateHistory.push_back(new_state);
        } // end if
        break;
    default:
        /* no action */
        break;
    } // end switch
    return G_SOURCE_CONTINUE;
} // end handle_bus_message


/**
 * @brief Timeout callback that ends the run when the watchdog expires.
 *
 * @param data User data passed by GLib.
 * @return TRUE to keep the timeout.
 */
gboolean handle_watchdog(gpointer data)
{
    auto *context = static_cast<RunContext_t *>(data);
    UT_LOG("DEBUG hook: handle_watchdog invoked");
    UT_LOG_ERROR("Scenario did not finish within its time limit");
    context->observations.bFailed = true;
    context->bWatchdogFired = true;  // Mark that watchdog fired
    g_main_loop_quit(context->loop);
    return G_SOURCE_REMOVE;
} // end handle_watchdog


/**
 * @brief Probe callback that inspects video sink pad caps and buffers.
 *
 * @param info Probe information for the buffer or event.
 * @param data User data passed by GLib.
 * @return Probe return value.
 */
GstPadProbeReturn inspect_sink_pad(GstPad *, GstPadProbeInfo *info,
                                   gpointer data)
{
    PlaybackObservations_t &observations =
        static_cast<RunContext_t *>(data)->observations;
    if ((GST_PAD_PROBE_INFO_TYPE(info) &
         (GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM |
          GST_PAD_PROBE_TYPE_EVENT_FLUSH)) != 0) {
        GstEvent *pEvent = GST_PAD_PROBE_INFO_EVENT(info);
        if (GST_EVENT_TYPE(pEvent) == GST_EVENT_CAPS &&
            observations.bCapsSeen == false) {
            GstCaps *caps = nullptr;
            gst_event_parse_caps(pEvent, &caps);
            if (caps != nullptr && gst_caps_is_empty(caps) == FALSE) {
                gchar *pCapsString = gst_caps_to_string(caps);
                observations.negotiatedCaps =
                    pCapsString ? pCapsString : "";
                g_free(pCapsString);
                const GstStructure *structure =
                    gst_caps_get_structure(caps, 0);
                gst_structure_get_int(structure, "width",
                                      &observations.iCapsWidth);
                gst_structure_get_int(structure, "height",
                                      &observations.iCapsHeight);
                gint numerator = 0;
                gint denominator = 1;
                if (gst_structure_get_fraction(structure, "framerate",
                                               &numerator,
                                               &denominator) == TRUE) {
                    observations.iCapsFrameRateNumerator = numerator;
                    observations.iCapsFrameRateDenominator =
                        denominator;
                } // end if
                observations.bCapsSeen = true;
                UT_LOG("DEBUG probe: caps negotiated: %s",
                       observations.negotiatedCaps.c_str());
            } // end if
        } // end if
        return GST_PAD_PROBE_OK;
    } // end if
    if ((GST_PAD_PROBE_INFO_TYPE(info) & GST_PAD_PROBE_TYPE_BUFFER) !=
        0) {
        if (++observations.playbackBuffers == 1) {
            UT_LOG("DEBUG probe: first buffer at video sink pad");
        } // end if
    } // end if
    return GST_PAD_PROBE_OK;
} // end inspect_sink_pad


/**
 * @brief Signal handler that records the first video frame.
 *
 * @param data User data passed by GLib.
 */
void on_first_video_frame(GstElement *, guint, gpointer, gpointer data)
{
    UT_LOG("DEBUG signal: first-video-frame-callback invoked");
    static_cast<RunContext_t *>(data)->observations.bFirstFrameSeen =
        true;
} // end on_first_video_frame


/**
 * @brief Signal handler that records a PTS error from the sink.
 *
 * @param errorCode Error code reported by the sink.
 * @param data User data passed by GLib.
 */
void on_pts_error(GstElement *, guint errorCode, gpointer,
                  gpointer data)
{
    PlaybackObservations_t &observations =
        static_cast<RunContext_t *>(data)->observations;
    UT_LOG("DEBUG signal: pts-error-callback invoked, code=%u",
           errorCode);
    // Store first error code only (don't overwrite)
    if (observations.bSinkPtsErrorDetected == false) {
        observations.uiSinkPtsErrorCode = errorCode;
    } // end if
    // Count all occurrences
    observations.uiSinkPtsErrorCount++;
    observations.bSinkPtsErrorDetected = true;
} // end on_pts_error


/**
 * @brief Signal handler that records a decode error from the sink.
 *
 * @param errorCode Error code reported by the sink.
 * @param data User data passed by GLib.
 */
void on_decode_error(GstElement *, guint errorCode, gpointer,
                     gpointer data)
{
    PlaybackObservations_t &observations =
        static_cast<RunContext_t *>(data)->observations;
    UT_LOG("DEBUG signal: decode-error-callback invoked, code=%u",
           errorCode);
    // Store first error code only (don't overwrite)
    if (observations.bSinkDecodeErrorDetected == false) {
        observations.uiSinkDecodeErrorCode = errorCode;
    } // end if
    // Count all occurrences
    observations.uiSinkDecodeErrorCount++;
    observations.bSinkDecodeErrorDetected = true;
} // end on_decode_error


/**
 * @brief Signal handler that records a buffer underflow from the sink.
 *
 * @param data User data passed by GLib.
 */
void on_buffer_underflow(GstElement *, guint, gpointer, gpointer data)
{
    UT_LOG("DEBUG signal: buffer-underflow-callback invoked");
    ++static_cast<RunContext_t *>(data)
          ->observations.sinkBufferUnderflowCount;
} // end on_buffer_underflow

namespace {

/**
 * @brief Reads a 64-bit unsigned field from a GStreamer structure.
 *
 * @param structure GStreamer structure to read.
 * @param field Field name to read.
 * @return Field value, or 0 when the field is absent.
 */
std::uint64_t structure_u64(const GstStructure *structure,
                            const char *field)
{
    guint64 value64 = 0;
    if (gst_structure_get_uint64(structure, field, &value64) == TRUE) {
        return value64;
    } // end if
    guint value32 = 0;
    if (gst_structure_get_uint(structure, field, &value32) == TRUE) {
        return value32;
    } // end if
    return 0;
} // end structure_u64


/**
 * @brief Counts the critical GstValidate reports for the run.
 *
 * @param runner GstValidate runner.
 * @return Number of critical reports.
 */
std::uint64_t critical_report_count(GstValidateRunner *runner)
{
    GList *pReports = gst_validate_runner_get_reports(runner);
    std::uint64_t count = 0;  // Number of critical reports
    for (GList *item = pReports; item; item = item->next) {
        const auto *report =
            static_cast<GstValidateReport *>(item->data);
        if (report != nullptr &&
            report->level == GST_VALIDATE_REPORT_LEVEL_CRITICAL) {
            ++count;
        } // end if
    } // end for
    g_list_free_full(pReports, [](gpointer report) {
        gst_validate_report_unref(
            static_cast<GstValidateReport *>(report));
    });
    return count;
} // end critical_report_count


/**
 * @brief Reads sink statistics into the run observations.
 *
 * @param context Run state, updated in place.
 */
void poll_sink_stats(RunContext_t *context)
{
    GstElement *sink = context->sink;
    if (sink == nullptr ||
        g_object_class_find_property(G_OBJECT_GET_CLASS(sink),
                                     "stats") == nullptr) {
        return;
    } // end if
    GstStructure *pStats = nullptr;
    g_object_get(sink, "stats", &pStats, nullptr);
    if (pStats == nullptr) {
        return;
    } // end if
    context->observations.bSinkStatsAvailable = true;
    context->observations.sinkStatsDroppedFrames =
        structure_u64(pStats, "dropped");
    context->observations.sinkStatsRenderedFrames =
        structure_u64(pStats, "rendered");
    gst_structure_free(pStats);
} // end poll_sink_stats

} // namespace


/**
 * @brief Timeout callback that samples sink statistics periodically.
 *
 * @param data User data passed by GLib.
 * @return TRUE to keep sampling.
 */
gboolean sample_sink_stats(gpointer data)
{
    poll_sink_stats(static_cast<RunContext_t *>(data));
    poll_decoder_dimensions(static_cast<RunContext_t *>(data));
    poll_decoder_drop_count(static_cast<RunContext_t *>(data));
    poll_decoder_error_counts(static_cast<RunContext_t *>(data));
    return G_SOURCE_CONTINUE;
} // end sample_sink_stats

namespace {

/**
 * @brief Returns the video sink of a playbin pipeline.
 *
 * @param pipeline Pipeline element.
 * @return Owned reference to the sink, or nullptr.
 */
GstObjectPtr_t<GstElement> videoSinkOf(GstElement *pipeline)
{
    GstElement *videoSink = nullptr;
    if (g_object_class_find_property(G_OBJECT_GET_CLASS(pipeline),
                                     "video-sink") != nullptr) {
        g_object_get(pipeline, "video-sink", &videoSink, nullptr);
    } // end if
    return GstObjectPtr_t<GstElement>(videoSink);
} // end videoSinkOf


/**
 * @brief Returns the audio sink of a playbin pipeline.
 *
 * @param pipeline Pipeline element.
 * @return Owned reference to the sink, or nullptr.
 */
GstObjectPtr_t<GstElement> audioSinkOf(GstElement *pipeline)
{
    GstElement *pFound = nullptr;
    GstIterator *iterator = gst_bin_iterate_recurse(GST_BIN(pipeline));
    GValue item = G_VALUE_INIT;
    bool done = false;  // True when the loop should stop
    while (done == false && pFound == nullptr) {
        switch (gst_iterator_next(iterator, &item)) {
        case GST_ITERATOR_OK: {
            GstElement *element =
                GST_ELEMENT(g_value_get_object(&item));
            GstElementFactory *pFactory =
                gst_element_get_factory(element);
            const gchar *klass =
                pFactory ? gst_element_factory_get_metadata(
                               pFactory, GST_ELEMENT_METADATA_KLASS)
                         : nullptr;
            if (klass != nullptr && strstr(klass, "Sink") != nullptr &&
                strstr(klass, "Audio") != nullptr) {
                pFound = GST_ELEMENT(gst_object_ref(element));
            } // end if
            g_value_reset(&item);
            break;
        }
        case GST_ITERATOR_RESYNC:
            gst_iterator_resync(iterator);
            break;
        default:
            done = true;
            break;
        } // end switch
    } // end while
    g_value_unset(&item);
    gst_iterator_free(iterator);
    return GstObjectPtr_t<GstElement>(pFound);
} // end audioSinkOf


/**
 * @brief Logs one check result with its label and detail.
 *
 * @param label Label used in messages.
 * @param name Name to look up.
 * @param check Check result to inspect.
 */
void log_check(const std::string &label, const char *name,
               const NormalPlaybackCheck_t &check)
{
    if (check.bSkipped == true) {
        UT_LOG("%s %s SKIPPED: %s", label.c_str(), name,
               check.detail.c_str());
    } else if (check.bPassed == true) {
        UT_LOG("%s %s ok: %s", label.c_str(), name,
               check.detail.c_str());
    } else {
        UT_LOG_ERROR("%s %s failed: %s", label.c_str(), name,
                     check.detail.c_str());
    } // end if
} // end log_check

} // namespace


/**
 * @brief Plays one scenario file and checks the playback result.
 *
 * @param configuration Test configuration for the run.
 * @param suite UT Core suite name.
 * @param scenarioPath Scenario file path.
 * @param mediaPath Media file path.
 * @param timeoutS Timeout in seconds.
 * @param expectedVideoFrames Expected number of video frames.
 * @param expectedDurationS Expected playback duration in seconds.
 * @return True when the scenario passes.
 */
bool runScenarioFile(const L4Configuration_t &configuration,
                     const std::string &suite,
                     const std::string &scenarioPath,
                     const std::string &mediaPath, uint32_t timeoutS,
                     uint32_t expectedVideoFrames,
                     uint32_t expectedDurationS)
{
    GstValidateRunner *runner = ensureGstValidateInitialized();
    if (runner == nullptr) {
        UT_LOG_ERROR("Could not create GStreamer Validate runner.");
        return false;
    } // end if

    const std::string absoluteMedia =
        fs::absolute(mediaPath).lexically_normal().string();
    const std::string label =
        fs::path(absoluteMedia).filename().string();

    MediaInfo_t mediaInfo;  // Media information for this run
    try {
        mediaInfo = MediaStreamDetector_t::detect(absoluteMedia);
    } catch (const std::exception &error) {
        UT_LOG_ERROR("%s: %s", label.c_str(), error.what());
        return false;
    }

    GError *pParse_error = nullptr;
    GstObjectPtr_t<GstElement> pipeline;
    try {
        // Pipeline management layer in use
        PipelineManagementLayer_t pipelineManagementLayer;
        pipeline.reset(
            pipelineManagementLayer.createScenarioGstPipeline(
                configuration, absoluteMedia, mediaInfo,
                &pParse_error));
    } catch (const std::exception &error) {
        UT_LOG_ERROR("Could not create scenario pipeline: %s",
                     error.what());
        g_clear_error(&pParse_error);
        return false;
    }
    if (pipeline == nullptr) {
        UT_LOG_ERROR("Could not create pipeline: %s",
                     pParse_error ? pParse_error->message : "unknown");
        g_clear_error(&pParse_error);
        return false;
    } // end if
    g_clear_error(&pParse_error);

    GstObjectPtr_t<GstElement> sink(videoSinkOf(pipeline.get()));

    GstObjectPtr_t<GstValidateMonitor> monitor(
        gst_validate_monitor_factory_create(GST_OBJECT(pipeline.get()),
                                            runner, nullptr));
    if (monitor == nullptr) {
        UT_LOG_ERROR("Could not create GStreamer Validate monitor.");
        return false;
    } // end if

    GstObjectPtr_t<GstValidateScenario> validate_scenario(
        gst_validate_scenario_factory_create(runner, pipeline.get(),
                                             scenarioPath.c_str()));
    if (validate_scenario == nullptr) {
        UT_LOG_ERROR("Could not create scenario from %s",
                     scenarioPath.c_str());
        return false;
    } // end if

    UT_LOG("Running GStreamer Validate scenario %s on %s",
           scenarioPath.c_str(), absoluteMedia.c_str());

    const std::uint64_t criticalReportsBefore =
        critical_report_count(runner);
    MainLoopPtr_t loop(g_main_loop_new(nullptr, FALSE));
    RunContext_t context{loop.get(), pipeline.get(),
                         sink.get(), {},
                         mediaInfo,  configuration.uiAllowedFrameDrops};
    context.observations.bTimingChecksApply = suite == "NormalPlayback";
    context.observations.expectedDurationS = expectedDurationS;

    GstObjectPtr_t<GstPad> sinkPad(
        sink ? gst_element_get_static_pad(sink.get(), "sink")
             : nullptr);
    UT_LOG("DEBUG hook: video sink pad probe %s",
           sinkPad ? "attached" : "not attached (no video sink)");
    if (sinkPad != nullptr) {
        gst_pad_add_probe(sinkPad.get(),
                          static_cast<GstPadProbeType>(
                              GST_PAD_PROBE_TYPE_BUFFER |
                              GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM |
                              GST_PAD_PROBE_TYPE_EVENT_FLUSH),
                          inspect_sink_pad, &context, nullptr);
    } // end if

    GstObjectPtr_t<GstElement> audioSink(audioSinkOf(pipeline.get()));
    GstObjectPtr_t<GstPad> audioSinkPad(
        audioSink ? gst_element_get_static_pad(audioSink.get(), "sink")
                  : nullptr);
    UT_LOG("DEBUG hook: audio sink pad probe %s",
           audioSinkPad ? "attached" : "not attached (no audio sink)");
    if (audioSinkPad != nullptr) {
        gst_pad_add_probe(audioSinkPad.get(),
                          static_cast<GstPadProbeType>(
                              GST_PAD_PROBE_TYPE_BUFFER |
                              GST_PAD_PROBE_TYPE_EVENT_DOWNSTREAM |
                              GST_PAD_PROBE_TYPE_EVENT_FLUSH),
                          inspect_audio_sink_pad, &context, nullptr);
    } // end if

    auto connectIfSupported =
        [](GstElement *element, const char *signalName,
           GCallback callback, gpointer data) -> gulong {
        if (element == nullptr ||
            g_signal_lookup(signalName, G_OBJECT_TYPE(element)) == 0) {
            UT_LOG("DEBUG hook: signal %s not connected (not supported "
                   "by sink)",
                   signalName);
            return 0;
        } // end if
        UT_LOG("DEBUG hook: signal %s connected", signalName);
        return g_signal_connect(element, signalName, callback, data);
    };
    connectIfSupported(sink.get(), "first-video-frame-callback",
                       G_CALLBACK(on_first_video_frame), &context);
    context.observations.bSinkPtsErrorSignalConnected =
        connectIfSupported(sink.get(), "pts-error-callback",
                           G_CALLBACK(on_pts_error), &context) != 0;
    context.observations.bSinkDecodeErrorSignalConnected =
        connectIfSupported(sink.get(), "decode-error-callback",
                           G_CALLBACK(on_decode_error), &context) != 0;
    context.observations.bUnderflowSignalConnected =
        connectIfSupported(sink.get(), "buffer-underflow-callback",
                           G_CALLBACK(on_buffer_underflow),
                           &context) != 0;

    GstObjectPtr_t<GstBus> bus(gst_element_get_bus(pipeline.get()));
    gst_bus_add_signal_watch(bus.get());
    g_signal_connect(bus.get(), "message",
                     G_CALLBACK(handle_bus_message), &context);
    UT_LOG("DEBUG hook: bus message handler connected");

    const guint watchdog =
        g_timeout_add_seconds(timeoutS, handle_watchdog, &context);
    const guint sampleId =
        g_timeout_add(uiSinkStatsIntervalMs, sample_sink_stats,
                      &context);
    if (gst_element_set_state(pipeline.get(), GST_STATE_PLAYING) ==
        GST_STATE_CHANGE_FAILURE) {
        context.observations.bFailed = true;
    } else {
        g_main_loop_run(loop.get());
    } // end if

    context.observations.bRecordStateChanges = false;
    // Only remove watchdog if it hasn't already fired (to avoid double-removal)
    if (context.bWatchdogFired == false) {
        g_source_remove(watchdog);
    } // end if
    g_source_remove(sampleId);
    poll_sink_stats(&context);
    poll_decoder_dimensions(&context);
    poll_decoder_drop_count(&context);
    poll_decoder_error_counts(&context);
    gst_element_set_state(pipeline.get(), GST_STATE_NULL);

    PlaybackObservations_t &observations = context.observations;
    gst_validate_runner_exit(runner, TRUE);
    const std::uint64_t criticalReportsAfter =
        critical_report_count(runner);
    observations.validateCriticalReportCount =
        criticalReportsAfter >= criticalReportsBefore
            ? criticalReportsAfter - criticalReportsBefore
            : 0;
    if (observations.validateCriticalReportCount > 0) {
        UT_LOG_ERROR(
            "GStreamer Validate reported %llu critical report(s)",
            static_cast<unsigned long long>(
                observations.validateCriticalReportCount));
    } // end if

    gst_bus_remove_signal_watch(bus.get());

    std::uint64_t audioBuffers = 0;  // Audio buffers counted
    buffer_pts_span(context.audioTimeline, observations.audioFirstPtsS,
                    observations.audioLastPtsS, audioBuffers);
    observations.audioPlaybackBuffers = audioBuffers;
    const NormalPlaybackResult_t result =
        NormalPlaybackChecks_t::evaluate(observations, configuration,
                                         mediaInfo,
                                         expectedVideoFrames);
    log_check(label, "decoder_lifecycle", result.decoderLifecycle);
    log_check(label, "decoder_dimensions(Amlogic)", result.decoderDimensions);
    log_check(label, "decoder_drop_count(Amlogic)", result.decoderDropCount);
    log_check(label, "decoder_frame_error_count(Amlogic)",
              result.decoderFrameErrorCount);
    log_check(label, "decoder_hardware_error_count(Amlogic)",
              result.decoderHardwareErrorCount);
    log_check(label, "decoder_drops(Broadcom)", result.decoderDrops);
    log_check(label, "decoder_errors(Broadcom)", result.decoderErrors);
    log_check(label, "decoder_overflows(Broadcom)", result.decoderOverflows);
    log_check(label, "decoder_input_errors(Broadcom)", result.decoderInputErrors);
    log_check(label, "decoder_dropped(Realtek)", result.realtekDecoderDropped);
    #ifdef L4_REALTEK_PLATFORM
    log_check(label, "decoder_lifecycle(Realtek)", result.decoderLifecycle);
#else
    log_check(label, "decoder_lifecycle", result.decoderLifecycle);
#endif
    log_check(label, "decoder_dropped(Realtek)", result.realtekDecoderDropped);
    log_check(label, "decoder_errors(Realtek)", result.realtekDecoderErrors);
    log_check(label, "decoder_overflows(Realtek)", result.realtekDecoderOverflows);
#ifdef L4_REALTEK_PLATFORM
    logRealtekDecoderFrameCountDifference(absoluteMedia);
#endif
    log_check(label, "caps", result.caps);
    log_check(label, "sink_input_caps", result.sinkInputCaps);
    log_check(label, "buffer_flow", result.bufferFlow);
    log_check(label, "buffer_status", result.bufferStatus);
    log_check(label, "av_sync", result.avSync);
    log_check(label, "completion", result.completion);
    log_check(label, "pipeline_state", result.pipelineState);
    log_check(label, "audio_caps", result.audioCaps);
    log_check(label, "audio_duration", result.audioDuration);
    const bool overall = result.overallPass();
    UT_LOG("%s overall: %s", label.c_str(), overall ? "PASS" : "FAIL");
    return overall;
} // end runScenarioFile
// End vts_media_framework.cpp
