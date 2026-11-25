#ifndef PICOOS_LIBSSH2_CONFIG_H
#define PICOOS_LIBSSH2_CONFIG_H

/* The lab uses libssh2's callback I/O and never a hosted socket.  Leaving the
 * socket feature probes unset makes session startup accept the supplied dummy
 * descriptor without attempting fcntl/ioctl operations. */
#define HAVE_INTTYPES_H 1
#ifndef _WIN32
#define HAVE_SYS_SELECT_H 1
#define HAVE_SYS_TIME_H 1
#define HAVE_SYS_UIO_H 1
#define HAVE_UNISTD_H 1
#endif

#endif

