#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <unistd.h>

int main(void) {
  uid_t uid = geteuid();
  struct passwd *pw = getpwuid(uid);
  if (pw == NULL) {
    fprintf(stderr, "whoami: cannot find name for user ID %u\n", uid);
    return EXIT_FAILURE;
  }
  printf("%s\n", pw->pw_name);
  return EXIT_SUCCESS;
}
