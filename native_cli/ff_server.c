#include "ff_server.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

static const char* content_type_for(const char* path) {
    const char* dot = strrchr(path, '.');
    if (!dot) return "application/octet-stream";
    if (strcmp(dot, ".html") == 0) return "text/html; charset=utf-8";
    if (strcmp(dot, ".png") == 0)  return "image/png";
    if (strcmp(dot, ".json") == 0) return "application/json; charset=utf-8";
    if (strcmp(dot, ".lua") == 0)  return "text/plain; charset=utf-8";
    if (strcmp(dot, ".js") == 0)   return "application/javascript; charset=utf-8";
    if (strcmp(dot, ".css") == 0)  return "text/css; charset=utf-8";
    return "application/octet-stream";
}

static int send_all(int fd, const void* buf, size_t len) {
    const char* p = (const char*)buf;
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, p + sent, len - sent, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) return -1;
        sent += (size_t)n;
    }
    return 0;
}

static void send_err(int fd, int code, const char* msg) {
    char buf[256];
    int n = snprintf(buf, sizeof(buf),
                     "HTTP/1.1 %d %s\r\nContent-Type: text/plain\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n%s",
                     code, msg, strlen(msg), msg);
    send_all(fd, buf, (size_t)n);
}

int ff_serve_dir(const char* root_dir, int port) {
    signal(SIGPIPE, SIG_IGN);

    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) {
        perror("socket");
        return 1;
    }
    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    addr.sin_addr.s_addr = inet_addr("127.0.0.1");

    if (bind(srv, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(srv);
        return 1;
    }
    if (listen(srv, 64) < 0) {
        perror("listen");
        close(srv);
        return 1;
    }

    printf("FF-Engine Native HTTP serving http://127.0.0.1:%d/ (dir=%s)\n", port, root_dir);
    fflush(stdout);

    for (;;) {
        int cli = accept(srv, NULL, NULL);
        if (cli < 0) {
            if (errno == EINTR) continue;
            break;
        }
        char req[2048];
        ssize_t rn = recv(cli, req, sizeof(req) - 1, 0);
        if (rn <= 0) { close(cli); continue; }
        req[rn] = '\0';

        char method[16] = {0}, raw_path[1024] = {0};
        if (sscanf(req, "%15s %1023s", method, raw_path) != 2 ||
            (strcmp(method, "GET") != 0 && strcmp(method, "HEAD") != 0)) {
            send_err(cli, 405, "Method Not Allowed");
            close(cli);
            continue;
        }
        char* q = strchr(raw_path, '?');
        if (q) *q = '\0';

        if (strstr(raw_path, "..") != NULL) {
            send_err(cli, 403, "Forbidden");
            close(cli);
            continue;
        }

        char fpath[2048];
        if (strcmp(raw_path, "/") == 0) {
            snprintf(fpath, sizeof(fpath), "%s/mobs_showcase.html", root_dir);
            struct stat st;
            if (stat(fpath, &st) != 0) {
                snprintf(fpath, sizeof(fpath), "%s/preview.html", root_dir);
                if (stat(fpath, &st) != 0) {
                    snprintf(fpath, sizeof(fpath), "%s/index.html", root_dir);
                }
            }
        } else {
            const char* rel = (raw_path[0] == '/') ? raw_path + 1 : raw_path;
            snprintf(fpath, sizeof(fpath), "%s/%s", root_dir, rel);
        }

        struct stat st;
        if (stat(fpath, &st) != 0 || !S_ISREG(st.st_mode)) {
            send_err(cli, 404, "Not Found");
            close(cli);
            continue;
        }
        FILE* f = fopen(fpath, "rb");
        if (!f) {
            send_err(cli, 500, "Read Error");
            close(cli);
            continue;
        }
        size_t sz = (size_t)st.st_size;
        uint8_t* data = (uint8_t*)malloc(sz > 0 ? sz : 1);
        if (sz > 0) {
            size_t rd = fread(data, 1, sz, f);
            sz = rd;
        }
        fclose(f);

        char hdr[512];
        int hn = snprintf(hdr, sizeof(hdr),
                          "HTTP/1.1 200 OK\r\n"
                          "Content-Type: %s\r\n"
                          "Content-Length: %zu\r\n"
                          "Cache-Control: no-store\r\n"
                          "Connection: close\r\n\r\n",
                          content_type_for(fpath), sz);
        send_all(cli, hdr, (size_t)hn);
        if (strcmp(method, "GET") == 0 && sz > 0) {
            send_all(cli, data, sz);
        }
        free(data);
        close(cli);
    }
    close(srv);
    return 0;
}
