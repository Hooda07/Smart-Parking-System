/* CampusPark: portable HTTP server for Linux/Docker hosting */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define FILE_SIZE 100000
#define DEFAULT_PORT 8765

static int readData(const char *fileName, char data[])
{
    FILE *file = fopen(fileName, "rb");
    size_t n;
    if (!file) return 0;
    n = fread(data, 1, FILE_SIZE - 1, file);
    data[n] = '\0';
    fclose(file);
    return 1;
}

static int saveData(const char *fileName, const char *data, int length)
{
    FILE *file = fopen(fileName, "wb");
    if (!file) return 0;
    if (length > 0 && fwrite(data, 1, (size_t)length, file) != (size_t)length) {
        fclose(file);
        return 0;
    }
    fclose(file);
    return 1;
}

static int sendAll(int client, const char *message, size_t length)
{
    size_t sent = 0;
    while (sent < length) {
        ssize_t n = send(client, message + sent, length - sent, 0);
        if (n <= 0) return 0;
        sent += (size_t)n;
    }
    return 1;
}

static void sendReply(int client, const char *status, const char *type, const char *body, size_t length)
{
    char header[512];
    int n = snprintf(header, sizeof(header),
        "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
        "Cache-Control: no-store\r\nConnection: close\r\nAccess-Control-Allow-Origin: *\r\n\r\n",
        status, type, length);
    if (n > 0) sendAll(client, header, (size_t)n);
    if (length) sendAll(client, body, length);
}

static int getRequest(int client, char request[], int *bodyStart, int *bodyLength)
{
    int total = 0;
    char *headerEnd;
    int contentLength = 0;
    while (total < FILE_SIZE - 1) {
        ssize_t got = recv(client, request + total, FILE_SIZE - 1 - (size_t)total, 0);
        if (got <= 0) return 0;
        total += (int)got;
        request[total] = '\0';
        headerEnd = strstr(request, "\r\n\r\n");
        if (headerEnd) break;
    }
    headerEnd = strstr(request, "\r\n\r\n");
    if (!headerEnd) return 0;
    *bodyStart = (int)(headerEnd - request) + 4;
    char *cl = strstr(request, "Content-Length:");
    if (cl) contentLength = atoi(cl + 15);
    if (contentLength < 0 || contentLength > FILE_SIZE - *bodyStart - 1) return 0;
    while (total < *bodyStart + contentLength) {
        ssize_t got = recv(client, request + total, FILE_SIZE - 1 - (size_t)total, 0);
        if (got <= 0) return 0;
        total += (int)got;
        request[total] = '\0';
    }
    *bodyLength = contentLength;
    return 1;
}

static void handleBrowser(int client)
{
    char request[FILE_SIZE] = {0};
    char data[FILE_SIZE] = {0};
    int bodyStart = 0, bodyLength = 0;
    if (!getRequest(client, request, &bodyStart, &bodyLength)) {
        const char *msg = "Bad request";
        sendReply(client, "400 Bad Request", "text/plain", msg, strlen(msg));
        close(client);
        return;
    }
    if (strncmp(request, "GET /api/state ", 15) == 0) {
        if (readData("data.json", data)) sendReply(client, "200 OK", "application/json", data, strlen(data));
        else { const char *msg = "{}"; sendReply(client, "200 OK", "application/json", msg, 2); }
    } else if (strncmp(request, "POST /api/state ", 16) == 0) {
        if (saveData("data.json", request + bodyStart, bodyLength)) {
            const char *msg = "{\"saved\":true}"; sendReply(client, "200 OK", "application/json", msg, strlen(msg));
        } else {
            const char *msg = "{\"error\":\"Save failed\"}"; sendReply(client, "500 Internal Server Error", "application/json", msg, strlen(msg));
        }
    } else if (strncmp(request, "POST /api/records ", 18) == 0) {
        if (saveData("parking_records.csv", request + bodyStart, bodyLength)) {
            const char *msg = "{\"saved\":true}"; sendReply(client, "200 OK", "application/json", msg, strlen(msg));
        } else {
            const char *msg = "{\"error\":\"CSV save failed\"}"; sendReply(client, "500 Internal Server Error", "application/json", msg, strlen(msg));
        }
    } else if (strncmp(request, "GET / ", 6) == 0 || strncmp(request, "GET /index.html ", 16) == 0) {
        if (readData("www/index.html", data)) sendReply(client, "200 OK", "text/html; charset=utf-8", data, strlen(data));
        else { const char *msg = "Website file not found."; sendReply(client, "404 Not Found", "text/plain", msg, strlen(msg)); }
    } else {
        const char *msg = "Page not found."; sendReply(client, "404 Not Found", "text/plain", msg, strlen(msg));
    }
    close(client);
}

int main(void)
{
    int server, client, port = DEFAULT_PORT;
    struct sockaddr_in address;
    int reuse = 1;
    const char *portText = getenv("PORT");
    FILE *file;
    if (portText && *portText) port = atoi(portText);
    if (port <= 0 || port > 65535) port = DEFAULT_PORT;

    file = fopen("parking_records.csv", "r");
    if (!file) {
        file = fopen("parking_records.csv", "w");
        if (file) { fprintf(file, "Vehicle,Owner,Zone,Space,Entry,Exit,Duration,Status\n"); fclose(file); }
    } else fclose(file);

    signal(SIGPIPE, SIG_IGN);
    server = socket(AF_INET, SOCK_STREAM, 0);
    if (server < 0) { perror("socket"); return 1; }
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons((unsigned short)port);
    if (bind(server, (struct sockaddr *)&address, sizeof(address)) < 0) { perror("bind"); close(server); return 1; }
    if (listen(server, 20) < 0) { perror("listen"); close(server); return 1; }
    printf("CampusPark listening on port %d\n", port);
    fflush(stdout);
    while (1) {
        client = accept(server, NULL, NULL);
        if (client >= 0) handleBrowser(client);
        else if (errno != EINTR) perror("accept");
    }
    close(server);
    return 0;
}
