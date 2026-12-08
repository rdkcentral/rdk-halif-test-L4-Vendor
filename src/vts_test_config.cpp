/** @file vts_test_config.cpp
 * @brief Parses the AV test configuration, the stream configuration, and one use-case file with libfyaml.
 */
#include "vts_test_config.h"

#include <cstring>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>

#include <libfyaml.h>

namespace {

namespace fs = std::filesystem;

using DocumentPtr = std::unique_ptr<struct fy_document, decltype(&fy_document_destroy)>;

DocumentPtr openDocument(const std::string& path)
{
    DocumentPtr document(fy_document_build_from_file(nullptr, path.c_str()), &fy_document_destroy);
    if (!document) {
        throw std::runtime_error("Cannot parse YAML: " + path);
    }
    return document;
}

std::string scalarOf(struct fy_node* node, const std::string& where)
{
    if (!node || !fy_node_is_scalar(node)) {
        throw std::runtime_error(where + " must be a scalar value");
    }
    size_t length = 0;
    const char* text = fy_node_get_scalar(node, &length);
    if (!text) {
        throw std::runtime_error("Cannot read value of " + where);
    }
    return std::string(text, length);
}

/** Returns the value node stored under key in a mapping, or nullptr when the key is absent. */
struct fy_node* childOf(struct fy_node* mapping, const std::string& key)
{
    if (!mapping || !fy_node_is_mapping(mapping)) {
        return nullptr;
    }
    void* iterator = nullptr;
    while (struct fy_node_pair* pair = fy_node_mapping_iterate(mapping, &iterator)) {
        struct fy_node* keyNode = fy_node_pair_key(pair);
        if (keyNode && fy_node_is_scalar(keyNode)) {
            size_t length = 0;
            const char* text = fy_node_get_scalar(keyNode, &length);
            if (text && std::string(text, length) == key) {
                return fy_node_pair_value(pair);
            }
        }
    }
    return nullptr;
}

/** Returns a required child of a mapping, and throws when it is absent or not a mapping. */
struct fy_node* requiredMapping(struct fy_node* mapping, const std::string& key, const std::string& where)
{
    struct fy_node* value = childOf(mapping, key);
    if (!value) {
        throw std::runtime_error("Missing key " + where + key);
    }
    if (!fy_node_is_mapping(value)) {
        throw std::runtime_error(where + key + " must be a mapping");
    }
    return value;
}

/** Returns a required scalar child of a mapping, and throws when it is absent. */
std::string requiredScalar(struct fy_node* mapping, const std::string& key, const std::string& where)
{
    struct fy_node* value = childOf(mapping, key);
    if (!value) {
        throw std::runtime_error("Missing key " + where + key);
    }
    return scalarOf(value, where + key);
}

int64_t parseInteger(const std::string& text, const std::string& where)
{
    try {
        size_t used = 0;
        const int64_t value = std::stoll(text, &used);
        if (used != text.size()) {
            throw std::invalid_argument(text);
        }
        return value;
    } catch (const std::exception&) {
        throw std::runtime_error(where + " must be an integer, got '" + text + "'");
    }
}

uint32_t parseUnsigned(const std::string& text, const std::string& where)
{
    const int64_t value = parseInteger(text, where);
    if (value < 0) {
        throw std::runtime_error(where + " must not be negative");
    }
    return static_cast<uint32_t>(value);
}

bool parseBool(const std::string& text, const std::string& where)
{
    if (text == "true") {
        return true;
    }
    if (text == "false") {
        return false;
    }
    throw std::runtime_error(where + " must be true or false, got '" + text + "'");
}

/** A scenario name is a plain file name, so it cannot point outside scenario_dir. */
std::string scenarioPathOf(const fs::path& scenarioDir, const std::string& name, const std::string& where)
{
    if (name.empty() || name.find('/') != std::string::npos || name.find('\\') != std::string::npos ||
        name.find("..") != std::string::npos) {
        throw std::runtime_error(where + " must be a plain scenario file name, got '" + name + "'");
    }
    return (scenarioDir / name).lexically_normal().string();
}

/** Reads AVStreams entries. Stream paths are resolved against the stream input directory. */
void parseStreams(struct fy_node* streams, const fs::path& inputDir, std::map<std::string, L4StreamInfo>& out)
{
    if (!fy_node_is_mapping(streams)) {
        throw std::runtime_error("AVStreams must be a mapping");
    }
    void* iterator = nullptr;
    while (struct fy_node_pair* pair = fy_node_mapping_iterate(streams, &iterator)) {
        const std::string id = scalarOf(fy_node_pair_key(pair), "AVStreams key");
        struct fy_node* entry = fy_node_pair_value(pair);
        if (!entry || !fy_node_is_mapping(entry)) {
            throw std::runtime_error("AVStreams." + id + " must be a mapping");
        }
        const std::string where = "AVStreams." + id + ".";

        L4StreamInfo stream;
        stream.id = id;
        const std::string input = scalarOf(childOf(entry, "input"), where + "input");
        if (input.empty() || input[0] == '/' || input.find("..") != std::string::npos) {
            throw std::runtime_error(where + "input must be a relative path without '..', got '" + input + "'");
        }
        stream.input = input;
        stream.path = (inputDir / fs::path(input).filename()).lexically_normal().string();
        stream.durationS = parseUnsigned(scalarOf(childOf(entry, "duration"), where + "duration"), where + "duration");

        auto optionalCount = [&](const char* key) -> uint32_t {
            struct fy_node* value = childOf(entry, key);
            return value ? parseUnsigned(scalarOf(value, where + key), where + key) : 0;
        };
        stream.audioFrames = optionalCount("audio_frames");
        stream.videoFrames = optionalCount("video_frames");
        stream.audioErrorFrames = optionalCount("audio_error_frames");
        stream.videoErrorFrames = optionalCount("video_error_frames");

        out[id] = stream;
    }
}

/** Returns the stream id whose input equals streamName, or an empty string when no stream has that input. */
std::string streamIdForInput(const std::map<std::string, L4StreamInfo>& streams, const std::string& streamName)
{
    for (const auto& [id, stream] : streams) {
        if (stream.input == streamName) {
            return id;
        }
    }
    return std::string();
}

} // namespace

L4TestConfig TestConfigLayer::load(const std::string& globalPath, const std::string& useCase)
{
    const std::string extension = globalPath.substr(globalPath.find_last_of('.') + 1);
    if (extension != "yaml" && extension != "yml") {
        throw std::runtime_error("Only YAML test configuration is supported: " + globalPath);
    }

    const fs::path base = fs::absolute(globalPath).lexically_normal().parent_path().parent_path();
    DocumentPtr document = openDocument(globalPath);
    struct fy_node* root = fy_document_root(document.get());
    if (!root || !fy_node_is_mapping(root)) {
        throw std::runtime_error("Test configuration root must be a mapping: " + globalPath);
    }

    L4TestConfig config;
    config.useCase.name = useCase;

    struct fy_node* module = requiredMapping(root, "AVModule", "");
    const fs::path inputDir =
        (base / requiredScalar(module, "input_streams_path", "AVModule.")).lexically_normal();
    config.inputStreamsPath = inputDir.string();

    std::string scenarioDirName = "scenarios";
    if (struct fy_node* dirNode = childOf(module, "scenario_dir")) {
        scenarioDirName = scalarOf(dirNode, "AVModule.scenario_dir");
    }
    const fs::path scenarioDir = (base / scenarioDirName).lexically_normal();

    const fs::path streamsConfigDir =
        (base / requiredScalar(module, "streams_config_dir", "AVModule.")).lexically_normal();

    config.userChoice = true;
    if (struct fy_node* userChoice = childOf(module, "userChoice")) {
        config.userChoice = parseBool(scalarOf(userChoice, "AVModule.userChoice"), "AVModule.userChoice");
    }

    // Stream configurations named by include_<n> keys, then the AVStreams of the global file.
    void* iterator = nullptr;
    while (struct fy_node_pair* pair = fy_node_mapping_iterate(root, &iterator)) {
        const std::string key = scalarOf(fy_node_pair_key(pair), "top-level key");
        if (key.rfind("include_", 0) != 0) {
            continue;
        }
        const std::string includePath = scalarOf(fy_node_pair_value(pair), key);
        DocumentPtr include = openDocument((base / includePath).lexically_normal().string());
        struct fy_node* includeRoot = fy_document_root(include.get());
        if (struct fy_node* streams = childOf(includeRoot, "AVStreams")) {
            parseStreams(streams, inputDir, config.streams);
        }
    }
    if (struct fy_node* streams = childOf(root, "AVStreams")) {
        parseStreams(streams, inputDir, config.streams);
    }

    // AVModule.actions: action name -> scenario file in scenario_dir.
    std::map<std::string, std::string> actionScenarios;
    struct fy_node* actions = requiredMapping(module, "actions", "AVModule.");
    void* actionIt = nullptr;
    while (struct fy_node_pair* actionPair = fy_node_mapping_iterate(actions, &actionIt)) {
        const std::string action = scalarOf(fy_node_pair_key(actionPair), "AVModule.actions key");
        const std::string where = "AVModule.actions." + action;
        actionScenarios[action] = scenarioPathOf(scenarioDir, scalarOf(fy_node_pair_value(actionPair), where), where);
    }

    // The use-case file: AVModule (name, delay_between_play) and L4Test (one entry per stream).
    DocumentPtr useDocument = openDocument((streamsConfigDir / (useCase + ".yaml")).string());
    struct fy_node* useRoot = fy_document_root(useDocument.get());
    struct fy_node* useModule = requiredMapping(useRoot, "AVModule", "");
    const std::string name = requiredScalar(useModule, "name", "AVModule.");
    if (name != useCase) {
        throw std::runtime_error("Use-case file " + useCase + ".yaml declares AVModule.name '" + name + "'");
    }
    config.useCase.delayBetweenPlayMs = 0;
    if (struct fy_node* delay = childOf(useModule, "delay_between_play")) {
        config.useCase.delayBetweenPlayMs = parseUnsigned(scalarOf(delay, "AVModule.delay_between_play"),
                                                          "AVModule.delay_between_play");
    }

    struct fy_node* entries = childOf(useModule, "L4Test");
    if (!entries || !fy_node_is_sequence(entries)) {
        throw std::runtime_error("AVModule.L4Test must be a sequence in " + useCase + ".yaml");
    }
    void* entryIt = nullptr;
    while (struct fy_node* item = fy_node_sequence_iterate(entries, &entryIt)) {
        if (!fy_node_is_mapping(item)) {
            throw std::runtime_error("Each L4Test entry must be a mapping in " + useCase + ".yaml");
        }
        const std::string tcid = requiredScalar(item, "tcid", "L4Test entry ");
        const std::string where = "L4Test " + tcid + ".";
        const std::string action = requiredScalar(item, "action", where);
        const std::string streamName = requiredScalar(item, "stream_name", where);

        const auto scenario = actionScenarios.find(action);
        if (scenario == actionScenarios.end()) {
            throw std::runtime_error(where + "action '" + action + "' is not in AVModule.actions");
        }
        const std::string streamId = streamIdForInput(config.streams, streamName);
        if (streamId.empty()) {
            throw std::runtime_error(where + "stream_name '" + streamName + "' is not an AVStreams input");
        }

        L4Entry entry;
        entry.tcid = tcid;
        entry.action = action;
        entry.scenario = scenario->second;
        entry.streamId = streamId;
        config.useCase.entries.push_back(entry);
    }

    return config;
}
