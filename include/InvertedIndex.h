#pragma once

#include <stddef.h>
#include <string>
#include <unordered_map>
#include <vector>

struct Entry {
    size_t doc_id, count;
    bool operator==(const Entry& other) const;
};

class InvertedIndex {
public:
    void UpdateDocumentBase(std::vector<std::string> input_docs);
    std::vector<Entry> GetWordCount(const std::string& word);

private:
    std::unordered_map<std::string, std::vector<Entry>> freq_dictionary;
};
