/* persistence.c - saves/loads the index to index.bin and exports reports. */
/* File layout: header, document records, term records, checksum at the end. */


#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* fixed-size integer types, so the file looks the same on every computer */
#include <stdint.h>
#include "persistence.h"

/* identify our file: name tag, version number, and a byte-order test value */
#define FILE_MAGIC        "SIDX"
#define FILE_VERSION      1u
#define BYTE_ORDER_CHECK  0x01020304u

/* upper limits, used to reject a damaged file with silly values */
#define MAX_TABLE_SIZE    (1 << 22)
#define MAX_DOCS          1000000
#define MAX_TERM_LEN      1024

/* Sizes of the pieces of the file (used for sanity checks) */
#define HEADER_SIZE       36
#define CHECKSUM_SIZE     4
#define DOC_RECORD_SIZE   (4 + MAX_PATH_LEN + MAX_PATH_LEN + 4 + 4)
#define MIN_TERM_RECORD   17   /* 4+4+1+4+4: a term with a 1-letter name */
#define POSTING_RECORD    8

/* starting value for the checksum (FNV-1a), which detects a damaged file */
#define CHECKSUM_START    2166136261u

/* last error text, so the menu can show the user what went wrong */

static char last_error[256] = "";

static void set_error(const char* msg) {
    strncpy(last_error, msg, sizeof(last_error) - 1);
    last_error[sizeof(last_error) - 1] = '\0';
}

const char* persistence_last_error(void) {
    return last_error;
}

/* Checksum (FNV-1a, 32 bit)-----------------------------------------*/

// Mixes bytes into a number. If the file changes, the number changes.
static uint32_t checksum_update(uint32_t hash, const void* data, size_t n) {
    const unsigned char* p = data;
    for (size_t i = 0; i < n; i++) {
        hash ^= p[i];
        hash *= 16777619u;
    }
    return hash;
}
 
/* Writing helpers                                                     */

/* A Writer wraps the output file, the running checksum and an "ok" flag.
 * Once one fwrite fails, ok becomes 0 and all later writes are skipped,
 * so we only need to check ok once at the end. */


// Bundles the file, the checksum so far, and an ok flag (0 = a write failed).
typedef struct {
    FILE* f;
    uint32_t sum;
    int ok;
} Writer;
// Writes bytes to the file and adds them to the checksum.
static void write_bytes(Writer* w, const void* data, size_t n) {
    if (!w->ok || n == 0) return;
    if (fwrite(data, 1, n, w->f) != n) {
        w->ok = 0;
        return;
    }
    w->sum = checksum_update(w->sum, data, n);
}

// Helpers to write one number of a fixed size.
static void write_i32(Writer* w, int32_t v)  { write_bytes(w, &v, sizeof v); }
static void write_u32(Writer* w, uint32_t v) { write_bytes(w, &v, sizeof v); }
static void write_i64(Writer* w, int64_t v)  { write_bytes(w, &v, sizeof v); }
// Writes text into a fixed 256-byte block, padded with zeros.
static void write_fixed_string(Writer* w, const char* s) {
    char buf[MAX_PATH_LEN];
    memset(buf, 0, sizeof buf);       // start with all zeros
 
    size_t len = strlen(s);
    if (len > MAX_PATH_LEN - 1) {
        len = MAX_PATH_LEN - 1;       // cut it short if too long
    }
    memcpy(buf, s, len);              // copy the text in
    write_bytes(w, buf, sizeof buf);  // write the whole block
}
 
/* Walks the whole index once. Counts the terms and postings that are really there and checks nothing is obviously broken. 
Returns 1 if fine, 0 if not.(We store the real counts, not the counters in the struct, so the file is
always self-consistent.) */
static int count_index(const InvertedIndex* idx, int32_t* out_terms, int32_t* out_postings) {
    int32_t terms = 0;
    int32_t postings = 0;
 
    for (int b = 0; b < idx->table_size; b++) {
        for (const TermNode* t = idx->buckets[b]; t != NULL; t = t->next) {
            if (t->term == NULL) return 0;
            size_t len = strlen(t->term);
            if (len == 0 || len > MAX_TERM_LEN) return 0;
            terms++;
 
            for (const PostingNode* p = t->postings; p != NULL; p = p->next) {
                // Counts the real terms and postings, and checks nothing is broken.   
                if (p->doc_id < 0 || p->doc_id >= idx->total_docs) return 0;
                postings++;
            }
        }
    }
 
    *out_terms = terms;
    *out_postings = postings;
    return 1;
}
 
/* ------------------------------------------------------------------ */
/* save_index_binary                                                   */
/* ------------------------------------------------------------------ */
 
int save_index_binary(const InvertedIndex* idx, const char* filepath) {
    // Clear any old error message.
    set_error("");

    // Stop early if the inputs are missing.
    if (idx == NULL || filepath == NULL) {
        set_error("save: no index or file path was given.");
        return -1;
    }

    // Stop early if the index looks damaged.
    if (idx->buckets == NULL || idx->table_size <= 0 || idx->table_size > MAX_TABLE_SIZE ||
        idx->total_docs < 0 || idx->total_docs > MAX_DOCS ||
        (idx->total_docs > 0 && idx->docs == NULL)) {
        set_error("save: the index structure is not valid.");
        return -1;
    }

    // Count terms and postings first, so the header has the right numbers.
    int32_t term_count = 0;
    int32_t posting_count = 0;
    if (!count_index(idx, &term_count, &posting_count)) {
        set_error("save: the index contains a bad term or posting entry.");
        return -1;
    }

    // Write to a temporary file, then rename it, so a failed save keeps the old file.
    char tmp_path[MAX_PATH_LEN + 8];
    int len = snprintf(tmp_path, sizeof tmp_path, "%s.tmp", filepath);
    if (len < 0 || (size_t)len >= sizeof tmp_path) {
        set_error("save: the file path is too long.");
        return -1;
    }

    // Open the temp file for writing in binary mode.
    FILE* f = fopen(tmp_path, "wb");
    if (f == NULL) {
        set_error("save: cannot create the file (does the folder exist?).");
        return -1;
    }

    // Start the writer with an empty checksum.
    Writer w = { f, CHECKSUM_START, 1 };

    // Header: name tag, version, byte-order test, then the sizes.
    write_bytes(&w, FILE_MAGIC, 4);
    write_u32(&w, FILE_VERSION);
    write_u32(&w, BYTE_ORDER_CHECK);
    write_i32(&w, idx->table_size);
    write_i32(&w, idx->total_docs);
    write_i32(&w, term_count);
    write_i32(&w, posting_count);
    write_i64(&w, (int64_t)idx->total_corpus_terms);
    // Documents: write one record for each document.
    for (int i = 0; i < idx->total_docs; i++) {
        const Document* d = &idx->docs[i];
        write_i32(&w, d->doc_id);
        write_fixed_string(&w, d->filepath);
        write_fixed_string(&w, d->title);
        write_i32(&w, d->total_terms);
        write_i32(&w, d->unique_terms);
    }
 
    // Terms: go through every bucket and every term in its chain.
    for (int b = 0; b < idx->table_size; b++) {
        for (const TermNode* t = idx->buckets[b]; t != NULL; t = t->next) {
            int32_t term_len = (int32_t)strlen(t->term);
 
            // Count the postings, so the loader knows how many to read.
            int32_t n_postings = 0;
            for (const PostingNode* p = t->postings; p != NULL; p = p->next) {
                n_postings++;
            }
 
            // The term: bucket number, length, the word, then its counts.
            write_i32(&w, b);
            write_i32(&w, term_len);
            write_bytes(&w, t->term, (size_t)term_len);
            write_i32(&w, t->doc_freq);
            write_i32(&w, n_postings);
 
            // The postings: which document, and how many times.
            for (const PostingNode* p = t->postings; p != NULL; p = p->next) {
                write_i32(&w, p->doc_id);
                write_i32(&w, p->term_freq);
            }
        }
    }

    // Footer: the checksum, which is not counted in itself.
    uint32_t sum = w.sum;
    if (w.ok && fwrite(&sum, 1, sizeof sum, f) != sizeof sum) {
        w.ok = 0;
    }

    // Closing can fail too (for example a full disk).
    if (fclose(f) != 0) {
        w.ok = 0;
    }

    // If anything failed, delete the temp file and report it.
    if (!w.ok) {
        remove(tmp_path);
        set_error("save: writing the file failed (disk full?).");
        return -1;
    }

    // Swap the finished temp file in as the real file.
    // (On Windows rename() fails if the target exists, so delete the old one and retry.)
    if (rename(tmp_path, filepath) != 0) {
        remove(filepath);
        if (rename(tmp_path, filepath) != 0) {
            remove(tmp_path);
            set_error("save: could not replace the old index file.");
            return -1;
        }
    }

    // Success.
    return 0;
}
 
typedef struct {
    FILE* f;
    long remaining;     // bytes still allowed to be read
    int ok;             // 0 = something went wrong
} Reader;

static void read_bytes(Reader* r, void* out, size_t n) {
    if (!r->ok || n > (size_t)r->remaining || fread(out, 1, n, r->f) != n) {
        r->ok = 0;
        memset(out, 0, n);              // give back zeros, never garbage
        return;
    }
    r->remaining -= (long)n;
}

// Small helpers to read one number of each type.
static int32_t read_i32(Reader* r)  { int32_t v = 0;  read_bytes(r, &v, sizeof v); return v; }
static uint32_t read_u32(Reader* r) { uint32_t v = 0; read_bytes(r, &v, sizeof v); return v; }
static int64_t read_i64(Reader* r)  { int64_t v = 0;  read_bytes(r, &v, sizeof v); return v; }

// Frees an index we built while loading, so a half-loaded index leaks nothing.
static void free_loaded_index(InvertedIndex* idx) {
    if (idx == NULL) return;

    if (idx->buckets != NULL) {
        for (int b = 0; b < idx->table_size; b++) {
            TermNode* t = idx->buckets[b];
            while (t != NULL) {
                TermNode* next_term = t->next;

                // Free this term's postings first.
                PostingNode* p = t->postings;
                while (p != NULL) {
                    PostingNode* next_post = p->next;
                    free(p);
                    p = next_post;
                }

                free(t->term);
                free(t);
                t = next_term;
            }
        }
        free(idx->buckets);
    }

    free(idx->docs);
    free(idx);
}
// Recomputes the checksum of the first payload_size bytes and compares it
// with the 4 checksum bytes stored at the end of the file.
static int checksum_matches(FILE* f, long payload_size) {
    unsigned char buf[4096];
    uint32_t sum = CHECKSUM_START;
    long left = payload_size;

    rewind(f);                              // start from the beginning of the file

    // Read the file in chunks and feed every byte into the checksum.
    while (left > 0) {
        size_t want = (left > (long)sizeof buf) ? sizeof buf : (size_t)left;
        size_t got = fread(buf, 1, want, f);
        if (got != want) return 0;          // could not read it all
        sum = checksum_update(sum, buf, got);
        left -= (long)got;
    }

    // Read the checksum that was saved at the end of the file.
    uint32_t stored = 0;
    if (fread(&stored, 1, sizeof stored, f) != sizeof stored) return 0;

    rewind(f);                              // go back to the start for the next step
    return sum == stored;                   // 1 if they match, 0 if not
}

// Starts loading the index. For now it only checks the file is safe to read.
InvertedIndex* load_index_binary(const char* filepath) {
    FILE* f = NULL;
    InvertedIndex* idx = NULL;

    set_error("");                          // clear any old error message

    // Stop early if no file name was given.
    if (filepath == NULL) {
        set_error("load: no file path was given.");
        return NULL;
    }

    // Open the file for reading in binary mode.
    f = fopen(filepath, "rb");
    if (f == NULL) {
        set_error("load: cannot open the index file (missing or unreadable).");
        return NULL;
    }

    // Find out how big the file is: jump to the end and see where we are.
    if (fseek(f, 0, SEEK_END) != 0) {
        set_error("load: cannot read the file size.");
        goto fail;
    }
    long file_size = ftell(f);
    if (file_size < 0) {
        set_error("load: cannot read the file size.");
        goto fail;
    }

    // Too small to hold even a header and a checksum? Then it is empty or cut off.
    if (file_size < HEADER_SIZE + CHECKSUM_SIZE) {
        set_error("load: the file is too small to be an index (empty or cut off).");
        goto fail;
    }
    long payload = file_size - CHECKSUM_SIZE;   // everything except the last 4 bytes

    // Check the first 4 bytes are our name tag, so we know it is our kind of file.
    rewind(f);
    char magic[4];
    if (fread(magic, 1, 4, f) != 4 || memcmp(magic, FILE_MAGIC, 4) != 0) {
        set_error("load: this is not an index file (wrong magic number).");
        goto fail;
    }

    // Check the checksum before trusting any number inside the file.
    if (!checksum_matches(f, payload)) {
        set_error("load: checksum mismatch - the index file is corrupted or incomplete.");
        goto fail;
    }

    // The file passed every check, so start reading from the beginning.
    Reader r = { f, payload, 1 };

    // Header: read the same fields, in the same order, as we saved them.
    read_bytes(&r, magic, 4);
    uint32_t version = read_u32(&r);
    uint32_t byte_order = read_u32(&r);
    int32_t table_size = read_i32(&r);
    int32_t total_docs = read_i32(&r);
    int32_t total_terms = read_i32(&r);
    int32_t total_postings = read_i32(&r);
    int64_t corpus_terms = read_i64(&r);

    if (!r.ok) {
        set_error("load: the header is incomplete.");
        goto fail;
    }
    if (version != FILE_VERSION) {
        set_error("load: this index file has an incompatible version number.");
        goto fail;
    }
    if (byte_order != BYTE_ORDER_CHECK) {
        set_error("load: this index file was written on a machine with a different byte order.");
        goto fail;
    }
    // Reject numbers that make no sense.
    if (table_size < 1 || table_size > MAX_TABLE_SIZE ||
        total_docs < 0 || total_docs > MAX_DOCS ||
        total_terms < 0 || total_postings < 0 || corpus_terms < 0) {
        set_error("load: the header contains impossible values.");
        goto fail;
    }

    // The counts in the header must fit inside the bytes that are really there.
    int64_t needed = (int64_t)total_docs * DOC_RECORD_SIZE
                   + (int64_t)total_terms * MIN_TERM_RECORD
                   + (int64_t)total_postings * POSTING_RECORD;
    if (needed > (int64_t)r.remaining) {
        set_error("load: the counts in the header do not match the file size.");
        goto fail;
    }

    // Make the empty index and its hash table.
    idx = calloc(1, sizeof *idx);
    if (idx == NULL) {
        set_error("load: out of memory.");
        goto fail;
    }
    idx->buckets = calloc((size_t)table_size, sizeof(TermNode*));
    if (idx->buckets == NULL) {
        set_error("load: out of memory.");
        goto fail;
    }
    idx->table_size = table_size;
    idx->total_docs = total_docs;
    idx->total_corpus_terms = (long)corpus_terms;

    if (total_docs > 0) {
        idx->docs = calloc((size_t)total_docs, sizeof(Document));
        if (idx->docs == NULL) {
            set_error("load: out of memory.");
            goto fail;
        }
    }

    // Documents: read one record for each document.
    for (int i = 0; i < total_docs; i++) {
        Document* d = &idx->docs[i];
        d->doc_id = read_i32(&r);
        read_bytes(&r, d->filepath, MAX_PATH_LEN);
        read_bytes(&r, d->title, MAX_PATH_LEN);
        d->filepath[MAX_PATH_LEN - 1] = '\0';   // make sure the text ends
        d->title[MAX_PATH_LEN - 1] = '\0';
        d->total_terms = read_i32(&r);
        d->unique_terms = read_i32(&r);

        if (!r.ok || d->doc_id < 0) {
            set_error("load: a document record is damaged.");
            goto fail;
        }
    }

    // Terms: each one is linked into its bucket straight away, so if something
    // goes wrong half way, free_loaded_index() can still find and free it.
    for (int i = 0; i < total_terms; i++) {
        int32_t bucket = read_i32(&r);
        int32_t term_len = read_i32(&r);
        if (!r.ok || bucket < 0 || bucket >= table_size ||
            term_len < 1 || term_len > MAX_TERM_LEN) {
            set_error("load: a term record is damaged.");
            goto fail;
        }

        TermNode* node = calloc(1, sizeof *node);
        if (node == NULL) {
            set_error("load: out of memory.");
            goto fail;
        }
        node->next = idx->buckets[bucket];
        idx->buckets[bucket] = node;
        idx->total_unique_terms++;

        node->term = malloc((size_t)term_len + 1);
        if (node->term == NULL) {
            set_error("load: out of memory.");
            goto fail;
        }
        read_bytes(&r, node->term, (size_t)term_len);
        node->term[term_len] = '\0';

        node->doc_freq = read_i32(&r);
        int32_t n_postings = read_i32(&r);
        if (!r.ok || node->doc_freq < 0 || n_postings < 0 ||
            n_postings > total_postings - idx->total_postings) {
            set_error("load: a term record is damaged.");
            goto fail;
        }

        // Postings: keep them in the same order as they were saved.
        PostingNode* tail = NULL;
        for (int j = 0; j < n_postings; j++) {
            PostingNode* p = calloc(1, sizeof *p);
            if (p == NULL) {
                set_error("load: out of memory.");
                goto fail;
            }
            if (tail == NULL) {
                node->postings = p;
            } else {
                tail->next = p;
            }
            tail = p;
            idx->total_postings++;

            p->doc_id = read_i32(&r);
            p->term_freq = read_i32(&r);
            if (!r.ok || p->doc_id < 0 || p->doc_id >= total_docs || p->term_freq < 0) {
                set_error("load: a posting entry is damaged.");
                goto fail;
            }
        }
        node->tail = tail;  // remember the last posting
    }

    // Final check: the totals must match the header and nothing may be left over.
    if (idx->total_postings != total_postings || r.remaining != 0) {
        set_error("load: the file contents do not match its header.");
        goto fail;
    }

    fclose(f);
    return idx;             // success: give back the loaded index

fail:
    fclose(f);              // always close the file on a failure
    free_loaded_index(idx); // and free whatever was half-built
    return NULL;
}

static void write_csv_field(FILE *out, const char *value)
{
    fputc('"', out);
    for (; *value; ++value) {
        if (*value == '"') fputc('"', out);
        fputc(*value, out);
    }
    fputc('"', out);
}

int export_results_csv(const SearchResult *results, int count,
                       const InvertedIndex *idx, const char *query, const char *path)
{
    FILE *out = fopen(path, "wx");
    if (!out) return -1;
    fputs("query,rank,document_id,title,score,matched_terms\n", out);
    for (int i = 0; i < count; ++i) {
        int id = results[i].doc_id;
        write_csv_field(out, query);
        fprintf(out, ",%d,%d,", i + 1, id);
        write_csv_field(out, idx->docs[id].title);
        fprintf(out, ",%.8g,%d\n", results[i].score, results[i].matched_terms_count);
    }
    int failed = ferror(out);
    if (fclose(out) || failed) {
        remove(path);
        return -1;
    }
    return 0;
}