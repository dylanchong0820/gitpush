#ifndef SEARCH_H
#define SEARCH_H

#include "common.h"
#include "tokenizer.h"

SearchResult* search_index(const InvertedIndex* idx,
                           const StopwordList* stopwords,
                           const char* raw_query,
                           int top_k,
                           int* out_result_count);
void sort_search_results(SearchResult* results, int count);

#define WILDCARD_MIN_PREFIX 2

bool search_query_has_ignored_wildcard(const char* raw_query);

#define SNIPPET_CONTEXT 60
char* build_snippet(const char* text, const StopwordList* stopwords, const char* raw_query);

#endif /* SEARCH_H */
