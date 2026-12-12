#ifndef UI_H
#define UI_H

#include "common.h"
#include "tokenizer.h"

void run_cli_loop(void);
InvertedIndex *build_index(Document *docs, int count, const StopwordList *stopwords);
void display_statistics(const InvertedIndex* idx);
void display_search_results(const SearchResult* results, int count, const InvertedIndex* idx);
void display_search_results_with_snippets(const SearchResult* results, int count, const InvertedIndex* idx, const StopwordList* stopwords, const char* query);
void view_document_content(const InvertedIndex* idx, int doc_id);

#endif
