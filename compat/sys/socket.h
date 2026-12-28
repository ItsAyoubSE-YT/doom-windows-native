/* Winsock shim for <sys/socket.h> (only i_net.c includes this) */
#ifndef DOOM_COMPAT_SYS_SOCKET_H
#define DOOM_COMPAT_SYS_SOCKET_H
#include <winsock2.h>
#define socket(a, b, c) doom_socket(a, b, c)
#define ioctl(a, b, c)  doom_ioctl(a, b, c)
#ifndef EWOULDBLOCK
#define EWOULDBLOCK WSAEWOULDBLOCK
#endif
#define errno       WSAGetLastError()
#define strerror(e) doom_wsa_strerror(e)
#endif
