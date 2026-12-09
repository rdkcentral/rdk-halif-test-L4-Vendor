#** *****************************************************************************
# *
# * If not stated otherwise in this file or this component's LICENSE file the
# * following copyright and licenses apply:
# *
# * Copyright 2025 RDK Management
# *
# * Licensed under the Apache License, Version 2.0 (the "License");
# * you may not use this file except in compliance with the License.
# * You may obtain a copy of the License at
# *
# *
# * http://www.apache.org/licenses/LICENSE-2.0
# *
# * Unless required by applicable law or agreed to in writing, software
# * distributed under the License is distributed on an "AS IS" BASIS,
# * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# * See the License for the specific language governing permissions and
# * limitations under the License.
# *
#** ******************************************************************************

/** @file vts_test_config.cpp
 * @brief Parses the AV test configuration, the stream configuration, and one use-case file with UT KVP.
 */
#include "vts_test_config.h"

#include <array>
#include <exception>
#include <filesystem>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>

#include <ut_kvp.h>

namespace {

namespace fs = std::filesystem;

using KvpPtr = std::unique_ptr<ut_kvp_instance_t, decltype(&ut_kvp_destroyInstance)>;

KvpPtr openYaml(const std::string& path)
{
    KvpPtr document(ut_kvp_createInstance(), &ut_kvp_destroyInstance);
    if (!document) {
        throw std::runtime_error("Cannot create UT KVP instance for: " + path);
    }
    if (ut_kvp_open(document.get(), path.c_str()) != UT_KVP_STATUS_SUCCESS) {
        throw std::runtime_error("Cannot parse YAML: " + path);
    }
    return document;
}

std::string requiredString(ut_kvp_instance_t* document, const std::string& key)
{
    std::array<char, UT_KVP_MAX_ELEMENT_SIZE> value{};
    if (ut_kvp_getStringField(document, key.c_str(), value.data(), static_cast<uint32_t>(value.size())) !=
        UT_KVP_STATUS_SUCCESS) {
        throw std::runtime_error("Missing or invalid key " + key);
    }
    if (value.back() != '\0') {
        throw std::runtime_error("Value exceeds UT KVP limit for " + key);
    }
    return value.data();
}

bool hasField(ut_kvp_instance_t* document, const std::string& key)
{
    return ut_kvp_fieldPresent(document, key.c_str());
}

struct SequenceResult {
    std::exception_ptr error;
};

void iterateSequence(ut_kvp_instance_t* document, const std::string& path,
                     ut_kvp_iter_callback_t callback, void* context, SequenceResult& sequenceResult)
{
    std::unique_ptr<ut_kvp_iterator_t, decltype(&ut_kvp_iterDestroy)> iterator(
        ut_kvp_iterCreate(document, path.c_str()), &ut_kvp_iterDestroy);
    if (!iterator) {
        throw std::runtime_error("Missing or invalid sequence " + path);
    }
    const ut_kvp_iter_result_t result = ut_kvp_iterIterate(iterator.get(), callback, context);
    if (result.status != UT_KVP_ITER_STATUS_FINISHED) {
        if (sequenceResult.error) {
            std::rethrow_exception(sequenceResult.error);
        }
        throw std::runtime_error("Cannot iterate sequence " + path);
    }
}

void recordCallbackError(SequenceResult& result)
{
    result.error = std::current_exception();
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
    if (value < 0 || value > UINT32_MAX) {
        throw std::runtime_error(where + " must be in the range 0.." + std::to_string(UINT32_MAX));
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

std::string streamIdForInput(const std::map<std::string, L4StreamInfo>& streams, const std::string& streamName);

struct StreamsContext : SequenceResult {
    const fs::path* inputDir;
    std::map<std::string, L4StreamInfo>* streams;
};

bool parseStream(ut_kvp_instance_t* entry, void* userData)
{
    auto& context = *static_cast<StreamsContext*>(userData);
    try {
        const std::string id = requiredString(entry, "id");
        const std::string where = "AVStreams." + id + ".";
        L4StreamInfo stream;
        stream.id = id;
        const std::string input = requiredString(entry, "input");
        if (input.empty() || input[0] == '/' || input.find("..") != std::string::npos) {
            throw std::runtime_error(where + "input must be a relative path without '..', got '" + input + "'");
        }
        stream.input = input;
        stream.path = (*context.inputDir / fs::path(input).filename()).lexically_normal().string();
        stream.durationS = parseUnsigned(requiredString(entry, "duration"), where + "duration");

        auto optionalCount = [&](const char* key) -> uint32_t {
            return hasField(entry, key) ? parseUnsigned(requiredString(entry, key), where + key) : 0;
        };
        stream.audioFrames = optionalCount("audio_frames");
        stream.videoFrames = optionalCount("video_frames");
        stream.audioErrorFrames = optionalCount("audio_error_frames");
        stream.videoErrorFrames = optionalCount("video_error_frames");

        (*context.streams)[id] = stream;
        return true;
    } catch (...) {
        recordCallbackError(context);
        return false;
    }
}

void parseStreams(ut_kvp_instance_t* document, const fs::path& inputDir,
                  std::map<std::string, L4StreamInfo>& streams)
{
    StreamsContext context;
    context.inputDir = &inputDir;
    context.streams = &streams;
    iterateSequence(document, "AVStreams", parseStream, &context, context);
}

struct ActionsContext : SequenceResult {
    const fs::path* scenarioDir;
    std::map<std::string, std::string>* actions;
};

bool parseAction(ut_kvp_instance_t* entry, void* userData)
{
    auto& context = *static_cast<ActionsContext*>(userData);
    try {
        const std::string action = requiredString(entry, "id");
        const std::string where = "AVModule.actions." + action;
        (*context.actions)[action] = scenarioPathOf(
            *context.scenarioDir, requiredString(entry, "scenario"), where);
        return true;
    } catch (...) {
        recordCallbackError(context);
        return false;
    }
}

struct EntriesContext : SequenceResult {
    const std::map<std::string, std::string>* actions;
    const std::map<std::string, L4StreamInfo>* streams;
    std::vector<L4Entry>* entries;
};

bool parseEntry(ut_kvp_instance_t* item, void* userData)
{
    auto& context = *static_cast<EntriesContext*>(userData);
    try {
        const std::string tcid = requiredString(item, "tcid");
        const std::string where = "L4Test " + tcid + ".";
        const std::string action = requiredString(item, "action");
        const std::string streamName = requiredString(item, "stream_name");
        const auto scenario = context.actions->find(action);
        if (scenario == context.actions->end()) {
            throw std::runtime_error(where + "action '" + action + "' is not in AVModule.actions");
        }
        const std::string streamId = streamIdForInput(*context.streams, streamName);
        if (streamId.empty()) {
            throw std::runtime_error(where + "stream_name '" + streamName + "' is not an AVStreams input");
        }
        context.entries->push_back({tcid, action, scenario->second, streamId});
        return true;
    } catch (...) {
        recordCallbackError(context);
        return false;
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

struct StreamFilesContext : SequenceResult {
    const fs::path* base;
    const fs::path* inputDir;
    std::map<std::string, L4StreamInfo>* streams;
};

bool parseStreamFile(ut_kvp_instance_t* entry, void* userData)
{
    auto& context = *static_cast<StreamFilesContext*>(userData);
    try {
        const fs::path path = (*context.base / requiredString(entry, "path")).lexically_normal();
        KvpPtr document = openYaml(path.string());
        if (hasField(document.get(), "AVStreams")) {
            parseStreams(document.get(), *context.inputDir, *context.streams);
        }
        return true;
    } catch (...) {
        recordCallbackError(context);
        return false;
    }
}

} // namespace

L4TestConfig TestConfigLayer::load(const std::string& globalPath, const std::string& useCase)
{
    const std::string extension = globalPath.substr(globalPath.find_last_of('.') + 1);
    if (extension != "yaml" && extension != "yml") {
        throw std::runtime_error("Only YAML test configuration is supported: " + globalPath);
    }

    const fs::path base = fs::absolute(globalPath).lexically_normal().parent_path().parent_path();
    KvpPtr document = openYaml(globalPath);

    L4TestConfig config;
    config.useCase.name = useCase;

    const fs::path inputDir = (base / requiredString(document.get(), "AVModule.input_streams_path")).lexically_normal();
    config.inputStreamsPath = inputDir.string();

    std::string scenarioDirName = "scenarios";
    if (hasField(document.get(), "AVModule.scenario_dir")) {
        scenarioDirName = requiredString(document.get(), "AVModule.scenario_dir");
    }
    const fs::path scenarioDir = (base / scenarioDirName).lexically_normal();

    const fs::path streamsConfigDir = (base / requiredString(document.get(), "AVModule.streams_config_dir")).lexically_normal();

    config.userChoice = true;
    if (hasField(document.get(), "AVModule.userChoice")) {
        config.userChoice = parseBool(requiredString(document.get(), "AVModule.userChoice"), "AVModule.userChoice");
    }

    if (hasField(document.get(), "stream_config_files")) {
        StreamFilesContext streamFiles;
        streamFiles.base = &base;
        streamFiles.inputDir = &inputDir;
        streamFiles.streams = &config.streams;
        iterateSequence(document.get(), "stream_config_files", parseStreamFile, &streamFiles, streamFiles);
    }
    if (hasField(document.get(), "AVStreams")) {
        parseStreams(document.get(), inputDir, config.streams);
    }

    std::map<std::string, std::string> actionScenarios;
    ActionsContext actions;
    actions.scenarioDir = &scenarioDir;
    actions.actions = &actionScenarios;
    iterateSequence(document.get(), "AVModule.actions", parseAction, &actions, actions);

    KvpPtr useDocument = openYaml((streamsConfigDir / (useCase + ".yaml")).string());
    const std::string name = requiredString(useDocument.get(), "AVModule.name");
    if (name != useCase) {
        throw std::runtime_error("Use-case file " + useCase + ".yaml declares AVModule.name '" + name + "'");
    }
    config.useCase.delayBetweenPlayMs = 0;
    if (hasField(useDocument.get(), "AVModule.delay_between_play")) {
        config.useCase.delayBetweenPlayMs = parseUnsigned(
            requiredString(useDocument.get(), "AVModule.delay_between_play"), "AVModule.delay_between_play");
    }

    EntriesContext entries;
    entries.actions = &actionScenarios;
    entries.streams = &config.streams;
    entries.entries = &config.useCase.entries;
    iterateSequence(useDocument.get(), "AVModule.L4Test", parseEntry, &entries, entries);

    return config;
}
