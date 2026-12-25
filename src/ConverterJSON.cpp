#include "ConverterJSON.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace {
using Json = nlohmann::json;

Json readJson(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("Cannot open " + path);
    }
    try {
        return Json::parse(input);
    } catch (const Json::parse_error& e) {
        throw std::runtime_error(path + ": " + e.what());
    }
}

Json readConfig() {
    auto root = readJson("config.json");
    if (!root.contains("config") || !root.at("config").is_object()) {
        throw std::runtime_error("config.json: expected a 'config' object");
    }
    return root;
}

std::vector<std::string> readStrings(const Json& root, const std::string& key,
                                     const std::string& path) {
    if (!root.contains(key) || !root.at(key).is_array()) {
        throw std::runtime_error(path + ": expected an array named '" + key + "'");
    }
    std::vector<std::string> values;
    for (const auto& value : root.at(key)) {
        if (!value.is_string()) {
            throw std::runtime_error(path + ": '" + key + "' must contain only strings");
        }
        values.push_back(value.get<std::string>());
    }
    return values;
}

std::string readDocument(const std::string& path) {
    std::ifstream input(std::filesystem::u8path(path), std::ios::binary);
    if (!input) {
        std::cerr << "Cannot open document: " << path << '\n';
        return {};
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    auto text = buffer.str();
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) {
        text.erase(0, 3);
    }
    return text;
}
}  // namespace

std::vector<std::string> ConverterJSON::GetTextDocuments() {
    auto documents = readStrings(readConfig(), "files", "config.json");
    if (documents.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        throw std::runtime_error("config.json: too many documents for integer document IDs");
    }
    // Replace each path in place so that missing files cannot shift subsequent IDs.
    for (auto& path : documents) {
        if (path.empty() || path.find('\0') != std::string::npos) {
            throw std::runtime_error("config.json: invalid document path");
        }
        path = readDocument(path);
    }
    return documents;
}

int ConverterJSON::GetResponsesLimit() {
    const auto root = readConfig();
    const auto& config = root.at("config");
    if (!config.contains("max_responses")) {
        return 5;
    }
    const auto& limit = config.at("max_responses");
    if (!limit.is_number_integer() || limit < 1 || limit > std::numeric_limits<int>::max()) {
        throw std::runtime_error("config.json: 'max_responses' must be a positive int");
    }
    return limit.get<int>();
}

std::vector<std::string> ConverterJSON::GetRequests() {
    return readStrings(readJson("requests.json"), "requests", "requests.json");
}

void ConverterJSON::putAnswers(std::vector<std::vector<std::pair<int, float>>> answers) {
    Json requests = Json::object();
    std::size_t number = 0;
    for (const auto& results : answers) {
        std::ostringstream key;
        key << "request" << std::setw(3) << std::setfill('0') << ++number;
        auto& answer = requests[key.str()];
        answer["result"] = results.empty() ? "false" : "true";
        for (const auto& [id, rank] : results) {
            if (id < 0 || !std::isfinite(rank) || rank < 0 || rank > 1) {
                throw std::invalid_argument("Invalid document ID or relevance");
            }
            if (results.size() == 1) {
                answer["docid"] = id;
                answer["rank"] = rank;
            } else {
                answer["relevance"].push_back({{"docid", id}, {"rank", rank}});
            }
        }
    }

    std::ofstream output("answers.json");
    output << Json{{"answers", std::move(requests)}}.dump(4) << '\n';
    output.close();
    if (!output) {
        throw std::runtime_error("Cannot write answers.json");
    }
}
