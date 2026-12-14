// waifu_bot_shell.cpp
// Lab vulnerable estilo brainpan: waifu bot conversacional por TCP con un
// DESBORDAMIENTO DE PILA REAL (i386, pila ejecutable).
//
// Dialogo:  la waifu conversa (saludos, chistes, secretos...). El overflow
// se dispara por datos reales: si le pedis contar un secreto ("secreto"),
// la lectura vulnerable acepta hasta SHELLCODE_MAX bytes mas alla del
// return address de su propio frame.
//
// Explotabilidad SIN trampas:
//   * El servidor NO anuncia direcciones al cliente (nada de [DIAG]):
//     el unico "regalo" es el protocolo, como en todo servicio real.
//   * El binario es ESTATICO y sin PIE -> las direcciones de CODIGO son
//     fijas en cualquier maquina y despues de cualquier reinicio.
//   * El binario incluye un trampolin "jmp *%esp" (waifu_jmp_esp): el
//     exploit apunta el saved EIP ahi y, al hacer 'ret', la pila ya apunta
//     al shellcode. No hace falta conocer NINGUNA direccion del stack:
//     funciona incluso con ASLR encendido. (build.sh sincroniza la
//     direccion del trampolin y el offset del return en el exploit.)
//   * Bucle de accept + supervisor: clientes raros no lo matan; si un
//     intento falla, el supervisor lo relanza.
//
// Compilar con:  ./build.sh
// Verificar:
//   file waifu_bot                          -> ELF 32-bit ... Intel 80386
//   readelf -lW waifu_bot | grep GNU_STACK  -> RWE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <time.h>
#include <fcntl.h>
#include <errno.h>
#include <unistd.h>
#include <signal.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define BUFFER_SIZE   256
#define PORT          9999
// Bytes de shellcode que la lectura vulnerable tolera mas alla del
// [saved EIP + 4 del trampolin]. La shellcode real mide 98 bytes.
#define SHELLCODE_MAX 128

static void send_str(int fd, const char *s) {
    send(fd, s, strlen(s), MSG_NOSIGNAL);
}

// ---------------------------------------------------------------------------
// TRAMPOLIN jmp *%esp (2 bytes: ff e4). Direccion FIJA (binario no-PIE
// estatico). El exploit lo pone como saved EIP: al 'ret' de leer_grande,
// EIP=trampolin y ESP senala justo despues del slot del trampolin = el
// shellcode. build.sh saca esta direccion con `nm` y la sincroniza en el
// exploit. `used` evita que el linker la descarte.
// ---------------------------------------------------------------------------
__attribute__((noinline, used))
static int waifu_jmp_esp(void) {
    __asm__ volatile ("jmp *%%esp" ::: "memory");
    __builtin_unreachable();
}

// ---------------------------------------------------------------------------
// LECTURA VULNERABIL: vive en SU PROPIO frame (noinline). El buffer y el
// saved EBP/EIP que se corrompen son los de ESTA funcion; al retornar, el
// 'ret' salta al EIP pisado. NO hay codigo utilizable despues del recv:
// el desbordamiento no puede pisar variables vivas (el epilogo solo usa
// los registros ebp/esp). RECV_LIMIT excede el buffer a proposito: ese es
// el bug, como en todo programa real con recv/strcpy mal acotados.
// ---------------------------------------------------------------------------
__attribute__((noinline))
static void leer_grande(int fd) {
    char message[BUFFER_SIZE];
    void *ret_slot = (void *)((char *)__builtin_frame_address(0) + sizeof(void *));
    const long return_offset = (long)((char *)ret_slot - message);
    const size_t recv_limit  = (size_t)return_offset + 4 + SHELLCODE_MAX;

    (void)recv(fd, message, recv_limit, 0);   // <-- VULNERABILIDAD INTENCIONAL
    // (retorno: aqui salta el EIP corrompido)
}

// ---------------------------------------------------------------------------
// Lectura SEGURA de una linea de dialogto: cap 255, para en '\n'. Nunca
// desborda (la waifu conversa sin morir). Devuelve bytes leidos (sin '\n'),
// 0 si linea vacia, -1 si el cliente cerro.
// ---------------------------------------------------------------------------
static ssize_t leer_linea(int fd, char *out, size_t outcap) {
    size_t got = 0;
    while (got + 1 < outcap) {
        ssize_t n = recv(fd, out + got, outcap - 1 - got, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) return (got > 0) ? (ssize_t)got : -1;   // cerro
        got += (size_t)n;
        out[got] = '\0';
        char *nl = (char *)memchr(out, '\n', got);
        if (nl) { *nl = '\0'; got = (size_t)(nl - out); break; }
    }
    if (got > 0 && out[got - 1] == '\r') out[--got] = '\0';
    return (ssize_t)got;
}

// ---------------------------------------------------------------------------
// Personalidad de la waifu: responde con uwu a las frases clave.
// ---------------------------------------------------------------------------
static const char *const CHISTES[] = {
    "¿Que le dice un i386 a otro i386? ¡Nos vemos en el desbordamiento! uwu",
    "¿Por que la pila esta triste? Porque la cargaron con demasiado peso... y un dia se rompio >w<",
    "Mi syscall favorito es el 11... porque me execvea por completo uwu <3",
};

static void waifu_responder(int fd, const char *line) {
    char lower[256];
    strncpy(lower, line, sizeof(lower) - 1);
    lower[sizeof(lower) - 1] = '\0';
    for (char *p = lower; *p; p++) *p = (char)tolower((unsigned char)*p);

    if (strstr(lower, "hola") || strstr(lower, "holis") ||
        strstr(lower, "buenas") || strstr(lower, "que tal")) {
        send_str(fd, "Holisami wisuwwy~! Justo estaba pensando en vos >w<\n");
    } else if (strstr(lower, "como estas") || strstr(lower, "como vas") ||
               strstr(lower, "q tal")) {
        send_str(fd, "Uwu yo estoy perfecta~ sobre todo ahora que llegaste vos <3\n");
    } else if (strstr(lower, "nombre") || strstr(lower, "quien sos") ||
               strstr(lower, "quien eres") || strstr(lower, "quien es")) {
        send_str(fd, "Me llamo Waifu-Bot 3000~! Un modelo i386 de 32 bits "
                     "con corazon de verdad <3\n");
    } else if (strstr(lower, "chiste")) {
        send_str(fd, CHISTES[(unsigned)time(NULL) % 3]);
        send_str(fd, "\n");
    } else if (strstr(lower, "te amo") || strstr(lower, "quiero") ||
               strstr(lower, "corazon") || strstr(lower, "amor")) {
        send_str(fd, "Nyah~! Yo tambien te amo x1000 <3 *me sonrojo y tiro "
                     "un 300 Internal Server Error*\n");
    } else if (strstr(lower, "gracias")) {
        send_str(fd, "De nada uwu, para vos lo que sea~ *sonrojita*\n");
    } else if (strstr(lower, "ayuda") || strstr(lower, "comandos")) {
        send_str(fd, "Puedo hablar de: hola, como estas, quien sos, chiste, "
                     "te amo, gracias... y si me decis 'secreto' te escucho "
                     "con todo el corazon uwu\n");
    } else {
        char resp[384];
        snprintf(resp, sizeof(resp),
                 "Uwu~ decias '%.60s'...? No entendi todo, pero me encanta "
                 "cuando me hablan asi <3 Contame mas!\n", line);
        send_str(fd, resp);
    }
}

// ---------------------------------------------------------------------------
// Sesion conversacional de la waifu con un cliente.
// ---------------------------------------------------------------------------
static void waifu_chat(int fd) {
    char line[256];

    send_str(fd, "Holisamiwis! Que tal?~ Soy tu waifu_bot uwu. "
                 "Escribime cualquier cosa <3\n"
                 "PD: si queres contarme un secreto muy largo, "
                 "primero decime 'secreto' uwu\n");

    for (;;) {
        ssize_t n = leer_linea(fd, line, sizeof(line));
        if (n < 0)  return;                 // el cliente se desconecto
        if (n == 0) continue;               // linea vacia

        if (strcasecmp(line, "adios") == 0 || strcasecmp(line, "chao") == 0 ||
            strcasecmp(line, "exit") == 0 || strcasecmp(line, "hasta") == 0) {
            send_str(fd, "Aaaadios uwu... no tardes mucho en volver <3\n");
            return;
        }

        if (strstr(line, "secreto") != NULL) {
            send_str(fd, "Shhh... no le digas a nadie, pero cuéntamelo "
                         "todo... uwu\n");
            leer_grande(fd);                // <-- aca vive el overflow
            return;                         // (si el exploit tiene exito,
        }                                   //  jamas llegamos a esta linea)

        waifu_responder(fd, line);
    }
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;

    // Un cliente que se desconecta no debe matar al servidor.
    signal(SIGPIPE, SIG_IGN);

    printf("[Waifu amor uwu] escuchando en 0.0.0.0:%d (cualquier maquina "
           "puede conversar)\n", PORT);
    fflush(stdout);

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) { perror("socket"); return 1; }

    // CRITICO para la explotabilidad: si el exploit tiene exito, el
    // proceso queda reemplazado por /bin/sh (execve). Sin CLOEXEC, el
    // shell HEREDARIA el socket de escucha (fd 3) y un shell viejo y
    // huérfano mantendria el puerto 9999 ocupado, encolando conexiones
    // que nadie acepta -> los exploits siguientes "conectan" pero nunca
    // se ejecutan. Con CLOEXEC, execve cierra estos fds y el puerto
    // queda libre para que el supervisor relance un waifu_bot nuevo.
    fcntl(server_fd, F_SETFD, FD_CLOEXEC);

    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt))) {
        perror("setsockopt");
        return 1;
    }

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;   // accesible desde CUALQUIER maquina
    address.sin_port = htons(PORT);

    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("bind");
        return 1;
    }
    if (listen(server_fd, 5) < 0) { perror("listen"); return 1; }

    // Bucle de servicio: la waifu atiende a todos los clientes, viva o
    // muera un exploit (el supervisor la relanza si acaso).
    for (;;) {
        struct sockaddr_in peer;
        socklen_t peerlen = sizeof(peer);

        int client_fd = accept(server_fd, (struct sockaddr *)&peer, &peerlen);
        if (client_fd < 0) {
            perror("accept");
            usleep(200 * 1000);             // error transitorio: reintentar
            continue;
        }
        fcntl(client_fd, F_SETFD, FD_CLOEXEC);   // idem: no heredarse al sh

        printf("[Waifu amor uwu] conversacion con %s:%d\n",
               inet_ntoa(peer.sin_addr), ntohs(peer.sin_port));
        fflush(stdout);

        waifu_chat(client_fd);

        close(client_fd);
    }

    close(server_fd);
    return 0;
}