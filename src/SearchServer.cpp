#include "SearchServer.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace {
struct Term {
    std::vector<Entry> entries;
    std::size_t frequency = 0;
};

// Оба списка упорядочены по doc_id. У совпавших документов суммируем частоты.
void intersect(std::vector<Entry>& candidates, const std::vector<Entry>& entries) {
    auto current = entries.begin();
    std::size_t kept = 0;
    for (const auto& candidate : candidates) {
        while (current != entries.end() && current->doc_id < candidate.doc_id) {
            ++current;
        }
        if (current == entries.end()) {
            break;
        }
        if (current->doc_id == candidate.doc_id) {
            candidates[kept++] = {candidate.doc_id, candidate.count + current->count};
            ++current;
        }
    }
    candidates.resize(kept);
}

std::vector<RelativeIndex> searchQuery(InvertedIndex& index, const std::string& query,
                                       std::size_t limit) {
    std::unordered_set<std::string> seen;
    std::vector<Term> terms;
    std::istringstream words(query);
    for (std::string word; words >> word;) {
        if (!seen.insert(word).second) {
            continue;
        }
        Term term{index.GetWordCount(word)};
        if (term.entries.empty()) {
            return {};
        }
        for (const auto& entry : term.entries) {
            term.frequency += entry.count;
        }
        terms.push_back(std::move(term));
    }
    if (terms.empty()) {
        return {};
    }

    std::sort(terms.begin(), terms.end(), [](const Term& a, const Term& b) {
        return a.frequency < b.frequency;
    });
    auto& candidates = terms.front().entries;
    for (std::size_t i = 1; i < terms.size(); ++i) {
        intersect(candidates, terms[i].entries);
        if (candidates.empty()) {
            return {};
        }
    }

    const auto best = std::max_element(candidates.begin(), candidates.end(),
                                       [](const Entry& a, const Entry& b) {
                                           return a.count < b.count;
                                       });
    std::vector<RelativeIndex> result;
    result.reserve(candidates.size());
    for (const auto& candidate : candidates) {
        const auto rank = static_cast<double>(candidate.count) / static_cast<double>(best->count);
        result.push_back({candidate.doc_id, static_cast<float>(rank)});
    }
    const auto size = std::min(limit, result.size());
    std::partial_sort(result.begin(), result.begin() + static_cast<std::ptrdiff_t>(size),
                      result.end(), [](const RelativeIndex& a, const RelativeIndex& b) {
                          return a.rank != b.rank ? a.rank > b.rank : a.doc_id < b.doc_id;
                      });
    result.resize(size);
    return result;
}
}  // namespace

bool RelativeIndex::operator==(const RelativeIndex& other) const {
    return doc_id == other.doc_id && rank == other.rank;
}

SearchServer::SearchServer(InvertedIndex& idx) : SearchServer(idx, 5) {}

SearchServer::SearchServer(InvertedIndex& idx, size_t max_responses)
    : index_(idx), max_responses_(max_responses) {
    if (max_responses == 0) {
        throw std::invalid_argument("max_responses must be positive");
    }
}

std::vector<std::vector<RelativeIndex>> SearchServer::search(
    const std::vector<std::string>& queries_input) {
    std::vector<std::vector<RelativeIndex>> results;
    results.reserve(queries_input.size());
    std::transform(queries_input.begin(), queries_input.end(), std::back_inserter(results),
                   [this](const auto& query) { return searchQuery(index_, query, max_responses_); });
    return results;
}
