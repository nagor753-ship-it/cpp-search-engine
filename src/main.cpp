#include "ConverterJSON.h"
#include "InvertedIndex.h"
#include "SearchServer.h"

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <iterator>
#include <utility>
#include <vector>

int main() {
    try {
        ConverterJSON converter;
        const auto limit = static_cast<std::size_t>(converter.GetResponsesLimit());
        const auto requests = converter.GetRequests();
        InvertedIndex index;
        index.UpdateDocumentBase(converter.GetTextDocuments());
        SearchServer server(index, limit);

        std::vector<std::vector<std::pair<int, float>>> answers;
        answers.reserve(requests.size());
        for (const auto& results : server.search(requests)) {
            auto& answer = answers.emplace_back();
            answer.reserve(results.size());
            std::transform(results.begin(), results.end(), std::back_inserter(answer),
                           [](const RelativeIndex& result) {
                               return std::make_pair(static_cast<int>(result.doc_id), result.rank);
                           });
        }
        converter.putAnswers(std::move(answers));
        std::cout << "Processed " << requests.size() << " requests. Results: answers.json\n";
        return EXIT_SUCCESS;
    } catch (const std::exception& e) {
        std::cerr << "search_engine: " << e.what() << '\n';
        return EXIT_FAILURE;
    }
}
