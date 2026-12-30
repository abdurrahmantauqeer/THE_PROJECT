#define _POSIX_C_SOURCE 200809L

#include "../header/headers.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static double get_time_sec(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec + ts.tv_nsec / 1e9;
}

int main(void) {
  const int N_BUFFERED = 10000;
  const int N_SYNC = 500;
  char key[64];
  char val[64];

  printf("\n=== ARKV Benchmark ===\n\n");

  // --- Test 1: Buffered Writes & Reads (OS Page Cache) ---
  remove("bench_buffered.db");
  KVStore *store = kv_open("bench_buffered.db", false);
  if (!store) {
    fprintf(stderr, "Failed to open bench_buffered.db\n");
    return 1;
  }

  double start = get_time_sec();
  for (int i = 0; i < N_BUFFERED; i++) {
    snprintf(key, sizeof(key), "key_%d", i);
    snprintf(val, sizeof(val), "value_payload_%d", i);
    kv_set(store, key, val);
  }
  double write_time = get_time_sec() - start;

  start = get_time_sec();
  for (int i = 0; i < N_BUFFERED; i++) {
    snprintf(key, sizeof(key), "key_%d", i);
    char *res = kv_get(store, key);
    free(res);
  }
  double read_time = get_time_sec() - start;

  kv_close(store);
  remove("bench_buffered.db");

  printf("[1] Buffered Mode (OS Page Cache) - %d ops:\n", N_BUFFERED);
  printf("    SET: %.4f s | %.0f ops/sec | %.2f us/op\n", write_time,
         N_BUFFERED / write_time, (write_time / N_BUFFERED) * 1e6);
  printf("    GET: %.4f s | %.0f ops/sec | %.2f us/op\n\n", read_time,
         N_BUFFERED / read_time, (read_time / N_BUFFERED) * 1e6);

  // --- Test 2: Durable Writes (fsync per write) ---
  remove("bench_sync.db");
  store = kv_open("bench_sync.db", true);
  if (!store) {
    fprintf(stderr, "Failed to open bench_sync.db\n");
    return 1;
  }

  start = get_time_sec();
  for (int i = 0; i < N_SYNC; i++) {
    snprintf(key, sizeof(key), "key_%d", i);
    snprintf(val, sizeof(val), "value_payload_%d", i);
    kv_set(store, key, val);
  }
  double sync_time = get_time_sec() - start;

  kv_close(store);
  remove("bench_sync.db");

  printf("[2] Durable Mode (fsync per write) - %d ops:\n", N_SYNC);
  printf("    SET: %.4f s | %.0f ops/sec | %.2f us/op\n\n", sync_time,
         N_SYNC / sync_time, (sync_time / N_SYNC) * 1e6);

  return 0;
}
