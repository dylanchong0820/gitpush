#include "benchmark.h"
#include "search.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

void execute_benchmark_suite(const InvertedIndex *idx, const StopwordList *stopwords)
{
    const char *queries[] = {"computer", "space science", "graphics"};
    const int repetitions = 10000;
    puts("Indexed search benchmark (10000 searches per query)");
    for (size_t i = 0; i < sizeof queries / sizeof queries[0]; ++i) {
        int count = 0;
        clock_t start = clock();
        for (int j = 0; j < repetitions; ++j) {
            SearchResult *results = search_index(idx, stopwords, queries[i], 10, &count);
            free(results);
        }
        clock_t end = clock();
        if (start == (clock_t)-1 || end == (clock_t)-1) {
            puts("Timer unavailable.");
            return;
        }
        double ms = 1000.0 * (end - start) / CLOCKS_PER_SEC;
        printf("%s: %d results, %.6f ms/search\n", queries[i], count, ms / repetitions);
    }
}