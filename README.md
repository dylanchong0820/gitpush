# COMP1028 Document Search & Information Retrieval System in C
Group Coursework (Autumn 2026) — Standard C (C11) implementation of an inverted-index search engine.

## Build & Run
```bash
make
./search_engine
```

## GTK GUI on macOS

With Apple's command line tools and Homebrew installed, run these commands in the project folder.

```sh
brew install gtk4 pkgconf
make gui CC=clang
./search_gui .
```

The GUI requires GTK 4.12 or newer. On Windows with MSYS2 UCRT64, run `make gui` and `./search_gui.exe .`. Omit the final dot to select a folder manually.

Search for `retrieval` and check for `cranfield-validation.txt`. Expand **Benchmark settings and run**, enter `file:cranfield-validation.txt` in the relevant documents field and click **Benchmark**. Separate entries with commas, for example `0, file:sample paper.txt`. Use the exact filename including its extension.

## Coursework benchmark

Menu option 7 accepts any number of queries on the loaded collection. Supply K, a positive repetition count and the relevant document IDs for each query. A blank query finishes the run. Each method uses the same TF-IDF score: sum (1 + ln(term frequency)) * ln(1 + document count / document frequency) over distinct matching query terms. Ties use ascending internal document ID.

Choose **1. Load Documents** and enter the folder containing the text documents, then choose **2. Build Index**. You can also use **10. Load Index** to open a saved index. In **7. Benchmark**, enter each relevant document by its displayed ID or as `file:filename.txt`. Press Enter after the last judgment. The program prints timing and retrieval quality for linear scan, hash index and binary lookup.
