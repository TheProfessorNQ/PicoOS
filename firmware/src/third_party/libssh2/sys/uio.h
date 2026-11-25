#ifndef PICOOS_LIBSSH2_UIO_COMPAT_H
#define PICOOS_LIBSSH2_UIO_COMPAT_H

#include <stddef.h>

struct iovec {
    void* iov_base;
    size_t iov_len;
};

#endif

