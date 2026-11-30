#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

int make_parents(char *path);

int main(int argc, char *argv[]) {
  int parents = 0;
  int start = 1;
  if (argc > 1 && strcmp(argv[1], "-p") == 0) {
    parents = 1;
    start = 2;
  }
  if (start >= argc) {
    fprintf(stderr, "mkdir: missing directory operand\n");
    return 1;
  }
  int f_result = 0;
  for (int i = start; i < argc; i++) {
    if (parents == 1) {
      if (make_parents(argv[i]) == -1) {
        f_result = 1;
      }
    } else {
      if (mkdir(argv[i], 0755) == -1) {
        perror(argv[i]);
        f_result = 1;
      }
    }
  }
  return f_result;
}

int make_parents(char *path) {
  if (path[0] == '\0') {
    fprintf(stderr, "Error: No path received\n");
    return -1;
  }
  for (char *p = path + 1; *p != '\0'; p++) {
    if (*p == '/') {
      *p = '\0';
      if (mkdir(path, 0755) == -1 && errno != EEXIST) {
        perror(path);
        return -1;
      }
      *p = '/';
    }
  }
  if (mkdir(path, 0755) == -1 && errno != EEXIST) {
    perror(path);
    return -1;
  }
  return 0;
}
