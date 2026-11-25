#include <errno.h>
#include <stddef.h>
#include <sys/select.h>
#include <sys/socket.h>

/* libssh2 retains hosted default I/O callbacks in session.c even when the
 * caller replaces them.  These fail-closed stubs satisfy those unreachable
 * defaults; the physical proof verifies that all traffic uses CalcTcpStream. */
ssize_t send(int socket, const void* buffer, size_t length, int flags) {
    (void)socket;
    (void)buffer;
    (void)length;
    (void)flags;
    errno = ENOTSUP;
    return -1;
}

ssize_t recv(int socket, void* buffer, size_t length, int flags) {
    (void)socket;
    (void)buffer;
    (void)length;
    (void)flags;
    errno = ENOTSUP;
    return -1;
}

int shutdown(int socket, int how) {
    (void)socket;
    (void)how;
    errno = ENOTSUP;
    return -1;
}

int select(int count, fd_set* read_set, fd_set* write_set, fd_set* error_set,
           struct timeval* timeout) {
    (void)count;
    (void)read_set;
    (void)write_set;
    (void)error_set;
    (void)timeout;
    errno = ENOTSUP;
    return -1;
}

