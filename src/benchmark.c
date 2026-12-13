#include "benchmark.h"
#include "index.h"
#include "search.h"
#include "file_loader.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Current time in milliseconds, using only standard C.
   timespec_get is the C11 wall clock and works on Windows, macOS and Linux.
   TIME_UTC is defined only by C libraries that provide timespec_get, so an
   older compiler falls back to clock(), which every C compiler has. */
double benchmark_now_ms(void)
{
#ifdef TIME_UTC
    struct timespec ts;
    if (timespec_get(&ts, TIME_UTC) == TIME_UTC)
        return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
#endif
    return 1000.0 * (double)clock() / CLOCKS_PER_SEC;
}

/* Read each document once per query. Keep only matches for this query
   so the common TF-IDF ranker can use their corpus document frequencies. */
static SearchResult *scan(const InvertedIndex *idx, const StopwordList *sw,
                          const char *query, int *count)
{
    *count = -1;
    Document *scratch = calloc(idx->total_docs, sizeof *scratch);
    if (!scratch) return NULL;
    for (int i = 0; i < idx->total_docs; ++i)
        scratch[i].doc_id = idx->docs[i].doc_id;
    InvertedIndex *matches = create_index(1, scratch, idx->total_docs);
    char *copy = malloc(strlen(query) + 1);
    int nq = 0;
    char **terms = NULL;
    SearchResult *ranked = NULL;
    if (!copy || !matches) goto done;
    strcpy(copy, query);
    normalize_text(copy);
    terms = tokenize_text(copy, sw, &nq);
    if (!terms) goto done;
    for (int d = 0; d < idx->total_docs; ++d) {
        char *content = read_file_content(idx->docs[d].filepath);
        if (!content) goto done;
        normalize_text(content);
        int nw;
        char **words = tokenize_text(content, sw, &nw);
        free(content);
        if (!words) goto done;
        bool ok = true;
        for (int w = 0; ok && w < nw; ++w) {
            for (int q = 0; q < nq; ++q) {
                if (strcmp(words[w], terms[q]) == 0) {
                    if (strlen(words[w]) < MAX_WORD_LEN)
                        ok = index_add_term(matches, words[w], idx->docs[d].doc_id);
                    break;
                }
            }
        }
        free_tokens(words, nw);
        if (!ok) goto done;
    }
    ranked = search_index(matches, sw, query, idx->total_docs, count);
done:
    free(copy);
    free_tokens(terms, nq);
    free_index(matches);
    free(scratch);
    return ranked;
}

double run_linear_scan_baseline(const InvertedIndex *idx, const StopwordList *sw,
                                const char *query)
{
    int count;
    double start = benchmark_now_ms();
    free(scan(idx, sw, query, &count));
    return count < 0 ? -1 : benchmark_now_ms() - start;
}

EvalMetrics evaluate_query_quality(const SearchResult *results, int count,
                                   const int *ids, int n, int k)
{
    EvalMetrics quality = {0};
    int hits = 0;
    for (int i = 0; i < count; ++i) {
        for (int j = 0; j < n; ++j) {
            if (results[i].doc_id == ids[j]) {
                if (i < k) ++hits;
                if (!quality.mrr) quality.mrr = 1.0 / (i + 1);
                break;
            }
        }
    }
    if (k > 0) quality.precision_at_k = (double)hits / k;
    if (n) quality.recall_at_k = (double)hits / n;
    return quality;
}

static int compare_terms(const void *a, const void *b)
{
    return strcmp((*(TermNode *const *)a)->term, (*(TermNode *const *)b)->term);
}

static bool read_line(FILE *input, FILE *out, const char *prompt, char *line, int size)
{
    if (input == stdin) {
        fputs(prompt, out);
        fflush(out);
    }
    if (!fgets(line, size, input)) return false;
    if (!strchr(line, '\n') && !feof(input)) {
        int ch;
        while ((ch = fgetc(input)) != EOF && ch != '\n') {}
        fprintf(out, "%s\n", "Input too long. Benchmark stopped.");
        return false;
    }
    line[strcspn(line, "\r\n")] = 0;
    size_t len = strlen(line);
    while (len && isspace((unsigned char)line[len - 1])) line[--len] = 0;
    size_t first = 0;
    while (isspace((unsigned char)line[first])) ++first;
    if (first) memmove(line, line + first, len - first + 1);
    return true;
}

static bool read_number(FILE *input, FILE *out, const char *prompt, int *value)
{
    char line[64], *end;
    while (read_line(input, out, prompt, line, sizeof line)) {
        errno = 0;
        long n = strtol(line, &end, 10);
        if (end != line && !*end && !errno && n > 0 && n <= INT_MAX) {
            *value = (int)n;
            return true;
        }
        fprintf(out, "%s\n", "Enter a positive whole number.");
    }
    return false;
}

int benchmark_document_id(const InvertedIndex *idx, const char *entry)
{
    if (strncmp(entry, "file:", 5) == 0) {
        for (int i = 0; i < idx->total_docs; ++i) {
            const char *name = idx->docs[i].filepath;
            for (const char *p = name; *p; ++p)
                if (*p == '/' || *p == '\\') name = p + 1;
            if (strcmp(name, entry + 5) == 0) return idx->docs[i].doc_id;
        }
        return -1;
    }
    char *end;
    errno = 0;
    long id = strtol(entry, &end, 10);
    if (errno || end == entry || *end || id < 0 || id >= idx->total_docs) return -1;
    return (int)id;
}

static int judgments(FILE *input, FILE *out, int *ids, const InvertedIndex *idx)
{
    char line[MAX_PATH_LEN + 8];
    int count = 0;
    while (read_line(input, out, "Relevant document ID or file:name (Enter to finish): ", line, sizeof line)) {
        if (!*line) return count;
        int id = benchmark_document_id(idx, line);
        if (id < 0) {
            fprintf(out, "%s\n", "Unknown ID.");
            continue;
        }
        int j = 0;
        while (j < count && ids[j] != id) ++j;
        if (j == count) ids[count++] = (int)id;
    }
    return -1;
}

void benchmark_session(const InvertedIndex *idx, const StopwordList *sw, FILE *input, FILE *out)
{
    int k, repeats;
    fprintf(out, "%s\n", "\nSearch benchmark\n----------------");
    fprintf(out, "%s\n", "Each query runs against linear scan, hash index, and binary lookup.");
    if (!read_number(input, out, "How many top results should count toward precision and recall? ", &k) ||
        !read_number(input, out, "Timing repetitions per query: ", &repeats)) return;
    index_print_stats(idx, out);
    if (idx->build_ms > 0) fprintf(out, "Load text + tokenize + build index: %.6f ms\n", idx->build_ms);
    else fprintf(out, "%s\n", "Index build time unavailable.");
    InvertedIndex sorted = *idx;
    double started = benchmark_now_ms();
    sorted.sorted_terms = calloc((size_t)idx->total_unique_terms + 1, sizeof(TermNode *));
    int *ids = malloc((size_t)idx->total_docs * sizeof *ids);
    if (!ids || !sorted.sorted_terms) {
        fprintf(out, "%s\n", "Insufficient memory.");
        goto done;
    }
    size_t payload = (size_t)idx->total_postings * sizeof(PostingNode);
    int terms = 0;
    for (int i = 0; i < idx->table_size; ++i) {
        for (TermNode *t = idx->buckets[i]; t; t = t->next) {
            sorted.sorted_terms[terms++] = t;
            payload += sizeof *t + strlen(t->term) + 1;
        }
    }
    qsort(sorted.sorted_terms, terms, sizeof(TermNode *), compare_terms);
    fprintf(out, "Sorted vocabulary preparation: %.6f ms\n", benchmark_now_ms() - started);
    fprintf(out, "Allocated index payload (excludes allocator overhead and document metadata): %zu bytes\n",
           sizeof *idx + payload + idx->table_size * sizeof(TermNode *));
    fprintf(out, "Binary lookup shares postings and adds %zu bytes for sorted vocabulary pointers.\n",
           ((size_t)terms + 1) * sizeof(TermNode *));
    fprintf(out, "%s\n", "\nDocuments for relevance judgments");
    for (int i = 0; i < idx->total_docs; ++i)
        fprintf(out, "%d. %s (%s)\n", idx->docs[i].doc_id, idx->docs[i].title, idx->docs[i].filepath);

    const char *names[] = {"Linear scan", "Hash index", "Binary lookup"};
    double total[3] = {0}, worst[3] = {0}, rr[3] = {0};
    int queries = 0;
    char query[1024];
    while (read_line(input, out, "\nBenchmark query (Enter to finish): ", query, sizeof query) && *query) {
        fprintf(out, "Query %d: %s\n", queries + 1, query);
        int n = judgments(input, out, ids, idx);
        if (n < 0) break;
        for (int method = 0; method < 3; ++method) {
            double elapsed = 0;
            int count = 0;
            EvalMetrics quality = {0};
            for (int r = 0; r < repeats; ++r) {
                double start = benchmark_now_ms();
                SearchResult *results = method == 0 ? scan(idx, sw, query, &count)
                    : search_index(method == 1 ? idx : &sorted, sw, query, idx->total_docs, &count);
                double ms = benchmark_now_ms() - start;
                if (count < 0) {
                    fprintf(out, "%s\n", "Scan failed. Check that the loaded documents are still readable.");
                    goto done;
                }
                elapsed += ms;
                if (ms > worst[method]) worst[method] = ms;
                if (!r) quality = evaluate_query_quality(results, count, ids, n, k);
                free(results);
            }
            total[method] += elapsed;
            rr[method] += quality.mrr;
            fprintf(out, "%s: %d matches, %.6f ms/query, P@%d %.4f, ", names[method], count,
                   elapsed / repeats, k, quality.precision_at_k);
            if (n) fprintf(out, "R@%d %.4f", k, quality.recall_at_k);
            else fprintf(out, "R@%d N/A (no relevant documents)", k);
            fprintf(out, ", reciprocal rank %.4f\n", quality.mrr);
        }
        ++queries;
    }
    if (queries) {
        fprintf(out, "%s\n", "\nBenchmark summary\n-----------------");
        fprintf(out, "Queries evaluated: %d\n", queries);
        double runs = (double)queries * repeats;
        for (int i = 0; i < 3; ++i) {
            fprintf(out, "%s: mean %.6f ms, worst %.6f ms, MRR %.4f, ",
                   names[i], total[i] / runs, worst[i], rr[i] / queries);
            if (total[i] > 0) fprintf(out, "%.2f queries/s\n", 1000 * runs / total[i]);
            else fprintf(out, "%s\n", "throughput below timer resolution");
        }
    } else {
        fprintf(out, "%s\n", "No queries evaluated.");
    }
done:
    free(ids);
    free(sorted.sorted_terms);
}

void execute_benchmark_suite(const InvertedIndex *idx, const StopwordList *sw)
{
    benchmark_session(idx, sw, stdin, stdout);
}
