#include "ui.h"
#include "file_loader.h"
#include "index.h"
#include "search.h"
#include "persistence.h"
#include "benchmark.h"
#include <stdlib.h>

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

static const char *const options[] = {
    "Load Documents", "Build Index", "Search", "Statistics",
    "View Document", "Save Search Results", "Benchmark", "Exit",
    "Save Index", "Load Index", "Save Statistics"
};

enum { OPTION_COUNT = sizeof options / sizeof options[0] };

static void show_menu(void)
{
    puts("\nDocument Search and Information Retrieval");
    puts("-----------------------------------------");
    printf("  1. %-22s  6. %s\n", options[0], options[5]);
    printf("  2. %-22s  7. %s\n", options[1], options[6]);
    printf("  3. %-22s  9. %s\n", options[2], options[8]);
    printf("  4. %-22s 10. %s\n", options[3], options[9]);
    printf("  5. %-22s 11. %s\n", options[4], options[10]);
    printf("\n  8. %s\n\nChoose an option (1-%d): ", options[7], OPTION_COUNT);
    fflush(stdout);
}

static int read_choice(void)
{
    char line[128];
    if (fgets(line, sizeof line, stdin) == NULL) {
        return EOF;
    }

    if (strchr(line, '\n') == NULL && !feof(stdin)) {
        int ch;
        while ((ch = getchar()) != '\n' && ch != EOF) {
        }
        return 0;
    }

    char *end;
    long choice = strtol(line, &end, 10);
    if (end == line || choice < 1 || choice > OPTION_COUNT) return 0;
    while (isspace((unsigned char)*end)) ++end;
    return *end == '\0' ? (int)choice : 0;
}

static int prompt_line(const char *prompt, char *line, int capacity)
{
    fputs(prompt, stdout);
    fflush(stdout);
    if (!fgets(line, capacity, stdin)) return 0;
    if (!strchr(line, '\n') && !feof(stdin)) {
        int ch;
        while ((ch = getchar()) != '\n' && ch != EOF) {}
        puts("Input too long.");
        return 0;
    }
    line[strcspn(line, "\r\n")] = '\0';
    return 1;
}

void view_document_content(const InvertedIndex *idx, int doc_id)
{
    char *content = read_file_content(idx->docs[doc_id].filepath);
    if (content) {
        puts(content);
        free(content);
    } else {
        puts("Could not read the document.");
    }
}

void display_statistics(const InvertedIndex *idx)
{
    printf("Loaded documents: %d\n", idx->total_docs);
    if (idx->buckets) {
        printf("Indexed terms: %ld\nUnique terms: %d\n",
               idx->total_corpus_terms, idx->total_unique_terms);
    }
}

static int output_path(char path[MAX_PATH_LEN], const char *stem, const char *ext, bool saving)
{
    char name[MAX_PATH_LEN], prompt[96];
    snprintf(prompt, sizeof prompt, "%s file [output/%s%s]: ", saving ? "Save" : "Load", stem, ext);
    if (!prompt_line(prompt, name, sizeof name)) return 0;
    if (!*name) strcpy(name, stem);
    bool plain = strpbrk(name, "/\\:") == NULL;
    const char *leaf = name;
    for (const char *p = name; *p; ++p)
        if (*p == '/' || *p == '\\') leaf = p + 1;
    int n = snprintf(path, MAX_PATH_LEN, "%s%s%s", plain ? "output/" : "",
                     name, strchr(leaf, '.') ? "" : ext);
    if (n < 0 || n >= MAX_PATH_LEN) { puts("File path too long."); return 0; }
    if (plain && saving) {
#ifdef _WIN32
        int status = _mkdir("output");
#else
        int status = mkdir("output", 0777);
#endif
        if (status && errno != EEXIST) { puts("Could not create output folder."); return 0; }
    }
    return 1;
}

static InvertedIndex *build_index(Document *docs, int count, const StopwordList *stopwords)
{
    double start = benchmark_now_ms();
    InvertedIndex *idx = create_index(HASH_TABLE_SIZE, docs, count);
    if (!idx) return NULL;
    for (int i = 0; i < count; ++i) {
        char *content = read_file_content(docs[i].filepath);
        normalize_text(content);
        int n;
        char **tokens = tokenize_text(content, stopwords, &n);
        free(content);
        bool ok = tokens != NULL;
        for (int j = 0; ok && j < n; ++j) {
            if (strlen(tokens[j]) < MAX_WORD_LEN)
                ok = index_add_term(idx, tokens[j], docs[i].doc_id);
        }
        free_tokens(tokens, n);
        if (!ok) {
            fprintf(stderr, "Could not index %s\n", docs[i].filepath);
            free_index(idx);
            return NULL;
        }
    }
    idx->build_ms = benchmark_now_ms() - start;
    return idx;
}

static void print_result(int rank, const SearchResult *result, const Document *doc)
{
    const char *name = doc->filepath;
    for (const char *p = name; *p; ++p)
        if (*p == '/' || *p == '\\') name = p + 1;
    printf("%d. %s (document %d, score %.3f, matched terms %d)\n   %s\n",
           rank, name, result->doc_id, result->score, result->matched_terms_count, doc->title);
}

void display_search_results(const SearchResult *results, int count, const InvertedIndex *idx)
{
    if (!count) puts("No matches.");
    for (int i = 0; i < count; ++i) {
        int id = results[i].doc_id;
        print_result(i + 1, &results[i], &idx->docs[id]);
    }
}

/* Same list as display_search_results, plus a snippet under each result:
   a short piece of the document around the first matching word. */
void display_search_results_with_snippets(const SearchResult *results, int count,
                                          const InvertedIndex *idx,
                                          const StopwordList *stopwords, const char *query)
{
    if (!count) puts("No matches.");
    for (int i = 0; i < count; ++i) {
        int id = results[i].doc_id;
        print_result(i + 1, &results[i], &idx->docs[id]);
        char *text = read_file_content(idx->docs[id].filepath);
        if (text) {
            char *snippet = build_snippet(text, stopwords, query);
            if (snippet) printf("   %s\n", snippet);
            free(snippet);
            free(text);
        }
    }
}

void run_cli_loop(void)
{
    InvertedIndex corpus = {0};
    InvertedIndex *idx = NULL;
    StopwordList *stopwords = load_stopwords("stopwords.txt");
    SearchResult *results = NULL;
    int result_count = 0;
    char query[MAX_PATH_LEN] = "";
    for (;;) {
        show_menu();
        int choice = read_choice();
        if (choice == EOF) {
            if (ferror(stdin)) {
                fputs("Error reading menu input.\n", stderr);
            }
            break;
        }
        if (choice == 8) {
            puts("Goodbye.");
            break;
        }
        if (choice == 0) {
            printf("Enter a menu number from 1 to %d.\n", OPTION_COUNT);
            continue;
        }
        char input[MAX_PATH_LEN];
        switch (choice) {
        case 1: {
            if (!prompt_line("Document folder: ", input, sizeof input)) break;
            int count;
            Document *docs = load_document_metadata(input, &count);
            if (docs) {
                free(results);
                results = NULL;
                query[0] = '\0';
                free_index(idx);
                idx = NULL;
                free(corpus.docs);
                corpus.docs = docs;
                corpus.total_docs = count;
                display_statistics(&corpus);
            } else {
                puts("No readable documents loaded.");
            }
            break;
        }
        case 4:
            if (idx) {
                index_print_stats(idx, stdout);
                for (int i = 0; i < idx->total_docs; ++i)
                    printf("%6d terms  %6d unique  %s\n", idx->docs[i].total_terms,
                           idx->docs[i].unique_terms, idx->docs[i].filepath);
            }
            else display_statistics(&corpus);
            break;
        case 5: {
            if (!corpus.docs) {
                puts("Load documents first.");
                break;
            }
            for (int i = 0; i < corpus.total_docs; ++i)
                printf("%d. %s\n", i, corpus.docs[i].title);
            if (!prompt_line("Document ID: ", input, sizeof input)) break;
            char *end;
            long id = strtol(input, &end, 10);
            if (end == input || *end || id < 0 || id >= corpus.total_docs)
                puts("Invalid document ID.");
            else
                view_document_content(&corpus, (int)id);
            break;
        }
        case 2:
            if (!corpus.docs) { puts("Load documents first."); break; }
            free(results);
            results = NULL;
            query[0] = '\0';
            free_index(idx);
            idx = build_index(corpus.docs, corpus.total_docs, stopwords);
            puts(idx ? "Index ready." : "Index build failed.");
            break;
        case 3: {
            if (!idx) { puts("Build or load an index first."); break; }
            if (!prompt_line("Search query: ", input, sizeof input)) break;
            if (input[strspn(input, " \t\r\n\v\f")] == '\0') {
                puts("Query cannot be empty.");
                break;
            }
            char limit[32], *end;
            if (!prompt_line("Number of top results: ", limit, sizeof limit)) break;
            errno = 0;
            long k = strtol(limit, &end, 10);
            if (errno || *end || k <= 0 || k > INT_MAX) {
                puts("Enter a positive whole number.");
                break;
            }
            strcpy(query, input);
            if (search_query_has_ignored_wildcard(query))
                puts("Note: a wildcard needs at least 2 letters or digits before the *, so it was ignored.");
            free(results);
            results = search_index(idx, stopwords, query, (int)k, &result_count);
            display_search_results_with_snippets(results, result_count, idx, stopwords, query);
            if (result_count > 0 && result_count < k)
                printf("Only %d document%s matched (%ld requested).\n",
                       result_count, result_count == 1 ? "" : "s", k);
            break;
        }
        case 6:
            if (!*query) { puts("Run a search first."); break; }
            if (!output_path(input, "report", ".csv", true)) break;
            if (export_results_csv(results, result_count, idx, query, input) == 0)
                printf("Report saved to %s.\n", input);
            else
                puts("Could not create report. Choose a new writable filename.");
            break;
        case 9:
            if (!idx) { puts("Build or load an index first."); break; }
            if (!output_path(input, "index", ".bin", true)) break;
            if (save_index_binary(idx, input) == 0) printf("Index saved to %s.\n", input);
            else puts("Could not save the index.");
            break;
        case 10: {
            if (!output_path(input, "index", ".bin", false)) break;
            InvertedIndex *loaded = load_index_binary(input);
            if (!loaded) {
                puts("Could not load that index. Check the filename and file format.");
                break;
            }
            free(results);
            results = NULL;
            result_count = 0;
            query[0] = '\0';
            free_index(idx);
            free(corpus.docs);
            idx = loaded;
            /* The index borrows its document array. The CLI owns it. */
            corpus.docs = loaded->docs;
            corpus.total_docs = loaded->total_docs;
            puts("Index loaded. Ready to search.");
            display_statistics(idx);
            break;
        }
        case 11: {
            if (!idx) { puts("Build or load an index first."); break; }
            if (!output_path(input, "report", ".txt", true)) break;
            if (export_statistics_txt(idx, input) == 0) printf("Statistics saved to %s.\n", input);
            else puts("Could not save statistics. Choose a new writable filename.");
            break;
        }
        case 7:
            if (idx) execute_benchmark_suite(idx, stopwords);
            else puts("Build or load an index first.");
            break;
        }
    }
    free(results);
    free_index(idx);
    free_stopwords(stopwords);
    free(corpus.docs);
}
