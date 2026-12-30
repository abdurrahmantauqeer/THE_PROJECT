#include "../header/headers.h"
#include <stdlib.h>
#include <string.h>

// djb2 hash function: turns any string key into a bucket number (0 to 4095)
static unsigned long hash_key(const char *key) {
  unsigned long hash = 5381;
  int c;

  while ((c = (unsigned char)*key++)) {
    hash = ((hash << 5) + hash) + c; // hash * 33 + c
  }

  return hash % HASH_TABLE_SIZE;
}

// 1. Create an empty KeyDir in RAM
KeyDir *keydir_create(void) {
  // calloc allocates memory AND sets all 4096 bucket pointers to NULL
  // automatically
  KeyDir *kd = calloc(1, sizeof(KeyDir));
  return kd;
}

// 2. Insert a new key, OR update an existing key's offset/size/timestamp
void keydir_put(KeyDir *kd, const char *key, uint64_t record_offset,
                uint32_t value_size, uint64_t timestamp) {
  unsigned long index = hash_key(key);
  KeyDirEntry *curr = kd->buckets[index];

  // Step A: Walk the bucket's linked list to see if this key already exists
  while (curr != NULL) {
    if (strcmp(curr->key, key) == 0) {
      // Key found! Just update its metadata in place
      curr->record_offset = record_offset;
      curr->value_size = value_size;
      curr->timestamp = timestamp;
      return;
    }
    curr = curr->next;
  }

  // Step B: Key doesn't exist yet — create a brand-new node
  KeyDirEntry *entry = malloc(sizeof(KeyDirEntry));
  if (!entry)
    return;

  // Make our own copy of the key string in heap memory
  entry->key = malloc(strlen(key) + 1);
  if (!entry->key) {
    free(entry);
    return;
  }
  strcpy(entry->key, key);

  entry->record_offset = record_offset;
  entry->value_size = value_size;
  entry->timestamp = timestamp;

  // Insert the new node at the very front of this bucket's linked list
  entry->next = kd->buckets[index];
  kd->buckets[index] = entry;
}

// 3. Look up a key and return its index card (or NULL if not found)
KeyDirEntry *keydir_get(KeyDir *kd, const char *key) {
  unsigned long index = hash_key(key);
  KeyDirEntry *curr = kd->buckets[index];

  while (curr != NULL) {
    if (strcmp(curr->key, key) == 0) {
      return curr;
    }
    curr = curr->next;
  }

  return NULL; // Not found
}

// 4. Remove a key from RAM and free its memory
void keydir_delete(KeyDir *kd, const char *key) {
  unsigned long index = hash_key(key);
  KeyDirEntry *curr = kd->buckets[index];
  KeyDirEntry *prev = NULL;

  while (curr != NULL) {
    if (strcmp(curr->key, key) == 0) {
      // Unlink the node from the linked list
      if (prev == NULL) {
        kd->buckets[index] = curr->next; // It was the first node
      } else {
        prev->next = curr->next; // It was in the middle or end
      }

      free(curr->key); // Free the copied string first
      free(curr);      // Then free the node itself
      return;
    }
    prev = curr;
    curr = curr->next;
  }
}

// 5. Clean up the entire KeyDir when the database closes
void keydir_free(KeyDir *kd) {
  if (!kd)
    return;

  for (int i = 0; i < HASH_TABLE_SIZE; i++) {
    KeyDirEntry *curr = kd->buckets[i];
    while (curr != NULL) {
      KeyDirEntry *next = curr->next; // Save 'next' BEFORE freeing 'curr'
      free(curr->key);
      free(curr);
      curr = next;
    }
  }

  free(kd);
}
