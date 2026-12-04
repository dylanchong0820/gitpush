#include "ui.h"
#include "file_loader.h"
#include <stdlib.h>

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static const char *const options[] = {
    "Load Documents", "Build Index", "Search", "Statistics",
    "View Document", "Save Report", "Benchmark", "Exit"
};

enum { OPTION_COUNT = sizeof options / sizeof options[0] };

static void show_menu(void)
{
    puts("\nDocument Search and Information Retrieval");
    for (int i = 0; i < OPTION_COUNT; ++i) {
        printf("%d. %s\n", i + 1, options[i]);
    }
    printf("Choose an option (1-%d): ", OPTION_COUNT);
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

    const char *p = line;
    while (isspace((unsigned char)*p)) {
        ++p;
    }
    if (*p < '1' || *p > '0' + OPTION_COUNT) {
        return 0;
    }
    int choice = *p++ - '0';
    while (isspace((unsigned char)*p)) {
        ++p;
    }
    return *p == '\0' ? choice : 0;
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
    return line[0] != '\0';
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

void run_cli_loop(void)
{
    InvertedIndex corpus = {0};
    for (;;) {
        show_menu();
        int choice = read_choice();
        if (choice == EOF) {
            if (ferror(stdin)) {
                fputs("Error reading menu input.\n", stderr);
            }
            break;
        }
        if (choice == OPTION_COUNT) {
            puts("Goodbye.");
            break;
        }
        if (choice == 0) {
            puts("Invalid input. Enter one menu number from 1 to 8.");
            continue;
        }
        char input[MAX_PATH_LEN];
        switch (choice) {
        case 1: {
            if (!prompt_line("Document folder: ", input, sizeof input)) break;
            int count;
            Document *docs = load_document_metadata(input, &count);
            if (docs) {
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
            display_statistics(&corpus);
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
        case 2: puts("Build Index requires the indexing module."); break;
        case 3: puts("Search requires the search and indexing modules."); break;
        case 6: puts("Save Report requires the results export module."); break;
        case 7: puts("Benchmark requires the benchmark and indexing modules."); break;
        }
    }
    free(corpus.docs);
}
