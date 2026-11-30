#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

#define PORT 8080
// define a preprocessor so we can change it in one place if ever needed

int main(void) {
  int server_fd = socket(AF_INET, SOCK_STREAM, 0);
  // server_fd = linux gives us a plain number, a file descriptor used alot
  // later socket() = asks linux for a network endpoint
  // AF_INET = IPv4 addresses
  // SOCK_STREAM = TCP, reliable stream of bytes
  // 0 = pick the normal protocol for that combo
  if (server_fd == -1) {
    // check to make sure socket() did not fail, if it did it returns -1
    perror("socket"); // print out the error
    return EXIT_FAILURE;
  }
  printf("socket number: %d\n", server_fd);
  struct sockaddr_in addr = {0};
  // makes a struct that has 3 parts that we fill in each with 0 so theres no
  // garbage
  addr.sin_family = AF_INET;
  // sin_family = IPv4 address, same as socket(they have to match)
  addr.sin_port = htons(PORT);
  // sin_port = sets the port to 8080
  // htons = puts the cpu and network on the same byte order
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  // sin_addr.s_addr = accept connections on any address this machine
  // has htonl is the same as htons just with bigger numbers

  if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
    // attaches the address to the socket.
    // bind is to take a general struct sockaddr * that covers every address
    // type so we cast our IPv4 one to it sizeof(addr) tells it how big our
    // struct really is
    perror("bind");
    close(server_fd);
    return EXIT_FAILURE;
  }

  printf("bound to port: %d\n", PORT);

  close(server_fd); // close the socket as linux treats sockets like files
  return EXIT_SUCCESS;
}
