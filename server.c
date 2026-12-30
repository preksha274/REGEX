
/* Cloud-ready Regex Engine server */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>

void run_regex(const char *pattern, const char *text, char *buf, int size);

static void param(const char *url, const char *key, char *dst, int size) {
    const char *p = strstr(url, key);
    int n = 0;

    if (p) {
        for (p += strlen(key); *p && *p != '&' &&
             *p != ' ' && n < size - 1; p++) {
            if (*p == '%' && p[1] && p[2]) {
                char hex[3] = {p[1], p[2], 0};
                dst[n++] = (char)strtol(hex, NULL, 16);
                p += 2;
            } else {
                dst[n++] = *p;
            }
        }
    }
    dst[n] = 0;
}

static void reply(int c, const char *type,
                  const char *body, int n) {
    char head[512];

    int h = snprintf(head, sizeof(head),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: %s; charset=utf-8\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Methods: GET, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type\r\n"
        "Content-Length: %d\r\n"
        "Connection: close\r\n\r\n",
        type, n);

    send(c, head, h, 0);
    if (n > 0) send(c, body, n, 0);
}

int main(void) {
    static char req[8192];
    static char result[65536];
    char pattern[102], text[1001];

    signal(SIGPIPE, SIG_IGN);

    const char *env_port = getenv("PORT");
    int port = env_port ? atoi(env_port) : 8080;

    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) {
        perror("socket");
        return 1;
    }

    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR,
               &yes, sizeof(yes));

    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = INADDR_ANY;

    if (bind(s, (struct sockaddr *)&a, sizeof(a)) ||
        listen(s, 10)) {
        perror("bind/listen");
        return 1;
    }

    printf("Regex server listening on port %d\n", port);
    fflush(stdout);

    for (;;) {
        int c = accept(s, NULL, NULL);
        if (c < 0) continue;

        struct timeval wait = {5, 0};
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO,
                   &wait, sizeof(wait));

        int n = recv(c, req, sizeof(req) - 1, 0);

        if (n > 0) {
            req[n] = 0;

            if (!strncmp(req, "OPTIONS ", 8)) {
                reply(c, "text/plain", "", 0);
            }
            else if (!strncmp(req, "GET /run?", 9)) {
                param(req, "p=", pattern, sizeof(pattern));
                param(req, "&t=", text, sizeof(text));

                run_regex(pattern, text,
                          result, sizeof(result));

                reply(c, "text/plain",
                      result, strlen(result));
            }
            else {
                reply(c, "text/plain",
                      "Regex backend is running", 25);
            }
        }

        close(c);
    }

    close(s);
    return 0;
}
