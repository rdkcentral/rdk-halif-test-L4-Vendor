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

/** @file vts_test_config.cpp
 * @brief Parses the AV test configuration, the stream configuration,
 * and one use-case file with UT KVP.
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

using KvpPtr_t = std::unique_ptr<ut_kvp_instance_t,
                                 decltype(&ut_kvp_destroyInstance)>;


/**
 * @brief Opens a YAML file with the UT Core key-value parser.
 *
 * @param path File path.
 * @return Parser instance that owns the file.
 */
KvpPtr_t openYaml(const std::string &path)
{
    KvpPtr_t document(ut_kvp_createInstance(), &ut_kvp_destroyInstance);
    if (document == nullptr) {
        throw std::runtime_error("Cannot create UT KVP instance for: " +
                                 path);
    } // end if
    if (ut_kvp_open(document.get(), path.c_str()) !=
        UT_KVP_STATUS_SUCCESS) {
        throw std::runtime_error("Cannot parse YAML: " + path);
    } // end if
    return document;
} // end openYaml


/**
 * @brief Reads a required string field and fails when it is missing.
 *
 * @param document Parsed YAML document.
 * @param key Configuration key for error messages.
 * @return Field value.
 */
std::string requiredString(ut_kvp_instance_t *document,
                           const std::string &key)
{
    std::array<char, UT_KVP_MAX_ELEMENT_SIZE> value{};
    if (ut_kvp_getStringField(document, key.c_str(), value.data(),
                              static_cast<uint32_t>(value.size())) !=
        UT_KVP_STATUS_SUCCESS) {
        throw std::runtime_error("Missing or invalid key " + key);
    } // end if
    if (value.back() != '\0') {
        throw std::runtime_error("Value exceeds UT KVP limit for " +
                                 key);
    } // end if
    return value.data();
} // end requiredString


/**
 * @brief Returns true when the document contains the field.
 *
 * @param document Parsed YAML document.
 * @param key Configuration key for error messages.
 * @return True when the field exists.
 */
bool hasField(ut_kvp_instance_t *document, const std::string &key)
{
    return ut_kvp_fieldPresent(document, key.c_str());
} // end hasField

struct SequenceResult_t {
    std::exception_ptr error;  // Exception captured for rethrow
};


/**
 * @brief Calls the callback for each entry of a YAML sequence and
 *        records errors in the result.
 *
 * @param document Parsed YAML document.
 * @param path File path.
 * @param callback Function called for each entry.
 * @param context Run state, updated in place.
 * @param sequenceResult Receives callback errors.
 */
void iterateSequence(ut_kvp_instance_t *document,
                     const std::string &path,
                     ut_kvp_iter_callback_t callback, void *context,
                     SequenceResult_t &sequenceResult)
{
    std::unique_ptr<ut_kvp_iterator_t, decltype(&ut_kvp_iterDestroy)>
        iterator(ut_kvp_iterCreate(document, path.c_str()),
                 &ut_kvp_iterDestroy);
    if (iterator == nullptr) {
        throw std::runtime_error("Missing or invalid sequence " + path);
    } // end if
    const ut_kvp_iter_result_t result =
        ut_kvp_iterIterate(iterator.get(), callback, context);
    if (result.status != UT_KVP_ITER_STATUS_FINISHED) {
        if (sequenceResult.error != nullptr) {
            std::rethrow_exception(sequenceResult.error);
        } // end if
        throw std::runtime_error("Cannot iterate sequence " + path);
    } // end if
} // end iterateSequence


/**
 * @brief Records the current exception in the sequence result.
 *
 * @param result Result to update.
 */
void recordCallbackError(SequenceResult_t &result)
{
    result.error = std::current_exception();
} // end recordCallbackError


/**
 * @brief Parses a signed integer and fails with a message that names
 *        the field.
 *
 * @param text Text to parse.
 * @param where Field name used in error messages.
 * @return Parsed value.
 */
int64_t parseInteger(const std::string &text, const std::string &where)
{
    try {
        size_t used = 0;  // Bytes used in the buffer
        const int64_t value = std::stoll(text, &used);
        if (used != text.size()) {
            throw std::invalid_argument(text);
        } // end if
        return value;
    } catch (const std::exception &) {
        throw std::runtime_error(where + " must be an integer, got '" +
                                 text + "'");
    }
} // end parseInteger


/**
 * @brief Parses an unsigned integer and fails with a message that names
 *        the field.
 *
 * @param text Text to parse.
 * @param where Field name used in error messages.
 * @return Parsed value.
 */
uint32_t parseUnsigned(const std::string &text,
                       const std::string &where)
{
    const int64_t value = parseInteger(text, where);
    if (value < 0 || value > UINT32_MAX) {
        throw std::runtime_error(where + " must be in the range 0.." +
                                 std::to_string(UINT32_MAX));
    } // end if
    return static_cast<uint32_t>(value);
} // end parseUnsigned


/**
 * @brief Parses a boolean value from text.
 *
 * @param text Text to parse.
 * @param where Field name used in error messages.
 * @return Parsed value.
 */
bool parseBool(const std::string &text, const std::string &where)
{
    if (text == "true") {
        return true;
    } // end if
    if (text == "false") {
        return false;
    } // end if
    throw std::runtime_error(where + " must be true or false, got '" +
                             text + "'");
} // end parseBool


/**
 * @brief Returns the full path of a scenario file.
 *
 * @param scenarioDir Scenario directory.
 * @param name Name to look up.
 * @param where Field name used in error messages.
 * @return Full scenario path.
 */
std::string scenarioPathOf(const fs::path &scenarioDir,
                           const std::string &name,
                           const std::string &where)
{
    if (name.empty() == true || name.find('/') != std::string::npos ||
        name.find('\\') != std::string::npos ||
        name.find("..") != std::string::npos) {
        throw std::runtime_error(
            where + " must be a plain scenario file name, got '" +
            name + "'");
    } // end if
    return (scenarioDir / name).lexically_normal().string();
} // end scenarioPathOf


/**
 * @brief Returns the stream identifier for a named stream input.
 *
 * @param streams Streams keyed by identifier.
 * @param streamName Stream name to look up.
 * @return Matching stream identifier.
 */
std::string
streamIdForInput(const std::map<std::string, L4StreamInfo_t> &streams,
                 const std::string &streamName);

struct StreamsContext_t : SequenceResult_t {
    const fs::path *inputDir;
    std::map<std::string, L4StreamInfo_t> *streams;
};


/**
 * @brief Parses one AVStreams entry into a stream descriptor.
 *
 * @param entry Entry to process.
 * @param userData Output context for the iteration.
 * @return True to continue the iteration.
 */
bool parseStream(ut_kvp_instance_t *entry, void *userData)
{
    auto &context = *static_cast<StreamsContext_t *>(userData);
    try {
        const std::string id = requiredString(entry, "id");
        const std::string where = "AVStreams." + id + ".";
        L4StreamInfo_t stream;  // Stream information for the test
        stream.id = id;
        const std::string input = requiredString(entry, "input");
        if (input.empty() == true || input[0] == '/' ||
            input.find("..") != std::string::npos) {
            throw std::runtime_error(
                where +
                "input must be a relative path without '..', got '" +
                input + "'");
        } // end if
        stream.input = input;
        stream.path = (*context.inputDir / fs::path(input).filename())
                          .lexically_normal()
                          .string();
        stream.uiDurationS = parseUnsigned(
            requiredString(entry, "duration"), where + "duration");

        auto optionalCount = [&](const char *key) -> uint32_t {
            return hasField(entry, key)
                       ? parseUnsigned(requiredString(entry, key),
                                       where + key)
                       : 0;
        };
        stream.uiAudioFrames = optionalCount("audio_frames");
        stream.uiVideoFrames = optionalCount("video_frames");
        stream.uiAudioErrorFrames = optionalCount("audio_error_frames");
        stream.uiVideoErrorFrames = optionalCount("video_error_frames");

        (*context.streams)[id] = stream;
        return true;
    } catch (...) {
        recordCallbackError(context);
        return false;
    }
} // end parseStream


/**
 * @brief Parses all stream entries in the document.
 *
 * @param document Parsed YAML document.
 * @param inputDir Directory that holds the stream files.
 * @param streams Streams keyed by identifier.
 */
void parseStreams(ut_kvp_instance_t *document, const fs::path &inputDir,
                  std::map<std::string, L4StreamInfo_t> &streams)
{
    StreamsContext_t context;  // Context for stream parsing
    context.inputDir = &inputDir;
    context.streams = &streams;
    iterateSequence(document, "AVStreams", parseStream, &context,
                    context);
} // end parseStreams

struct ActionsContext_t : SequenceResult_t {
    const fs::path *scenarioDir;
    std::map<std::string, std::string> *actions;
};


/**
 * @brief Parses one action entry of the test sequence.
 *
 * @param entry Entry to process.
 * @param userData Output context for the iteration.
 * @return True to continue the iteration.
 */
bool parseAction(ut_kvp_instance_t *entry, void *userData)
{
    auto &context = *static_cast<ActionsContext_t *>(userData);
    try {
        const std::string action = requiredString(entry, "id");
        const std::string where = "AVModule.actions." + action;
        (*context.actions)[action] =
            scenarioPathOf(*context.scenarioDir,
                           requiredString(entry, "scenario"), where);
        return true;
    } catch (...) {
        recordCallbackError(context);
        return false;
    }
} // end parseAction

struct EntriesContext_t : SequenceResult_t {
    const std::map<std::string, std::string> *actions;
    const std::map<std::string, L4StreamInfo_t> *streams;
    std::vector<L4Entry_t> *entries;
};


/**
 * @brief Parses one entry of the test sequence.
 *
 * @param item YAML item to process.
 * @param userData Output context for the iteration.
 * @return True to continue the iteration.
 */
bool parseEntry(ut_kvp_instance_t *item, void *userData)
{
    auto &context = *static_cast<EntriesContext_t *>(userData);
    try {
        const std::string tcid = requiredString(item, "tcid");
        const std::string where = "L4Test " + tcid + ".";
        const std::string action = requiredString(item, "action");
        const std::string streamName =
            requiredString(item, "stream_name");
        const auto scenario = context.actions->find(action);
        if (scenario == context.actions->end()) {
            throw std::runtime_error(where + "action '" + action +
                                     "' is not in AVModule.actions");
        } // end if
        const std::string streamId =
            streamIdForInput(*context.streams, streamName);
        if (streamId.empty() == true) {
            throw std::runtime_error(where + "stream_name '" +
                                     streamName +
                                     "' is not an AVStreams input");
        } // end if
        context.entries->push_back(
            {tcid, action, scenario->second, streamId});
        return true;
    } catch (...) {
        recordCallbackError(context);
        return false;
    }
} // end parseEntry


/**
 * @brief Returns the stream identifier for a named stream input.
 *
 * @param streams Streams keyed by identifier.
 * @param streamName Stream name to look up.
 * @return Matching stream identifier.
 */
std::string
streamIdForInput(const std::map<std::string, L4StreamInfo_t> &streams,
                 const std::string &streamName)
{
    for (const auto &[id, stream] : streams) {
        if (stream.input == streamName) {
            return id;
        } // end if
    } // end for
    return std::string();
} // end streamIdForInput

struct StreamFilesContext_t : SequenceResult_t {
    const fs::path *base;
    const fs::path *inputDir;
    std::map<std::string, L4StreamInfo_t> *streams;
};


/**
 * @brief Parses a stream file referenced by the configuration.
 *
 * @param entry Entry to process.
 * @param userData Output context for the iteration.
 * @return True to continue the iteration.
 */
bool parseStreamFile(ut_kvp_instance_t *entry, void *userData)
{
    auto &context = *static_cast<StreamFilesContext_t *>(userData);
    try {
        const fs::path path =
            (*context.base / requiredString(entry, "path"))
                .lexically_normal();
        KvpPtr_t document = openYaml(path.string());
        if (hasField(document.get(), "AVStreams") == true) {
            parseStreams(document.get(), *context.inputDir,
                         *context.streams);
        } // end if
        return true;
    } catch (...) {
        recordCallbackError(context);
        return false;
    }
} // end parseStreamFile

} // namespace


/**
 * @brief Loads the configuration for one use case from YAML files.
 *
 * @param globalPath Global configuration file path.
 * @param useCase Use case name.
 * @return Loaded configuration.
 */
L4TestConfig_t TestConfigLayer_t::load(const std::string &globalPath,
                                       const std::string &useCase)
{
    const std::string extension =
        globalPath.substr(globalPath.find_last_of('.') + 1);
    if (extension != "yaml" && extension != "yml") {
        throw std::runtime_error(
            "Only YAML test configuration is supported: " + globalPath);
    } // end if

    const fs::path base = fs::absolute(globalPath)
                              .lexically_normal()
                              .parent_path()
                              .parent_path();
    KvpPtr_t document = openYaml(globalPath);

    L4TestConfig_t config;  // Test configuration
    config.useCase.name = useCase;

    const fs::path inputDir =
        (base /
         requiredString(document.get(), "AVModule.input_streams_path"))
            .lexically_normal();
    config.inputStreamsPath = inputDir.string();

    std::string scenarioDirName = "scenarios";  // Scenario directory
    if (hasField(document.get(), "AVModule.scenario_dir") == true) {
        scenarioDirName =
            requiredString(document.get(), "AVModule.scenario_dir");
    } // end if
    const fs::path scenarioDir =
        (base / scenarioDirName).lexically_normal();

    const fs::path streamsConfigDir =
        (base /
         requiredString(document.get(), "AVModule.streams_config_dir"))
            .lexically_normal();

    config.bUserChoice = true;
    if (hasField(document.get(), "AVModule.userChoice") == true) {
        config.bUserChoice = parseBool(
            requiredString(document.get(), "AVModule.userChoice"),
            "AVModule.userChoice");
    } // end if

    if (hasField(document.get(), "stream_config_files") == true) {
        StreamFilesContext_t streamFiles;  // Stream file list
        streamFiles.base = &base;
        streamFiles.inputDir = &inputDir;
        streamFiles.streams = &config.streams;
        iterateSequence(document.get(), "stream_config_files",
                        parseStreamFile, &streamFiles, streamFiles);
    } // end if
    if (hasField(document.get(), "AVStreams") == true) {
        parseStreams(document.get(), inputDir, config.streams);
    } // end if

    std::map<std::string, std::string> actionScenarios;
    ActionsContext_t actions;  // Actions list
    actions.scenarioDir = &scenarioDir;
    actions.actions = &actionScenarios;
    iterateSequence(document.get(), "AVModule.actions", parseAction,
                    &actions, actions);

    KvpPtr_t useDocument =
        openYaml((streamsConfigDir / (useCase + ".yaml")).string());
    const std::string name =
        requiredString(useDocument.get(), "AVModule.name");
    if (name != useCase) {
        throw std::runtime_error("Use-case file " + useCase +
                                 ".yaml declares AVModule.name '" +
                                 name + "'");
    } // end if
    config.useCase.uiDelayBetweenPlayMs = 0;
    if (hasField(useDocument.get(), "AVModule.delay_between_play") ==
        true) {
        config.useCase.uiDelayBetweenPlayMs =
            parseUnsigned(requiredString(useDocument.get(),
                                         "AVModule.delay_between_play"),
                          "AVModule.delay_between_play");
    } // end if

    EntriesContext_t entries;  // Entries list
    entries.actions = &actionScenarios;
    entries.streams = &config.streams;
    entries.entries = &config.useCase.entries;
    iterateSequence(useDocument.get(), "AVModule.L4Test", parseEntry,
                    &entries, entries);

    return config;
} // end load
// End vts_test_config.cpp
