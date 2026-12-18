#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>

#define FILE_SIZE 100000
#define PORT 8765

int readData(char fileName[], char data[])
{
    FILE *file;
    int i = 0;
    int letter;

    file = fopen(fileName, "r");

    if (file == NULL)
    {
        return 0;
    }

    letter = fgetc(file);

    while (letter != EOF && i < FILE_SIZE - 1)
    {
        data[i] = (char)letter;
        i++;
        letter = fgetc(file);
    }

    data[i] = '\0';
    fclose(file);

    return 1;
}

int saveData(char fileName[], char data[])
{
    FILE *file;

    file = fopen(fileName, "w");

    if (file == NULL)
    {
        return 0;
    }

    fputs(data, file);
    fclose(file);

    return 1;
}



void sendMessage(SOCKET client, char message[])
{
    int sent = 0;
    int length = (int)strlen(message);

    while (sent < length)
    {
        int amount = send(client, message + sent, length - sent, 0);

        if (amount <= 0)
        {
            break;
        }

        sent = sent + amount;
    }
}

void sendReply(SOCKET client, char type[], char message[])
{
    char reply[300];

    sprintf(reply,
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: %s\r\n"
            "Content-Length: %d\r\n"
            "Cache-Control: no-store\r\n"
            "Connection: close\r\n\r\n",
            type, (int)strlen(message));

    sendMessage(client, reply);
    sendMessage(client, message);
}

int getRequest(SOCKET client, char request[], int *dataStart, int *dataLength)
{
    int total = 0;
    int amount;
    char *endOfHeader = NULL;
    char *lengthText;

    *dataStart = 0;
    *dataLength = 0;

    while (total < FILE_SIZE - 1)
    {
        amount = recv(client, request + total, FILE_SIZE - total - 1, 0);

        if (amount <= 0)
        {
            return 0;
        }

        total = total + amount;
        request[total] = '\0';

        endOfHeader = strstr(request, "\r\n\r\n");

        if (endOfHeader != NULL)
        {
            *dataStart = (int)(endOfHeader - request) + 4;
            break;
        }
    }

    if (endOfHeader == NULL)
    {
        return 0;
    }

    lengthText = strstr(request, "Content-Length:");

    if (lengthText != NULL)
    {
        *dataLength = atoi(lengthText + 15);
    }

    if (*dataLength < 0 || *dataLength > FILE_SIZE - *dataStart - 1)
    {
        return 0;
    }

    while (total < *dataStart + *dataLength)
    {
        amount = recv(client, request + total, FILE_SIZE - total - 1, 0);

        if (amount <= 0)
        {
            return 0;
        }

        total = total + amount;
        request[total] = '\0';
    }

    return 1;
}

void handleBrowser(SOCKET client)
{
    char request[FILE_SIZE] = "";
    char data[FILE_SIZE] = "";
    char *sentData;
    int dataStart = 0;
    int dataLength = 0;

    if (getRequest(client, request, &dataStart, &dataLength) == 0)
    {
        closesocket(client);
        return;
    }

    sentData = request + dataStart;
    sentData[dataLength] = '\0';

    if (strncmp(request, "GET /api/state ", 15) == 0)
    {
        if (readData("data.json", data) == 1)
        {
            sendReply(client, "application/json", data);
        }
        else
        {
            sendReply(client, "application/json", "{}");
        }
    }
    else if (strncmp(request, "POST /api/state ", 16) == 0)
    {
        if (saveData("data.json", sentData) == 1)
        {
            sendReply(client, "application/json", "{\"saved\":true}");
        }
        else
        {
            sendReply(client, "application/json", "{\"error\":\"Save failed\"}");
        }
    }
    else if (strncmp(request, "POST /api/records ", 18) == 0)
    {
        if (saveData("parking_records.csv", sentData) == 1)
        {
            sendReply(client, "application/json", "{\"saved\":true}");
        }
        else
        {
            sendReply(client, "application/json", "{\"error\":\"CSV save failed\"}");
        }
    }
    else if (strncmp(request, "GET / ", 6) == 0 ||
             strncmp(request, "GET /index.html ", 16) == 0)
    {
        if (readData("www/index.html", data) == 1)
        {
            sendReply(client, "text/html; charset=utf-8", data);
        }
        else
        {
            sendReply(client, "text/plain", "Website file not found.");
        }
    }
    else
    {
        sendReply(client, "text/plain", "Page not found.");
    }

    closesocket(client);
}

int startServer(void)
{
    WSADATA windowsData;
    SOCKET server;
    SOCKET browser;
    struct sockaddr_in address;

    if (WSAStartup(MAKEWORD(2, 2), &windowsData) != 0)
    {
        printf("Could not start the connection.\n");
        return 1;
    }

    server = socket(AF_INET, SOCK_STREAM, 0);

    if (server == INVALID_SOCKET)
    {
        printf("Could not create the connection.\n");
        WSACleanup();
        return 1;
    }

    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(PORT);

    if (bind(server, (struct sockaddr *)&address, sizeof(address)) == SOCKET_ERROR)
    {
        printf("CampusPark is already running.\n");
        closesocket(server);
        WSACleanup();
        return 1;
    }

    if (listen(server, 5) == SOCKET_ERROR)
    {
        printf("Could not start the website.\n");
        closesocket(server);
        WSACleanup();
        return 1;
    }

    printf("Open http://127.0.0.1:8765 if the website does not open.\n");
    ShellExecuteA(NULL, "open", "http://127.0.0.1:8765", NULL, NULL, SW_SHOWNORMAL);

    while (1)
    {
        browser = accept(server, NULL, NULL);

        if (browser != INVALID_SOCKET)
        {
            handleBrowser(browser);
        }
    }

    closesocket(server);
    WSACleanup();
    return 0;
}

int main(void)
{
    FILE *file;

    file = fopen("parking_records.csv", "r");

    if (file == NULL)
    {
        file = fopen("parking_records.csv", "w");

        if (file != NULL)
        {
            fprintf(file, "Vehicle,Owner,Zone,Space,Entry,Exit,Duration,Status\n");
            fclose(file);
        }
    }
    else
    {
        fclose(file);
    }

    printf("Starting CampusPark...\n");
    printf("Keep this window open while using the website.\n");

    return startServer();
}
