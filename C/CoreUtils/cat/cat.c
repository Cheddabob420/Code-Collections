#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

int cat_fd(int fd, char *name);
int write_all(int fd, char *buf, ssize_t len);

int main(int argc, char *argv[]) {
  int f_result = 0;
  if (argc == 1) {
    if (cat_fd(STDIN_FILENO, argv[0]) == -1) {
      f_result = 1;
    }
    return f_result;
  }
  for (int i = 1; i < argc; i++) {
    char *path = argv[i];
    if (strcmp(argv[i], "-") == 0) {
      if (cat_fd(STDIN_FILENO, argv[i]) == -1) {
        f_result = 1;
      }
      continue;
    }
    int fd = open(path, O_RDONLY);
    if (fd == -1) {
      perror(path);
      f_result = 1;
      continue;
    }
    if (cat_fd(fd, path) == -1) {
      f_result = 1;
    }

    close(fd);
  }
  return f_result;
}

int cat_fd(int fd, char *name) {
  char buf[4096];
  ssize_t n;
  while ((n = read(fd, buf, sizeof(buf))) > 0) {
    if (write_all(STDOUT_FILENO, buf, n) == -1) {
      perror("write error");
      return -1;
    }
  }
  if (n == -1) {
    perror(name);
    return -1;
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
