#ifndef PICOOS_LIBSSH2_SOCKET_COMPAT_H
#define PICOOS_LIBSSH2_SOCKET_COMPAT_H

#include <stddef.h>
#include <sys/select.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned int socklen_t;

struct sockaddr {
    unsigned short sa_family;
    char sa_data[14];
};

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
#ifndef SHUT_RDWR
#define SHUT_RDWR 2
#endif

ssize_t send(int socket, const void* buffer, size_t length, int flags);
ssize_t recv(int socket, void* buffer, size_t length, int flags);
int shutdown(int socket, int how);

#ifdef __cplusplus
}
#endif

#endif

