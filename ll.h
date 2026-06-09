#pragma once

#include <stdbool.h>
#include <stdlib.h>
typedef struct LLNode LLNode;

struct LLNode {
    void *item;
    LLNode *prev;
    LLNode *next;
};

typedef struct LinkedList {
    LLNode *head;
    LLNode *tail;
} LinkedList;

// push new item onto the end of the linked list
void LL_push(LinkedList *l, void *data) {
    LLNode *tail = l->tail;
    LLNode *new_item = calloc(1, sizeof(LLNode));
    if (tail == NULL) {
    	*new_item = (LLNode){data,NULL,NULL};
    	l->tail = new_item;
    	l->head = new_item;
    } else {
    	*new_item = (LLNode){data, tail, NULL};
    	tail->next = new_item;
    	l->tail = new_item;
    }

}

bool LL_remove(LinkedList *l, LLNode *node) {
    if (node == NULL) return false;

    if (node->prev != NULL) {
    	node->prev->next = node->next;
    } else {
    	l->head = node->next;
    }

    if (node->next != NULL) {
    	node->next->prev = node->prev;
    } else {
    	l->tail = node->prev;
    }

    free(node->item);
    free(node);
    
    return true;
}

// purge list nodes without caring for what the item is
void LL_purge(LinkedList *l) {
    LLNode *cur = l->head;
    while (cur != NULL) {
    	LLNode *next = cur->next;
    	free(cur);
    	cur = next;
    }
    l->head = NULL;
    l->tail = NULL;
}

bool LL_iter(LinkedList *l, LLNode **current) {
    if (l->head == NULL) return false;
    if (*current == NULL) {
    	*current = l->head;
    	return true;
    }
    if ((*current)->next != NULL) {
    	*current = (*current)->next;
    	return true;
    }
    return false;
}
