#ifndef HEADERS_H
#define HEADERS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

// Size of our in-memory Hash Table (number of buckets)
#define HASH_TABLE_SIZE 4096

// Fixed size of our on-disk record header:
// CRC32 (4B) + Timestamp (8B) + Key Size (4B) + Value Size (4B) = 20 bytes
#define RECORD_HEADER_SIZE 20

// Special value_size that marks a record as DELETED (a "tombstone")
#define TOMBSTONE_MARKER UINT32_MAX

// One node in a bucket's linked list (stored in RAM)
typedef struct KeyDirEntry {
  char *key;
  uint64_t
      record_offset; // Exact byte position where this record starts in data.db
  uint32_t value_size; // Length of the value in bytes
  uint64_t timestamp;  // When it was written
  struct KeyDirEntry
      *next; // Pointer to next node if two keys collide in this bucket
} KeyDirEntry;

// The in-memory Hash Table itself
typedef struct {
  KeyDirEntry *buckets[HASH_TABLE_SIZE];
} KeyDir;

// The main database handle
typedef struct {
  int fd;             // Linux file descriptor for data.db
  KeyDir *keydir;     // Pointer to our in-memory index
  bool sync_on_write; // If true, call fsync() after every write (great for
                      // benchmarking!)
} KVStore;

// --- Function Prototypes ---

// crc.c
uint32_t compute_crc32(const uint8_t *data, size_t length);

// KeyDir.c
KeyDir *keydir_create(void);
void keydir_put(KeyDir *kd, const char *key, uint64_t record_offset,
                uint32_t value_size, uint64_t timestamp);
KeyDirEntry *keydir_get(KeyDir *kd, const char *key);
void keydir_delete(KeyDir *kd, const char *key);
void keydir_free(KeyDir *kd);

// storage.c
KVStore *kv_open(const char *filepath, bool sync_on_write);
int kv_set(KVStore *store, const char *key, const char *value);
char *kv_get(KVStore *store, const char *key);
int kv_del(KVStore *store, const char *key);
void kv_close(KVStore *store);

#endif
