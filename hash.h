#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const uint64_t FNV_OFFSET_BASIS = 0xcbf29ce484222325;
const uint64_t FNV_PRIME = 0x00000100000001b3;

typedef enum EntryStatus {
    HM_EMPTY,
    HM_DELETED,
    HM_OCCUPIED
} EntryStatus;

typedef enum SearchType {
    HM_SEARCH,
    HM_INSERT
} SearchType;

typedef struct HashMapEntry {
    char *key;
    void *value;
    EntryStatus status;
} HashMapEntry;

typedef struct HashMap {
    HashMapEntry *array;
    size_t len, capacity;
} HashMap;

typedef struct HashMapIter {
    size_t current_idx;
    HashMapEntry *current;
    HashMap *hm;
} HashMapIter;

// 64-bit FNV-1a
uint64_t HM_hash(const char *key) {
    uint64_t hash = FNV_OFFSET_BASIS;
    size_t len = strlen(key);
    for (size_t idx = 0; idx < len; idx++) {
	hash = hash ^ *(key + idx);
	hash = hash * FNV_PRIME;
    }
    return hash;
}


// doesnt account for if the hashmap is full yet but i shouldnt be reaching that
size_t HM_findidx(HashMap *hm, const char *key, SearchType search_type) {
    size_t idx = HM_hash(key) % hm->capacity;
    size_t start = idx;
    size_t first_tombstone = SIZE_MAX;
    do {
    	HashMapEntry *entry = &hm->array[idx];

    	if (search_type == HM_SEARCH) {
            if (entry->status == HM_EMPTY)
            	break;

            if (entry->status == HM_OCCUPIED && strcmp(entry->key, key) == 0)
            	break;
    	} else {
            if (entry->status == HM_EMPTY) {
            	if (first_tombstone == SIZE_MAX) break;
            	return first_tombstone;
	    } else if (entry->status == HM_DELETED) {
		if (first_tombstone == SIZE_MAX) first_tombstone = idx;
	    } else if (strcmp(entry->key, key) == 0) break;

    	}
    	idx = (idx + 1) % hm->capacity;
    } while (idx != start);

    if (search_type == HM_INSERT && first_tombstone != SIZE_MAX) {
    	return first_tombstone;
    }

    return idx;
}


HashMap HM_create(size_t capacity) {
    if (capacity == 0) {
    	capacity = 1;
    }
    HashMapEntry *array = calloc(capacity, sizeof(HashMapEntry));
    HashMap hm = {
    	.array = array,
    	.capacity = capacity,
    	.len = 0
    };
    return hm;
} 

bool HM_insert(HashMap *hm, const char *key, void *value) {
    if (hm->len == hm->capacity) return false;
    size_t idx = HM_findidx(hm, key, HM_INSERT);
    HashMapEntry *entry = &hm->array[idx];

    if (entry->status != HM_OCCUPIED) {
	entry->key = calloc(1, strlen(key) + 1);
	strcpy(entry->key, key);
	entry->status = HM_OCCUPIED;
	hm->len += 1;
    }
    entry->value = value;
    return true;
}

bool HM_remove(HashMap *hm, const char *key) {
    if (hm->len == 0) return false;
    size_t idx = HM_findidx(hm, key, HM_SEARCH);
    HashMapEntry *entry = &hm->array[idx];

    if (entry->status != HM_OCCUPIED) return false;
    free(entry->key);
    entry->value = NULL;
    entry->key = NULL;
    entry->status = HM_DELETED;
    hm->len -= 1;
    return true;

}

bool HM_get(HashMap *hm, const char *key, void **dst) {
    if (hm->len == 0) return false;
    size_t idx = HM_findidx(hm, key, HM_SEARCH);
    HashMapEntry *entry = &hm->array[idx];

    if (entry->status == HM_OCCUPIED) {
    	*dst = entry->value;
    	return true;
    } else {
    	return false;
    }

}

void HM_destroy(HashMap *hm) {
    for(size_t idx = 0; idx < hm->capacity; idx++) {
	HashMapEntry *entry = &hm->array[idx];
	if (entry->key != NULL) {
	    free(entry->key);
	    entry->key = NULL;
	    entry->value = NULL;
	}

    }
    free(hm->array);
    hm->array = NULL;
}

HashMapIter HM_CreateIter(HashMap *hm) {
    HashMapIter i = {
    	.current_idx = SIZE_MAX,
    	.current = NULL,
    	.hm = hm
    };

    return i;
}

bool HM_IterNext(HashMapIter *iter) {
    HashMap *hm = iter->hm;

    size_t i = (iter->current_idx == SIZE_MAX)? 0 : iter->current_idx + 1;


    for (; i < hm->capacity; i++) {
    	if (hm->array[i].status == HM_OCCUPIED) {
    	    iter->current = &hm->array[i];
    	    iter->current_idx = i;
    	    return true;
    	}
    }

    iter->current_idx = hm->len;
    iter->current = NULL;
    return false;
}


