#include "terminal.hpp"

#include <array>
#include <charconv>
#include <csignal>
#include <iostream>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace orbit {
namespace {
void number(std::string& s, int n) {
    char buf[16];
    const auto end = std::to_chars(buf, buf + sizeof(buf), n).ptr;
    s.append(buf, end);
}
void cursor(std::string& s, int x, int y) {
    s += "\x1b[";
    number(s, y + 1);
    s += ';';
    number(s, x + 1);
    s += 'H';
}
void trueColor(std::string& s, std::string_view prefix, Color c) {
    s += prefix;
    number(s, c.r);
    s += ';';
    number(s, c.g);
    s += ';';
    number(s, c.b);
    s += 'm';
}
void utf8(std::string& s, char32_t c) {
    if (c < 128) {
        s += char(c);
        return;
    }
    if (c < 2048)
        s += char(0xc0 | (c >> 6));
    else {
        if (c < 65536)
            s += char(0xe0 | (c >> 12));
        else {
            s += char(0xf0 | (c >> 18));
            s += char(0x80 | ((c >> 12) & 63));
        }
        s += char(0x80 | ((c >> 6) & 63));
    }
    s += char(0x80 | (c & 63));
}
#ifndef _WIN32
volatile std::sig_atomic_t interrupted = 0;
void interrupt(int) {
    interrupted = 1;
}
int nextByte(int timeout) {
    pollfd fd{STDIN_FILENO, POLLIN, 0};
    if (poll(&fd, 1, timeout) <= 0)
        return -1;
    unsigned char c{};
    return ::read(STDIN_FILENO, &c, 1) == 1 ? c : 3;
}
#endif
}

struct Terminal::Native {
#ifdef _WIN32
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE), out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD inputMode{}, outputMode{}, raw{};
    UINT codepage{};
#else
    termios saved{}, raw{};
    struct sigaction oldInt{}, oldTerm{};
#endif
};

Terminal::Terminal() : native_(std::make_unique<Native>()) {
    auto& n = *native_;
#ifdef _WIN32
    if (!GetConsoleMode(n.in, &n.inputMode) || !GetConsoleMode(n.out, &n.outputMode) ||
        !SetConsoleMode(n.out, n.outputMode | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING))
        throw std::runtime_error("Open ORBIT in Windows Terminal or a console with ANSI support.");
    n.codepage = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);
    n.raw = (n.inputMode | ENABLE_EXTENDED_FLAGS) &
            ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT | ENABLE_PROCESSED_INPUT | ENABLE_QUICK_EDIT_MODE |
              ENABLE_VIRTUAL_TERMINAL_INPUT);
    SetConsoleMode(n.in, n.raw);
#else
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO) || tcgetattr(STDIN_FILENO, &n.saved) != 0)
        throw std::runtime_error("Open ORBIT in an interactive terminal.");
    n.raw = n.saved;
    n.raw.c_lflag &= ~(ICANON | ECHO | ISIG);
    n.raw.c_iflag &= ~IXON;
    n.raw.c_cc[VMIN] = 1;
    n.raw.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &n.raw) != 0)
        throw std::runtime_error("Cannot configure terminal input.");
    struct sigaction action{};
    action.sa_handler = interrupt;
    sigemptyset(&action.sa_mask);
    sigaction(SIGINT, &action, &n.oldInt);
    sigaction(SIGTERM, &action, &n.oldTerm);
#endif
    write("\x1b[?1049h\x1b[?25l\x1b[?7l\x1b[0;40m\x1b[2J\x1b[H");
}

Terminal::~Terminal() {
    write("\x1b[0m\x1b[?7h\x1b[?25h\x1b[?1049l");
    auto& n = *native_;
#ifdef _WIN32
    SetConsoleMode(n.in, n.inputMode);
    SetConsoleMode(n.out, n.outputMode);
    SetConsoleOutputCP(n.codepage);
#else
    tcsetattr(STDIN_FILENO, TCSANOW, &n.saved);
    sigaction(SIGINT, &n.oldInt, nullptr);
    sigaction(SIGTERM, &n.oldTerm, nullptr);
#endif
}

void Terminal::write(std::string_view data) const {
    while (!data.empty()) {
#ifdef _WIN32
        DWORD n{};
        if (!WriteFile(native_->out, data.data(), static_cast<DWORD>(data.size()), &n, nullptr) || !n)
            return;
#else
        const auto n = ::write(STDOUT_FILENO, data.data(), data.size());
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return;
#endif
        data.remove_prefix(static_cast<std::size_t>(n));
    }
}

View Terminal::view() const {
    View v{{80, 24}, 2.f};
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info{};
    if (GetConsoleScreenBufferInfo(native_->out, &info))
        v.size = {info.srWindow.Right - info.srWindow.Left + 1, info.srWindow.Bottom - info.srWindow.Top + 1};
    CONSOLE_FONT_INFOEX font{};
    font.cbSize = sizeof(font);
    if (GetCurrentConsoleFontEx(native_->out, FALSE, &font) && font.dwFontSize.X && font.dwFontSize.Y)
        v.aspect = float(font.dwFontSize.Y) / font.dwFontSize.X;
#else
    winsize ws{};
    if (!ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) && ws.ws_col && ws.ws_row) {
        v.size = {ws.ws_col, ws.ws_row};
        if (ws.ws_xpixel && ws.ws_ypixel)
            v.aspect = float(ws.ws_ypixel) * ws.ws_col / (float(ws.ws_xpixel) * ws.ws_row);
    }
#endif
    v.size.w = std::clamp(v.size.w, 1, 640);
    v.size.h = std::clamp(v.size.h, 1, 320);
    v.aspect = std::clamp(v.aspect, 1.f, 3.f);
    return v;
}

int Terminal::key() {
#ifdef _WIN32
    INPUT_RECORD r{};
    DWORD count{};
    while (GetNumberOfConsoleInputEvents(native_->in, &count) && count &&
           ReadConsoleInputW(native_->in, &r, 1, &count)) {
        if (r.EventType != KEY_EVENT || !r.Event.KeyEvent.bKeyDown)
            continue;
        const auto& k = r.Event.KeyEvent;
        switch (k.wVirtualKeyCode) {
        case VK_UP:
            return up;
        case VK_DOWN:
            return down;
        case VK_LEFT:
            return left;
        case VK_RIGHT:
            return right;
        case VK_ESCAPE:
            return escape;
        case VK_RETURN:
            return enter;
        default:
            break;
        }
        if (k.uChar.UnicodeChar == 3)
            return quit;
        if (k.uChar.UnicodeChar)
            return k.uChar.UnicodeChar;
    }
#else
    if (interrupted)
        return quit;
    int c = nextByte(0);
    if (c == 3 || c == 4)
        return quit;
    if (c == '\n' || c == '\r')
        return enter;
    if (c == escape) {
        const int lead = nextByte(12);
        if (lead == '[' || lead == 'O') {
            const int end = nextByte(12);
            if (end == 'A')
                return up;
            if (end == 'B')
                return down;
            if (end == 'C')
                return right;
            if (end == 'D')
                return left;
            return none;
        }
        return escape;
    }
    if (c >= 0)
        return c;
#endif
    return none;
}

void Terminal::present(const Canvas& frame) {
    auto& out = buffer_;
    out.clear();
    const Size s = frame.size();
    const auto& cells = frame.cells();
    if (s != lastSize_) {
        out += "\x1b[2J";
        last_.assign(cells.size(), {});
        lastSize_ = s;
    }
    Color color{}, background{};
    bool hasColor = false;
    for (int y = 0; y < s.h; ++y) {
        int pen = -1;
        for (int x = 0; x < s.w; ++x) {
            const auto i = y * s.w + x;
            const auto& c = cells[i];
            if (c == last_[i])
                continue;
            if (pen != x)
                cursor(out, x, y);
            if (c.background != background) {
                background = c.background;
                if (background == Color{})
                    out += "\x1b[40m";
                else
                    trueColor(out, "\x1b[48;2;", background);
            }
            if (c.glyph != U' ' && (!hasColor || c.color != color)) {
                color = c.color;
                trueColor(out, "\x1b[38;2;", color);
                hasColor = true;
            }
            utf8(out, c.glyph);
            pen = x + 1;
            last_[i] = c;
        }
    }
    if (background != Color{})
        out += "\x1b[40m";
    write(out);
}

std::filesystem::path Terminal::readPath(bool saving) {
    write("\x1b[0;40m\x1b[2J\x1b[H\x1b[?7h\x1b[?25h");
    write(saving ? "Export ASCII video\r\n\r\nEnter a new MP4 file path."
                 : "Open video\r\n\r\nPaste a file path and press Enter.");
    write("\r\nLeave it blank to go back.\r\n\r\n> ");
#ifdef _WIN32
    SetConsoleMode(native_->in, (native_->inputMode | ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT) &
                                    ~(ENABLE_PROCESSED_INPUT | ENABLE_VIRTUAL_TERMINAL_INPUT));
    std::wstring line;
    std::array<wchar_t, 1024> part{};
    DWORD n{};
    while (ReadConsoleW(native_->in, part.data(), static_cast<DWORD>(part.size()), &n, nullptr) && n) {
        line.append(part.data(), n);
        if (line.find_first_of(L"\r\n") != line.npos)
            break;
    }
    SetConsoleMode(native_->in, native_->raw);
#else
    tcsetattr(STDIN_FILENO, TCSANOW, &native_->saved);
    std::string line;
    std::getline(std::cin, line);
    if (!std::cin)
        std::cin.clear();
    tcsetattr(STDIN_FILENO, TCSANOW, &native_->raw);
#endif
    write("\x1b[?25l\x1b[?7l\x1b[2J");
    lastSize_ = {};
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n'))
        line.pop_back();
    if (line.size() >= 2 && (line.front() == '"' || line.front() == '\'') && line.back() == line.front())
        line = line.substr(1, line.size() - 2);
    return line;
}

}
