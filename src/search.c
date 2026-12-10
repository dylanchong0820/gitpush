#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

#include "search.h"
#include "index.h"
#include "common.h"
#include "tokenizer.h"

#define INSERTION_SORT_CUTOFF 16

#ifndef WILDCARD_MIN_PREFIX
#define WILDCARD_MIN_PREFIX 2
#endif
#ifndef SNIPPET_CONTEXT
#define SNIPPET_CONTEXT 60
#endif 


//sorting
//higher score first (if equal score, then smaller doc_id first)
static int ranks_before(const SearchResult* a, const SearchResult* b){
    if((*a).score >(*b).score){
        return 1;
    }

    if((*a).score <(*b).score){
        return 0;
    }
    return (*a).doc_id < (*b).doc_id;
}

static void swap_result(SearchResult* a, SearchResult* b){
    SearchResult tmp=*a;
    *a=*b;
    *b=tmp;
}

//insertion sort from index low to high
static void insertion_sort_range(SearchResult*r, int lo, int hi){
    int j;
    for (int i=lo+1; i<=hi; i++){
        SearchResult key=r[i];
       j=i-1;
       while(j>=lo && ranks_before(&key, &r[j])){
        r[j+1]=r[j];
        j--;
       } 
       r[j+1]=key;
    }
}

//lomuto partition (mid of three pivot)
static int partition_range(SearchResult*r, int lo, int hi){
    int mid, i, j;
    mid=lo+(hi-lo)/2;
    SearchResult pivot;

    //makesure median in r[mid}
    if (ranks_before(&r[mid], &r[lo])){
        swap_result(&r[lo], &r[mid]);
    }

    if (ranks_before(&r[hi], &r[lo])){
        swap_result(&r[lo], &r[hi]);
    }

    if (ranks_before(&r[hi], &r[mid])){
        swap_result(&r[mid], &r[hi]);
    }

    swap_result(&r[mid], &r[hi]);
    pivot=r[hi];

    i=lo;
    for (j=lo; j<hi; j++){
        if (ranks_before(&r[j], &pivot)){
            swap_result(&r[i], &r[j]);
            i++;
        }
    }
    swap_result(&r[i], &r[hi]);
    return i;
}

//quicksort, recurses ion the smaller side, loop on the larger side
static void quicksort_range(SearchResult* r, int lo, int hi){
    while (hi-lo+1> INSERTION_SORT_CUTOFF){
        int p;
        p=partition_range(r, lo, hi);
        if (p-lo<hi-p){
            quicksort_range(r, lo, p-1);
            lo=p+1;
        } else{
            quicksort_range(r, p+1, hi);
            hi=p-1;
        }
    }
    insertion_sort_range(r, lo, hi);
}

void sort_search_results(SearchResult* results, int count){
    if (results==NULL || count<2){
        return;
    }
    quicksort_range(results, 0, count-1);
}

//query parsing: normal terms plus trailing wildcards such as comput*

//a query split into its normal terms and its wildcard prefixes
typedef struct {
    char*  copy;            //working copy of the raw query
    char** tokens;          //normal terms (lowercase, stopwords removed)
    int    token_count;
    char** prefixes;        //wildcard prefixes, lowercase, without the *
    int    prefix_count;
    int    ignored_wildcards; //wildcards skipped: prefix too short or too long
} ParsedQuery;

static void free_parsed_query(ParsedQuery* pq){
    int i;
    if (pq==NULL){
        return;
    }
    if ((*pq).tokens!=NULL){
        free_tokens((*pq).tokens, (*pq).token_count);
    }
    for (i=0; i<(*pq).prefix_count; i++){
        free((*pq).prefixes[i]);
    }
    free((*pq).prefixes);
    free((*pq).copy);
    memset(pq, 0, sizeof *pq);
}

static bool is_word_char(char c){
    return isalnum((unsigned char)c)!=0;
}

//a wildcard is a * that is not followed by a letter or digit. The letters and
//digits just before it are the prefix. Prefixes are cut out of the query so
//they are not also searched as ordinary terms.
static bool parse_query(const char* raw, const StopwordList* stopwords, ParsedQuery* pq){
    size_t qlen, i;

    memset(pq, 0, sizeof *pq);
    if (raw==NULL){
        return false;
    }
    qlen=strlen(raw);
    (*pq).copy=(char*)malloc(qlen+1);
    (*pq).prefixes=(char**)calloc(qlen/2+1, sizeof(char*));
    if ((*pq).copy==NULL || (*pq).prefixes==NULL){
        free_parsed_query(pq);
        return false;
    }
    memcpy((*pq).copy, raw, qlen+1);

    for (i=0; i<qlen; i++){
        size_t s, len, k;
        if ((*pq).copy[i]!='*'){
            continue;
        }
        if (i+1<qlen && is_word_char((*pq).copy[i+1])){
            continue; //a*b is not a trailing wildcard
        }
        s=i;
        while (s>0 && is_word_char((*pq).copy[s-1])){
            s--;
        }
        len=i-s;
        if (len==0){
            continue; //a lone * means nothing
        }
        if (len<WILDCARD_MIN_PREFIX || len>=MAX_WORD_LEN){
            (*pq).ignored_wildcards++;
        } else{
            char* p=(char*)malloc(len+1);
            if (p==NULL){
                free_parsed_query(pq);
                return false;
            }
            for (k=0; k<len; k++){
                p[k]=(char)tolower((unsigned char)(*pq).copy[s+k]);
            }
            p[len]='\0';
            (*pq).prefixes[(*pq).prefix_count++]=p;
        }
        for (k=s; k<i; k++){
            (*pq).copy[k]=' ';
        }
    }

    normalize_text((*pq).copy);
    (*pq).tokens=tokenize_text((*pq).copy, stopwords, &(*pq).token_count);
    if ((*pq).tokens==NULL){
        free_parsed_query(pq);
        return false;
    }
    return true;
}

bool search_query_has_ignored_wildcard(const char* raw_query){
    ParsedQuery pq;
    bool ignored;
    if (!parse_query(raw_query, NULL, &pq)){
        return false;
    }
    ignored=pq.ignored_wildcards>0;
    free_parsed_query(&pq);
    return ignored;
}

//adds every vocabulary term that starts with prefix to *list (grows it)
static bool collect_prefix_terms(const InvertedIndex* idx, const char* prefix,
                                 const char*** list, int* count, int* cap){
    size_t plen=strlen(prefix);
    int b;

    if ((*idx).buckets==NULL){
        return true;
    }
    for (b=0; b<(*idx).table_size; b++){
        const TermNode* n;
        for (n=(*idx).buckets[b]; n!=NULL; n=(*n).next){
            if ((*n).term!=NULL && strncmp((*n).term, prefix, plen)==0){
                if (*count>=*cap){
                    int new_cap=(*cap==0)? 64 : *cap*2;
                    const char** bigger=(const char**)realloc((void*)*list, (size_t)new_cap*sizeof(const char*));
                    if (bigger==NULL){
                        return false;
                    }
                    *list=bigger;
                    *cap=new_cap;
                }
                (*list)[(*count)++]=(*n).term;
            }
        }
    }
    return true;
}

static int compare_terms(const void* a, const void* b){
    return strcmp(*(const char* const*)a, *(const char* const*)b);
}

//main search function 
SearchResult* search_index(const InvertedIndex* idx, const StopwordList* stopwords, const char* raw_query, int top_k, int* out_result_count){
    ParsedQuery pq;
    const char** expanded=NULL;
    const char** uniq=NULL;
    double* scores= NULL;
    int* matched=NULL;
    SearchResult* results= NULL;
    int expanded_count=0, expanded_cap=0, uniq_count=0, total_terms;
    int max_id=-1, slots, i, t, match_count=0, out_count;

    memset(&pq, 0, sizeof pq);
    if (out_result_count==NULL){
        return NULL;
    }
    *out_result_count=0; 

    if (idx==NULL || raw_query==NULL || top_k<=0 || (*idx).docs==NULL || (*idx).total_docs <=0){
        return NULL;
    }

    //normalize and tokenize (wildcard prefixes are split off first)
    if (!parse_query(raw_query, stopwords, &pq)){
        return NULL;
    }
    if (pq.token_count<=0 && pq.prefix_count<=0){
        goto cleanup; 
    }

    //wildcards: every vocabulary term that starts with the prefix
    for (i=0; i<pq.prefix_count; i++){
        if (!collect_prefix_terms(idx, pq.prefixes[i], &expanded, &expanded_count, &expanded_cap)){
            goto cleanup;
        }
    }

    //distinct query terms in abc order
    total_terms=pq.token_count+expanded_count;
    uniq= (const char**)malloc((size_t)(total_terms+1)*sizeof(const char*));
    if (uniq==NULL){
        goto cleanup;
    }
    for (i=0; i<pq.token_count; i++){
        if (pq.tokens[i]!=NULL && pq.tokens[i][0]!='\0'){
            uniq[uniq_count++]=pq.tokens[i];
        }
    }
    for (i=0; i<expanded_count; i++){
        uniq[uniq_count++]=expanded[i];
    }
    if (uniq_count==0){
        goto cleanup;
    }
    qsort((void*)uniq, (size_t)uniq_count, sizeof(const char*), compare_terms);
    {
        int w=1; //drop duplicate terms, keep one of each
        for (i=1; i<uniq_count; i++){
            if (strcmp(uniq[i], uniq[w-1])!=0){
                uniq[w++]=uniq[i];
            }
        }
        uniq_count=w;
    }

    //accumulate indexedd by doc_id
    for (i=0; i<(*idx).total_docs;i++){
        if ((*idx).docs[i].doc_id>max_id){
            max_id=(*idx).docs[i].doc_id;
        }
    }
    if (max_id<0){
        goto cleanup;
    }
    slots=max_id+1;
    scores=(double*)calloc((size_t)slots, sizeof(double));
    matched=(int*)calloc((size_t)slots, sizeof(int));
    if(scores==NULL || matched==NULL){
        goto cleanup;
    }

    //posting list and tf-idf
    for (t=0; t<uniq_count; t++){
        const TermNode* node=index_lookup(idx, uniq[t]);
        const PostingNode* p;
        double idf;

        if (node==NULL || (*node).doc_freq<=0){
            continue; //term is not in the index
        }

        idf=log(1.0+(double)(*idx).total_docs/(double)(*node).doc_freq);

        for (p=(*node).postings; p!=NULL; p=(*p).next){
            if((*p).term_freq<=0 || (*p).doc_id<0 || (*p).doc_id>=slots){
                continue;
            }
            scores[(*p).doc_id]+= (1.0+log((double)(*p).term_freq))*idf;
            matched[(*p).doc_id]++;
        }
    }

    //collect matching doc
    for (i=0; i<slots; i++){
        if (matched[i]>0){
            match_count++;
        }
    }

    if (match_count==0){
        goto cleanup;
    }

    results=(SearchResult*)malloc((size_t)match_count*sizeof(SearchResult));
    if (results==NULL){
        goto cleanup;
    }
    {
        int k=0;
        for (i=0; i<slots; i++){
            if (matched[i]>0){
                results[k].doc_id=i;
                results[k].score=scores[i];
                results[k].matched_terms_count=matched[i];
                k++;
            }
        }
    }

    //ranking and top_k
    sort_search_results(results, match_count);
    if (match_count<top_k){
        out_count=match_count;
    } else{
        out_count=top_k;
    }
    *out_result_count= out_count;

    cleanup:
    free(scores);
    free(matched);
    free((void*)uniq);
    free((void*)expanded);
    free_parsed_query(&pq);
    return results; //null when noting found
}

//snippets: a short piece of the document around the first query term

//true if the lowercase document word matches a query term or wildcard prefix
static bool word_matches_query(const ParsedQuery* pq, const StopwordList* stopwords, const char* word){
    int i;
    for (i=0; i<(*pq).token_count; i++){
        if (strcmp((*pq).tokens[i], word)==0){
            return true;
        }
    }
    for (i=0; i<(*pq).prefix_count; i++){
        if (strncmp(word, (*pq).prefixes[i], strlen((*pq).prefixes[i]))==0 && !is_stopword(stopwords, word)){
            return true;
        }
    }
    return false;
}

char* build_snippet(const char* text, const StopwordList* stopwords, const char* raw_query){
    ParsedQuery pq;
    char* out=NULL;
    size_t n, i=0, hit_s=0, hit_e=0, from, to, j, o=0, content_start;
    bool found=false;

    if (text==NULL || raw_query==NULL){
        return NULL;
    }
    if (!parse_query(raw_query, stopwords, &pq)){
        return NULL;
    }
    if (pq.token_count<=0 && pq.prefix_count<=0){
        goto done;
    }

    //first document word that matches a query term
    n=strlen(text);
    while (i<n && !found){
        char word[MAX_WORD_LEN];
        size_t s, len, k;
        if (!is_word_char(text[i])){
            i++;
            continue;
        }
        s=i;
        while (i<n && is_word_char(text[i])){
            i++;
        }
        len=i-s;
        if (len>=MAX_WORD_LEN){
            continue; //too long to be in the index
        }
        for (k=0; k<len; k++){
            word[k]=(char)tolower((unsigned char)text[s+k]);
        }
        word[len]='\0';
        if (word_matches_query(&pq, stopwords, word)){
            found=true;
            hit_s=s;
            hit_e=i;
        }
    }
    if (!found){
        goto done;
    }

    //window around the hit, moved to word boundaries
    from=(hit_s>SNIPPET_CONTEXT)? hit_s-SNIPPET_CONTEXT : 0;
    to=(hit_e+SNIPPET_CONTEXT<n)? hit_e+SNIPPET_CONTEXT : n;
    while (from>0 && from<hit_s && is_word_char(text[from-1]) && is_word_char(text[from])){
        from++;
    }
    while (to<n && to>hit_e && is_word_char(text[to-1]) && is_word_char(text[to])){
        to--;
    }

    out=(char*)malloc((to-from)+16);
    if (out==NULL){
        goto done;
    }
    if (from>0){
        memcpy(out+o, "...", 3);
        o+=3;
    }
    content_start=o;
    for (j=from; j<=to; j++){
        unsigned char c;
        if (j==hit_s){
            out[o++]='[';
        }
        if (j==hit_e){
            out[o++]=']';
        }
        if (j==to){
            break;
        }
        c=(unsigned char)text[j];
        if (c<32 || c==127){ //new lines, tabs and other control characters become one space
            if (o>content_start && out[o-1]!=' '){
                out[o++]=' ';
            }
        } else if (c==' '){
            if (o>content_start && out[o-1]!=' '){
                out[o++]=' ';
            }
        } else{
            out[o++]=(char)c;
        }
    }
    while (o>content_start && out[o-1]==' '){
        o--;
    }
    if (to<n){
        memcpy(out+o, "...", 3);
        o+=3;
    }
    out[o]='\0';

    done:
    free_parsed_query(&pq);
    return out;
}
