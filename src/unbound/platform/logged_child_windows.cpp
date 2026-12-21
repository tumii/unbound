/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <windows.h>

#include "src/unbound/platform/logged_child.hpp"
#include "src/unbound/platform/windows_command_line.hpp"

namespace unbound::platform {

namespace {

/// \brief The UTF-16 form of the UTF-8 `text`; empty for empty text.
std::wstring widen(std::string const& text) {
    if (text.empty()) return {};
    int const length =
        ::MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(length), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(),
                          length);
    return out;
}

/// \brief Runs CreateProcessW for `exe_path` with stdout and stderr on `log`, which is the only
///   handle the child inherits; fills `process` and returns true on success.
/// \pre `log` is a valid inheritable handle.
/// \detail The application name is null when `exe_path` has neither '/' nor '\', so
///   CreateProcessW searches for it; stdin is this process's standard input handle value, or
///   null when there is none.
bool createLogged(std::string const& exe_path, std::vector<std::string> const& args, HANDLE log,
                  PROCESS_INFORMATION& process) {
    SIZE_T size = 0;
    ::InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<unsigned char> storage(size);
    auto* const attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!::InitializeProcThreadAttributeList(attributes, 1, 0, &size)) return false;

    bool started = false;
    if (::UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &log,
                                    sizeof(log), nullptr, nullptr)) {
        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof(si);
        si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        HANDLE const input = ::GetStdHandle(STD_INPUT_HANDLE);
        si.StartupInfo.hStdInput = input == INVALID_HANDLE_VALUE ? nullptr : input;
        si.StartupInfo.hStdOutput = log;
        si.StartupInfo.hStdError = log;
        si.lpAttributeList = attributes;

        std::wstring cmd = widen(windowsCommandLine(exe_path, args));
        std::wstring const exe = widen(exe_path);
        bool const search = exe_path.find_first_of("/\\") == std::string::npos;
        started = ::CreateProcessW(search ? nullptr : exe.c_str(), cmd.data(), nullptr, nullptr,
                                   TRUE, EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW, nullptr,
                                   nullptr, &si.StartupInfo, &process) != 0;
    }
    ::DeleteProcThreadAttributeList(attributes);
    return started;
}

}  // namespace

LoggedChild::LoggedChild(std::uint64_t pid, void* handle)
    : m_pid(pid), m_handle(handle), m_done(false) {}

LoggedChild::LoggedChild(LoggedChild&& other) noexcept
    : m_pid(other.m_pid),
      m_handle(other.m_handle),
      m_done(other.m_done),
      m_exit_code(other.m_exit_code) {
    other.m_handle = nullptr;
    other.m_done = true;
    other.m_exit_code.reset();
}

LoggedChild& LoggedChild::operator=(LoggedChild&& other) noexcept {
    if (this == &other) return *this;
    if (m_handle != nullptr) ::CloseHandle(static_cast<HANDLE>(m_handle));
    m_pid = other.m_pid;
    m_handle = other.m_handle;
    m_done = other.m_done;
    m_exit_code = other.m_exit_code;
    other.m_handle = nullptr;
    other.m_done = true;
    other.m_exit_code.reset();
    return *this;
}

LoggedChild::~LoggedChild() {
    if (m_handle != nullptr) ::CloseHandle(static_cast<HANDLE>(m_handle));
}

bool LoggedChild::running() {
    if (m_done || m_handle == nullptr) return false;
    if (::WaitForSingleObject(static_cast<HANDLE>(m_handle), 0) == WAIT_TIMEOUT) return true;
    m_done = true;
    DWORD code = 0;
    if (::GetExitCodeProcess(static_cast<HANDLE>(m_handle), &code)) {
        m_exit_code = static_cast<int>(code);
    }
    return false;
}

std::optional<int> LoggedChild::exitCode() const { return m_exit_code; }

void LoggedChild::kill() {
    if (!running()) return;
    ::TerminateProcess(static_cast<HANDLE>(m_handle), 1);
    ::WaitForSingleObject(static_cast<HANDLE>(m_handle), INFINITE);
    m_done = true;
    DWORD code = 0;
    if (::GetExitCodeProcess(static_cast<HANDLE>(m_handle), &code)) {
        m_exit_code = static_cast<int>(code);
    }
}

std::optional<LoggedChild> spawnLogged(std::string const& exe_path,
                                       std::vector<std::string> const& args,
                                       std::string const& log_path) {
    SECURITY_ATTRIBUTES inheritable{};
    inheritable.nLength = sizeof(inheritable);
    inheritable.bInheritHandle = TRUE;
    HANDLE const log = ::CreateFileW(widen(log_path).c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                     &inheritable, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (log == INVALID_HANDLE_VALUE) return std::nullopt;

    PROCESS_INFORMATION process{};
    bool const started = createLogged(exe_path, args, log, process);
    ::CloseHandle(log);
    if (!started) return std::nullopt;
    ::CloseHandle(process.hThread);
    return LoggedChild(static_cast<std::uint64_t>(process.dwProcessId), process.hProcess);
}

}  // namespace unbound::platform
