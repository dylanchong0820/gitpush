# COMP1028 Document Search & Information Retrieval System in C
Group **Git Push** — COMP1028 Group Coursework (Autumn 2026).
A command-line search engine in standard C (C11). It builds an inverted index, ranks results with TF-IDF and compares three search methods.

## Build & Run
Requires `gcc` and `make` (macOS, Linux, or Windows with MinGW).
```bash
make
./search_engine
```
Run it from the project folder so that `stopwords.txt` is found. `make clean` removes build files.

## Menu
| Option | What it does |
|---|---|
| 1. Load Documents | Load every `.txt` file in a folder (e.g. `stage1_data`) |
| 2. Build Index | Tokenise, remove stopwords and build the hash-table inverted index |
| 3. Search | Ranked search with snippets; supports multi-word queries and wildcards (`comp*`, at least 2 characters before `*`) |
| 4. Statistics | Collection and index statistics, plus per-document term counts |
| 5. View Document | Show one document by ID |
| 6. Save Search Results | Save the last search to a CSV file |
| 7. Benchmark | Compare linear scan, hash index and binary lookup (see below) |
| 9. Save Index / 10. Load Index | Save or reload the index as a binary file |
| 11. Save Statistics | Save index statistics to a text file |
| 8. Exit | Quit |

Saved files go in the `output/` folder that comes with the project (keep it next to the program). Press Enter to accept the default name, or type a name. The file extension is added for you.

## Datasets
| Folder | Stage | Source | Documents | Words |
|---|---|---|---|---|
| `stage1_data/` | Stage 1 | 20 Newsgroups (UCI), random posts drawn from all 20 groups | 300 | ~157,000 |
| `stage3_data/` | Stage 3 | BBC Sport (Greene & Cunningham, 2006), 5 sports | 737 | ~251,000 |

Stage 2 was validated on the Cranfield collection (1,400 documents, 225 queries); see `cranfield-validation.txt`.
For newsgroup posts, the loader uses the `Subject:` line as the title and skips the email headers when indexing.

## Ranking
score(d, q) = Σ over distinct query terms t in d of (1 + ln tf(t,d)) × ln(1 + N / df(t))
Ties are broken by ascending document ID.

## Benchmark (option 7)
Load the documents and build the index first. Then enter:
1. K, the cut-off for Precision@K and Recall@K
2. the number of timing repetitions per query
3. for each query: the query text, then one relevant document ID per line, then a blank line. A blank query ends the run.

The output covers index build time, index memory, per-query P@K, R@K and reciprocal rank, plus mean and worst latency, MRR and throughput for each method.
Relevant documents can also be entered as `file:name.txt`. On macOS, use numeric IDs instead.

## File formats
**Search results (`output/report.csv`)** — one row per result:
`query,rank,doc_id,file,title,score,matched_count,matched_terms`

**Statistics (`output/report.txt`)** — plain text: documents, total terms, unique terms, postings, hash buckets and averages.

**Index (`output/index.bin`)** — binary, little-endian:
1. Header: magic `SIDX`, version `1`, byte-order check, table size, document count, term count, posting count, total corpus terms (64-bit)
2. Document records: `doc_id`, file path (256 bytes), title (256 bytes), total terms, unique terms
3. Term records: bucket number, term length, term bytes, document frequency, posting count, then the postings as (`doc_id`, `term_freq`) pairs
4. Footer: FNV-1a 32-bit checksum of everything above. A file that is corrupted or cut off is rejected when loaded.

## Project structure
```
src/        main.c, file_loader.c, tokenizer.c, index.c, search.c, persistence.c, ui.c, benchmark.c
include/    header files
tests/      unit tests and the TF-IDF worked example
stopwords.txt
```

## Team
| Member | Main responsibility |
|---|---|
| Zachary | File loading, tokeniser, stopwords, headers |
| Dylan | Inverted index (hash table) |
| Yi-Qin | Search, wildcards, snippets |
| Heroshan | Index persistence (save/load) |
| Santosh | User interface, benchmark, CSV export |