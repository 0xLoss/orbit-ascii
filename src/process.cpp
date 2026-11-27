#include "process.hpp"

#include <cerrno>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace orbit {

#ifdef _WIN32
namespace {
struct Handle {
    HANDLE value{};
    ~Handle() {
        if (value && value != INVALID_HANDLE_VALUE)
            CloseHandle(value);
    }
    Handle() = default;
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
};

void check(BOOL ok) {
    if (!ok)
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category());
}

std::wstring quote(const std::wstring& s) {
    std::wstring out = L"\"";
    std::size_t slashes = 0;
    for (wchar_t c : s) {
        if (c == L'\\') {
            ++slashes;
            continue;
        }
        out.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        slashes = 0;
        out += c;
    }
    out.append(slashes * 2, L'\\');
    out += L'"';
    return out;
}
}

struct Process::Native {
    Handle pipe, process;
    bool running{};
};

Process::Process(const fs::path& program, const std::vector<fs::path>& args)
    : native_(std::make_unique<Native>()) {
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    Handle writer, null;
    check(CreatePipe(&native_->pipe.value, &writer.value, &sa, 0));
    check(SetHandleInformation(native_->pipe.value, HANDLE_FLAG_INHERIT, 0));
    null.value = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                             OPEN_EXISTING, 0, nullptr);
    check(null.value != INVALID_HANDLE_VALUE);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = writer.value;
    si.hStdInput = null.value;
    si.hStdError = null.value;
    PROCESS_INFORMATION info{};
    auto cmd = quote(program.native());
    for (const auto& arg : args) {
        cmd += L' ';
        cmd += quote(arg.native());
    }
    check(CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si,
                         &info));
    CloseHandle(info.hThread);
    native_->process.value = info.hProcess;
    native_->running = true;
}

std::size_t Process::read(std::span<char> buffer) {
    DWORD got = 0;
    return ReadFile(native_->pipe.value, buffer.data(), static_cast<DWORD>(buffer.size()), &got, nullptr)
               ? got
               : 0;
}
void Process::terminate() {
    if (native_->running)
        TerminateProcess(native_->process.value, 1);
}
int Process::wait() {
    if (native_->running) {
        WaitForSingleObject(native_->process.value, INFINITE);
        DWORD code = 1;
        GetExitCodeProcess(native_->process.value, &code);
        status_ = static_cast<int>(code);
        native_->running = false;
    }
    return status_;
}

#else
namespace {
void check(int error) {
    if (error)
        throw std::system_error(error, std::generic_category());
}
struct Pipe {
    int fd[2]{-1, -1};
    ~Pipe() {
        for (int n : fd)
            if (n >= 0)
                close(n);
    }
};
struct Actions {
    posix_spawn_file_actions_t value;
    Actions() { check(posix_spawn_file_actions_init(&value)); }
    ~Actions() { posix_spawn_file_actions_destroy(&value); }
};
}

struct Process::Native {
    int pipe{-1};
    pid_t pid{-1};
    ~Native() {
        if (pipe >= 0)
            close(pipe);
    }
};

Process::Process(const fs::path& program, const std::vector<fs::path>& args)
    : native_(std::make_unique<Native>()) {
    std::vector<char*> argv{const_cast<char*>(program.c_str())};
    for (const auto& arg : args)
        argv.push_back(const_cast<char*>(arg.c_str()));
    argv.push_back(nullptr);
    Pipe p;
    if (pipe(p.fd) < 0)
        check(errno);
    if (fcntl(p.fd[0], F_SETFD, FD_CLOEXEC) < 0 || fcntl(p.fd[1], F_SETFD, FD_CLOEXEC) < 0)
        check(errno);
    Actions actions;
    check(posix_spawn_file_actions_adddup2(&actions.value, p.fd[1], STDOUT_FILENO));
    check(posix_spawn_file_actions_addclose(&actions.value, p.fd[0]));
    check(posix_spawn_file_actions_addclose(&actions.value, p.fd[1]));
    check(posix_spawn_file_actions_addopen(&actions.value, STDIN_FILENO, "/dev/null", O_RDONLY, 0));
    check(posix_spawn_file_actions_addopen(&actions.value, STDERR_FILENO, "/dev/null", O_WRONLY, 0));
    pid_t pid{};
    check(posix_spawnp(&pid, program.c_str(), &actions.value, nullptr, argv.data(), environ));
    native_->pid = pid;
    native_->pipe = p.fd[0];
    p.fd[0] = -1;
}

std::size_t Process::read(std::span<char> buffer) {
    ssize_t n;
    do {
        n = ::read(native_->pipe, buffer.data(), buffer.size());
    } while (n < 0 && errno == EINTR);
    return n > 0 ? static_cast<std::size_t>(n) : 0;
}
void Process::terminate() {
    if (native_->pid > 0)
        kill(native_->pid, SIGKILL);
}
int Process::wait() {
    if (native_->pid > 0) {
        int code{};
        pid_t n;
        do {
            n = waitpid(native_->pid, &code, 0);
        } while (n < 0 && errno == EINTR);
        status_ = (n > 0 && WIFEXITED(code)) ? WEXITSTATUS(code) : -1;
        native_->pid = -1;
    }
    return status_;
}
#endif

Process::~Process() {
    terminate();
    wait();
}

}
