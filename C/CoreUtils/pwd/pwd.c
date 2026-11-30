#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(void) {
  char path[PATH_MAX];
  if (getcwd(path, sizeof(path)) == NULL) {
    perror("pwd");
    return EXIT_FAILURE;
  }
  printf("%s\n", path);
  return EXIT_SUCCESS;
}
