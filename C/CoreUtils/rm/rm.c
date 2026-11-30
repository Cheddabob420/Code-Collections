#include <dirent.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int remove_tree(char *path);
int is_forbidden(char *path);

int main(int argc, char *argv[]) {
  int start = 1;
  int f_result = 0;
  int parents = 0;
  if (argc > 1 && strcmp(argv[1], "-r") == 0) {
    parents = 1;
    start = 2;
  }
  if (start >= argc) {
    fprintf(stderr, "rm: missing operand\n");
    f_result = 1;
    return f_result;
  }
  for (int i = start; i < argc; i++) {
    if (is_forbidden(argv[i]) == 1) {
      fprintf(stderr, "rm: refusing to remove '%s'\n", argv[i]);
      f_result = 1;
      continue;
    }
    if (!parents) {
      if (unlink(argv[i]) == -1) {
        perror(argv[i]);
        f_result = 1;
        continue;
      }
    } else {
      struct stat st;
      if (lstat(argv[i], &st) == -1) {
        perror(argv[i]);
        f_result = 1;
        continue;
      }
      if (S_ISDIR(st.st_mode)) {
        if (remove_tree(argv[i]) == -1) {
          f_result = 1;
          continue;
        }
      } else {
        if (unlink(argv[i]) == -1) {
          perror(argv[i]);
          f_result = 1;
          continue;
        }
      }
    }
  }
  return f_result;
}

int remove_tree(char *path) {
  int result = 0;
  DIR *dir = opendir(path);
  if (dir == NULL) {
    perror(path);
    return -1;
  }
  struct dirent *entry;
  while ((entry = readdir(dir)) != NULL) {
    if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
      continue;
    }
    char full[PATH_MAX];
    int len = snprintf(full, sizeof(full), "%s/%s", path, entry->d_name);
    if (len < 0 || (size_t)len >= sizeof(full)) {
      fprintf(stderr, "%s/%s: path too long\n", path, entry->d_name);
      result = -1;
      continue;
    }
    struct stat st;
    if (lstat(full, &st) == -1) {
      perror(full);
      result = -1;
      continue;
    }
    if (S_ISDIR(st.st_mode)) {
      if (remove_tree(full) == -1) {
        result = -1;
      }
    } else {
      if (unlink(full) == -1) {
        perror(full);
        result = -1;
      }
    }
  }
  closedir(dir);
  if (rmdir(path) == -1) {
    perror(path);
    result = -1;
  }
  return result;
}

int is_forbidden(char *path) {
  return strcmp(path, ".") == 0 || strcmp(path, "..") == 0 ||
         strcmp(path, "/") == 0;
}
