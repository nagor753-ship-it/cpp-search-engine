#include "ConverterJSON.h"
#include "InvertedIndex.h"
#include "SearchServer.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <limits>
#include <random>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace {
namespace fs = std::filesystem;
using Json = nlohmann::json;

using Documents = std::vector<std::string>;
using SearchResults = std::vector<std::vector<RelativeIndex>>;

static_assert(std::is_same_v<decltype(&Entry::operator==), bool (Entry::*)(const Entry&) const>);
static_assert(std::is_same_v<decltype(&RelativeIndex::operator==),
                             bool (RelativeIndex::*)(const RelativeIndex&) const>);
static_assert(std::is_same_v<decltype(&InvertedIndex::UpdateDocumentBase),
                             void (InvertedIndex::*)(Documents)>);
static_assert(std::is_same_v<decltype(&InvertedIndex::GetWordCount),
                             std::vector<Entry> (InvertedIndex::*)(const std::string&)>);
static_assert(std::is_constructible_v<SearchServer, InvertedIndex&>);
static_assert(std::is_same_v<decltype(&SearchServer::search),
                             SearchResults (SearchServer::*)(const Documents&)>);

void checkIndex(Documents docs, const std::vector<std::string>& requests,
                const std::vector<std::vector<Entry>>& expected) {
    InvertedIndex index;
    index.UpdateDocumentBase(std::move(docs));
    ASSERT_EQ(requests.size(), expected.size());
    for (std::size_t i = 0; i < requests.size(); ++i) {
        EXPECT_EQ(index.GetWordCount(requests[i]), expected[i]) << requests[i];
    }
}

TEST(TestCaseInvertedIndex, TestBasic) {
    checkIndex({"london is the capital of great britain",
                "big ben is the nickname for the Great bell of the striking clock"},
               {"london", "the"}, {{{0, 1}}, {{0, 1}, {1, 3}}});
}

TEST(TestCaseInvertedIndex, TestBasic2) {
    // Для заданных частот нужны два water в документе 0 и точное написание в документе 3.
    checkIndex({"milk milk milk milk water water", "milk water water",
                "milk milk milk milk milk water water water water water", "americano cappuchino"},
               {"milk", "water", "cappuchino"},
               {{{0, 4}, {1, 1}, {2, 5}}, {{0, 2}, {1, 2}, {2, 5}}, {{3, 1}}});
}

TEST(TestCaseInvertedIndex, TestInvertedIndexMissingWord) {
    checkIndex({"abcdefghijkl", "statement"}, {"m", "statement"}, {{}, {{1, 1}}});
}

const Documents milkDocs = {
    "milk milk milk milk water water water", "milk water water",
    "milk milk milk milk milk water water water water water", "americano cappuccino"};

TEST(InvertedIndexTest, CountsLiteralBasic2InputWithoutSpellingCorrections) {
    checkIndex(milkDocs, {"milk", "water", "cappuchino", "cappuccino"},
               {{{0, 4}, {1, 1}, {2, 5}}, {{0, 3}, {1, 2}, {2, 5}}, {}, {{3, 1}}});
}

TEST(TestCaseSearchServer, TestSimple) {
    InvertedIndex index;
    index.UpdateDocumentBase(milkDocs);
    SearchServer server(index);
    const SearchResults expected = {{{2, 1}, {0, 0.7f}, {1, 0.3f}}, {}};
    EXPECT_EQ(server.search({"milk water", "sugar"}), expected);
}

TEST(TestCaseSearchServer, TestTop5) {
    const Documents docs = {
        "london is the capital of great britain",
        "paris is the capital of france",
        "berlin is the capital of germany",
        "rome is the capital of italy",
        "madrid is the capital of spain",
        "lisbon is the capital of portugal",
        "vienna is the capital of austria",
        "moscow is the capital of russia and stands on the moskva river",
        "oslo is the capital of norway",
        "stockholm is the capital of sweden",
        "helsinki is the capital of finland",
        "copenhagen is the capital of denmark",
        "prague is the capital of the czech republic",
        "athens is the capital of greece",
        "welcome to moscow the capital of russia the third rome is waiting for you",
        "brussels is the capital of belgium",
        "amsterdam is the capital of the netherlands",
        "budapest is the capital of hungary",
        "dublin is the capital of ireland",
        "sofia is the capital of bulgaria",
        "bucharest is the capital of romania",
        "warsaw is the capital of poland"};
    ASSERT_EQ(docs.size(), 22u);
    InvertedIndex index;
    index.UpdateDocumentBase(docs);
    SearchServer server(index);
    const SearchResults expected = {{{7, 1}, {14, 1}}};
    EXPECT_EQ(server.search({"moscow is the capital of russia"}), expected);
}

TEST(SearchServerTest, RejectsCapitalDescriptionWithoutIs) {
    InvertedIndex index;
    index.UpdateDocumentBase({"moscow is the capital of russia",
                              "welcome to moscow the capital of russia the third rome"});
    EXPECT_EQ(SearchServer(index).search({"moscow is the capital of russia"}),
              (SearchResults{{{0, 1}}}));
}

TEST(InvertedIndexTest, CountsWordsInDocumentOrder) {
    InvertedIndex index;
    index.UpdateDocumentBase({"milk milk water", "", "milk\twater\nmilk", "milk"});
    EXPECT_EQ(index.GetWordCount("milk"), (std::vector<Entry>{{0, 2}, {2, 2}, {3, 1}}));
    EXPECT_EQ(index.GetWordCount("water"), (std::vector<Entry>{{0, 1}, {2, 1}}));
    EXPECT_TRUE(index.GetWordCount("tea").empty());
}

TEST(InvertedIndexTest, ReplacesOldIndexAndCanClearIt) {
    InvertedIndex index;
    index.UpdateDocumentBase({"milk", "milk"});
    index.UpdateDocumentBase({"tea", "water"});
    EXPECT_TRUE(index.GetWordCount("milk").empty());
    EXPECT_EQ(index.GetWordCount("water"), (std::vector<Entry>{{1, 1}}));
    index.UpdateDocumentBase({});
    EXPECT_TRUE(index.GetWordCount("tea").empty());
}

TEST(InvertedIndexTest, HandlesManyDocumentsWithoutLosingCounts) {
    std::vector<std::string> docs(513, "shared shared");
    std::vector<Entry> expected;
    for (std::size_t id = 0; id < docs.size(); ++id) {
        docs[id] += " " + std::to_string(id);
        expected.push_back({id, 2});
    }
    InvertedIndex index;
    index.UpdateDocumentBase(std::move(docs));
    EXPECT_EQ(index.GetWordCount("shared"), expected);
    EXPECT_EQ(index.GetWordCount("512"), (std::vector<Entry>{{512, 1}}));
}

TEST(SearchServerTest, RequiresEveryDistinctWordAndPreservesRequestOrder) {
    InvertedIndex index;
    index.UpdateDocumentBase({"milk milk water", "milk", "water water water water",
                              "milk water", "tea"});
    SearchServer server(index);
    const auto results = server.search({"water water milk absent", "milk tea", "water water milk",
                                        "milk water", "milk"});
    ASSERT_EQ(results.size(), 5u);
    EXPECT_TRUE(results[0].empty());
    EXPECT_TRUE(results[1].empty());
    EXPECT_EQ(results[2], (std::vector<RelativeIndex>{{0, 1}, {3, 2.f / 3}}));
    EXPECT_EQ(results[3], results[2]);
    EXPECT_EQ(results[4], (std::vector<RelativeIndex>{{0, 1}, {1, 0.5f}, {3, 0.5f}}));
}

TEST(SearchServerTest, IntersectsThreeListsBeforeNormalizingAndLimiting) {
    InvertedIndex index;
    index.UpdateDocumentBase({"a a a a a a a b", "b c", "a b c", "a c", "c b b a a", "c b a b"});
    SearchServer server(index, 2);
    const SearchResults expected = {{{4, 1}, {5, 0.8f}}, {{4, 1}, {5, 0.8f}}};
    EXPECT_EQ(server.search({"a b c", "c a c b"}), expected);
}

TEST(SearchServerTest, BreaksTiesByIdBeforeLimitingResults) {
    InvertedIndex index;
    index.UpdateDocumentBase({"a", "a", "a", "a", "a", "a", "a a"});
    const auto results = SearchServer(index).search({"a"});
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results.front(), (std::vector<RelativeIndex>{
                                   {6, 1}, {0, 0.5f}, {1, 0.5f}, {2, 0.5f}, {3, 0.5f}}));
    EXPECT_EQ(SearchServer(index, 1).search({"a"}),
              (std::vector<std::vector<RelativeIndex>>{{{6, 1}}}));
    EXPECT_THROW(SearchServer(index, 0), std::invalid_argument);
}

TEST(SearchServerTest, HandlesEmptyInputsAndSeesSubsequentUpdates) {
    InvertedIndex index;
    SearchServer server(index);
    EXPECT_TRUE(server.search({}).empty());
    EXPECT_EQ(server.search({"a", "", " \t "}), std::vector<std::vector<RelativeIndex>>(3));
    index.UpdateDocumentBase({"", "a"});
    EXPECT_EQ(server.search({"a", " "}), (std::vector<std::vector<RelativeIndex>>{{{1, 1}}, {}}));
}

TEST(SearchServerTest, MatchesTokensExactlyIncludingUtf8) {
    InvertedIndex index;
    index.UpdateDocumentBase({u8"чай чай", u8"Чай", u8"чай,"});
    EXPECT_EQ(SearchServer(index).search({u8"чай", u8"Чай", u8"чай,"}),
              (std::vector<std::vector<RelativeIndex>>{{{0, 1}}, {{1, 1}}, {{2, 1}}}));
}

class ConverterTest : public testing::Test {
protected:
    void SetUp() override {
        original_ = fs::current_path();
        const auto path = fs::temp_directory_path() /
                          ("search_engine_" + std::to_string(std::random_device{}()));
        ASSERT_TRUE(fs::create_directory(path));
        directory_ = path;
        fs::current_path(directory_);
    }

    void TearDown() override {
        if (!directory_.empty()) {
            fs::current_path(original_);
            fs::remove_all(directory_);
        }
    }

    static void write(const fs::path& name, const std::string& content) {
        std::ofstream file(name, std::ios::binary);
        file.exceptions(std::ios::badbit | std::ios::failbit);
        file << content;
        file.close();
    }

    static Json answers() {
        std::ifstream input("answers.json");
        return Json::parse(input).at("answers");
    }

    ConverterJSON converter;

private:
    fs::path original_;
    fs::path directory_;
};

TEST_F(ConverterTest, ReadsDocumentsInOrderIncludingMissingFileAndUtf8Bom) {
    write("config.json", u8R"({"config":{},"files":["нет.txt","мой файл.txt","empty.txt"]})");
    write(fs::u8path(u8"мой файл.txt"), u8"\uFEFFчай\nвода");
    write("empty.txt", "");
    EXPECT_EQ(converter.GetTextDocuments(), (std::vector<std::string>{"", u8"чай\nвода", ""}));
    EXPECT_EQ(converter.GetResponsesLimit(), 5);
}

TEST_F(ConverterTest, ReadsLimitAndRequestOrder) {
    write("config.json", R"({"config":{"max_responses":2},"files":[]})");
    write("requests.json", R"({"requests":["water milk","","water milk"]})");
    EXPECT_EQ(converter.GetResponsesLimit(), 2);
    EXPECT_TRUE(converter.GetTextDocuments().empty());
    EXPECT_EQ(converter.GetRequests(), (std::vector<std::string>{"water milk", "", "water milk"}));
}

TEST_F(ConverterTest, RejectsInvalidLimitsWithoutNarrowing) {
    for (const std::string limit : {"0", "-1", "null", "true", "1.5", "\"2\"", "2147483648",
                                    "18446744073709551615"}) {
        SCOPED_TRACE(limit);
        write("config.json", R"({"config":{"max_responses":)" + limit + "}}");
        EXPECT_THROW(converter.GetResponsesLimit(), std::runtime_error);
    }
}

TEST_F(ConverterTest, ReportsMissingMalformedAndInvalidConfig) {
    EXPECT_THROW(converter.GetResponsesLimit(), std::runtime_error);
    for (const auto* contents : {"", "{", "{}", R"({"config":0})", R"({"config":{}})",
                                 R"({"config":{},"files":[42]})", R"({"config":{},"files":[""]})",
                                 R"({"config":{},"files":["a\u0000b"]})"}) {
        write("config.json", contents);
        EXPECT_THROW(converter.GetTextDocuments(), std::runtime_error);
    }
}

TEST_F(ConverterTest, ReportsInvalidRequests) {
    EXPECT_THROW(converter.GetRequests(), std::runtime_error);
    for (const auto* contents : {"[]", "{", R"({"requests":{}})", R"({"requests":[1]})",
                                 R"({"requests":[]} trailing)"}) {
        write("requests.json", contents);
        EXPECT_THROW(converter.GetRequests(), std::runtime_error);
    }
    write("requests.json", R"({"requests":[]})");
    EXPECT_TRUE(converter.GetRequests().empty());
}

TEST_F(ConverterTest, WritesAllThreeAnswerShapesAndReplacesPreviousOutput) {
    converter.putAnswers({{}, {{2, 1.0f}}, {{1, 1.0f}, {3, 0.5f}}});
    const auto expected = Json::parse(R"({
        "request001":{"result":"false"},
        "request002":{"result":"true","docid":2,"rank":1.0},
        "request003":{"result":"true","relevance":[{"docid":1,"rank":1},{"docid":3,"rank":0.5}]}
    })");
    EXPECT_EQ(answers(), expected);
    converter.putAnswers({});
    EXPECT_EQ(answers(), Json::object());
}

TEST_F(ConverterTest, PadsButNeverTruncatesRequestNumbers) {
    converter.putAnswers(std::vector<std::vector<std::pair<int, float>>>(1000));
    const auto output = answers();
    EXPECT_EQ(output.size(), 1000u);
    for (const auto* key : {"request001", "request010", "request100", "request1000"}) {
        EXPECT_TRUE(output.contains(key));
    }
}

TEST_F(ConverterTest, RejectsInvalidResultsAndReportsOutputFailure) {
    EXPECT_THROW(converter.putAnswers({{{-1, 1.0f}}}), std::invalid_argument);
    EXPECT_THROW(converter.putAnswers({{{0, std::numeric_limits<float>::quiet_NaN()}}}),
                 std::invalid_argument);
    EXPECT_THROW(converter.putAnswers({{{0, 2.0f}}}), std::invalid_argument);
    ASSERT_TRUE(fs::create_directory("answers.json"));
    EXPECT_THROW(converter.putAnswers({}), std::runtime_error);
}
}  // namespace
