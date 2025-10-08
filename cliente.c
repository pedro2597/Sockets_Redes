#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/socket.h>
#include <netdb.h>
#include <sys/time.h>

void send_all_files(int sock, const char *directory, long *total_bytes_sent) {
    DIR *dir = opendir(directory);
    struct dirent *entry;
    char buffer[1024];

    if (!dir) {
        perror("opendir");
        exit(EXIT_FAILURE);
    }

    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_type == DT_REG) {
            if (strcmp(entry->d_name, "bye") == 0) {
                snprintf(buffer, sizeof(buffer), "ESC bye");
            } else {
                snprintf(buffer, sizeof(buffer), "%s", entry->d_name);
            }

            int sent = send(sock, buffer, strlen(buffer), 0);
            if (sent > 0) *total_bytes_sent += sent;
            usleep(50000);  // delay para evitar colisões
        }
    }

    int sent = send(sock, "bye", 3, 0);
    if (sent > 0) *total_bytes_sent += sent;
    closedir(dir);
}

int main(int argc, char *argv[]) {
    if (argc != 4) {
        fprintf(stderr, "Uso: %s <ip> <porta> <diretório|SHUTDOWN>\n", argv[0]);
        exit(EXIT_FAILURE);
    }

    const char *hostname = argv[1];
    const char *port = argv[2];
    const char *arg = argv[3];

    struct addrinfo hints, *res, *p;
    int sock;
    char buffer[1024];
    struct timeval start, end;
    long total_bytes_sent = 0;

    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC; // IPv4 ou IPv6
    hints.ai_socktype = SOCK_STREAM;

    if (getaddrinfo(hostname, port, &hints, &res) != 0) {
        perror("getaddrinfo");
        exit(EXIT_FAILURE);
    }

    for (p = res; p != NULL; p = p->ai_next) {
        sock = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (sock == -1) continue;
        if (connect(sock, p->ai_addr, p->ai_addrlen) == 0) break;
        close(sock);
    }

    if (!p) {
        fprintf(stderr, "Não foi possível conectar\n");
        exit(EXIT_FAILURE);
    }

    freeaddrinfo(res);

    // Se for comando SHUTDOWN
    if (strcmp(arg, "SHUTDOWN") == 0) {
        send(sock, "SHUTDOWN", 8, 0);
        close(sock);
        return 0;
    }

    // Verifica se diretório existe ANTES de enviar READY
    DIR *dir = opendir(arg);
    if (!dir) {
        fprintf(stderr, "Erro: diretório inexistente ou inacessível: %s\n", arg);
        close(sock);
        return 1;
    }
    closedir(dir);

    // Envia READY e inicia contagem de tempo
    send(sock, "READY", 5, 0);
    gettimeofday(&start, NULL);

    memset(buffer, 0, sizeof buffer);
    int bytes = read(sock, buffer, sizeof buffer);
    if (bytes <= 0 || strncmp(buffer, "READY ACK", 9) != 0) {
        fprintf(stderr, "Não recebeu READY ACK\n");
        close(sock);
        return 1;
    }

    // Envia arquivos
    send_all_files(sock, arg, &total_bytes_sent);
    gettimeofday(&end, NULL);

    long elapsed = (end.tv_sec - start.tv_sec) * 1000000L + (end.tv_usec - start.tv_usec);
    double throughput = (double)total_bytes_sent / (double)elapsed;

    printf("Tempo total: %ld microsegundos\n", elapsed);
    printf("Total de bytes enviados: %ld bytes\n", total_bytes_sent);
    printf("Throughput: %.6f bytes/microsegundo\n", throughput);

    close(sock);
    return 0;
}