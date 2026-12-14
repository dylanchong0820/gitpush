# COMP1028 Document Search & Information Retrieval System in C
Group **Git Push** — COMP1028 Group Coursework (Autumn 2026).
A search engine in standard C (C11) with a console menu and an optional GTK4 GUI. It builds an inverted index, ranks results with TF-IDF and compares three search methods.

## Quick start on Windows (no install needed)
1. Download the ZIP (**Code → Download ZIP** on GitHub) and right-click it → **Extract All**. Do not run the program from inside the ZIP.
2. Open the extracted folder and double-click `search_engine.exe`. It runs on Windows 10/11 without installing anything.
3. Choose **1. Load Documents** and type `stage1_data`, `stage2_data` or `stage3_data`, then **2. Build Index**.

Keep `search_engine.exe` in the extracted folder, next to `stopwords.txt`, `output/` and the data folders.

## Build & Run
Requires `gcc` and `make` (macOS, Linux, or Windows with MinGW).
```bash
make
./search_engine
```
Run it from the project folder so that `stopwords.txt` is found. `make clean` removes build files.

**On Windows:** gcc adds `.exe`, so the program is `search_engine.exe` (a prebuilt copy is included). Run it with `search_engine.exe`, or `.\search_engine.exe` in PowerShell.
If `make` is not found, use `mingw32-make`. `make clean` uses `rm`, so run it in an MSYS2 or Git Bash terminal.

**Without `make`:** if only gcc is installed, build the program with one command from the project folder:
```bash
gcc -std=c11 -Iinclude -o search_engine src/main.c src/file_loader.c src/tokenizer.c src/index.c src/search.c src/persistence.c src/ui.c src/benchmark.c -lm
```
On Windows this creates `search_engine.exe` (gcc adds `.exe`) and replaces the prebuilt copy.

Folder listing uses `dirent.h` (POSIX), because standard C has no directory functions. It is included with gcc on macOS, Linux and MinGW on Windows. The module convenor confirmed this is acceptable with gcc.

## Start the GUI

The GUI is an optional advanced feature; the module convenor approved the use of GTK4. GTK is only used for the window. Loading, indexing, search, ranking and the benchmark are the same C code as the console program.

Open a terminal in the project folder containing `Makefile` and `stopwords.txt`. Choose your operating system below. The first command installs the dependencies once. The second builds the GUI, and the third launches it with the current folder indexed. GTK 4.12 or newer is required. The console version works without GTK.

### macOS

Use Terminal with [Homebrew](https://brew.sh/) and the Xcode Command Line Tools installed.

```bash
brew install gtk4 pkgconf
make gui CC=clang
./search_gui .
```

### Windows

Install [MSYS2](https://www.msys2.org) first. It is not included with Windows, and it provides the terminal, gcc, make and GTK4 used below.

Open **MSYS2 UCRT64** from the Start menu. To change folders, type `cd ` followed by the project path in quotes, for example `cd "/c/Users/YourName/Downloads/gitpush-main"`.

```bash
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-gtk4 mingw-w64-ucrt-x86_64-pkgconf make
make gui
./search_gui.exe .
```

Run `search_gui.exe` from the MSYS2 UCRT64 terminal. Double-clicking it elsewhere will report missing GTK DLLs.

### Linux

On Ubuntu 24.04 or a Debian release with GTK 4.12 or newer, run

```bash
sudo apt install build-essential libgtk-4-dev pkg-config
make gui
./search_gui .
```

### Without `make`

If `make` is missing but GTK4 and pkg-config are installed, build the GUI with one command from the project folder (MSYS2 UCRT64, macOS Terminal or Linux; not Command Prompt or PowerShell):

```bash
gcc -std=c11 -Iinclude -DWITH_GTK $(pkg-config --cflags gtk4) -o search_gui src/ui.c src/file_loader.c src/tokenizer.c src/index.c src/search.c src/persistence.c src/benchmark.c $(pkg-config --libs gtk4) -lm
```

`src/main.c` is left out because the GUI has its own `main` in `ui.c`. On Windows this creates `search_gui.exe`.

### Try a search and benchmark

1. Keep the final dot in the launch command for this example. Type `retrieval` and click **Search**. Look for `cranfield-validation.txt` in the results.
2. Expand **Benchmark settings and run**. Enter `file:cranfield-validation.txt` in the relevant documents field and click **Benchmark**. The report compares linear scan, hash index and binary lookup.
3. To search the coursework collection, click **Load Documents**, select `stage1_data` or `stage3_data`, then click **Build Index**. You can also replace the dot in the launch command with either folder name to index it automatically.

The GUI accepts comma-separated document IDs and filenames, including names with spaces. For example, with Stage 3 loaded, try `file:081.txt, file:081 copy.txt`. Use the exact filenames shown in the document list.

Use **View Document** to read a file, **Statistics** to inspect the index, or the sidebar buttons to save results, statistics or an index. **Load Index** reopens a saved index.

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
All three datasets are included in this repository, so nothing needs to be downloaded separately. Run the program from the project folder, choose **1. Load Documents**, and at the `Document folder:` prompt type the folder name exactly as shown, without quotes:

```
stage1_data
stage2_data
stage3_data
```

| Folder | Stage | Source | Documents | Words |
|---|---|---|---|---|
| `stage1_data/` | Stage 1 | 20 Newsgroups (UCI), 15 random posts from each of the 20 newsgroups | 300 | ~157,000 |
| `stage2_data/` | Stage 2 | Cranfield collection ([cranfield-trec-dataset](https://github.com/oussbenk/cranfield-trec-dataset)), one file per abstract named by Cranfield document number (`cran_0001.txt` to `cran_1400.txt`) | 1,400 | ~247,000 |
| `stage3_data/` | Stage 3 | BBC Sport (Greene & Cunningham, 2006), 5 sports | 737 | ~251,000 |

Stage 2 was validated on the Cranfield collection (1,400 documents, 225 queries, 1,837 relevance judgments); see `cranfield-validation.txt`.
For newsgroup posts, the loader uses the `Subject:` line as the title and skips the email headers when indexing.

## Text processing and stopwords
Documents and queries are processed the same way: text is converted to lowercase, every character that is not a letter or digit becomes a space, and the text is split into words.
Stopwords are the 127 common English words listed in `stopwords.txt`, one per line (e.g. `the`, `and`, `is`). They are removed from documents before indexing and from queries before searching. The list is read at startup from the folder the program is run in; if `stopwords.txt` is missing, no words are removed.

## Ranking
score(d, q) = Σ over distinct query terms t in d of (1 + ln tf(t,d)) × ln(1 + N / df(t))
Ties are broken by ascending document ID.

## Benchmark (option 7)
Load the documents and build the index first. Then enter:
1. K, the cut-off for Precision@K and Recall@K
2. the number of timing repetitions per query
3. for each query: the query text, then one relevant document ID per line, then a blank line. A blank query ends the run.

The output covers index build time, index memory, per-query P@K, R@K and reciprocal rank, plus mean and worst latency, MRR and throughput for each method.
Relevant documents can also be entered as `file:name.txt`. Use one entry per line in the console.

## File formats
**Search results (`output/report.csv`)** — one row per result:
`query,rank,doc_id,file,title,score,matched_count,matched_terms`

**Statistics (`output/report.txt`)** — plain text: documents, total terms, unique terms, postings, hash buckets and averages.

**Index (`output/index.bin`)** — binary, written in the machine's native byte order (little-endian on Windows PCs and Macs); the byte-order check value makes the loader reject a file from a machine with a different byte order:
1. Header: magic `SIDX`, version `1`, byte-order check, table size, document count, term count, posting count, total corpus terms (64-bit)
2. Document records: `doc_id`, file path (256 bytes), title (256 bytes), total terms, unique terms
3. Term records: bucket number, term length, term bytes, document frequency, posting count, then the postings as (`doc_id`, `term_freq`) pairs
4. Footer: FNV-1a 32-bit checksum of everything above. A file that is corrupted or cut off is rejected when loaded.

## Project structure
```
src/                      main.c, file_loader.c, tokenizer.c, index.c, search.c, persistence.c, ui.c, benchmark.c
include/                  header files
tests/                    unit tests and the TF-IDF worked example
stage1_data/              Stage 1 dataset (20 Newsgroups)
stage2_data/              Stage 2 dataset (Cranfield)
stage3_data/              Stage 3 dataset (BBC Sport)
output/                   saved results, statistics and index files
.github/workflows/        automatic macOS build and benchmark check
search_engine.exe         prebuilt Windows console program
cranfield-validation.txt  Stage 2 benchmark output
stopwords.txt             stopword list
Makefile
```

## Team
| Member | Main responsibility |
|---|---|
| Zachary | File loading, tokeniser, stopwords, headers |
| Dylan | Inverted index (hash table) |
| Yi-Qin | Search, wildcards, snippets |
| Heroshan | Index persistence (save/load) |
| Santosh | Console menu, GTK GUI, benchmark, CSV export |
