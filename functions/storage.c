#define _POSIX_C_SOURCE 200809L

#include "../header/headers.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

// Helper: packs a record into raw bytes, computes CRC32, and appends it to disk
static int write_record(KVStore *store, const char *key, const char *value,
                        uint32_t val_size, uint64_t *out_offset,
                        uint64_t *out_timestamp) {
  uint64_t timestamp = (uint64_t)time(NULL);
  uint32_t key_size = (uint32_t)strlen(key);

  // If this is a tombstone (DELETE), we store 0 value bytes on disk
  uint32_t actual_val_bytes = (val_size == TOMBSTONE_MARKER) ? 0 : val_size;
  size_t total_size = RECORD_HEADER_SIZE + key_size + actual_val_bytes;

  // Allocate one contiguous buffer to hold the entire record
  uint8_t *buf = malloc(total_size);
  if (!buf)
    return -1;

  // Pack the header fields manually (avoids C struct padding!)
  // Layout: [ CRC(4) | Timestamp(8) | KeySize(4) | ValSize(4) | Key... |
  // Value... ]
  memcpy(buf + 4, &timestamp, 8);
  memcpy(buf + 12, &key_size, 4);
  memcpy(buf + 16, &val_size, 4);
  memcpy(buf + 20, key, key_size);

  if (actual_val_bytes > 0) {
    memcpy(buf + 20 + key_size, value, actual_val_bytes);
  }

  // Compute CRC32 over everything AFTER the first 4 CRC bytes
  uint32_t crc = compute_crc32(buf + 4, total_size - 4);
  memcpy(buf, &crc, 4);

  // Jump to the very end of the file and record the exact byte offset
  off_t offset = lseek(store->fd, 0, SEEK_END);
  if (offset < 0) {
    free(buf);
    return -1;
  }

  // Write the entire buffer to the file
  ssize_t written = write(store->fd, buf, total_size);
  free(buf);

  if (written != (ssize_t)total_size) {
    return -1;
  }

  // Optional: force Linux to flush from RAM Page Cache to physical SSD/HDD
  if (store->sync_on_write) {
    fsync(store->fd);
  }

  if (out_offset)
    *out_offset = (uint64_t)offset;
  if (out_timestamp)
    *out_timestamp = timestamp;
  return 0;
}

// 1. Open (or create) data.db and rebuild KeyDir from scratch (Crash Recovery)
KVStore *kv_open(const char *filepath, bool sync_on_write) {
  int fd = open(filepath, O_RDWR | O_CREAT, 0644);
  if (fd < 0)
    return NULL;

  KVStore *store = malloc(sizeof(KVStore));
  if (!store) {
    close(fd);
    return NULL;
  }

  store->fd = fd;
  store->keydir = keydir_create();
  store->sync_on_write = sync_on_write;

  if (!store->keydir) {
    close(fd);
    free(store);
    return NULL;
  }

  // --- Startup Recovery: Scan data.db from byte 0 to EOF ---
  uint64_t offset = 0;
  uint8_t header[RECORD_HEADER_SIZE];

  while (1) {
    // Read the 20-byte header at 'offset'
    ssize_t n = pread(fd, header, RECORD_HEADER_SIZE, (off_t)offset);
    if (n < RECORD_HEADER_SIZE) {
      // Reached end of file (or an incomplete/truncated tail record)
      break;
    }

    uint32_t stored_crc, key_size, val_size;
    uint64_t timestamp;

    memcpy(&stored_crc, header, 4);
    memcpy(&timestamp, header + 4, 8);
    memcpy(&key_size, header + 12, 4);
    memcpy(&val_size, header + 16, 4);

    uint32_t actual_val_bytes = (val_size == TOMBSTONE_MARKER) ? 0 : val_size;
    size_t total_size = RECORD_HEADER_SIZE + key_size + actual_val_bytes;

    uint8_t *buf = malloc(total_size);
    if (!buf)
      break;

    // Read the full record and verify its CRC32 fingerprint
    if (pread(fd, buf, total_size, (off_t)offset) != (ssize_t)total_size) {
      free(buf);
      break; // Truncated record at end of file
    }

    uint32_t computed_crc = compute_crc32(buf + 4, total_size - 4);
    if (computed_crc != stored_crc) {
      free(buf);
      break; // Corrupted record — stop recovery safely
    }

    // Extract the key as a normal null-terminated C string
    char *key = malloc(key_size + 1);
    if (!key) {
      free(buf);
      break;
    }
    memcpy(key, buf + RECORD_HEADER_SIZE, key_size);
    key[key_size] = '\0';

    // Replay the record into our in-memory KeyDir
    if (val_size == TOMBSTONE_MARKER) {
      keydir_delete(store->keydir, key);
    } else {
      keydir_put(store->keydir, key, offset, val_size, timestamp);
    }

    free(key);
    free(buf);

    // Advance to the exact start of the next record
    offset += total_size;
  }

  return store;
}

// 2. SET: Append to disk, then update KeyDir in RAM
int kv_set(KVStore *store, const char *key, const char *value) {
  uint64_t offset, timestamp;
  uint32_t val_size = (uint32_t)strlen(value);

  if (write_record(store, key, value, val_size, &offset, &timestamp) != 0) {
    return -1;
  }

  keydir_put(store->keydir, key, offset, val_size, timestamp);
  return 0;
}

// 3. GET: Look up offset in RAM -> jump to disk -> verify CRC -> return value
// Note: Caller must free() the returned string!
char *kv_get(KVStore *store, const char *key) {
  KeyDirEntry *entry = keydir_get(store->keydir, key);
  if (!entry)
    return NULL; // Key doesn't exist

  uint8_t header[RECORD_HEADER_SIZE];
  if (pread(store->fd, header, RECORD_HEADER_SIZE,
            (off_t)entry->record_offset) != RECORD_HEADER_SIZE) {
    return NULL;
  }

  uint32_t stored_crc, key_size, val_size;
  memcpy(&stored_crc, header, 4);
  memcpy(&key_size, header + 12, 4);
  memcpy(&val_size, header + 16, 4);

  size_t total_size = RECORD_HEADER_SIZE + key_size + val_size;
  uint8_t *buf = malloc(total_size);
  if (!buf)
    return NULL;

  if (pread(store->fd, buf, total_size, (off_t)entry->record_offset) !=
      (ssize_t)total_size) {
    free(buf);
    return NULL;
  }

  // Verify data integrity before returning
  if (compute_crc32(buf + 4, total_size - 4) != stored_crc) {
    fprintf(stderr, "Error: CRC32 mismatch (corrupted data on disk)\n");
    free(buf);
    return NULL;
  }

  // Copy out the value string and add '\0' so it's printable in C
  char *value = malloc(val_size + 1);
  if (!value) {
    free(buf);
    return NULL;
  }
  memcpy(value, buf + RECORD_HEADER_SIZE + key_size, val_size);
  value[val_size] = '\0';

  free(buf);
  return value;
}

// 4. DEL: Append a tombstone record to disk, then remove key from RAM
int kv_del(KVStore *store, const char *key) {
  if (!keydir_get(store->keydir, key)) {
    return -1; // Key doesn't exist, nothing to delete
  }

  if (write_record(store, key, NULL, TOMBSTONE_MARKER, NULL, NULL) != 0) {
    return -1;
  }

  keydir_delete(store->keydir, key);
  return 0;
}

// 5. Close the file descriptor and free all RAM
void kv_close(KVStore *store) {
  if (!store)
    return;
  close(store->fd);
  keydir_free(store->keydir);
  free(store);
}
