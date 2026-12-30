#define _POSIX_C_SOURCE 200809L

#include "header/headers.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// Helper: returns current monotonic time in seconds (high precision for
// benchmarks)
static double get_time_sec(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec + ts.tv_nsec / 1e9;
}

// Built-in benchmark: compares Buffered (Page Cache) vs. fsync() durability
static void run_benchmark(void) {
  const int N_BUFFERED = 10000;
  const int N_SYNC =
      500; // Smaller count because physical disk syncs are much slower
  char key[64];
  char val[64];

  printf("\n=== ZeroKV Benchmark ===\n\n");

  // --- Test 1: Buffered Writes & Reads (sync_on_write = false) ---
  remove("bench_buffered.db");
  KVStore *store = kv_open("bench_buffered.db", false);
  if (!store) {
    fprintf(stderr, "Failed to open bench_buffered.db\n");
    return;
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
    free(res); // Always free the string returned by kv_get
  }
  double read_time = get_time_sec() - start;

  kv_close(store);
  remove("bench_buffered.db");

  printf("[1] Buffered Mode (OS Page Cache) - %d ops:\n", N_BUFFERED);
  printf("    SET: %.4f s | %.0f ops/sec | %.2f us/op\n", write_time,
         N_BUFFERED / write_time, (write_time / N_BUFFERED) * 1e6);
  printf("    GET: %.4f s | %.0f ops/sec | %.2f us/op\n\n", read_time,
         N_BUFFERED / read_time, (read_time / N_BUFFERED) * 1e6);

  // --- Test 2: Durable Writes (sync_on_write = true, calls fsync() every SET)
  // ---
  remove("bench_sync.db");
  store = kv_open("bench_sync.db", true);
  if (!store) {
    fprintf(stderr, "Failed to open bench_sync.db\n");
    return;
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
}

int main(int argc, char *argv[]) {
  // If user runs "./zerokv bench", run the benchmark and exit
  if (argc > 1 && strcmp(argv[1], "bench") == 0) {
    run_benchmark();
    return 0;
  }

  // Otherwise, start the interactive CLI
  KVStore *store = kv_open("data.db", false);
  if (!store) {
    fprintf(stderr, "Error: Could not open data.db\n");
    return 1;
  }

  printf("ZeroKV ready (data.db loaded). Commands: SET <k> <v> | GET <k> | DEL "
         "<k> | EXIT\n");

  char line[1024];
  char cmd[16];
  char key[256];
  char val[512];

  while (1) {
    printf("zerokv> ");
    if (!fgets(line, sizeof(line), stdin)) {
      break; // Exit cleanly on Ctrl+D (EOF)
    }

    // Parse the command and arguments from the line
    int count = sscanf(line, "%15s %255s %511[^\n]", cmd, key, val);
    if (count <= 0)
      continue; // Ignore empty lines

    if (strcmp(cmd, "EXIT") == 0 || strcmp(cmd, "exit") == 0) {
      break;
    } else if (strcmp(cmd, "SET") == 0 || strcmp(cmd, "set") == 0) {
      if (count < 3) {
        printf("Usage: SET <key> <value>\n");
      } else if (kv_set(store, key, val) == 0) {
        printf("OK\n");
      } else {
        printf("Error: write failed\n");
      }
    } else if (strcmp(cmd, "GET") == 0 || strcmp(cmd, "get") == 0) {
      if (count < 2) {
        printf("Usage: GET <key>\n");
      } else {
        char *result = kv_get(store, key);
        if (result) {
          printf("%s\n", result);
          free(result); // Free the heap string returned by kv_get
        } else {
          printf("(nil)\n");
        }
      }
    } else if (strcmp(cmd, "DEL") == 0 || strcmp(cmd, "del") == 0) {
      if (count < 2) {
        printf("Usage: DEL <key>\n");
      } else if (kv_del(store, key) == 0) {
        printf("OK\n");
      } else {
        printf("(not found)\n");
      }
    } else {
      printf("Unknown command. Use: SET, GET, DEL, EXIT\n");
    }
  }

  kv_close(store);
  return 0;
}
