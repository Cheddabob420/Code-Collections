#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/limits.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

int copy_fd(int in, char *in_name, int out, char *out_name);
int write_all(int fd, char *buf, ssize_t len);
int copy_file(char *src, char *dst);
int copy_tree(char *src, char *dst);
int is_inside(char *start, struct stat *src_st);

int main(int argc, char *argv[]) {
  int start = 1;
  int recursive = 0;
  if (argc > 1 && strcmp(argv[1], "-r") == 0) {
    recursive = 1;
    start = 2;
  }
  if (argc - start != 2) {
    fprintf(stderr, "cp: missing file operand\n");
    return 1;
  }
  char *dst = argv[start + 1];
  char *src = argv[start];
  struct stat src_st;
  if (stat(src, &src_st) == -1) {
    perror(src);
    return 1;
  }
  if (S_ISDIR(src_st.st_mode) && !recursive) {
    fprintf(stderr, "cp: -r not specified; omitting directory '%s'\n", src);
    return 1;
  }
  char target[PATH_MAX];
  struct stat dst_st;
  if (stat(dst, &dst_st) == 0 && S_ISDIR(dst_st.st_mode)) {
    char *name = strrchr(src, '/');
    if (name == NULL) {
      name = src;
    } else {
      name++;
    }
    int len = snprintf(target, sizeof(target), "%s/%s", dst, name);
    if ((size_t)len >= sizeof(target)) {
      fprintf(stderr, "%s/%s: path too long\n", dst, name);
      return 1;
    }
    dst = target;
  }
  if (S_ISDIR(src_st.st_mode)) {
    char parent[PATH_MAX];
    char *check_start = dst;
    struct stat check_st;
    if (stat(dst, &check_st) == -1) {
      if (strlen(dst) >= sizeof(parent)) {
        fprintf(stderr, "cp: cannot check '%s'\n", dst);
        return 1;
      }
      strcpy(parent, dst);
      size_t plen = strlen(parent);
      while (plen > 1 && parent[plen - 1] == '/') {
        parent[--plen] = '\0';
      }
      char *slash = strrchr(parent, '/');
      if (slash == NULL) {
        strcpy(parent, ".");
      } else if (slash == parent) {
        parent[1] = '\0';
      } else {
        *slash = '\0';
      }
      check_start = parent;
    }
    int inside = is_inside(check_start, &src_st);
    if (inside == 1) {
      fprintf(stderr, "cp: cannot copy a directory, '%s', into itself, '%s'\n",
              src, dst);
      return 1;
    }
    if (inside == -1) {
      fprintf(stderr, "cp: cannot check '%s'\n", check_start);
      return 1;
    }
    if (copy_tree(src, dst) == -1) {
      return 1;
    }
  } else {
    if (copy_file(src, dst) == -1) {
      return 1;
    }
  }
  return 0;
}

int write_all(int fd, char *buf, ssize_t len) {
  ssize_t done = 0;
  while (done < len) {
    ssize_t w = write(fd, buf + done, len - done);
    if (w == -1) {
      return -1;
    }
    done += w;
  }
  return 0;
}

int copy_fd(int in, char *in_name, int out, char *out_name) {
  char buf[4096];
  ssize_t n;
  while ((n = read(in, buf, sizeof(buf))) > 0) {
    if (write_all(out, buf, n) == -1) {
      perror(out_name);
      return -1;
    }
  }
  if (n == -1) {
    perror(in_name);
    return -1;
  }
  return 0;
}

int copy_file(char *src, char *dst) {
  int in = open(src, O_RDONLY);
  if (in == -1) {
    perror(src);
    return -1;
  }
  struct stat src_st;
  struct stat dst_st;
  if (fstat(in, &src_st) == -1) {
    perror(src);
    close(in);
    return -1;
  }
  if (stat(dst, &dst_st) == 0 && src_st.st_dev == dst_st.st_dev &&
      src_st.st_ino == dst_st.st_ino) {
    fprintf(stderr, "cp: %s and %s are the same file\n", src, dst);
    close(in);
    return -1;
  }
  int out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, src_st.st_mode & 0777);
  if (out == -1) {
    perror(dst);
    close(in);
    return -1;
  }
  if (copy_fd(in, src, out, dst) == -1) {
    close(in);
    close(out);
    return -1;
  }
  close(in);
  close(out);
  return 0;
}

int copy_tree(char *src, char *dst) {
  int result = 0;
  if (mkdir(dst, 0755) == -1 && errno != EEXIST) {
    perror(dst);
    return -1;
  }
  DIR *dir = opendir(src);
  if (dir == NULL) {
    perror(src);
    return -1;
  }
  struct dirent *entry;
  while ((entry = readdir(dir)) != NULL) {
    if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
      continue;
    }
    char src_full[PATH_MAX];
    char dst_full[PATH_MAX];
    int src_len =
        snprintf(src_full, sizeof(src_full), "%s/%s", src, entry->d_name);
    int dst_len =
        snprintf(dst_full, sizeof(dst_full), "%s/%s", dst, entry->d_name);
    if ((size_t)dst_len >= sizeof(dst_full)) {
      fprintf(stderr, "%s/%s: path too long!\n", dst, entry->d_name);
      result = -1;
      continue;
    }
    if ((size_t)src_len >= sizeof(src_full)) {
      fprintf(stderr, "%s/%s: path too long!\n", src, entry->d_name);
      result = -1;
      continue;
    }
    struct stat st;
    if (lstat(src_full, &st) == -1) {
      perror(src_full);
      result = -1;
      continue;
    }
    if (S_ISDIR(st.st_mode)) {
      if (copy_tree(src_full, dst_full) == -1) {
        result = -1;
      }
    } else if (S_ISREG(st.st_mode)) {
      if (copy_file(src_full, dst_full) == -1) {
        result = -1;
      }
    } else {
      fprintf(stderr, "cp: skipping '%s': not a regular file\n", src_full);
    }
  }
  if (closedir(dir) == -1) {
    perror(src);
    result = -1;
  }
  return result;
}

int is_inside(char *start, struct stat *src_st) {
  char path[PATH_MAX];
  struct stat here;
  struct stat up;

  if (strlen(start) >= sizeof(path)) {
    return -1;
  }
  strcpy(path, start);
  if (stat(path, &here) == -1) {
    return -1;
  }
  while (1) {
    if (here.st_dev == src_st->st_dev && here.st_ino == src_st->st_ino) {
      return 1;
    }
    if (strlen(path) + 3 >= sizeof(path)) {
      return -1;
    }
    strcat(path, "/..");
    if (stat(path, &up) == -1) {
      return -1;
    }
    if (up.st_dev == here.st_dev && up.st_ino == here.st_ino) {
      return 0;
    }
    here = up;
  }
}
