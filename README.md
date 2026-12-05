# COMP1028 Document Search & Information Retrieval System in C
Group Coursework (Autumn 2026) — Standard C (C11) implementation of an inverted-index search engine.

## Build & Run
```bash
make
./search_engine
```

## Coursework benchmark

Menu option 7 accepts any number of queries on the loaded collection. Supply K, a positive repetition count and the relevant document IDs for each query. A blank query finishes the run. Each method uses the same TF-IDF score: sum (1 + ln(term frequency)) * ln(1 + document count / document frequency) over distinct matching query terms. Ties use ascending internal document ID.

To run a whole TREC collection, pass its document XML, topic XML and four-column qrels file to the input preparation script. The last path is a new report file. Python formats the inputs and collects console output. The C executable performs indexing, search, ranking, timing and quality evaluation.

```text
python benchmark_trec.py DOCUMENTS.xml TOPICS.xml QRELS.txt results.txt --k 10 --repeats 1 --qrel-ids position
```

Use `position` for the coursework-linked Cranfield TREC distribution: its judgments refer to the one-based order of the topics, while its XML topic numbers have gaps. Use `topic` for collections whose judgments reference XML topic numbers directly. Positive judgment grades count as relevant. Documents use title and text fields. Counts come from the input records. K and repetition count are run settings. The report includes each query, its measured latency and quality, and an overall comparison. The memory figure estimates index allocations and excludes allocator overhead, document metadata and temporary search storage.
