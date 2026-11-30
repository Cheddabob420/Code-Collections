#include <dirent.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#define PORT 8080
// define a macro so we can change it in one place if ever needed

void handle_client(int client_fd);
void send_not_found(int client_fd);
void list_folder(const char *name);

int main(void) {
  signal(SIGPIPE, SIG_IGN);
  // tells linux how to handle the hangup: if SIGPIPE do SIG_IGN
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
  int yes = 1; // is the value for the setting, where 1 means on
  if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) ==
      -1) {
    // setsockopt = changes the socket settings
    // server_fd is which socket to change
    // SOL_SOCKET = says the setting belongs to the socket itself
    // SO_REUSEADDR means let me bind this port even if it’s still in a
    // one-minute wait yes is where the value is sizeof(yes) how big yes is
    perror("setsockopt");
    close(server_fd);
    return EXIT_FAILURE;
  }
  struct sockaddr_in addr = {0};
  // makes a struct that has 3 parts that we fill in each with 0 so theres no
  // garbage
  addr.sin_family = AF_INET;
  // sin_family = IPv4 address, same as socket(they have to match)
  addr.sin_port = htons(PORT);
  // sin_port = sets the port to 8080
  // htons = it converts the number from your CPU’s byte order to the network’s
  // byte order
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

  if (listen(server_fd, 10) == -1) {
    // listen = flips the socket into taking incoming connections mode
    // 10 = the number of pending/waiting visitors allowed
    perror("listen");
    close(server_fd);
    return EXIT_FAILURE;
  }
  printf("waiting for a connection on port %d\n", PORT);
  while (1) { // a loop to accept and close clients
    int client_fd = accept(server_fd, NULL, NULL);
    // client_fd = accept hands back a brand new socket just for that one
    // visitor server_fd stays the front door and client_fd is the conversation
    // with this one person accept = takes the next visitor out of that line If
    // nobody’s there the program stops on this line and waits The two NULLs
    // mean we don’t want the visitor’s address for now
    if (client_fd == -1) {
      perror("accept");
      continue;
    }
    printf("someone connected, client socket number: %d\n", client_fd);
    handle_client(client_fd);
    close(client_fd);
  }
}

void handle_client(int client_fd) {
  char buffer[4096];
  // block of memory to hold the incoming bytes
  char method[16]; // memory for the first word of request
  char path[256];  // memory for the second word
  ssize_t bytes = read(client_fd, buffer, sizeof(buffer) - 1);
  // ssize_t bytes is a signed size type
  // read = the same read used for files
  // it copies the bytes to the buffer
  if (bytes == -1) {
    // would write a zero into the byte just before the array starts
    perror("read");
    return;
  }
  if (bytes == 0) {
    printf("Client disconnected without sending anything\n");
  } else {
    buffer[bytes] = '\0';
    if (sscanf(buffer, "%15s %255s", method, path) < 2) {
      // sscanf = reads from a string (buffer)
      //  %15s = one word stopping at space 15 char limit leaving space for a
      //  null terminator %255s = limits the path to avoid writing past the
      //  array
      printf("Error on sscanf\n");
      return;
    }
    printf("Method: %s | Path: %s\n", method, path);
    if (strcmp(method, "GET") != 0) {
      printf("Method is not supported\n");
      return;
    }
    if (strstr(path, "..") != NULL) {
      // searches for one string inside another, returns NULL
      printf("blocked path: %s\n", path);
      send_not_found(client_fd);
      // refuse the request if it has .. in it at all (for security)
      return;
    }
    const char *filename = path + 1;
    // skips the leading / so we look ath the path not the slash
    if (strcmp(path, "/") == 0) {
      filename = "index.html";
    }
    if (filename[0] == '/') {
      send_not_found(client_fd);
      printf("Blocked Path!\n");
      return;
    }
    int file_fd = open(filename, O_RDONLY);
    // file_fd = a file discriptor number like a socket
    // open(...) = opens the file for reading only in the dir of the ran program
    if (file_fd == -1) { // same as above just this is for if the file to serve
                         // is not found
      perror("open");
      send_not_found(client_fd);
      return;
    }
    struct stat st; // struct that linux fills in with facts about the file
    if (fstat(file_fd, &st) == -1) { // ask for the facts about the file open
      perror("fstat");
      close(file_fd);
      return;
    }
    if (!S_ISREG(st.st_mode)) {
      send_not_found(client_fd);
      close(file_fd);
      return;
    }
    if (S_ISDIR(st.st_mode)) {
      list_folder(filename);
    }
    const char *type = "application/octet-stream";
    // a default label we send so the browser will download the file
    const char *ext = strrchr(filename, '.');
    // gets whats after the . so we can tell what kind of file it is
    if (ext == NULL) {
      type = "text/plain";
    } else {
      if (strcmp(ext, ".html") == 0) {
        // NULL crashes strcmp so check ext first
        // .html is only for html files
        type = "text/html";
      } else if (strcmp(ext, ".txt") == 0) {
        type = "text/plain";
      } else if (strcmp(ext, ".css") == 0) {
        type = "text/css";
      } else if (strcmp(ext, ".png") == 0) {
        type = "image/png";
      } else if (strcmp(ext, ".jpg") == 0) {
        type = "image/jpeg";
      }
    }
    char header[256];
    int header_len = snprintf(
        header, sizeof(header), // builds a char array
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %ld\r\n"
        "\r\n",
        type, (long)st.st_size); // gets the size to fill in Content-Length
    if (write(client_fd, header, header_len) == -1) {
      // sends the header
      perror("write");
      close(file_fd);
      return;
    }
    char chunk[8192]; // the block of memory that is used to pass the data 8192
                      // bytes at a time
    while (1) {
      ssize_t got = read(file_fd, chunk, sizeof(chunk));
      // gets the next pass of data from above
      if (got == -1) { // check for errors
        perror("read");
        break;
      }
      if (got == 0) { // check for the end of the data
        break;
      }
      if (write(client_fd, chunk, got) == -1) { // sends the peice
        perror("write");
        close(file_fd);
        return;
      }
    }
    close(file_fd);
  }
  printf("\nBytes received: %zd\n", bytes); // zd for ssize zu for size
}

void send_not_found(int client_fd) {
  const char *not_found = "HTTP/1.1 404 Not Found\r\n"
                          "Content-Type: text/plain\r\n"
                          "Content-Length: 10\r\n"
                          "\r\n"
                          "not found\n";
  if (write(client_fd, not_found, strlen(not_found)) == -1) {
    perror("write");
    return;
  }
}

void list_folder(const char *name) { // take in the folder name in a constant
  DIR *dir = opendir(name);          // opens the dir at the name given
  if (dir == NULL) {
    perror("open");
    return;
  }
  while (1) {
    struct dirent *entry = readdir(dir);
    // we read through the directorys like reading through a file
    if ((strcmp(entry->d_name, ".") == 0) || strcmp(entry->d_name, "..") == 0) {
      continue;
    }
    if (entry == NULL) { // stop when there are no more directorys
      break;
    }
    printf("%s\n", entry->d_name);
  }
  closedir(dir);
}
