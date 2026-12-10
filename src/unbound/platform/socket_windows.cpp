/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// socket_os.hpp first: it sets NOMINMAX and WIN32_LEAN_AND_MEAN before any
// Windows header, and WIN32_LEAN_AND_MEAN keeps <windows.h> from pulling in the
// legacy <winsock.h> that would clash with <winsock2.h>.
#include "src/unbound/platform/socket_os.hpp"

// <windows.h> is needed here for FormatMessageA/LocalFree.
#include <windows.h>

// These three need <winsock2.h> already included (a separate include block so
// clang-format's alphabetical sort never hoists them above it).
#include <iphlpapi.h>
#include <mstcpip.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/platform/socket.hpp"

// Not every SDK/header combination exposes SIO_UDP_CONNRESET (a clang-cl build on the Windows
// tester's machine did not); the value is fixed by the Winsock ABI.
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif

namespace unbound::platform {

void initSockets() {
    [[maybe_unused]] static bool const k_started = [] {
        WSADATA data;
        ::WSAStartup(MAKEWORD(2, 2), &data);
        return true;
    }();
}

namespace {

SocketHandle openSocketNoInherit(int type, int protocol) {
    return static_cast<SocketHandle>(::WSASocketW(
        AF_INET, type, protocol, nullptr, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT));
}

}  // namespace

SocketHandle openTcpSocketNoInherit() { return openSocketNoInherit(SOCK_STREAM, IPPROTO_TCP); }

SocketHandle openUdpSocketNoInherit() { return openSocketNoInherit(SOCK_DGRAM, IPPROTO_UDP); }

SocketHandle acceptNoInherit(SocketHandle socket) {
    SOCKET const accepted = ::accept(static_cast<SOCKET>(socket), nullptr, nullptr);
    if (accepted == INVALID_SOCKET) return k_invalid_socket;
    if (::SetHandleInformation(reinterpret_cast<HANDLE>(accepted), HANDLE_FLAG_INHERIT, 0) == 0) {
        ::closesocket(accepted);
        ::WSASetLastError(static_cast<int>(::GetLastError()));
        return k_invalid_socket;
    }
    return static_cast<SocketHandle>(accepted);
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

SocketBufferSizes requestSocketBuffers(SocketHandle socket, SocketBufferSizes requested) {
    auto const apply = [socket](int option, int bytes) {
        auto const handle = static_cast<SOCKET>(socket);
        if (bytes > 0) {
            (void)::setsockopt(handle, SOL_SOCKET, option, sendBuffer(&bytes),
                               static_cast<SocketLen>(sizeof(bytes)));
        }
        int granted = 0;
        auto len = static_cast<SocketLen>(sizeof(granted));
        if (::getsockopt(handle, SOL_SOCKET, option, recvBuffer(&granted), &len) != 0) return 0;
        return granted;
    };
    return SocketBufferSizes{.send_bytes = apply(SO_SNDBUF, requested.send_bytes),
                             .receive_bytes = apply(SO_RCVBUF, requested.receive_bytes)};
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
        case WSAECONNRESET:
        case WSAENETRESET:
            return SocketError::k_connection_reset;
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

bool disableUdpConnectionReset(SocketHandle socket) {
    BOOL enable = FALSE;
    DWORD bytes_returned = 0;
    return ::WSAIoctl(static_cast<SOCKET>(socket), SIO_UDP_CONNRESET, &enable, sizeof(enable),
                      nullptr, 0, &bytes_returned, nullptr, nullptr) == 0;
}

std::vector<std::string> localIpv4Addresses() {
    std::vector<std::string> addresses;
    ULONG const flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG buffer_size = 0;
    if (::GetAdaptersAddresses(AF_INET, flags, nullptr, nullptr, &buffer_size) !=
        ERROR_BUFFER_OVERFLOW) {
        return addresses;
    }
    // std::max_align_t-sized units, not std::byte: IP_ADAPTER_ADDRESSES has pointer/ULONGLONG
    // members, and a std::byte buffer gives no alignment guarantee for the reinterpret_cast below.
    std::vector<std::max_align_t> buffer((buffer_size + sizeof(std::max_align_t) - 1) /
                                         sizeof(std::max_align_t));
    auto* first_adapter = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
    if (::GetAdaptersAddresses(AF_INET, flags, nullptr, first_adapter, &buffer_size) != NO_ERROR) {
        return addresses;
    }
    for (IP_ADAPTER_ADDRESSES* adapter = first_adapter; adapter != nullptr;
         adapter = adapter->Next) {
        if (adapter->OperStatus != IfOperStatusUp) continue;
        if (adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        for (IP_ADAPTER_UNICAST_ADDRESS* unicast = adapter->FirstUnicastAddress; unicast != nullptr;
             unicast = unicast->Next) {
            sockaddr const* raw_address = unicast->Address.lpSockaddr;
            if (raw_address == nullptr || raw_address->sa_family != AF_INET) continue;
            auto const* address = reinterpret_cast<sockaddr_in const*>(raw_address);
            char text[INET_ADDRSTRLEN] = {};
            if (::inet_ntop(AF_INET, &address->sin_addr, text, sizeof(text)) == nullptr) continue;
            std::string const dotted_quad(text);
            if (dotted_quad.rfind("169.254.", 0) == 0) continue;
            addresses.push_back(dotted_quad);
        }
    }
    return addresses;
}

}  // namespace unbound::platform
