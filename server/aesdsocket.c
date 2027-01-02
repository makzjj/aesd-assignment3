/*
 * aesdsocket.c - AESD Assignment 5 part 1
 *
 * Listens on port 9000. Each line received is appended to DATA_FILE, then the
 * whole file is sent back. Run with -d to run as a daemon.
 * SIGINT / SIGTERM: clean up, delete DATA_FILE and exit.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <syslog.h>
#include <unistd.h>

#define PORT       9000
#define BACKLOG    10
#define CHUNK_SIZE 1024
#define DATA_FILE  "/var/tmp/aesdsocketdata"

/* Shared with the signal handler, so they must be volatile sig_atomic_t */
static volatile sig_atomic_t exit_requested = 0;
static volatile sig_atomic_t listen_fd = -1;
static volatile sig_atomic_t client_fd = -1;

/* ---------- STAGE 4: signals ---------- */

/* Do very little here: set a flag and wake up accept() or recv(). */
static void handle_signal(int signo)
{
    (void)signo;
    int saved_errno = errno;

    exit_requested = 1;
    if (listen_fd != -1)
        shutdown(listen_fd, SHUT_RDWR);
    if (client_fd != -1)
        shutdown(client_fd, SHUT_RD);   /* stop receiving, finish sending */

    errno = saved_errno;
}

static int setup_signals(void)
{
    struct sigaction sa;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_signal;
    sigemptyset(&sa.sa_mask);

    if (sigaction(SIGINT, &sa, NULL) == -1 ||
        sigaction(SIGTERM, &sa, NULL) == -1) {
        syslog(LOG_ERR, "sigaction failed: %s", strerror(errno));
        return -1;
    }
    return 0;
}

/* ---------- STAGE 1: open the socket ---------- */

/* socket -> setsockopt -> bind. Returns the descriptor, or -1. */
static int open_server_socket(void)
{
    struct sockaddr_in addr;
    int reuse = 1;
    int fd = socket(AF_INET, SOCK_STREAM, 0);   /* IPv4, TCP */

    if (fd == -1) {
        syslog(LOG_ERR, "socket failed: %s", strerror(errno));
        return -1;
    }

    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) == -1) {
        syslog(LOG_ERR, "setsockopt failed: %s", strerror(errno));
        close(fd);
        return -1;
    }

    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);   /* any address we own */
    addr.sin_port = htons(PORT);                /* network byte order */

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        syslog(LOG_ERR, "bind failed: %s", strerror(errno));
        close(fd);
        return -1;
    }
    return fd;
}

/* ---------- STAGE 2: save a packet ---------- */

static int append_to_file(const char *data, size_t len)
{
    int fd = open(DATA_FILE, O_WRONLY | O_CREAT | O_APPEND, 0644);

    if (fd == -1) {
        syslog(LOG_ERR, "open for append failed: %s", strerror(errno));
        return -1;
    }

    /* write() may write less than we asked, so loop */
    while (len > 0) {
        ssize_t n = write(fd, data, len);
        if (n == -1) {
            if (errno == EINTR)
                continue;
            syslog(LOG_ERR, "write failed: %s", strerror(errno));
            close(fd);
            return -1;
        }
        data += n;
        len -= (size_t)n;
    }
    close(fd);
    return 0;
}

/* ---------- STAGE 3: send the file back ---------- */

static int send_all(int sock, const char *data, size_t len)
{
    while (len > 0) {
        /* MSG_NOSIGNAL: get an error, not SIGPIPE, if the client has gone */
        ssize_t n = send(sock, data, len, MSG_NOSIGNAL);
        if (n == -1) {
            if (errno == EINTR)
                continue;
            syslog(LOG_ERR, "send failed: %s", strerror(errno));
            return -1;
        }
        data += n;
        len -= (size_t)n;
    }
    return 0;
}

/* One small chunk at a time: the file may be bigger than RAM. */
static int send_file(int sock)
{
    char chunk[CHUNK_SIZE];
    int result = 0;
    int fd = open(DATA_FILE, O_RDONLY);

    if (fd == -1) {
        syslog(LOG_ERR, "open for read failed: %s", strerror(errno));
        return -1;
    }

    while (true) {
        ssize_t n = read(fd, chunk, sizeof(chunk));
        if (n == 0)
            break;                              /* end of file */
        if (n == -1) {
            if (errno == EINTR)
                continue;
            syslog(LOG_ERR, "read failed: %s", strerror(errno));
            result = -1;
            break;
        }
        if (send_all(sock, chunk, (size_t)n) == -1) {
            result = -1;
            break;
        }
    }
    close(fd);
    return result;
}

/* ---------- Handle one client until it disconnects ---------- */

static void handle_client(int sock)
{
    char chunk[CHUNK_SIZE];
    char *packet = NULL;                        /* grows until we see '\n' */
    size_t packet_len = 0;

    while (true) {
        ssize_t n = recv(sock, chunk, sizeof(chunk), 0);
        if (n == 0)
            break;                              /* client hung up */
        if (n == -1) {
            if (errno == EINTR)
                continue;
            syslog(LOG_ERR, "recv failed: %s", strerror(errno));
            break;
        }

        /* Add what just arrived to the end of the packet */
        char *bigger = realloc(packet, packet_len + (size_t)n);
        if (bigger == NULL) {
            syslog(LOG_ERR, "out of memory, packet dropped");
            break;                              /* packet is freed below */
        }
        packet = bigger;
        memcpy(packet + packet_len, chunk, (size_t)n);
        packet_len += (size_t)n;

        /* Handle every complete line we now have */
        char *newline;
        while (packet_len > 0 &&
               (newline = memchr(packet, '\n', packet_len)) != NULL) {
            size_t line_len = (size_t)(newline - packet) + 1;

            if (append_to_file(packet, line_len) == -1 ||
                send_file(sock) == -1) {
                free(packet);
                return;
            }
            /* Keep anything that came after the newline */
            packet_len -= line_len;
            memmove(packet, packet + line_len, packet_len);
        }
    }
    free(packet);
}

/* ---------- STAGE 5: run in the background ---------- */

static int become_daemon(void)
{
    pid_t pid = fork();

    if (pid == -1) {
        syslog(LOG_ERR, "fork failed: %s", strerror(errno));
        return -1;
    }
    if (pid > 0)
        _exit(EXIT_SUCCESS);                    /* parent is done */

    /* Only the child gets here */
    if (setsid() == -1 || chdir("/") == -1) {
        syslog(LOG_ERR, "daemon setup failed: %s", strerror(errno));
        return -1;
    }

    int null_fd = open("/dev/null", O_RDWR);
    if (null_fd == -1) {
        syslog(LOG_ERR, "open /dev/null failed: %s", strerror(errno));
        return -1;
    }
    dup2(null_fd, STDIN_FILENO);
    dup2(null_fd, STDOUT_FILENO);
    dup2(null_fd, STDERR_FILENO);
    if (null_fd > STDERR_FILENO)
        close(null_fd);
    return 0;
}

int main(int argc, char *argv[])
{
    bool daemon_mode = false;
    int result = 0;
    int opt;

    while ((opt = getopt(argc, argv, "d")) != -1) {
        if (opt != 'd') {
            fprintf(stderr, "Usage: %s [-d]\n", argv[0]);
            return -1;
        }
        daemon_mode = true;
    }

    openlog("aesdsocket", LOG_PID, LOG_USER);

    if (setup_signals() == -1) {
        closelog();
        return -1;
    }

    listen_fd = open_server_socket();
    if (listen_fd == -1) {
        fprintf(stderr, "Could not open port %d, see syslog\n", PORT);
        closelog();
        return -1;
    }

    /* Fork only after bind() has worked */
    if (daemon_mode && become_daemon() == -1) {
        close(listen_fd);
        closelog();
        return -1;
    }

    if (listen(listen_fd, BACKLOG) == -1) {
        syslog(LOG_ERR, "listen failed: %s", strerror(errno));
        close(listen_fd);
        closelog();
        return -1;
    }

    while (!exit_requested) {
        struct sockaddr_in client_addr;
        socklen_t addr_len = sizeof(client_addr);
        char ip[INET_ADDRSTRLEN];

        /* Waits here until a client connects */
        int fd = accept(listen_fd, (struct sockaddr *)&client_addr, &addr_len);
        if (fd == -1) {
            if (exit_requested)
                break;
            if (errno == EINTR || errno == ECONNABORTED)
                continue;
            syslog(LOG_ERR, "accept failed: %s", strerror(errno));
            result = -1;
            break;
        }
        client_fd = fd;

        inet_ntop(AF_INET, &client_addr.sin_addr, ip, sizeof(ip));
        syslog(LOG_INFO, "Accepted connection from %s", ip);

        if (!exit_requested)
            handle_client(fd);

        client_fd = -1;
        close(fd);
        syslog(LOG_INFO, "Closed connection from %s", ip);
    }

    if (exit_requested)
        syslog(LOG_INFO, "Caught signal, exiting");

    int fd = listen_fd;
    listen_fd = -1;
    close(fd);
    unlink(DATA_FILE);
    closelog();
    return result;
}
