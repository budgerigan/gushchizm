#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cerrno>
#include <chrono>
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

#include "terminal.hpp"
#include <algorithm>
#include <stdexcept>
#include <string>

namespace gushchizm {
namespace {
constexpr auto enterScreen = "\x1b[?1049h\x1b[?25l\x1b[?7l\x1b[0m\x1b[2J\x1b[H";
constexpr auto leaveScreen = "\x1b[0m\x1b[?7h\x1b[?25h\x1b[?1049l\x1b[?25h";

int asciiKey(unsigned c) {
    switch (c) {
        case 3: case 4: return Quit;
        case '\r': case '\n': return Enter;
        case 8: case 127: return Backspace;
        case 9: return Tab;
        case 27: return Escape;
        default: return c >= 32 && c <= 126 ? static_cast<int>(c) : None;
    }
}

#ifdef _WIN32
volatile LONG stopping = 0;
BOOL WINAPI onControl(DWORD event) {
    InterlockedExchange(&stopping, 1);
    return event == CTRL_C_EVENT || event == CTRL_BREAK_EVENT;
}

int winKey(const KEY_EVENT_RECORD& k) {
    switch (k.wVirtualKeyCode) {
        case VK_UP: return Up;
        case VK_DOWN: return Down;
        case VK_LEFT: return Left;
        case VK_RIGHT: return Right;
        case VK_PRIOR: return PgUp;
        case VK_NEXT: return PgDn;
        case VK_HOME: return Home;
        case VK_END: return End;
        case VK_F1: return F1;
        case VK_ESCAPE: return Escape;
        case VK_BACK: return Backspace;
        case VK_RETURN: return Enter;
        case VK_TAB: return Tab;
    }
    const auto c = k.uChar.UnicodeChar;
    // Keep letter shortcuts usable under non-Latin keyboard layouts.
    if (c > 127 && k.wVirtualKeyCode >= 'A' && k.wVirtualKeyCode <= 'Z')
        return k.wVirtualKeyCode + ('a' - 'A');
    return asciiKey(c);
}
#else
volatile sig_atomic_t stopping = 0;
void onSignal(int) { stopping = 1; }
constexpr int signals[] = {SIGINT, SIGTERM, SIGHUP, SIGQUIT};

int escapeKey(std::string_view sequence) {
    if (sequence == "\x1b[[A") return F1; // Linux console
    switch (sequence.back()) {
        case 'A': return Up;
        case 'B': return Down;
        case 'C': return Right;
        case 'D': return Left;
        case 'H': return Home;
        case 'F': return End;
        case 'P': return F1;
        case '~': {
            auto number = sequence.substr(2, sequence.size() - 3);
            number = number.substr(0, number.find(';'));
            if (number == "1" || number == "7") return Home;
            if (number == "4" || number == "8") return End;
            if (number == "5") return PgUp;
            if (number == "6") return PgDn;
            if (number == "11") return F1;
        }
    }
    return None;
}
#endif
} // namespace

struct Terminal::Impl {
    bool active = false;
    ~Impl() {
        if (active) {
            try { send(leaveScreen); } catch (...) {}
        }
        restore();
    }

#ifdef _WIN32
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE), out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD inputMode = 0, outputMode = 0;
    bool modesSaved = false, handler = false;
    int repeated = None;
    WORD remaining = 0;
    std::wstring wide;

    void setup() {
        if (!GetConsoleMode(in, &inputMode) || !GetConsoleMode(out, &outputMode))
            throw std::runtime_error("Run gushchizm in an interactive Windows terminal.");
        modesSaved = true;
        InterlockedExchange(&stopping, 0);
        handler = SetConsoleCtrlHandler(onControl, TRUE) != 0;
        const DWORD disable = ENABLE_ECHO_INPUT | ENABLE_LINE_INPUT | ENABLE_PROCESSED_INPUT |
                              ENABLE_QUICK_EDIT_MODE | ENABLE_VIRTUAL_TERMINAL_INPUT;
        if (!handler || !SetConsoleMode(in, (inputMode & ~disable) | ENABLE_EXTENDED_FLAGS) ||
            !SetConsoleMode(out, outputMode | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING))
            throw std::runtime_error("Cannot enable VT mode. Try Windows Terminal.");
    }

    void restore() noexcept {
        if (modesSaved) {
            SetConsoleMode(out, outputMode);
            SetConsoleMode(in, inputMode);
        }
        if (handler) SetConsoleCtrlHandler(onControl, FALSE);
    }

    std::pair<int,int> size() const {
        CONSOLE_SCREEN_BUFFER_INFO info{};
        if (!GetConsoleScreenBufferInfo(out, &info)) return {80, 24};
        const auto& r = info.srWindow;
        return {r.Right - r.Left + 1, r.Bottom - r.Top + 1};
    }

    int key() {
        if (InterlockedCompareExchange(&stopping, 0, 0)) return Quit;
        if (remaining) {
            --remaining;
            return repeated;
        }
        for (;;) {
            DWORD n = 0;
            if (!GetNumberOfConsoleInputEvents(in, &n)) return Quit;
            if (!n) return None;
            INPUT_RECORD record{};
            if (!ReadConsoleInputW(in, &record, 1, &n)) return Quit;
            if (!n || record.EventType != KEY_EVENT || !record.Event.KeyEvent.bKeyDown) continue;
            const auto& k = record.Event.KeyEvent;
            repeated = winKey(k);
            if (repeated == None) continue;
            remaining = k.wRepeatCount > 0 ? static_cast<WORD>(k.wRepeatCount - 1) : 0;
            return repeated;
        }
    }

    void send(std::string_view text) {
        if (text.empty()) return;
        // Wide console I/O leaves the terminal's input and output code pages alone.
        const int length = static_cast<int>(text.size());
        wide.resize(text.size());
        const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), length, wide.data(), length);
        if (!n) throw std::runtime_error("UTF-8 conversion failed.");
        for (DWORD i = 0; i < static_cast<DWORD>(n); ) {
            DWORD written = 0;
            DWORD count = std::min<DWORD>(16384, static_cast<DWORD>(n) - i);
            const auto last = wide[i + count - 1];
            if (count > 1 && last >= 0xd800 && last <= 0xdbff) --count;
            if (!WriteConsoleW(out, wide.data() + i, count, &written, nullptr) || !written)
                throw std::runtime_error("Console write failed.");
            i += written;
        }
    }
#else
    using Clock = std::chrono::steady_clock;
    termios saved{};
    bool changed = false;
    struct sigaction previous[sizeof(signals) / sizeof(*signals)]{};
    std::size_t installed = 0;
    std::string input;
    Clock::time_point escapeStarted{};

    void setup() {
        if (!isatty(STDOUT_FILENO) || tcgetattr(STDIN_FILENO, &saved) != 0)
            throw std::runtime_error("Run gushchizm in an interactive terminal.");
        stopping = 0;
        struct sigaction action{};
        action.sa_handler = onSignal;
        sigemptyset(&action.sa_mask);
        for (int signum : signals) {
            if (sigaction(signum, &action, &previous[installed]) != 0)
                throw std::runtime_error("Cannot install terminal signal handlers.");
            ++installed;
        }
        auto mode = saved;
        mode.c_iflag &= ~static_cast<tcflag_t>(ICRNL | IXON | IXOFF | INLCR | IGNCR | ISTRIP);
        mode.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO | ECHONL | ISIG | IEXTEN);
        mode.c_cc[VMIN] = 0;
        mode.c_cc[VTIME] = 0;
        if (tcsetattr(STDIN_FILENO, TCSANOW, &mode) != 0)
            throw std::runtime_error("Cannot configure terminal input.");
        changed = true;
    }

    void restore() noexcept {
        if (changed) {
            while (tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved) < 0 && errno == EINTR) {}
        }
        while (installed) {
            --installed;
            sigaction(signals[installed], &previous[installed], nullptr);
        }
    }

    std::pair<int,int> size() const {
        winsize ws{};
        if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) != 0 || !ws.ws_col || !ws.ws_row) return {80, 24};
        return {ws.ws_col, ws.ws_row};
    }

    int key() {
        if (stopping) return Quit;
        if (input.size() < 64) {
            pollfd fd{STDIN_FILENO, POLLIN, 0};
            const int result = poll(&fd, 1, 0);
            if (result < 0 && errno != EINTR) return Quit;
            if (fd.revents & (POLLERR | POLLHUP | POLLNVAL)) return Quit;
            if (fd.revents & POLLIN) {
                char bytes[256];
                auto n = ::read(STDIN_FILENO, bytes, sizeof(bytes));
                if (n > 0) input.append(bytes, static_cast<std::size_t>(n));
                if (n < 0 && errno != EINTR && errno != EAGAIN) return Quit;
            }
        }
        while (!input.empty()) {
            int code = asciiKey(static_cast<unsigned char>(input.front()));
            std::size_t consumed = 1;
            if (code == Escape) {
                // A lone Esc and the beginning of a split VT sequence look identical.
                const bool prefix = input.size() > 1 && (input[1] == '[' || input[1] == 'O');
                std::size_t end = input.starts_with("\x1b[[") ? 3 : 2;
                while (prefix && end < input.size() && input[end] >= ' ' && input[end] < '@')
                    ++end;
                if (prefix && end < input.size() && input[end] >= '@' && input[end] <= '~') {
                    consumed = end + 1;
                    code = escapeKey(std::string_view(input).substr(0, consumed));
                } else if (input.size() == 1 || prefix) {
                    const auto now = Clock::now();
                    if (escapeStarted == Clock::time_point{}) escapeStarted = now;
                    if (input.size() < 64 && now - escapeStarted < std::chrono::milliseconds(35))
                        return None;
                }
            }
            escapeStarted = {};
            input.erase(0, consumed);
            if (code != None) return code;
        }
        return None;
    }

    void send(std::string_view text) {
        while (!text.empty()) {
            const auto n = ::write(STDOUT_FILENO, text.data(), text.size());
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) throw std::runtime_error("Terminal write failed.");
            text.remove_prefix(static_cast<std::size_t>(n));
        }
    }
#endif
};

Terminal::Terminal() : p(std::make_unique<Impl>()) {
    p->setup();
    p->active = true;
    p->send(enterScreen);
}
Terminal::~Terminal() = default;
std::pair<int,int> Terminal::size() const { return p->size(); }
int Terminal::key() { return p->key(); }
void Terminal::write(std::string_view ansi) { p->send(ansi); }
} // namespace gushchizm
