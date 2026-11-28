
#pragma once

// Cross-platform networking header

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>

using socket_t = SOCKET;

const socket_t INVALID_SOCKET_VALUE = INVALID_SOCKET;

inline bool net_init()
{
    WSADATA data;
    return WSAStartup(MAKEWORD(2, 2), &data) == 0;
}

inline void net_cleanup()
{
    WSACleanup();
}

inline void close_socket(socket_t s)
{
    closesocket(s);
}

inline void shutdown_socket(socket_t s)
{
    shutdown(s, SD_BOTH);
}

inline int socket_recv(socket_t s, char* buffer, int length)
{
    return recv(s, buffer, length, 0);
}

inline int socket_send(socket_t s, const char* buffer, int length)
{
    return send(s, buffer, length, 0);
}

inline int socket_select_read(
    fd_set* readfds,
    socket_t max_socket,
    timeval* timeout)
{
    (void)max_socket;
    return select(0, readfds, nullptr, nullptr, timeout);
}

#else

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>

using socket_t = int;

const socket_t INVALID_SOCKET_VALUE = -1;

inline bool net_init()
{
    return true;
}

inline void net_cleanup()
{
}

inline void close_socket(socket_t s)
{
    close(s);
}

inline void shutdown_socket(socket_t s)
{
    shutdown(s, SHUT_RDWR);
}

inline int socket_recv(socket_t s, char* buffer, int length)
{
    return static_cast<int>(recv(s, buffer, length, 0));
}

inline int socket_send(socket_t s, const char* buffer, int length)
{
    return static_cast<int>(send(s, buffer, length, 0));
}

inline int socket_select_read(
    fd_set* readfds,
    socket_t max_socket,
    timeval* timeout)
{
    return select(max_socket + 1, readfds, nullptr, nullptr, timeout);
}

#endif
