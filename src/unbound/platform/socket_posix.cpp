#include <fcntl.h>
#include <sys/time.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

#include "src/unbound/platform/socket.hpp"

namespace unbound::platform {

void initSockets() {}  // POSIX sockets need no process-wide startup.

void closeSocket(SocketHandle socket) {
    if (isValidSocket(socket)) ::close(socket);
}

bool setNonBlocking(SocketHandle socket) {
    int const flags = ::fcntl(socket, F_GETFL, 0);
    return flags >= 0 && ::fcntl(socket, F_SETFL, flags | O_NONBLOCK) >= 0;
}

bool setReceiveTimeout(SocketHandle socket, std::chrono::milliseconds timeout) {
    timeval value{};
    value.tv_sec = static_cast<decltype(value.tv_sec)>(timeout.count() / 1000);
    value.tv_usec = static_cast<decltype(value.tv_usec)>((timeout.count() % 1000) * 1000);
    return ::setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, &value, sizeof(value)) == 0;
}

SocketError lastSocketError() {
    switch (errno) {
        case 0:
            return SocketError::k_none;
#if EWOULDBLOCK != EAGAIN
        case EWOULDBLOCK:
#endif
        case EAGAIN:
            return SocketError::k_would_block;
        case EINTR:
            return SocketError::k_interrupted;
        case EINPROGRESS:
        case EALREADY:
            return SocketError::k_in_progress;
        case ENOTCONN:
            return SocketError::k_not_connected;
        default:
            return SocketError::k_other;
    }
}

std::string lastSocketErrorText() { return std::strerror(errno); }

}  // namespace unbound::platform
