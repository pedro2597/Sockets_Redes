#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netdb.h>
#include <arpa/inet.h>

//./servidor 127.0.0.1 8080
//./servidor ::1 8080

int main(int argc, char *argv[]) {
    if (argc != 3) {
        fprintf(stderr, "Uso: %s <endereço IP> <porta>\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    const char *ip_address = argv[1];
    const char *port = argv[2];
    int listen_fd, conn_fd;
    struct addrinfo hints, *res, *p;
    char buffer[1024];
    FILE *fout;
    int file_counter = 1;

    memset(&hints, 0, sizeof hints);
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;

    // Detecta se IP é IPv4 ou IPv6
    struct in6_addr ipv6_test;
    if (inet_pton(AF_INET6, ip_address, &ipv6_test) == 1) {
        hints.ai_family = AF_INET6;
    } else {
        hints.ai_family = AF_INET;
    }

    if (getaddrinfo(ip_address, port, &hints, &res) != 0) {
        perror("getaddrinfo");
        exit(EXIT_FAILURE);
    }

    for (p = res; p != NULL; p = p->ai_next) {
        listen_fd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (listen_fd == -1) continue;

        int opt = 1;
        setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

        if (bind(listen_fd, p->ai_addr, p->ai_addrlen) == 0) break;

        close(listen_fd);
    }

    if (!p) {
        fprintf(stderr, "Falha ao vincular socket\n");
        exit(EXIT_FAILURE);
    }

    int server_family = p->ai_family;
    freeaddrinfo(res);

    listen(listen_fd, 10);
    printf("Servidor está escutando (%s)\n", ip_address);

    while (1) {
        printf("Esperando conexão...\n");
        struct sockaddr_storage client_addr;
        socklen_t addr_len = sizeof(client_addr);
        conn_fd = accept(listen_fd, (struct sockaddr *)&client_addr, &addr_len);
        if (conn_fd < 0) {
            perror("accept");
            continue;
        }

        // Recusar cliente IPv4 se servidor for IPv6
        if (server_family == AF_INET6 && client_addr.ss_family == AF_INET) {
            fprintf(stderr, "Conexão IPv4 recusada em modo IPv6\n");
            close(conn_fd);
            continue;
        }

        memset(buffer, 0, sizeof buffer);
        read(conn_fd, buffer, sizeof buffer);

        if (strncmp(buffer, "READY", 5) == 0) {
            send(conn_fd, "READY ACK", 9, 0);
        } else if (strncmp(buffer, "SHUTDOWN", 8) == 0) {
            printf("Servidor encerrado\n");
            close(conn_fd);
            break;
        } else {
            close(conn_fd);
            continue;
        }

        // Cria novo arquivo recebidosN.txt
        char filename[64];
        snprintf(filename, sizeof filename, "recebidos%d.txt", file_counter++);
        fout = fopen(filename, "w");
        if (!fout) {
            perror("fopen");
            close(conn_fd);
            continue;
        }

        while (1) {
            memset(buffer, 0, sizeof buffer);
            int bytes = read(conn_fd, buffer, sizeof buffer);
            if (bytes <= 0) break;

            buffer[strcspn(buffer, "\r\n")] = 0;

            if (strcmp(buffer, "bye") == 0) {
                break;
            } else if (strcmp(buffer, "SHUTDOWN") == 0) {
                printf("Servidor encerrado\n");
                fclose(fout);
                close(conn_fd);
                close(listen_fd);
                return 0;
            } else if (strcmp(buffer, "ESC bye") == 0) {
                fprintf(fout, "bye\n");
            } else {
                fprintf(fout, "%s\n", buffer);
            }
        }

        fclose(fout);
        close(conn_fd);
        printf("Conexão encerrada\n");
    }

    close(listen_fd);
    return 0;
}