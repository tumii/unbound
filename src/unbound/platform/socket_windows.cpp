// WIN32_LEAN_AND_MEAN (from :socket_types' defines) keeps <windows.h> from
// pulling in the legacy <winsock.h> that would otherwise clash with
// <winsock2.h>, so the two may appear in either order; <windows.h> is needed
// here for FormatMessageA/LocalFree.
#include <windows.h>
#include <winsock2.h>

#include <algorithm>
#include <cstdint>

#include "src/unbound/platform/socket.hpp"

namespace unbound::platform {

void initSockets() {
    [[maybe_unused]] static bool const k_started = [] {
        WSADATA data;
        ::WSAStartup(MAKEWORD(2, 2), &data);
        return true;
    }();
    // No WSACleanup: the stack is torn down when the process exits, and a
    // WSACleanup racing a live socket in another thread is a worse bug than
    // leaking a refcount at exit.
}

void closeSocket(SocketHandle socket) {
    if (isValidSocket(socket)) ::closesocket(static_cast<SOCKET>(socket));
}

bool setNonBlocking(SocketHandle socket) {
    u_long mode = 1;
    return ::ioctlsocket(static_cast<SOCKET>(socket), FIONBIO, &mode) == 0;
}

bool setReceiveTimeout(SocketHandle socket, std::chrono::milliseconds timeout) {
    DWORD const ms = static_cast<DWORD>(
        std::clamp<std::int64_t>(timeout.count(), 0, static_cast<std::int64_t>(MAXDWORD)));
    return ::setsockopt(static_cast<SOCKET>(socket), SOL_SOCKET, SO_RCVTIMEO, sendBuffer(&ms),
                        static_cast<SocketLen>(sizeof(ms))) == 0;
}

SocketError lastSocketError() {
    switch (::WSAGetLastError()) {
        case 0:
            return SocketError::k_none;
        case WSAEWOULDBLOCK:
            return SocketError::k_would_block;
        case WSAEINTR:
            return SocketError::k_interrupted;
        case WSAEINPROGRESS:
        case WSAEALREADY:
            return SocketError::k_in_progress;
        case WSAENOTCONN:
            return SocketError::k_not_connected;
        default:
            return SocketError::k_other;
    }
}

std::string lastSocketErrorText() {
    int const code = ::WSAGetLastError();
    char* buffer = nullptr;
    DWORD const length = ::FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, static_cast<DWORD>(code), 0, reinterpret_cast<char*>(&buffer), 0, nullptr);
    if (length == 0 || buffer == nullptr) return "socket error " + std::to_string(code);
    std::string text(buffer, length);
    ::LocalFree(buffer);
    while (!text.empty() && (text.back() == '\r' || text.back() == '\n' || text.back() == ' ')) {
        text.pop_back();
    }
    return text;
}

}  // namespace unbound::platform
