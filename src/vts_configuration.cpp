/** @file vts_configuration.cpp
 * @brief Parses the suite's required runtime settings from YAML files.
 */
#include "vts_configuration.h"

#include <array>
#include <memory>
#include <stdexcept>
#include <string>

#include <ut_kvp.h>

namespace {

using KvpPtr = std::unique_ptr<ut_kvp_instance_t, decltype(&ut_kvp_destroyInstance)>;

KvpPtr openYaml(const std::string& path)
{
    KvpPtr document(ut_kvp_createInstance(), &ut_kvp_destroyInstance);
    if (!document) {
        throw std::runtime_error("Cannot create UT KVP instance for: " + path);
    }
    if (ut_kvp_open(document.get(), path.c_str()) != UT_KVP_STATUS_SUCCESS) {
        throw std::runtime_error("Cannot parse configuration: " + path);
    }
    return document;
}

std::string requiredString(ut_kvp_instance_t* document, const std::string& key)
{
    std::array<char, UT_KVP_MAX_ELEMENT_SIZE> value{};
    if (ut_kvp_getStringField(document, key.c_str(), value.data(), value.size()) != UT_KVP_STATUS_SUCCESS) {
        throw std::runtime_error("Missing or invalid configuration key: " + key);
    }
    if (value.back() != '\0') {
        throw std::runtime_error("Configuration value exceeds UT KVP limit: " + key);
    }
    return value.data();
}

} // namespace

L4Configuration ConfigurationLayer::load(const std::string& path)
{
    const std::string extension = path.substr(path.find_last_of('.') + 1);
    if (extension != "yaml" && extension != "yml") {
        throw std::runtime_error("Only YAML configuration is supported");
    }

    KvpPtr document = openYaml(path);

    L4Configuration configuration;
    configuration.platform = requiredString(document.get(), "platform");
    configuration.sourceElement = requiredString(document.get(), "elements.source_element");
    configuration.decoderElement = requiredString(document.get(), "elements.decoder_element");
    configuration.scenarioSourceElement = requiredString(document.get(), "elements.scenario_source_element");
    configuration.mp4DemuxElement = requiredString(document.get(), "elements.mp4_demux_element");
    configuration.tsDemuxElement = requiredString(document.get(), "elements.ts_demux_element");
    configuration.mp4DemuxLink = requiredString(document.get(), "elements.mp4_demux_link");
    configuration.tsDemuxLink = requiredString(document.get(), "elements.ts_demux_link");
    configuration.videoConvertElement = requiredString(document.get(), "elements.video_convert_element");
    configuration.audioSink = requiredString(document.get(), "elements.audio_sink");
    configuration.videoSink = requiredString(document.get(), "elements.video_sink");
    configuration.audioFilter = requiredString(document.get(), "elements.audio_filter");
    configuration.videoFilter = requiredString(document.get(), "elements.video_filter");
    configuration.volume = std::stod(requiredString(document.get(), "playback.volume"));
    configuration.mute = requiredString(document.get(), "playback.mute") == "true";
    configuration.frameDropThresholdPercent = std::stod(requiredString(document.get(), "verification.frame_drop_threshold_percent"));
    configuration.allowedFrameDrops = static_cast<unsigned int>(std::stoul(requiredString(document.get(), "verification.allowed_frame_drops")));
    configuration.avSyncToleranceMs = static_cast<unsigned int>(std::stoul(requiredString(document.get(), "verification.av_sync_tolerance_ms")));
    return configuration;
}
