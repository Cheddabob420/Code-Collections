#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define PORT 8080

void handle_client(int client_fd, const char *ip, int log_fd);
void list_folder(int client_fd, const char *name);
void url_decode(char *text);
void send_error(int client_fd, int code, const char *reason);
void make_stamp(char *out, size_t size);

int main(int argc, char *argv[]) {
  signal(SIGPIPE, SIG_IGN);
  signal(SIGCHLD, SIG_IGN);
  int log_fd = open(".server.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
  if (log_fd == -1) {
    perror("open");
    return EXIT_FAILURE;
  }
  if (argc > 1) {
    if (chdir(argv[1]) == -1) { // change the directory to the argument given
      perror("chdir");
      return EXIT_FAILURE;
    }
  }
  char server_folder[256];
  if (getcwd(server_folder, sizeof(server_folder)) == NULL) {
    perror("getcwd");
    return EXIT_FAILURE;
  }
  printf("Server host directory: %s\n", server_folder);
  int port = PORT;
  if (argc > 2) {
    port = atoi(argv[2]);
  }
  if (port < 1 || port > 65535) {
    printf("Error: port number must be between 1 - 65535\n");
    printf("Usage: %s [directory] [port]\n", argv[0]);
    return EXIT_FAILURE;
  }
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
  addr.sin_port = htons(port);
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

  printf("bound to port: %d\n", port);

  if (listen(server_fd, 10) == -1) {
    // listen = flips the socket into taking incoming connections mode
    // 10 = the number of pending/waiting visitors allowed
    perror("listen");
    close(server_fd);
    return EXIT_FAILURE;
  }
  printf("waiting for a connection on port %d\n", port);
  while (1) { // a loop to accept and close clients
    struct sockaddr_in client_addr;
    socklen_t client_len = sizeof(client_addr);
    int client_fd =
        accept(server_fd, (struct sockaddr *)&client_addr, &client_len);
    if (client_fd == -1) {
      perror("accept");
      continue;
    }
    char ip[INET_ADDRSTRLEN];
    if (inet_ntop(AF_INET, &client_addr.sin_addr, ip, sizeof(ip)) == NULL) {
      perror("inet_ntop");
      close(client_fd);
      continue;
    }
    int vis_port = ntohs(client_addr.sin_port);
    printf("someone connected from %s:%d\n", ip, vis_port);
    pid_t pid = fork(); // forks into parent and child giving them there ids
    if (pid == -1) {
      perror("fork");
      close(client_fd);
      continue;
    }
    if (pid == 0) {     // catches only the child
      close(server_fd); // closes the front door for the child
      handle_client(client_fd, ip, log_fd);
      close(client_fd);
      exit(EXIT_SUCCESS);
    }
    close(client_fd);
  }
}

void handle_client(int client_fd, const char *ip, int log_fd) {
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
  char stamp[32];
  make_stamp(stamp, sizeof(stamp));
  if (bytes == 0) {
    printf("%s [%s] Client disconnected without sending anything\n", stamp, ip);
    dprintf(log_fd, "%s [%s] Client disconnected without sending anything\n",
            stamp, ip);
  } else {
    buffer[bytes] = '\0';
    if (sscanf(buffer, "%15s %255s", method, path) < 2) {
      // sscanf = reads from a string (buffer)
      //  %15s = one word stopping at space 15 char limit leaving space for a
      //  null terminator %255s = limits the path to avoid writing past the
      //  array
      send_error(client_fd, 400, "Bad Request");
      return;
    }
    printf("%s [%s] %s %s\n", stamp, ip, method, path);
    dprintf(log_fd, "%s [%s] %s %s\n", stamp, ip, method, path);
    if (strcmp(method, "GET") != 0) {
      send_error(client_fd, 405, "Method Not Allowed");
      return;
    }
    url_decode(path);
    if (strstr(path, "..") != NULL) {
      // searches for one string inside another, returns NULL
      printf("%s [%s] Blocked Path: %s\n", stamp, ip, path);
      dprintf(log_fd, "%s [%s] Blocked Path: %s\n", stamp, ip, path);
      send_error(client_fd, 404, "Not Found");
      // refuse the request if it has .. in it at all (for security)
      return;
    }
    if (strstr(path, "/.") != NULL) {
      printf("%s [%s] Hidden Path: %s\n", stamp, ip, path);
      dprintf(log_fd, "%s [%s] Hidden Path: %s\n", stamp, ip, path);
      send_error(client_fd, 404, "Not Found");
      return;
    }
    const char *filename = path + 1;
    // skips the leading / so we look ath the path not the slash
    if (strcmp(path, "/") == 0) {
      if (access("index.html", F_OK) == 0) {
        // asks Linux a question about a file without opening it
        filename = "index.html";
      } else {
        filename = ".";
      }
    }
    if (filename[0] == '/') {
      send_error(client_fd, 404, "Not Found");
      printf("%s [%s] Blocked Path: %s\n", stamp, ip, path);
      dprintf(log_fd, "%s [%s] Blocked Path: %s\n", stamp, ip, path);
      return;
    }
    int file_fd = open(filename, O_RDONLY);
    // file_fd = a file discriptor number like a socket
    // open(...) = opens the file for reading only in the dir of the ran program
    if (file_fd == -1) { // same as above just this is for if the file to serve
                         // is not found
      perror("open");
      send_error(client_fd, 404, "Not Found");
      return;
    }
    struct stat st; // struct that linux fills in with facts about the file
    if (fstat(file_fd, &st) == -1) { // ask for the facts about the file open
      perror("fstat");
      close(file_fd);
      return;
    }
    if (S_ISDIR(st.st_mode)) { // is a folder not a file
      list_folder(client_fd, filename);
      close(file_fd);
      return;
    }
    if (!S_ISREG(st.st_mode)) { // not a regular file
      send_error(client_fd, 404, "Not Found");
      close(file_fd);
      return;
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
}

void list_folder(int client_fd,
                 const char *name) { // take in the folder name in a constant
  DIR *dir = opendir(name);          // opens the dir at the name given
  if (dir == NULL) {
    perror("opendir");
    return;
  }
  char body[8192]; // where the listing text will go
  int len = 0;     // tracks how much body is used so far
  len += snprintf(body + len, sizeof(body) - len, "<h1>Index of %s</h1><br>\n",
                  name);
  while (1) {
    struct dirent *entry = readdir(dir);
    if (entry == NULL) { // stop when there are no more entries
      break;
    }
    // we read through the directorys like reading through a file
    if (entry->d_name[0] == '.') {
      continue;
    }
    char full[512];
    snprintf(full, sizeof(full), "%s/%s", name, entry->d_name);
    struct stat st;
    if (stat(full, &st) == -1) {
      continue;
    }
    if (len > (int)sizeof(body) - 1024) {
      break;
    }
    char slash[2] = "";
    char size_text[32];
    char link[512];
    if (S_ISDIR(st.st_mode)) {
      strcpy(slash, "/");
      size_text[0] = '\0';
    } else if (st.st_size >= 1024 * 1024) {
      snprintf(size_text, sizeof(size_text), " (%.1f MB)",
               (double)st.st_size / (1024.0 * 1024.0));
    } else if (st.st_size >= 1024) {
      snprintf(size_text, sizeof(size_text), " (%.1f KB)",
               (double)st.st_size / 1024.0);

    } else {
      snprintf(size_text, sizeof(size_text), " (%ld bytes)", (long)st.st_size);
    }
    if (strcmp(name, ".") == 0) {
      snprintf(link, sizeof(link), "/%s", entry->d_name);
    } else {
      snprintf(link, sizeof(link), "/%s/%s", name, entry->d_name);
    }
    len += snprintf(body + len, sizeof(body) - len,
                    "<a href=\"%s\">%s%s</a>%s<br>\n", link, entry->d_name,
                    slash, size_text);
    // len += adds what snprintf returns to the running total
    // body + len points at the first unused point in body
    // sizeof(body) - len is how much room is left
    // <a href="...">...</a> is an HTML link
    // \" is a quote mark inside a C string
    // /%s/%s builds the address for the link
  }
  closedir(dir);
  char header[256];
  int dir_header = snprintf(header, sizeof(header), // builds a char array
                            "HTTP/1.1 200 OK\r\n"
                            "Content-Type: text/html\r\n"
                            "Content-Length: %d\r\n"
                            "\r\n",
                            len);
  if (write(client_fd, header, dir_header) == -1) { // write the header
    perror("write");
    return;
  }
  if (write(client_fd, body, len) == -1) { // write the body
    perror("write");
    return;
  }
}

void url_decode(char *text) {
  char *out =
      text; // gives us two pointers into the same string
            // text is where we’re reading and out is where we’re writing
  while (*text !=
         '\0') { // keeps going until the reading spot reaches the end of the
                 // string *text means the character text points at
    if (text[0] == '%' && isxdigit(text[1]) && isxdigit(text[2])) {
      // asks if this is a % followed by two hex digits
      char hex[3] = {text[1], text[2],
                     '\0'}; // makes a tiny string holding just the two digits
      *out = (char)strtol(hex, NULL,
                          16); // strtol turns that string into a number
                               // out writes that number as a single char
      text += 3;               // moves the reading spot past the %
    } else { // handles an ordinary character: copy it across and move the
             // reading spot by one
      *out = *text;
      text += 1;
    }
    out += 1; // moves the writing spot
  }
  *out = '\0'; // ends the string at its shorter length
}

void send_error(int client_fd, int code, const char *reason) {
  char reply[256];
  int len = snprintf(reply, sizeof(reply),
                     "HTTP/1.1 %d %s\r\n"
                     "Content-Type: text/plain\r\n"
                     "Content-Length: %zu\r\n"
                     "\r\n"
                     "%s\n",
                     code, reason, strlen(reason) + 1, reason);
  if (write(client_fd, reply, len) == -1) {
    perror("write");
    return;
  }
}

void make_stamp(char *out, size_t size) {
  time_t now = time(NULL);        // returns the current time as one big number
  struct tm *t = localtime(&now); // breaks that number into parts
  if (t == NULL) {
    snprintf(out, size, "No-Time");
    return;
  }
  if (strftime(out, size, "%Y-%m-%d %I:%M:%S%p", t) == 0) {
    snprintf(out, size, "No-Time");
  }
}
