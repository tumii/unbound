/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// clang-format off
// <windows.h> must precede <mmsystem.h>/<objbase.h>/<shellapi.h>: they rely on the basic
// Win32 types (HWND, WINAPI, ...) windows.h defines and do not include it
// themselves. clang-format's Google-style include regrouping would otherwise
// alphabetize these back to objbase/shellapi/windows.
#include <windows.h>
#include <mmsystem.h>
#include <objbase.h>
#include <shellapi.h>
// clang-format on

#include <chrono>
#include <vector>

#include "src/unbound/platform/process.hpp"
#include "src/unbound/platform/windows_command_line.hpp"

namespace unbound::platform {

namespace {

std::wstring widen(std::string const& text) {
    if (text.empty()) return {};
    int const length =
        ::MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(length), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(),
                          length);
    return out;
}

std::string narrow(std::wstring const& text) {
    if (text.empty()) return {};
    int const length = ::WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                             nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(length), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(),
                          length, nullptr, nullptr);
    return out;
}

// COM is required for ShellExecuteW's full functionality and must be
// initialised once per thread; a magic static gives the process-wide once
// this process only ever calls it from. RPC_E_CHANGED_MODE means some other
// caller already initialised COM in a different concurrency mode, which is
// not a failure openUrl needs to act on.
void ensureComInitialized() {
    [[maybe_unused]] static bool const k_initialized = [] {
        HRESULT const hr =
            ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        return SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE;
    }();
}

}  // namespace

std::string executablePath() {
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;) {
        DWORD const length =
            ::GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) return {};
        if (length < buffer.size()) return narrow(std::wstring(buffer.data(), length));
        if (buffer.size() >= 32768) return {};
        buffer.resize(buffer.size() * 2);
    }
}

std::optional<std::uint64_t> spawnSelf(std::string const& exe_path,
                                       std::vector<std::string> const& args) {
    std::wstring cmd = widen(windowsCommandLine(exe_path, args));
    std::wstring const exe = widen(exe_path);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    BOOL const ok =
        ::CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE,
                         CREATE_NEW_CONSOLE | CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &si, &pi);
    if (!ok) return std::nullopt;
    ::CloseHandle(pi.hThread);
    ::CloseHandle(pi.hProcess);
    return static_cast<std::uint64_t>(pi.dwProcessId);
}

/// \brief Runs the child and waits for it; see the header.
/// \detail CreateProcessW without console flags (the child shares this console), then
///   WaitForSingleObject up to `timeout`; on timeout TerminateProcess and a final wait.
std::optional<int> runAndWait(std::string const& exe_path, std::vector<std::string> const& args,
                              std::chrono::milliseconds timeout) {
    std::wstring cmd = widen(windowsCommandLine(exe_path, args));
    std::wstring const exe = widen(exe_path);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!::CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr,
                          &si, &pi)) {
        return std::nullopt;
    }
    ::CloseHandle(pi.hThread);
    std::optional<int> result;
    DWORD const wait = ::WaitForSingleObject(pi.hProcess, static_cast<DWORD>(timeout.count()));
    if (wait == WAIT_OBJECT_0) {
        DWORD code = 0;
        if (::GetExitCodeProcess(pi.hProcess, &code)) result = static_cast<int>(code);
    } else {
        ::TerminateProcess(pi.hProcess, 1);
        ::WaitForSingleObject(pi.hProcess, INFINITE);
    }
    ::CloseHandle(pi.hProcess);
    return result;
}

TrackedChild::TrackedChild(std::uint64_t pid, void* handle)
    : m_pid(pid), m_handle(handle), m_done(false) {}

TrackedChild::TrackedChild(TrackedChild&& other) noexcept
    : m_pid(other.m_pid), m_handle(other.m_handle), m_done(other.m_done) {
    other.m_handle = nullptr;
    other.m_done = true;
}

std::uint64_t TrackedChild::pid() const { return m_pid; }

TrackedChild& TrackedChild::operator=(TrackedChild&& other) noexcept {
    if (this == &other) return *this;
    if (m_handle != nullptr) ::CloseHandle(static_cast<HANDLE>(m_handle));
    m_pid = other.m_pid;
    m_handle = other.m_handle;
    m_done = other.m_done;
    other.m_handle = nullptr;
    other.m_done = true;
    return *this;
}

TrackedChild::~TrackedChild() {
    if (m_handle != nullptr) ::CloseHandle(static_cast<HANDLE>(m_handle));
}

bool TrackedChild::running() {
    if (m_done || m_handle == nullptr) return false;
    if (::WaitForSingleObject(static_cast<HANDLE>(m_handle), 0) == WAIT_TIMEOUT) return true;
    m_done = true;
    return false;
}

void TrackedChild::terminate() {
    if (!running()) return;
    ::TerminateProcess(static_cast<HANDLE>(m_handle), 1);
}

void TrackedChild::kill() {
    if (!running()) return;
    ::TerminateProcess(static_cast<HANDLE>(m_handle), 1);
    ::WaitForSingleObject(static_cast<HANDLE>(m_handle), INFINITE);
    m_done = true;
}

std::optional<TrackedChild> spawnTracked(std::string const& exe_path,
                                         std::vector<std::string> const& args) {
    std::wstring cmd = widen(windowsCommandLine(exe_path, args));
    std::wstring const exe = widen(exe_path);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    BOOL const ok =
        ::CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE,
                         CREATE_NEW_CONSOLE | CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &si, &pi);
    if (!ok) return std::nullopt;
    ::CloseHandle(pi.hThread);
    return TrackedChild(static_cast<std::uint64_t>(pi.dwProcessId), pi.hProcess);
}

void openUrl(std::string const& url) {
    ensureComInitialized();
    (void)::ShellExecuteW(nullptr, L"open", widen(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

TimerResolutionRequest::TimerResolutionRequest()
    : m_raised(::timeBeginPeriod(1) == TIMERR_NOERROR) {}

TimerResolutionRequest::~TimerResolutionRequest() {
    if (m_raised) (void)::timeEndPeriod(1);
}

}  // namespace unbound::platform
