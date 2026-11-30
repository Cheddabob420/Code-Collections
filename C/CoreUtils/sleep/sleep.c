#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char *argv[]) {
  if (argc != 2) {
    fprintf(stderr, "sleep: missing operand\n");
    fprintf(stderr, "Usage: %s [sleep length]\n", argv[0]);
    return EXIT_FAILURE;
  }
  char *end;
  long seconds = strtol(argv[1], &end, 10);
  if (*end != '\0' || end == argv[1] || seconds < 0) {
    fprintf(stderr, "sleep: invalid time interval '%s'\n", argv[1]);
    return EXIT_FAILURE;
  }
  sleep(seconds);
  return EXIT_SUCCESS;
}
