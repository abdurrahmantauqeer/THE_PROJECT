#include "header/headers.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
  KVStore *store = kv_open("data.db", false);
  if (!store) {
    fprintf(stderr, "Error: Could not open data.db\n");
    return 1;
  }

  printf("ARKV ready (data.db loaded). Commands: SET <k> <v> | GET <k> | DEL "
         "<k> | EXIT\n");

  char line[1024];
  char cmd[16];
  char key[256];
  char val[512];

  while (1) {
    printf("arkv> ");
    if (!fgets(line, sizeof(line), stdin)) {
      break;
    }

    int count = sscanf(line, "%15s %255s %511[^\n]", cmd, key, val);
    if (count <= 0)
      continue;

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
          free(result);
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
