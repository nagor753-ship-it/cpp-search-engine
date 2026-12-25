#include "InvertedIndex.h"

#include <algorithm>
#include <atomic>
#include <future>
#include <sstream>
#include <thread>

bool Entry::operator==(const Entry& other) const {
    return doc_id == other.doc_id && count == other.count;
}

void InvertedIndex::UpdateDocumentBase(std::vector<std::string> input_docs) {
    using Counts = std::unordered_map<std::string, std::size_t>;
    std::vector<Counts> counts(input_docs.size());
    std::atomic<std::size_t> next_doc{0};

    // Each worker owns a separate document's counters. Only the queue is shared.
    const auto count_words = [&] {
        for (;;) {
            const auto id = next_doc.fetch_add(1, std::memory_order_relaxed);
            if (id >= input_docs.size()) {
                return;
            }
            std::istringstream text(input_docs[id]);
            for (std::string word; text >> word;) {
                ++counts[id][word];
            }
        }
    };

    const auto concurrency = std::max(1u, std::thread::hardware_concurrency());
    const auto workers = std::min<std::size_t>(concurrency, input_docs.size());
    std::vector<std::future<void>> tasks;
    for (std::size_t i = 1; i < workers; ++i) {
        tasks.push_back(std::async(std::launch::async, count_words));
    }
    count_words();
    for (auto& task : tasks) {
        task.get();
    }

    // Publish a complete index in document order, regardless of worker scheduling.
    decltype(freq_dictionary) updated;
    for (std::size_t id = 0; id < counts.size(); ++id) {
        for (const auto& [word, count] : counts[id]) {
            updated[word].push_back({id, count});
        }
    }
    freq_dictionary.swap(updated);
}

std::vector<Entry> InvertedIndex::GetWordCount(const std::string& word) {
    const auto it = freq_dictionary.find(word);
    if (it == freq_dictionary.end()) {
        return {};
    }
    return it->second;
}
