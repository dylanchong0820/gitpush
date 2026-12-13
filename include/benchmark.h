#ifndef BENCHMARK_H
#define BENCHMARK_H

#include <stdio.h>
#include "common.h"
#include "tokenizer.h"

double benchmark_now_ms(void);
double run_linear_scan_baseline(const InvertedIndex* idx,
                                const StopwordList* stopwords,
                                const char* raw_query);
int benchmark_document_id(const InvertedIndex *idx, const char *entry);
void benchmark_session(const InvertedIndex *idx, const StopwordList *sw, FILE *input, FILE *out);
void execute_benchmark_suite(const InvertedIndex* idx, const StopwordList* stopwords);
EvalMetrics evaluate_query_quality(const SearchResult* results,
                                   int result_count,
                                   const int* relevant_doc_ids,
                                   int relevant_count,
                                   int k);

#endif /* BENCHMARK_H */
