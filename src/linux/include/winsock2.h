#pragma once
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <netdb.h>
#include <unistd.h>
#include <errno.h>
#define u_long lx_u_long
#include <windows.h>
typedef int SOCKET;
typedef struct { int unused; } WSADATA;
#define INVALID_SOCKET (-1)
#define SOCKET_ERROR (-1)
#define SD_SEND SHUT_WR
#ifndef SO_EXCLUSIVEADDRUSE
#define SO_EXCLUSIVEADDRUSE SO_REUSEADDR      /* Windows' way to say what Linux does anyway: nobody else on this port */
#endif
#define closesocket(s) close(s)
#define ioctlsocket(s, what, p) ioctl(s, what, p)
#define WSAStartup(v, d) ((void)(d), 0)
#define WSAGetLastError() errno
#undef WSAEWOULDBLOCK
#define WSAEWOULDBLOCK EAGAIN
int lx_select(fd_set* r, fd_set* w, fd_set* e, struct timeval* tv);
#define select(n, r, w, e, tv) lx_select(r, w, e, tv)
