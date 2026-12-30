/* Tiny local web server: connects the web page to the C engine */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
  #include <winsock2.h>
#else
  #include <signal.h>
  #include <unistd.h>
  #include <arpa/inet.h>
  #include <sys/socket.h>
  #define closesocket close
#endif

void run_regex(const char *pattern, const char *text, char *buf, int size);

/* copy the URL parameter "key" into dst, decoding %XX */
static void param(const char *url, const char *key, char *dst, int size) {
    const char *p = strstr(url, key);
    int n = 0;
    if (p)
        for (p += strlen(key); *p && *p != '&' && *p != ' ' && n < size - 1; p++) {
            if (*p == '%' && p[1] && p[2]) {
                char hex[3] = { p[1], p[2], 0 };
                dst[n++] = (char)strtol(hex, NULL, 16);
                p += 2;
            } else dst[n++] = *p;
        }
    dst[n] = 0;
}

static void reply(int c, const char *type, const char *body, int n) {
    char head[200];
    int h = sprintf(head, "HTTP/1.1 200 OK\r\nContent-Type: %s; charset=utf-8\r\n"
                    "Content-Length: %d\r\nConnection: close\r\n\r\n", type, n);
    send(c, head, h, 0);
    send(c, body, n, 0);
}

int main(void) {
    static char req[8192], page[8192], result[65536], pattern[102], text[1001];
#ifdef _WIN32
    WSADATA w;
    WSAStartup(MAKEWORD(2, 2), &w);
    DWORD wait = 2000;
#else
    signal(SIGPIPE, SIG_IGN);
    struct timeval wait = { 2, 0 };
#endif
    int s = socket(AF_INET, SOCK_STREAM, 0), yes = 1;
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_port = htons(8080);
    a.sin_addr.s_addr = inet_addr("127.0.0.1");
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (char *)&yes, sizeof yes);
    if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 10)) {
        puts("Cannot use port 8080");
        return 1;
    }
    puts("Open http://localhost:8080");
    fflush(stdout);
    for (;;) {
        int c = accept(s, NULL, NULL);
        if (c < 0) continue;
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (char *)&wait, sizeof wait);
        int n = recv(c, req, sizeof req - 1, 0);
        if (n > 0) {
            req[n] = 0;
            if (!strncmp(req, "GET /run?", 9)) {
                param(req, "p=", pattern, sizeof pattern);
                param(req, "&t=", text, sizeof text);
                run_regex(pattern, text, result, sizeof result);
                reply(c, "text/plain", result, strlen(result));
            } else {
                FILE *f = fopen("index.html", "rb");
                int m = f ? (int)fread(page, 1, sizeof page, f) : 0;
                if (f) fclose(f);
                reply(c, "text/html", page, m);
            }
        }
        closesocket(c);
    }
}
