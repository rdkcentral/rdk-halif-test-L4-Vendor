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

/** @file vts_amlogic_pipeline_management.cpp
 * @brief Builds scenario pipelines for Amlogic devices.
 */
#include "vts_pipeline_management_interface.h"

#include <glib.h>
#include <filesystem>
#include <memory>
#include <stdexcept>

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
            key + " must be set in platform.yaml for amlogic playbin");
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

class AmlogicPipelineManagement_t final
    : public PipelineManagementInterface_t {
    /**
     * @brief Identifies this platform implementation for configuration
     *        and build checks.
     *
     * @return Platform name.
     */
  public:
    /** Identifies this implementation for configuration/build
     * consistency checks. */
    std::string platform_name() const override
    {
        return "amlogic";
    } // end platform_name

    /**
     * @brief Reports whether stream probing is needed before the sinks
     *        are attached.
     *
     * @return True when codec detection is required.
     */
    bool requires_codec_detection() const override
    {
        return true;
    } // end requires_codec_detection

    /**
     * @brief Selects the playbin pipeline that matches the audio and
     *        video streams in the file.
     *
     * @param configuration Test configuration for the run.
     * @param fileUri Media file path or URI.
     * @param mediaInfo Stream information from the probe.
     * @return Pipeline element for the file. Throws when no stream is
     *         found.
     */
    GstElement *
    pipeline_creation(const L4Configuration_t &configuration,
                      const std::string &fileUri,
                      const MediaInfo_t &mediaInfo,
                      GError **) const override
    {
        const std::string uri = mediaUri(fileUri);
        if (mediaInfo.bHasAudio == true &&
            mediaInfo.bHasVideo == false) {
            return createAudioOnlyPipeline(configuration, uri);
        } // end if
        if (mediaInfo.bHasAudio == false &&
            mediaInfo.bHasVideo == true) {
            return createVideoOnlyPipeline(configuration, uri);
        } // end if
        if (mediaInfo.bHasAudio == true &&
            mediaInfo.bHasVideo == true) {
            return createAudioVideoPipeline(configuration, uri);
        } // end if
        throw std::runtime_error("No audio or video stream found in: " +
                                 fileUri);
    } // end pipeline_creation

    /**
     * @brief Builds a playbin that outputs only audio.
     *
     * @param configuration Test configuration for the run.
     * @param uri Media URI.
     * @return Playbin pipeline element.
     */
  private:
    /** Builds a playbin that outputs only audio. */
    GstElement *
    createAudioOnlyPipeline(const L4Configuration_t &configuration,
                            const std::string &uri) const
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
                            const std::string &uri) const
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
                             const std::string &uri) const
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
};
} // namespace


/**
 * @brief Creates the pipeline management implementation for this
 *        platform.
 *
 * @return Owned pointer to the platform implementation.
 */
std::unique_ptr<PipelineManagementInterface_t>
createPlatformPipelineManagement()
{
    return std::make_unique<AmlogicPipelineManagement_t>();
} // end createPlatformPipelineManagement
// End vts_amlogic_pipeline_management.cpp
