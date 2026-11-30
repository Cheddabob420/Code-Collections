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
    if (chdir(argv[1]) == -1) {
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
  if (server_fd == -1) {
    perror("socket");
    return EXIT_FAILURE;
  }
  printf("socket number: %d\n", server_fd);
  int yes = 1;
  if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) ==
      -1) {
    perror("setsockopt");
    close(server_fd);
    return EXIT_FAILURE;
  }
  struct sockaddr_in addr = {0};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
    perror("bind");
    close(server_fd);
    return EXIT_FAILURE;
  }
  printf("bound to port: %d\n", port);
  if (listen(server_fd, 10) == -1) {
    perror("listen");
    close(server_fd);
    return EXIT_FAILURE;
  }
  printf("waiting for a connection on port %d\n", port);
  while (1) {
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
    pid_t pid = fork();
    if (pid == -1) {
      perror("fork");
      close(client_fd);
      continue;
    }
    if (pid == 0) {
      close(server_fd);
      handle_client(client_fd, ip, log_fd);
      close(client_fd);
      exit(EXIT_SUCCESS);
    }
    close(client_fd);
  }
}

void handle_client(int client_fd, const char *ip, int log_fd) {
  char buffer[4096];
  char method[16];
  char path[256];
  ssize_t bytes = read(client_fd, buffer, sizeof(buffer) - 1);
  if (bytes == -1) {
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
      printf("%s [%s] Blocked Path: %s\n", stamp, ip, path);
      dprintf(log_fd, "%s [%s] Blocked Path: %s\n", stamp, ip, path);
      send_error(client_fd, 404, "Not Found");
      return;
    }
    if (strstr(path, "/.") != NULL) {
      printf("%s [%s] Hidden Path: %s\n", stamp, ip, path);
      dprintf(log_fd, "%s [%s] Hidden Path: %s\n", stamp, ip, path);
      send_error(client_fd, 404, "Not Found");
      return;
    }
    const char *filename = path + 1;
    if (strcmp(path, "/") == 0) {
      if (access("index.html", F_OK) == 0) {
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
    if (file_fd == -1) {
      perror("open");
      send_error(client_fd, 404, "Not Found");
      return;
    }
    struct stat st;
    if (fstat(file_fd, &st) == -1) {
      perror("fstat");
      close(file_fd);
      return;
    }
    if (S_ISDIR(st.st_mode)) {
      list_folder(client_fd, filename);
      close(file_fd);
      return;
    }
    if (!S_ISREG(st.st_mode)) {
      send_error(client_fd, 404, "Not Found");
      close(file_fd);
      return;
    }
    const char *type = "application/octet-stream";
    const char *ext = strrchr(filename, '.');
    if (ext == NULL) {
      type = "text/plain";
    } else {
      if (strcmp(ext, ".html") == 0) {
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
    int header_len = snprintf(header, sizeof(header),
                              "HTTP/1.1 200 OK\r\n"
                              "Content-Type: %s\r\n"
                              "Content-Length: %ld\r\n"
                              "\r\n",
                              type, (long)st.st_size);
    if (write(client_fd, header, header_len) == -1) {
      perror("write");
      close(file_fd);
      return;
    }
    char chunk[8192];
    while (1) {
      ssize_t got = read(file_fd, chunk, sizeof(chunk));
      if (got == -1) {
        perror("read");
        break;
      }
      if (got == 0) {
        break;
      }
      if (write(client_fd, chunk, got) == -1) {
        perror("write");
        close(file_fd);
        return;
      }
    }
    close(file_fd);
  }
}

void list_folder(int client_fd, const char *name) {
  DIR *dir = opendir(name);
  if (dir == NULL) {
    perror("opendir");
    return;
  }
  char body[8192];
  int len = 0;
  const char *shown = name;
  if (strcmp(name, ".") == 0) {
    shown = "/";
  }
  len += snprintf(body + len, sizeof(body) - len, "<h1>Index of %s</h1><br>\n",
                  shown);
  if (strcmp(name, ".") != 0) {
    char parent[256];
    snprintf(parent, sizeof(parent), "%s", name);
    size_t plen = strlen(parent);
    while (plen > 0 && parent[plen - 1] == '/') {
      parent[plen - 1] = '\0';
      plen--;
    }
    char *last = strrchr(parent, '/');
    if (last != NULL) {
      *last = '\0';
    } else {
      parent[0] = '\0';
    }
    len += snprintf(body + len, sizeof(body) - len,
                    "<a href=\"/%s\">Parent Dir</a><br>\n", parent);
  }
  while (1) {
    struct dirent *entry = readdir(dir);
    if (entry == NULL) {
      break;
    }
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
  }
  closedir(dir);
  char header[256];
  int dir_header = snprintf(header, sizeof(header),
                            "HTTP/1.1 200 OK\r\n"
                            "Content-Type: text/html\r\n"
                            "Content-Length: %d\r\n"
                            "\r\n",
                            len);
  if (write(client_fd, header, dir_header) == -1) {
    perror("write");
    return;
  }
  if (write(client_fd, body, len) == -1) {
    perror("write");
    return;
  }
}

void url_decode(char *text) {
  char *out = text;
  while (*text != '\0') {
    if (text[0] == '%' && isxdigit(text[1]) && isxdigit(text[2])) {
      char hex[3] = {text[1], text[2], '\0'};
      *out = (char)strtol(hex, NULL, 16);
      text += 3;
    } else {
      *out = *text;
      text += 1;
    }
    out += 1;
  }
  *out = '\0';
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
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  if (t == NULL) {
    snprintf(out, size, "No-Time");
    return;
  }
  if (strftime(out, size, "%Y-%m-%d %I:%M:%S%p", t) == 0) {
    snprintf(out, size, "No-Time");
  }
}
