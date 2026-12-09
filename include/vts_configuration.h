/** @file vts_configuration.h
 * @brief Defines the runtime settings loaded from the platform YAML file.
 */
#ifndef VTS_CONFIGURATION_H
#define VTS_CONFIGURATION_H

#include <string>

struct L4Configuration {
    // Platform identity.
    std::string platform;

    // Playback sinks.
    std::string audioSink;
    std::string videoSink;

    // Runtime limits use seconds, frames, and milliseconds respectively.
    double volume;
    bool mute;
    /** Maximum dropped frames as a percentage of the stream's total video frames. */
    double frameDropThresholdPercent;
    /** Maximum dropped frames, used only when the stream has no total video frame count. */
    unsigned int allowedFrameDrops;
    unsigned int avSyncToleranceMs;
};

class ConfigurationLayer {
public:
    /**
     * Loads the platform configuration from a YAML file.
     * @param path Path to a .yaml or .yml file.
     * @return Parsed configuration.
     */
    static L4Configuration load(const std::string& path);
};

#endif
