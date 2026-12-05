/*
 * Servidor HTTP simples em C (Linux/macOS) - para estudo
 *
 * Compilar: gcc -Wall -Wextra -o servidor servidor.c
 * Executar: ./servidor [porta]        (padrão: 8080)
 * Testar:   curl -i http://localhost:8080/
 *           curl -i http://localhost:8080/sobre
 *           curl -i http://localhost:8080/nada
 *
 * Fluxo: socket() -> bind() -> listen() -> accept() -> read() -> write() -> close()
 * Atende um cliente por vez (sem threads/fork), para manter o código simples.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>

#define PORTA_PADRAO 8080
#define TAM_BUFFER   4096

static int servidor_fd = -1;

/* Fecha o socket ao pressionar Ctrl+C */
static void encerrar(int sig) {
    (void)sig;
    if (servidor_fd >= 0) close(servidor_fd);
    write(STDOUT_FILENO, "\nServidor encerrado.\n", 21);
    _exit(0);
}

/* Monta e envia uma resposta HTTP/1.1 completa */
static void enviar_resposta(int cliente_fd, int codigo, const char *status,
                            const char *tipo, const char *corpo) {
    char cabecalho[512];
    size_t tam_corpo = strlen(corpo);

    int n = snprintf(cabecalho, sizeof(cabecalho),
                     "HTTP/1.1 %d %s\r\n"
                     "Content-Type: %s; charset=utf-8\r\n"
                     "Content-Length: %zu\r\n"
                     "Connection: close\r\n"
                     "\r\n",
                     codigo, status, tipo, tam_corpo);

    write(cliente_fd, cabecalho, (size_t)n);
    write(cliente_fd, corpo, tam_corpo);
}

/* Decide o que responder com base no método e no caminho */
static void tratar_requisicao(int cliente_fd, const char *metodo, const char *caminho) {
    if (strcmp(metodo, "GET") != 0) {
        enviar_resposta(cliente_fd, 405, "Method Not Allowed", "text/plain",
                        "Metodo nao permitido. Use GET.\n");
        return;
    }

    if (strcmp(caminho, "/") == 0) {
        enviar_resposta(cliente_fd, 200, "OK", "text/html",
                        "<h1>Ola, mundo!</h1>"
                        "<p>Servidor HTTP em C funcionando.</p>"
                        "<a href=\"/sobre\">Sobre</a>");
    } else if (strcmp(caminho, "/sobre") == 0) {
        enviar_resposta(cliente_fd, 200, "OK", "text/html",
                        "<h1>Sobre</h1><p>Projeto de estudo de sockets em C.</p>"
                        "<a href=\"/\">Voltar</a>");
    } else {
        enviar_resposta(cliente_fd, 404, "Not Found", "text/html",
                        "<h1>404</h1><p>Pagina nao encontrada.</p>");
    }
}

int main(int argc, char *argv[]) {
    int porta = (argc > 1) ? atoi(argv[1]) : PORTA_PADRAO;

    signal(SIGINT, encerrar);
    signal(SIGPIPE, SIG_IGN); /* evita morrer se o cliente desconectar antes */

    /* 1. Cria o socket TCP (IPv4) */
    servidor_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (servidor_fd < 0) { perror("socket"); return 1; }

    /* Permite reutilizar a porta logo após reiniciar o servidor */
    int opt = 1;
    setsockopt(servidor_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    /* 2. Associa o socket a um endereço/porta */
    struct sockaddr_in endereco;
    memset(&endereco, 0, sizeof(endereco));
    endereco.sin_family      = AF_INET;
    endereco.sin_addr.s_addr = htonl(INADDR_ANY); /* todas as interfaces */
    endereco.sin_port        = htons((unsigned short)porta);

    if (bind(servidor_fd, (struct sockaddr *)&endereco, sizeof(endereco)) < 0) {
        perror("bind"); return 1;
    }

    /* 3. Fica escutando conexões (fila de até 10 pendentes) */
    if (listen(servidor_fd, 10) < 0) { perror("listen"); return 1; }

    printf("Servidor rodando em http://localhost:%d (Ctrl+C para sair)\n", porta);

    /* 4. Loop principal */
    for (;;) {
        struct sockaddr_in addr_cliente;
        socklen_t tam = sizeof(addr_cliente);

        int cliente_fd = accept(servidor_fd, (struct sockaddr *)&addr_cliente, &tam);
        if (cliente_fd < 0) { perror("accept"); continue; }

        char buffer[TAM_BUFFER];
        ssize_t lidos = read(cliente_fd, buffer, sizeof(buffer) - 1);
        if (lidos <= 0) { close(cliente_fd); continue; }
        buffer[lidos] = '\0';

        /* A primeira linha tem o formato: "GET /caminho HTTP/1.1" */
        char metodo[16], caminho[1024], versao[16];
        if (sscanf(buffer, "%15s %1023s %15s", metodo, caminho, versao) == 3) {
            printf("[%s] %s %s\n", inet_ntoa(addr_cliente.sin_addr), metodo, caminho);
            tratar_requisicao(cliente_fd, metodo, caminho);
        } else {
            enviar_resposta(cliente_fd, 400, "Bad Request", "text/plain",
                            "Requisicao invalida.\n");
        }

        close(cliente_fd);
    }

    return 0;
}