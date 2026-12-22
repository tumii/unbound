/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// ISSUE 26-12-22-20 The Windows half of the map editor's bake has never been built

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

/// \brief Runs CreateProcessW for `exe_path` with stdin on `input` and stdout and stderr on
///   `log`, the only two handles the child inherits; fills `process` and returns true on success.
/// \pre `input` and `log` are two distinct valid inheritable handles.
/// \detail The application name is null when `exe_path` has neither '/' nor '\', so
///   CreateProcessW searches for it.
bool createLogged(std::string const& exe_path, std::vector<std::string> const& args, HANDLE input,
                  HANDLE log, PROCESS_INFORMATION& process) {
    SIZE_T size = 0;
    ::InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<unsigned char> storage(size);
    auto* const attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!::InitializeProcThreadAttributeList(attributes, 1, 0, &size)) return false;

    bool started = false;
    HANDLE inherited[] = {input, log};
    if (::UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited,
                                    sizeof(inherited), nullptr, nullptr)) {
        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof(si);
        si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        si.StartupInfo.hStdInput = input;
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

    HANDLE const input = ::CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                       &inheritable, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (input == INVALID_HANDLE_VALUE) {
        ::CloseHandle(log);
        return std::nullopt;
    }

    PROCESS_INFORMATION process{};
    bool const started = createLogged(exe_path, args, input, log, process);
    ::CloseHandle(input);
    ::CloseHandle(log);
    if (!started) return std::nullopt;
    ::CloseHandle(process.hThread);
    return LoggedChild(static_cast<std::uint64_t>(process.dwProcessId), process.hProcess);
}

}  // namespace unbound::platform
