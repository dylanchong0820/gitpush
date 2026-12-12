#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>
#include <dirent.h>
#include "file_loader.h"


static bool has_txt_extension(const char* filename) {
    if (filename == NULL) {
        return false;
    }
    size_t len = strlen(filename);
    if (len < 5) { 
        return false;
    }
    return strcmp(filename + (len - 4), ".txt") == 0;
}


/* Reads a whole file into a new '\0'-terminated buffer (caller frees it).
 * Returns NULL if the file cannot be opened or read. */
static char* read_raw_file(const char* filepath) {
    if (filepath == NULL) {
        return NULL;
    }

    FILE* fp = fopen(filepath, "rb");
    if (fp == NULL) {
        return NULL;
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }

    long size = ftell(fp);
    if (size < 0) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);

    char* buffer = malloc((size_t)size + 1);
    if (buffer == NULL) {
        fclose(fp);
        return NULL;
    }

    size_t bytes_read = fread(buffer, 1, (size_t)size, fp);
    fclose(fp);

    if (bytes_read != (size_t)size) {
        free(buffer);
        return NULL;
    }

    buffer[size] = '\0';
    return buffer;
}


/* Returns the length of the line starting at 'line', not counting "\n" or "\r\n". */
static size_t line_length(const char* line) {
    size_t len = strcspn(line, "\n");
    if (len > 0 && line[len - 1] == '\r') {
        len--;
    }
    return len;
}


/* Moves to the start of the next line (or to the final '\0'). */
static const char* next_line(const char* line) {
    const char* nl = strchr(line, '\n');
    return nl ? nl + 1 : line + strlen(line);
}


/* True if the line looks like an email header field, e.g. "Subject: hello".
 * As in the email standard (RFC 5322), a field name is any visible characters
 * except ':', e.g. "Article-I.D.:" or "Nntp-Posting-Host-[nntpd-23809]:". */
static bool is_header_field(const char* line, size_t len) {
    size_t i = 0;
    while (i < len && isgraph((unsigned char)line[i]) && line[i] != ':') {
        i++;
    }
    return i > 0 && i < len && line[i] == ':';
}


/* Newsgroup posts start with email-style header lines (Path:, From:, Subject: ...)
 * and a blank line, then the real message. Returns where the message body starts,
 * or 0 if the text does not start with such a header block. A block only counts
 * when every line is "Name: value" (or an indented continuation) and it has a
 * From:, Subject: or Newsgroups: line, so ordinary text files are left alone. */
static size_t find_body_start(const char* text) {
    bool known_field = false;
    const char* line = text;

    while (*line != '\0') {
        size_t len = line_length(line);
        if (len == 0) {                                  /* blank line: header ends */
            return (line == text || !known_field) ? 0 : (size_t)(next_line(line) - text);
        }
        if (line[0] == ' ' || line[0] == '\t') {         /* folded header line */
            if (line == text) return 0;
        } else if (is_header_field(line, len)) {
            if (strncmp(line, "From:", 5) == 0 || strncmp(line, "Subject:", 8) == 0 ||
                strncmp(line, "Newsgroups:", 11) == 0) {
                known_field = true;
            }
        } else {
            return 0;                                    /* not a header block */
        }
        line = next_line(line);
    }
    return 0;                                            /* header never ended */
}


/* Copies text[0..len) into out, trimming spaces at both ends. */
static void copy_trimmed(const char* text, size_t len, char* out, size_t max_len) {
    while (len > 0 && isspace((unsigned char)*text)) {
        text++;
        len--;
    }
    while (len > 0 && isspace((unsigned char)text[len - 1])) {
        len--;
    }
    if (len > max_len - 1) {
        len = max_len - 1;
    }
    memcpy(out, text, len);
    out[len] = '\0';
}


/* Finds the "Subject:" value inside the header (text[0..header_len)).
 * Returns true and fills out if a non-empty subject was found. */
static bool find_subject(const char* text, size_t header_len, char* out, size_t max_len) {
    const char* line = text;
    while (line < text + header_len && *line != '\0') {
        size_t len = line_length(line);
        if (len > 8 && strncmp(line, "Subject:", 8) == 0) {
            copy_trimmed(line + 8, len - 8, out, max_len);
            if (out[0] != '\0') {
                return true;
            }
        }
        line = next_line(line);
    }
    return false;
}


/* Finds the first non-empty line of text and copies it to out. */
static bool first_nonempty_line(const char* text, char* out, size_t max_len) {
    for (const char* line = text; *line != '\0'; line = next_line(line)) {
        copy_trimmed(line, line_length(line), out, max_len);
        if (out[0] != '\0') {
            return true;
        }
    }
    return false;
}


/* Title = the Subject: line for newsgroup posts, otherwise the first
 * non-empty line, otherwise the file name. */
static void extract_title(const char* filepath, const char* fallback_name, char* out_title, size_t max_len) {
    char* text = read_raw_file(filepath);
    if (text != NULL) {
        size_t body = find_body_start(text);
        bool found = (body > 0 && find_subject(text, body, out_title, max_len)) ||
                     first_nonempty_line(text + body, out_title, max_len);
        free(text);
        if (found) {
            return;
        }
    }
    copy_trimmed(fallback_name, strlen(fallback_name), out_title, max_len);
}



Document* load_document_metadata(const char* folder_path, int* out_doc_count) {
    if (out_doc_count == NULL) {
        return NULL;
    }
    *out_doc_count = 0;

    if (folder_path == NULL) {
        return NULL;
    }

    DIR* dir = opendir(folder_path);
    if (dir == NULL) {
        perror("Error opening document directory");
        return NULL;
    }

    int capacity = 64;
    int count = 0;
    Document* docs = malloc((size_t)capacity * sizeof(Document));
    if (docs == NULL) {
        closedir(dir);
        return NULL;
    }

    struct dirent* entry;
    while ((entry = readdir(dir)) != NULL) {
        
        if (entry->d_name[0] == '.' || !has_txt_extension(entry->d_name)) {
            continue;
        }

        char full_path[MAX_PATH_LEN];
        int written = snprintf(full_path, sizeof(full_path), "%s/%s", folder_path, entry->d_name);
        if (written < 0 || (size_t)written >= sizeof(full_path)) {
            fprintf(stderr, "Warning: Skipping file with path too long: %s\n", entry->d_name);
            continue;
        }

        
        FILE* fp = fopen(full_path, "rb");
        if (fp == NULL) {
            fprintf(stderr, "Warning: Cannot open unreadable file: %s\n", full_path);
            continue;
        }
        fseek(fp, 0, SEEK_END);
        long file_size = ftell(fp);
        fclose(fp);

        if (file_size < 0) {
            fprintf(stderr, "Warning: Skipping unreadable file: %s\n", full_path);
            continue;
        }

        
        if (count >= capacity) {
            capacity *= 2;
            Document* temp = realloc(docs, (size_t)capacity * sizeof(Document));
            if (temp == NULL) {
                free(docs);
                closedir(dir);
                *out_doc_count = 0;
                return NULL;
            }
            docs = temp;
        }

        
        docs[count].doc_id = count;
        strncpy(docs[count].filepath, full_path, MAX_PATH_LEN - 1);
        docs[count].filepath[MAX_PATH_LEN - 1] = '\0';

        extract_title(full_path, entry->d_name, docs[count].title, MAX_PATH_LEN);
        docs[count].total_terms = 0;
        docs[count].unique_terms = 0;

        count++;
    }

    closedir(dir);

    if (count == 0) {
        free(docs);
        return NULL;
    }

    *out_doc_count = count;
    return docs;
}


/* Returns the searchable text of a document (caller frees it).
 * For newsgroup posts the header lines (Path:, Xref:, From: ...) are dropped and
 * only the subject and the message body are kept, so header words are not
 * indexed, shown in snippets or matched by searches. Other files are returned
 * unchanged. */
char* read_file_content(const char* filepath) {
    char* text = read_raw_file(filepath);
    if (text == NULL) {
        return NULL;
    }

    size_t body = find_body_start(text);
    if (body == 0) {
        return text;
    }

    char subject[MAX_PATH_LEN] = "";
    find_subject(text, body, subject, sizeof subject);

    size_t subject_len = strlen(subject);
    size_t body_len = strlen(text + body);
    char* content = malloc(subject_len + 2 + body_len + 1);
    if (content == NULL) {
        free(text);
        return NULL;
    }

    /* "subject\n\nbody" */
    memcpy(content, subject, subject_len);
    memcpy(content + subject_len, "\n\n", 2);
    memcpy(content + subject_len + 2, text + body, body_len + 1);
    free(text);
    return content;
}
