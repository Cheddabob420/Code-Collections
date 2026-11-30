#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

int main(int argc, char *argv[]) {
  if (argc < 2) {
    fprintf(stderr, "touch: missing file operand\n");
    return 1;
  }
  int f_result = 0;
  for (int i = 1; i < argc; i++) {
    int fd = open(argv[i], O_WRONLY | O_CREAT, 0644);
    if (fd == -1) {
      perror(argv[i]);
      f_result = 1;
    } else {
      if (futimens(fd, NULL) == -1) {
        perror(argv[i]);
        f_result = 1;
      }
      close(fd);
    }
  }
  return f_result;
}
