#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

int main(void) {
  int server_fd = socket(
      AF_INET, SOCK_STREAM,
      0); // asks linux for a network endpoint
          // server_fd = linux gives us a plain number, a file discriptor used
          // a lot later AF_INET = IPV4 addresses SOCK_STREAM = TCP, reliable
          // stream of browser speak 0 = pick the normal protocol for that combo
  if (server_fd == -1) {
    // check to make sure socket() did not fail, if it did it returns -1
    perror("socket"); // print out the error
  }
  close(server_fd); // close the socket as linux treats sockets like files
  int server_fdo = socket(AF_INET, SOCK_STREAM, 0); // a second socket
  if (server_fdo == -1) {
    perror("socket");
  }
  printf(
      "Socket #1\treal socket number: %d\nSocket #2\treal socket number: %d\n",
      server_fd, server_fdo); // print out the socket number
  close(server_fdo); // i think i remember a video on linux and there are
                     // standard in and out so it has to start at 3.
  return EXIT_SUCCESS;
}
