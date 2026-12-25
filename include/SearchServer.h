#pragma once

#include "InvertedIndex.h"

#include <stddef.h>
#include <string>
#include <vector>

struct RelativeIndex {
    size_t doc_id;
    float rank;
    bool operator==(const RelativeIndex& other) const;
};

class SearchServer {
public:
    SearchServer(InvertedIndex& idx);
    SearchServer(InvertedIndex& idx, size_t max_responses);
    std::vector<std::vector<RelativeIndex>> search(const std::vector<std::string>& queries_input);

private:
    InvertedIndex& index_;
    size_t max_responses_;
};
