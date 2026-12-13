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

InvertedIndex *build_index(Document *docs, int count, const StopwordList *stopwords)
{
    double start = benchmark_now_ms();
    InvertedIndex *idx = create_index(HASH_TABLE_SIZE, docs, count);
    if (!idx) return NULL;
    for (int i = 0; i < count; ++i) {
        char *content = read_file_content(docs[i].filepath);
        if (!content) { free_index(idx); return NULL; }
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

#ifdef WITH_GTK
#include <gtk/gtk.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include "ui.h"
#include "index.h"
#include "file_loader.h"
#include "search.h"
#include "persistence.h"
#include "benchmark.h"

typedef struct {
    GtkWindow *window;
    GtkWidget *entry, *limit, *documents, *repeats, *judgments, *output;
    GtkStringList *titles;
    Document *docs;
    int count, matches;
    InvertedIndex *index;
    StopwordList *stopwords;
    SearchResult *results;
    char *query;
    const char *initial_folder;
} View;

static void show(View *v, const char *message)
{
    char *utf8 = g_utf8_make_valid(message, -1);
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(v->output)), utf8, -1);
    g_free(utf8);
}

static void clear_results(View *v)
{
    g_clear_pointer(&v->query, g_free);
    g_clear_pointer(&v->results, free);
    v->matches = 0;
}

static void replace_documents(View *v, Document *docs, int count, InvertedIndex *index)
{
    clear_results(v);
    free_index(v->index);
    free(v->docs);
    v->index = index;
    gtk_editable_set_text(GTK_EDITABLE(v->judgments), "");
    v->docs = docs;
    v->count = count;
    gtk_string_list_splice(v->titles, 0, g_list_model_get_n_items(G_LIST_MODEL(v->titles)), NULL);
    for (int i = 0; i < count; i++) {
        char *name = g_path_get_basename(docs[i].filepath);
        char *label = g_strdup_printf("%d. %s", docs[i].doc_id, name);
        char *utf8 = g_utf8_make_valid(label, -1);
        gtk_string_list_append(v->titles, utf8);
        g_free(utf8);
        g_free(label);
        g_free(name);
    }
}

static gboolean load_folder(View *v, const char *path)
{
    int count = 0;
    Document *docs = load_document_metadata(path, &count);
    if (!docs || !count) {
        free(docs);
        show(v, "No readable .txt documents in that folder.");
        return FALSE;
    }
    replace_documents(v, docs, count, NULL);
    char *message = g_strdup_printf("Loaded %d documents. Click Build Index to search.", count);
    show(v, message);
    g_free(message);
    return TRUE;
}

static void build(View *v)
{
    if (!v->docs) { show(v, "Load documents first."); return; }
    clear_results(v);
    free_index(v->index);
    v->index = build_index(v->docs, v->count, v->stopwords);
    show(v, v->index ? "Index ready. Enter search terms." : "Index build failed.");
}

static gboolean indexed(View *v)
{
    if (v->index) return TRUE;
    show(v, "Build or load an index first.");
    return FALSE;
}

static void search(View *v)
{
    if (!indexed(v)) return;
    char *query = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(v->entry))));
    if (!*query) { g_free(query); show(v, "Enter search terms first."); return; }
    clear_results(v);
    v->query = query;
    int k = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(v->limit));
    v->results = search_index(v->index, v->stopwords, query, k, &v->matches);
    GString *s = g_string_new(NULL);
    if (search_query_has_ignored_wildcard(query))
        g_string_append(s, "A wildcard needs at least two letters or digits before *.\n");
    g_string_append_printf(s, "%d matching result%s\n", v->matches, v->matches == 1 ? "" : "s");
    for (int i = 0; i < v->matches; i++) {
        SearchResult r = v->results[i];
        Document *doc = &v->docs[r.doc_id];
        char *name = g_path_get_basename(doc->filepath);
        g_string_append_printf(s, "\n%d. %s (document %d, score %.3f, matched terms %d)\n%s\n",
                               i + 1, name, r.doc_id, r.score, r.matched_terms_count, doc->title);
        g_free(name);
        char *body = read_file_content(doc->filepath);
        if (body) {
            char *snippet = build_snippet(body, v->stopwords, query);
            if (snippet) g_string_append_printf(s, "%s\n", snippet);
            free(snippet);
            free(body);
        }
    }
    show(v, s->str);
    g_string_free(s, TRUE);
}

static void view_document(View *v)
{
    guint row = gtk_drop_down_get_selected(GTK_DROP_DOWN(v->documents));
    if (row >= (guint)v->count) { show(v, "Load documents first."); return; }
    char *body = read_file_content(v->docs[row].filepath);
    show(v, body ? body : "Could not read this document.");
    free(body);
}

static void show_report(View *v, FILE *file)
{
    rewind(file);
    GString *s = g_string_new(NULL);
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, file))) g_string_append_len(s, buf, n);
    show(v, s->str);
    g_string_free(s, TRUE);
    fclose(file);
}

static void statistics(View *v)
{
    FILE *out = tmpfile();
    if (!out) { show(v, "Cannot create temporary report."); return; }
    if (v->index) {
        index_print_stats(v->index, out);
        for (int i = 0; i < v->count; i++)
            fprintf(out, "%d terms, %d unique  %s\n", v->docs[i].total_terms,
                    v->docs[i].unique_terms, v->docs[i].filepath);
    } else fprintf(out, "Loaded documents: %d", v->count);
    show_report(v, out);
}

static void benchmark(View *v)
{
    if (!indexed(v)) return;
    const char *query = gtk_editable_get_text(GTK_EDITABLE(v->entry));
    if (!*query || strlen(query) >= 1023) { show(v, "Enter a query of 1 to 1022 bytes."); return; }
    FILE *input = tmpfile(), *out = tmpfile();
    if (!input || !out) {
        if (input) fclose(input);
        if (out) fclose(out);
        show(v, "Cannot create temporary benchmark report.");
        return;
    }
    fprintf(input, "%d\n%d\n%s\n", gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(v->limit)),
            gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(v->repeats)), query);
    const char *entries = gtk_editable_get_text(GTK_EDITABLE(v->judgments));
    char **groups = g_strsplit(entries, ",", -1);
    gboolean valid = TRUE;
    for (int i = 0; valid && groups[i]; ++i) {
        char *group = g_strstrip(groups[i]);
        if (!*group) continue;
        /* Preserve spaces in filenames and accept the original space-separated IDs. */
        char **items = g_str_has_prefix(group, "file:") ? g_strsplit(group, ",", 1)
                                                      : g_strsplit_set(group, " \t", -1);
        for (int j = 0; items[j]; ++j) {
            if (!*items[j]) continue;
            int id = benchmark_document_id(v->index, items[j]);
            if (id < 0) {
                char *message = g_strdup_printf("Unknown document: %s. Use an ID or file:filename.txt.", items[j]);
                show(v, message);
                g_free(message);
                valid = FALSE;
                break;
            }
            fprintf(input, "%d\n", id);
        }
        g_strfreev(items);
    }
    g_strfreev(groups);
    if (valid) {
        fputs("\n\n", input);
        rewind(input);
        benchmark_session(v->index, v->stopwords, input, out);
        show_report(v, out);
    } else fclose(out);
    fclose(input);
}

enum FileAction { FOLDER, READ_INDEX, WRITE_INDEX, WRITE_RESULTS, WRITE_STATS };
static const char *const file_labels[] = {
    "Load Documents", "Load Index", "Save Index", "Save Search Results", "Save Statistics"
};

static void file_chosen(GObject *source, GAsyncResult *result, gpointer data)
{
    View *v = data;
    GtkFileDialog *dialog = GTK_FILE_DIALOG(source);
    int action = GPOINTER_TO_INT(g_object_get_data(source, "action"));
    GError *error = NULL;
    GFile *file;
    if (action == FOLDER) file = gtk_file_dialog_select_folder_finish(dialog, result, &error);
    else if (action == READ_INDEX) file = gtk_file_dialog_open_finish(dialog, result, &error);
    else file = gtk_file_dialog_save_finish(dialog, result, &error);
    if (file) {
        char *path = g_file_get_path(file);
        if (!path) show(v, "Choose a local file or folder.");
        else if (action == FOLDER) load_folder(v, path);
        else if (action == READ_INDEX) {
            InvertedIndex *idx = load_index_binary(path);
            if (idx) {
                replace_documents(v, idx->docs, idx->total_docs, idx);
                show(v, "Index loaded. Ready to search.");
            } else show(v, "Could not read that index.");
        } else {
            int status;
            if (action == WRITE_RESULTS)
                status = export_results_csv(v->results, v->matches, v->index, v->query, path);
            else if (action == WRITE_STATS) status = export_statistics_txt(v->index, path);
            else status = save_index_binary(v->index, path);
            char *msg = status ? g_strdup("Could not save. Choose a new writable filename.")
                               : g_strdup_printf("Saved to %s", path);
            show(v, msg);
            g_free(msg);
        }
        g_free(path);
        g_object_unref(file);
    }
    if (error && !g_error_matches(error, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_DISMISSED))
        show(v, error->message);
    g_clear_error(&error);
}

static void choose(GtkButton *button, gpointer data)
{
    View *v = data;
    int action = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "action"));
    if (action >= WRITE_INDEX && !indexed(v)) return;
    if (action == WRITE_RESULTS && !v->query) { show(v, "Run a search first."); return; }
    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, file_labels[action]);
    g_object_set_data(G_OBJECT(dialog), "action", GINT_TO_POINTER(action));
    if (action == FOLDER) gtk_file_dialog_select_folder(dialog, v->window, NULL, file_chosen, v);
    else if (action == READ_INDEX) gtk_file_dialog_open(dialog, v->window, NULL, file_chosen, v);
    else {
        gtk_file_dialog_set_initial_name(dialog,
            action == WRITE_INDEX ? "index.bin" : action == WRITE_STATS ? "statistics.txt" : "results.csv");
        gtk_file_dialog_save(dialog, v->window, NULL, file_chosen, v);
    }
    g_object_unref(dialog);
}

static GtkWidget *row(GtkWidget *box)
{
    GtkWidget *line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_append(GTK_BOX(box), line);
    return line;
}

static GtkWidget *button(GtkWidget *line, const char *label, GCallback callback, gpointer data)
{
    GtkWidget *b = gtk_button_new_with_label(label);
    gtk_box_append(GTK_BOX(line), b);
    g_signal_connect_swapped(b, "clicked", callback, data);
    return b;
}

static GtkWidget *number(GtkWidget *line, const char *label, int initial)
{
    gtk_box_append(GTK_BOX(line), gtk_label_new(label));
    GtkWidget *spin = gtk_spin_button_new_with_range(1, INT_MAX, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(spin), initial);
    gtk_box_append(GTK_BOX(line), spin);
    return spin;
}

static void open_window(GtkApplication *app, gpointer data)
{
    View *v = data;
    v->window = GTK_WINDOW(gtk_application_window_new(app));
    gtk_window_set_title(v->window, "Document Search and Information Retrieval");
    gtk_window_set_default_size(v->window, 1000, 640);
    GtkCssProvider *style = gtk_css_provider_new();
    gtk_css_provider_load_from_string(style,
        ".library { background: #203248; padding: 18px; }"
        ".library label.section { color: #e8f1fa; font-weight: bold; margin: 10px 0 4px; }"
        ".library button { padding: 6px 10px; }"
        ".workspace { padding: 22px; }"
        ".heading { font-size: 23px; font-weight: bold; }");
    gtk_style_context_add_provider_for_display(gtk_widget_get_display(GTK_WIDGET(v->window)),
        GTK_STYLE_PROVIDER(style), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(style);
    GtkWidget *layout = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_window_set_child(v->window, layout);
    GtkWidget *files = gtk_box_new(GTK_ORIENTATION_VERTICAL, 7);
    gtk_widget_add_css_class(files, "library");
    gtk_box_append(GTK_BOX(layout), files);
    for (int i = FOLDER; i <= WRITE_STATS; i++) {
        if (i == FOLDER || i == WRITE_RESULTS) {
            GtkWidget *label = gtk_label_new(i == FOLDER ? "Document library" : "Export");
            gtk_label_set_xalign(GTK_LABEL(label), 0);
            gtk_widget_add_css_class(label, "section");
            gtk_box_append(GTK_BOX(files), label);
        }
        GtkWidget *b = gtk_button_new_with_label(file_labels[i]);
        gtk_box_append(GTK_BOX(files), b);
        g_object_set_data(G_OBJECT(b), "action", GINT_TO_POINTER(i));
        g_signal_connect(b, "clicked", G_CALLBACK(choose), v);
        if (i == FOLDER) button(files, "Build Index", G_CALLBACK(build), v);
    }
    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(files), spacer);
    button(files, "Exit", G_CALLBACK(gtk_window_close), v->window);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(box, "workspace");
    gtk_widget_set_hexpand(box, TRUE);
    gtk_box_append(GTK_BOX(layout), box);
    GtkWidget *heading = gtk_label_new("Document search");
    gtk_widget_add_css_class(heading, "heading");
    gtk_label_set_xalign(GTK_LABEL(heading), 0);
    gtk_box_append(GTK_BOX(box), heading);
    GtkWidget *line = row(box);
    v->entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(v->entry), "Search terms");
    gtk_widget_set_hexpand(v->entry, TRUE);
    gtk_box_append(GTK_BOX(line), v->entry);
    v->limit = number(line, "Top results", 10);
    gtk_widget_add_css_class(button(line, "Search", G_CALLBACK(search), v), "suggested-action");
    g_signal_connect_swapped(v->entry, "activate", G_CALLBACK(search), v);
    line = row(box);
    v->titles = gtk_string_list_new(NULL);
    v->documents = gtk_drop_down_new(G_LIST_MODEL(v->titles), NULL);
    gtk_widget_set_hexpand(v->documents, TRUE);
    gtk_box_append(GTK_BOX(line), v->documents);
    button(line, "View Document", G_CALLBACK(view_document), v);
    button(line, "Statistics", G_CALLBACK(statistics), v);
    GtkWidget *advanced = gtk_expander_new("Benchmark settings and run");
    gtk_box_append(GTK_BOX(box), advanced);
    line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_expander_set_child(GTK_EXPANDER(advanced), line);
    v->repeats = number(line, "Repetitions", 1);
    v->judgments = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(v->judgments), "Relevant IDs or file:name.txt, comma-separated");
    gtk_widget_set_hexpand(v->judgments, TRUE);
    gtk_box_append(GTK_BOX(line), v->judgments);
    button(line, "Benchmark", G_CALLBACK(benchmark), v);

    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_scrolled_window_set_has_frame(GTK_SCROLLED_WINDOW(scroll), TRUE);
    v->output = gtk_text_view_new();
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(v->output), 16);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(v->output), 16);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(v->output), 14);
    gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(v->output), 14);
    gtk_text_view_set_editable(GTK_TEXT_VIEW(v->output), FALSE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(v->output), GTK_WRAP_WORD_CHAR);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), v->output);
    gtk_box_append(GTK_BOX(box), scroll);
    show(v, "Choose Load Documents to select a folder of .txt files, or Load Index to open a saved index.");
    if (v->initial_folder && load_folder(v, v->initial_folder)) build(v);
    gtk_window_present(v->window);
}

int main(int argc, char **argv)
{
    if (argc > 2) { fprintf(stderr, "Usage: %s [DOCUMENT_FOLDER]\n", argv[0]); return 1; }
    View v = {0};
    v.initial_folder = argv[1];
    v.stopwords = load_stopwords("stopwords.txt");
    GtkApplication *app = gtk_application_new(NULL, G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(open_window), &v);
    int status = g_application_run(G_APPLICATION(app), 1, argv);
    g_object_unref(app);
    clear_results(&v);
    free_index(v.index);
    free(v.docs);
    free_stopwords(v.stopwords);
    return status;
}

#endif /* WITH_GTK */
