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

/** @file vts_pipeline_management.cpp
 * @brief Coordinates codec checks and platform-agnostic pipeline
 * construction.
 */
#include "vts_pipeline_management.h"

#include <glib.h>
#include <filesystem>
#include <stdexcept>
#include <algorithm>
#include <cctype>

namespace {

/**
 * @brief Converts the media path to an absolute file URI for playbin.
 *
 * @param fileUri Media file path or URI.
 * @return File URI for the media.
 */
std::string mediaUri(const std::string &fileUri)
{
    const std::filesystem::path path(fileUri);
    const std::string absolutePath =
        std::filesystem::absolute(path).lexically_normal().string();
    gchar *uri =
        g_filename_to_uri(absolutePath.c_str(), nullptr, nullptr);
    if (uri == nullptr) {
        throw std::runtime_error("Cannot convert media path to URI: " +
                                 absolutePath);
    } // end if
    const std::string result(uri);
    g_free(uri);
    return result;
} // end mediaUri


/**
 * @brief Returns the configured sink element name, failing when it is
 *        not set.
 *
 * @param sinkName Sink element name.
 * @param key Configuration key for error messages.
 * @return Sink element name.
 */
std::string requiredSink(const std::string &sinkName,
                         const std::string &key)
{
    if (sinkName.empty() == true) {
        throw std::runtime_error(
            key + " must be set in platform.yaml for playbin");
    } // end if
    return sinkName;
} // end requiredSink


/**
 * @brief Creates the named sink and attaches it to playbin, which takes
 *        its own reference.
 *
 * @param playbin Playbin element to configure.
 * @param property Playbin property that receives the sink.
 * @param factoryName Sink element factory name.
 */
void attachSink(GstElement *playbin, const char *property,
                const std::string &factoryName)
{
    GstElement *sink =
        gst_element_factory_make(factoryName.c_str(), nullptr);
    if (sink == nullptr) {
        gst_object_unref(playbin);
        throw std::runtime_error("Could not create sink element: " +
                                 factoryName);
    } // end if
    gst_object_ref_sink(sink);
    g_object_set(playbin, property, sink, nullptr);
    gst_object_unref(sink);
} // end attachSink


/**
 * @brief Creates a playbin element for the media URI.
 *
 * @param uri Media URI.
 * @return New playbin element, owned by the caller.
 */
GstElement *createPlaybin(const std::string &uri)
{
    GstElement *playbin = gst_element_factory_make("playbin", "player");
    if (playbin == nullptr) {
        throw std::runtime_error("Could not create playbin element");
    } // end if
    g_object_set(playbin, "uri", uri.c_str(), nullptr);
    return playbin;
} // end createPlaybin


/**
 * @brief Builds a playbin that outputs only audio.
 *
 * @param configuration Test configuration for the run.
 * @param uri Media URI.
 * @return Playbin pipeline element.
 */
GstElement *
createAudioOnlyPipeline(const L4Configuration_t &configuration,
                        const std::string &uri)
{
    const std::string audioSink = requiredSink(
        configuration.audioSink, "elements.audio_sink");
    GstElement *playbin = createPlaybin(uri);
    attachSink(playbin, "audio-sink", audioSink);
    return playbin;
} // end createAudioOnlyPipeline


/**
 * @brief Builds a playbin that outputs only video.
 *
 * @param configuration Test configuration for the run.
 * @param uri Media URI.
 * @return Playbin pipeline element.
 */
GstElement *
createVideoOnlyPipeline(const L4Configuration_t &configuration,
                        const std::string &uri)
{
    const std::string videoSink = requiredSink(
        configuration.videoSink, "elements.video_sink");
    GstElement *playbin = createPlaybin(uri);
    attachSink(playbin, "video-sink", videoSink);
    return playbin;
} // end createVideoOnlyPipeline


/**
 * @brief Builds a playbin that outputs audio and video.
 *
 * @param configuration Test configuration for the run.
 * @param uri Media URI.
 * @return Playbin pipeline element.
 */
GstElement *
createAudioVideoPipeline(const L4Configuration_t &configuration,
                         const std::string &uri)
{
    const std::string audioSink = requiredSink(
        configuration.audioSink, "elements.audio_sink");
    const std::string videoSink = requiredSink(
        configuration.videoSink, "elements.video_sink");
    GstElement *playbin = createPlaybin(uri);
    attachSink(playbin, "audio-sink", audioSink);
    attachSink(playbin, "video-sink", videoSink);
    return playbin;
} // end createAudioVideoPipeline

} // namespace


/**
 * @brief Creates the pipeline management coordinator.
 */
PipelineManagementLayer_t::PipelineManagementLayer_t()
{
} // end PipelineManagementLayer_t


/**
 * @brief Returns the platform name defined at CMake configure time.
 *
 * @return Platform name.
 */
std::string PipelineManagementLayer_t::platform_name() const
{
#ifdef L4_COMPILED_PLATFORM_NAME
    return L4_COMPILED_PLATFORM_NAME;
#else
    return "unknown";
#endif
} // end platform_name


/**
 * @brief Creates the GStreamer pipeline for one scenario file.
 *
 * @param configuration Test configuration for the run.
 * @param fileUri Media file path or URI.
 * @param mediaInfo Stream information from the probe.
 * @param error Receives a GError on failure.
 * @return Pipeline element, or nullptr on failure.
 */
GstElement *PipelineManagementLayer_t::createScenarioGstPipeline(
    const L4Configuration_t &configuration, const std::string &fileUri,
    const MediaInfo_t &mediaInfo, GError **error) const
{
    const std::string compiledPlatform = platform_name();
    // Platform from the configuration
    std::string configuredPlatform = configuration.platform;
    std::transform(
        configuredPlatform.begin(), configuredPlatform.end(),
        configuredPlatform.begin(), [](unsigned char character) {
            return static_cast<char>(std::tolower(character));
        });
    if (configuredPlatform.find(compiledPlatform) ==
        std::string::npos) {
        throw std::runtime_error("Configured platform '" +
                                 configuration.platform +
                                 "' does not match the platform "
                                 "selected at CMake configure time ('" +
                                 compiledPlatform + "')");
    } // end if
    MediaInfo_t detected = mediaInfo;  // Detected media information
    // Codec detection is always performed for all platforms
    detected = MediaStreamDetector_t::detect(fileUri);
    
    // Select pipeline based on stream composition
    const std::string uri = mediaUri(fileUri);
    if (detected.bHasAudio == true && detected.bHasVideo == false) {
        return createAudioOnlyPipeline(configuration, uri);
    } // end if
    if (detected.bHasAudio == false && detected.bHasVideo == true) {
        return createVideoOnlyPipeline(configuration, uri);
    } // end if
    if (detected.bHasAudio == true && detected.bHasVideo == true) {
        return createAudioVideoPipeline(configuration, uri);
    } // end if
    throw std::runtime_error("No audio or video stream found in: " +
                             fileUri);
} // end createScenarioGstPipeline
// End vts_pipeline_management.cpp


