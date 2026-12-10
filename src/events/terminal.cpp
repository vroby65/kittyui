#include "kittyui/terminal.hpp"
#include "kittyui/calculator.hpp"
#include "kittyui/graphics.hpp"
#include "kittyui/kitty.hpp"
#include "kittyui/parser.hpp"

#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <istream>
#include <ostream>
#include <random>
#include <stdexcept>
#include <string_view>
#include <system_error>

namespace kittyui {
namespace {

volatile sig_atomic_t interrupted = 0;
constexpr std::array watched{SIGINT, SIGTERM, SIGHUP, SIGQUIT, SIGTSTP};

void interrupt(int signal) { interrupted = signal; }

class Signals {
public:
    explicit Signals(bool embedded = false) {
        interrupted = 0;
        struct sigaction action{};
        action.sa_handler = interrupt;
        sigemptyset(&action.sa_mask);
        const auto count = watched.size() - (embedded ? 1 : 0); // Keep normal job control in grid mode.
        for (; installed_ < count; ++installed_) {
            const auto signal = watched[installed_];
            action.sa_handler = embedded && (signal == SIGINT || signal == SIGQUIT) ? SIG_IGN : interrupt;
            if (sigaction(signal, &action, &previous_[installed_]) != 0) {
                const int error = errno;
                restore();
                throw std::system_error(error, std::generic_category(), "sigaction");
            }
        }
    }

    ~Signals() { restore(); }

private:
    void restore() noexcept {
        while (installed_ > 0) {
            --installed_;
            sigaction(watched[installed_], &previous_[installed_], nullptr);
        }
    }

    std::array<struct sigaction, watched.size()> previous_{};
    std::size_t installed_ = 0;
};

class Terminal {
public:
    Terminal() : fd_(open("/dev/tty", O_RDWR | O_CLOEXEC | O_NOCTTY)) {}
    ~Terminal() {
        try {
            clearFrame();
        } catch (...) {
            // Screen and termios restoration still need to run.
        }
        if (screen_) {
            if (mouse_) writeAll("\x1b[?1000l\x1b[?1006l");
            writeAll(pasteWasEnabled_ ? "\x1b[?2004h\x1b[?1049l" : "\x1b[?2004l\x1b[?1049l");
        }
        restoreInput();
        if (fd_ >= 0) close(fd_);
    }

    bool available() const { return fd_ >= 0 && tcgetpgrp(fd_) == getpgrp(); }

    void restoreInput() noexcept {
        if (!changed_) return;
        while (tcsetattr(fd_, TCSANOW, &original_) == -1 && errno == EINTR) {}
        changed_ = false;
    }

    void inputMode(bool kernelSignals = true) {
        if (!changed_ && tcgetattr(fd_, &original_) != 0)
            throw std::system_error(errno, std::generic_category(), "tcgetattr");
        auto settings = original_;
        settings.c_lflag &= ~(ICANON | ECHO | IEXTEN | ISIG);
        if (kernelSignals) settings.c_lflag |= ISIG;
        settings.c_iflag &= ~(IXON | ICRNL | INLCR | IGNCR | ISTRIP);
        settings.c_cc[VMIN] = 1;
        settings.c_cc[VTIME] = 0;
        if (tcsetattr(fd_, TCSANOW, &settings) != 0)
            throw std::system_error(errno, std::generic_category(), "tcsetattr");
        changed_ = true;
    }

    void enter(bool pasteWasEnabled) {
        // Interpret signal keys after paste framing, before treating them as commands.
        inputMode(false);
        pasteWasEnabled_ = pasteWasEnabled;
        screen_ = true;
        send("\x1b[?1049h\x1b[?2004h");
    }

    int signalForKey(char byte) const {
        const auto key = static_cast<cc_t>(byte);
        if (key == _POSIX_VDISABLE) return 0;
        if (key == original_.c_cc[VINTR]) return SIGINT;
        if (key == original_.c_cc[VQUIT]) return SIGQUIT;
        if (key == original_.c_cc[VSUSP]) return SIGTSTP;
        return 0;
    }

    void enableMouse() {
        if (mouse_) return;
        mouse_ = true;
        send("\x1b[?1000h\x1b[?1006h");
    }

    void send(std::string_view bytes) {
        if (!writeAll(bytes)) throw std::system_error(errno, std::generic_category(), "terminal write");
    }

    std::string readInput(int timeout) const {
        pollfd request{fd_, POLLIN, 0};
        const int result = poll(&request, 1, timeout);
        if (result == 0 || (result < 0 && errno == EINTR)) return {};
        if (result < 0) throw std::system_error(errno, std::generic_category(), "terminal poll");
        if (!(request.revents & POLLIN)) throw std::runtime_error("terminal disconnected");
        char bytes[256];
        const ssize_t size = read(fd_, bytes, sizeof(bytes));
        if (size < 0 && errno == EINTR) return {};
        if (size < 0) throw std::system_error(errno, std::generic_category(), "terminal read");
        if (size == 0) throw std::runtime_error("terminal disconnected");
        return {bytes, static_cast<std::size_t>(size)};
    }

    winsize size() const {
        winsize result{};
        while (ioctl(fd_, TIOCGWINSZ, &result) < 0 && errno == EINTR) {}
        return result;
    }

    void frame(std::string_view png, std::uint32_t id, int columns, int rows) {
        auto packets = kittyPackets(png, id, columns, rows);
        const auto previous = active_;
        send("\x1b[H");
        for (const auto& packet : packets) send(packet);
        active_ = id;
        if (previous != 0) send(kittyDelete(previous));
    }

    void clearFrame() {
        if (active_ != 0) send(kittyDelete(active_));
        active_ = 0;
    }

private:
    bool writeAll(std::string_view data) noexcept {
        while (!data.empty()) {
            const ssize_t written = write(fd_, data.data(), data.size());
            if (written < 0 && errno == EINTR) continue;
            if (written <= 0) return false;
            data.remove_prefix(static_cast<std::size_t>(written));
        }
        return true;
    }

    int fd_;
    termios original_{};
    bool changed_ = false;
    bool screen_ = false;
    bool pasteWasEnabled_ = false;
    bool mouse_ = false;
    std::uint32_t active_ = 0;
};

struct Viewport {
    int columns, rows, width, height;
    bool operator==(const Viewport&) const = default;
};

struct Pixels { int width = 0; int height = 0; };

struct Probe {
    bool kitty = false;
    bool pasteEnabled = false;
    Pixels pixels;
};

Pixels pixelReply(std::string_view response) {
    for (auto position = response.find("\x1b[4;"); position != response.npos;
         position = response.find("\x1b[4;", position + 4)) {
        const auto end = response.find('t', position + 4);
        if (end == response.npos || end - position > 20) continue;
        const std::string reply(response.substr(position + 4, end - position - 4));
        if (reply.find_first_not_of("0123456789;") != reply.npos ||
            reply.find(';') == reply.npos || reply.size() > 11) continue;
        const auto separator = reply.find(';');
        if (separator > 5 || reply.size() - separator - 1 > 5) continue;
        Pixels pixels;
        if (std::sscanf(reply.c_str(), "%d;%d", &pixels.height, &pixels.width) == 2 &&
            pixels.width > 0 && pixels.height > 0) return pixels;
    }
    return {};
}

Probe probe(Terminal& terminal, std::uint32_t id, bool queryKitty, bool queryPixels,
            std::chrono::milliseconds queryTimeout = std::chrono::milliseconds(500)) {
    using namespace std::chrono;
    Probe result;
    terminal.send("\x1b[?2004$p");
    if (queryPixels) terminal.send("\x1b[14t");
    if (queryKitty) terminal.send(kittyQuery(id));
    const auto replyPrefix = "\x1b_Gi=" + std::to_string(id) + ";OK\x1b\\";
    const auto deadline = steady_clock::now() + (queryKitty || queryPixels ? queryTimeout : milliseconds(100));
    std::string response;
    while (!interrupted && steady_clock::now() < deadline) {
        response += terminal.readInput(25);
        if (queryKitty) result.kitty = response.find(replyPrefix) != response.npos;
        if (queryPixels) result.pixels = pixelReply(response);
        constexpr std::string_view pasteReply = "\x1b[?2004;";
        const auto pasteMode = response.find(pasteReply);
        const auto mode = pasteMode == response.npos ? std::string_view{} :
            std::string_view(response).substr(pasteMode + pasteReply.size());
        const bool gotPasteMode = mode.size() >= 3 && mode.substr(1, 2) == "$y";
        if (gotPasteMode) result.pasteEnabled = mode[0] == '1' || mode[0] == '3';
        const bool gotAttributes = response.find("\x1b[?") != response.npos &&
            response.find('c', response.find("\x1b[?")) != response.npos;
        if ((!queryKitty || result.kitty || gotAttributes) &&
            (!queryPixels || result.pixels.width != 0 || gotAttributes) &&
            (gotPasteMode || gotAttributes)) break;
        if (response.size() > 4096) break;
    }
    return result;
}

Viewport dimensions(winsize size, Pixels pixels) {
    const int columns = size.ws_col > 0 ? size.ws_col : 80;
    const int rows = size.ws_row > 0 ? size.ws_row : 24;
    const int width = size.ws_xpixel > 0 ? size.ws_xpixel : pixels.width > 0 ? pixels.width : columns * 9;
    const int height = size.ws_ypixel > 0 ? size.ws_ypixel : pixels.height > 0 ? pixels.height : rows * 18;
    const double scale = std::min({1.0, 4096.0 / width, 4096.0 / height});
    return {columns, rows, std::max(1, static_cast<int>(width * scale)),
            std::max(1, static_cast<int>(height * scale))};
}

enum class Key {
    Ignored, Quit, Up, Down, PageUp, PageDown, Home, End, Theme, Redraw,
    NextFocus, PreviousFocus, Activate, Press, Release, CalculatorInput, PixelSize
};

struct Input {
    Key key;
    int column = 0;
    int row = 0;
    char calculatorKey = '\0';
    int exitSignal = 0;
};

Key keyFor(std::string_view sequence) {
    if (sequence == "\x1b[21~") return Key::Quit;
    if (sequence == "\x1b[A" || sequence == "\x1bOA") return Key::Up;
    if (sequence == "\x1b[B" || sequence == "\x1bOB") return Key::Down;
    if (sequence == "\x1b[5~") return Key::PageUp;
    if (sequence == "\x1b[6~") return Key::PageDown;
    if (sequence == "\x1b[H" || sequence == "\x1bOH" || sequence == "\x1b[1~") return Key::Home;
    if (sequence == "\x1b[F" || sequence == "\x1bOF" || sequence == "\x1b[4~") return Key::End;
    if (sequence == "\x1bOS" || sequence == "\x1b[14~") return Key::Theme;
    if (sequence == "\x1b[15~") return Key::Redraw;
    if (sequence == "\x1b[Z") return Key::PreviousFocus;
    return Key::Ignored;
}

Input mouseInput(std::string_view sequence) {
    const char final = sequence.back();
    if (final != 'M' && final != 'm') return {Key::Ignored};
    auto fields = sequence.substr(3, sequence.size() - 4);
    std::array<int, 3> numbers{};
    for (std::size_t i = 0; i < numbers.size(); ++i) {
        const auto separator = fields.find(';');
        if ((i < 2) != (separator != fields.npos)) return {Key::Ignored};
        const auto token = fields.substr(0, separator);
        const auto last = token.data() + token.size();
        const auto [end, error] = std::from_chars(token.data(), last, numbers[i]);
        if (error != std::errc{} || end != last) return {Key::Ignored};
        if (separator != fields.npos) fields.remove_prefix(separator + 1);
    }
    if (numbers[0] == 64 && final == 'M') return {Key::Up};
    if (numbers[0] == 65 && final == 'M') return {Key::Down};
    if (numbers[0] != 0) return {Key::Ignored};
    return {final == 'M' ? Key::Press : Key::Release, numbers[1], numbers[2]};
}

std::vector<Input> keys(std::string& input, std::optional<std::size_t>& pasteEndMatch,
                        const Terminal& terminal) {
    constexpr std::string_view pasteEnd = "\x1b[201~";
    std::vector<Input> result;
    std::size_t start = 0;
    while (start < input.size()) {
        if (pasteEndMatch) {
            const char c = input[start++];
            if (c == pasteEnd[*pasteEndMatch]) {
                if (++*pasteEndMatch == pasteEnd.size()) pasteEndMatch.reset();
            } else {
                *pasteEndMatch = c == pasteEnd.front() ? 1 : 0;
            }
            continue;
        }
        if (input[start] != '\x1b') {
            const char c = input[start++];
            if (const auto signal = terminal.signalForKey(c)) {
                result.push_back({.key = Key::Quit, .exitSignal = signal});
                continue;
            }
            if (c == 'q' || c == 'Q') result.push_back({Key::Quit});
            if (c == '\t') result.push_back({Key::NextFocus});
            if (c == '\r' || c == '\n' || c == ' ') result.push_back({Key::Activate});
            if (std::string_view("0123456789.,+-*/=cC").find(c) != std::string_view::npos)
                result.push_back({Key::CalculatorInput, 0, 0, c == ',' ? '.' : c});
            continue;
        }
        if (input.size() - start < 2) break;
        if (input[start + 1] == '_') {
            const auto end = input.find('\x1b', start + 2);
            if (end == input.npos || end + 1 == input.size()) break;
            start = input[end + 1] == '\\' ? end + 2 : end;
            continue;
        }
        if (input[start + 1] != '[' && input[start + 1] != 'O') {
            start += input[start + 1] == '\x1b' ? 1 : 2;
            continue;
        }
        const auto first = start + 2;
        auto end = first;
        while (end < input.size() && input[end] != '\x1b' && (input[end] < '@' || input[end] > '~')) ++end;
        if (end == input.size()) break;
        if (input[end] == '\x1b') {
            start = end;
            continue;
        }
        const auto sequence = std::string_view(input).substr(start, end - start + 1);
        if (sequence == "\x1b[200~") {
            pasteEndMatch = 0;
        } else if (sequence.starts_with("\x1b[4;") && sequence.back() == 't') {
            const auto pixels = pixelReply(sequence);
            if (pixels.width > 0) result.push_back({Key::PixelSize, pixels.width, pixels.height});
        } else {
            result.push_back(sequence.starts_with("\x1b[<") ? mouseInput(sequence) : Input{keyFor(sequence)});
        }
        start = end + 1;
    }
    input.erase(0, start);
    if (input.size() > 512) input.clear();
    return result;
}

std::optional<std::size_t> hitButton(const std::vector<ButtonHit>& buttons, const Input& event,
                                     const Viewport& view, int scroll) {
    if (event.column < 1 || event.column > view.columns || event.row < 1 || event.row > view.rows)
        return std::nullopt;
    const int x = (2 * event.column - 1) * view.width / (2 * view.columns);
    const int y = scroll + (2 * event.row - 1) * view.height / (2 * view.rows);
    for (std::size_t i = 0; i < buttons.size(); ++i) {
        const auto& box = buttons[i].rect;
        if (x >= box.x && x < box.x + box.width && y >= box.y && y < box.y + box.height) return i;
    }
    return std::nullopt;
}

std::optional<Component> requestPage(int fd, unsigned id) {
    std::string message = "{\"id\":" + std::to_string(id) + "}\n";
    auto bytes = std::string_view(message);
    while (!bytes.empty() && !interrupted) {
        const auto sent = send(fd, bytes.data(), bytes.size(), MSG_NOSIGNAL);
        if (sent < 0 && errno == EINTR) continue;
        if (sent <= 0) throw std::runtime_error("could not send the session event");
        bytes.remove_prefix(static_cast<std::size_t>(sent));
    }

    using namespace std::chrono;
    const auto deadline = steady_clock::now() + seconds(3);
    std::string source;
    while (!interrupted && steady_clock::now() < deadline) {
        pollfd reply{fd, POLLIN, 0};
        const int ready = poll(&reply, 1, 100);
        if (ready == 0 || (ready < 0 && errno == EINTR)) continue;
        if (ready < 0) throw std::system_error(errno, std::generic_category(), "session poll");
        char buffer[8192];
        const auto size = recv(fd, buffer, sizeof(buffer), 0);
        if (size < 0 && errno == EINTR) continue;
        if (size < 0) throw std::system_error(errno, std::generic_category(), "session receive");
        if (size == 0) return std::nullopt;
        const std::string_view chunk(buffer, static_cast<std::size_t>(size));
        const auto newline = chunk.find('\n');
        source += chunk.substr(0, newline);
        if (source.size() > maxSourceBytes) throw std::runtime_error("session document exceeds 1 MiB");
        if (newline != chunk.npos) return parse(source).root;
    }
    if (interrupted) return std::nullopt;
    throw std::runtime_error("session did not reply");
}

}

int showGrid(std::istream& commands, std::ostream& responses) {
    Terminal terminal;
    if (!terminal.available() || isatty(STDIN_FILENO))
        throw std::runtime_error("grid stream requires piped input and a foreground Kitty terminal");

    std::random_device entropy;
    const auto base = std::uniform_int_distribution<std::uint32_t>(1, 0x7ffffff0)(entropy);
    auto size = terminal.size();
    Signals signals(true);
    terminal.inputMode();
    // A console renderer such as bcon can process the first query after its initial modeset.
    const auto response = probe(terminal, base + 2, true, size.ws_xpixel == 0 || size.ws_ypixel == 0,
                                std::chrono::seconds(8));
    terminal.restoreInput();
    if (interrupted) return 128 + interrupted;
    if (!response.kitty) throw std::runtime_error("grid stream requires a Kitty-compatible terminal");
    responses << "ready" << std::endl;

    const auto* terminalProgram = std::getenv("TERM_PROGRAM");
    const bool bcon = terminalProgram && std::string_view(terminalProgram) == "bcon";
    CellGrid grid;
    bool second = false;
    std::vector<char> line(maxSourceBytes + 1);
    while (!interrupted && commands.getline(line.data(), line.size())) {
        const auto count = static_cast<std::size_t>(commands.gcount()) - (commands.eof() ? 0 : 1);
        const std::string_view input(line.data(), count);
        if (input == "quit") break;
        if (input == "reset") {
            grid = {};
            continue;
        } else if (input == "hide") {
            terminal.clearFrame();
            grid = {};
        } else if (input == "paint") {
            if (grid.columns() == 0) throw std::runtime_error("grid stream has no CellGrid to paint");
            const auto current = terminal.size();
            const auto view = dimensions(current, current.ws_col == size.ws_col && current.ws_row == size.ws_row ?
                                                  response.pixels : Pixels{});
            auto image = renderGrid(grid, view.width, view.height);
            terminal.frame(image.png, base + (second ? 1 : 0), view.columns, view.rows);
            // bcon 1.7.1 can skip an image-only update. Erasing the cell under
            // the cursor schedules a redraw without removing the Kitty overlay.
            if (bcon) terminal.send("\x1b[X");
            second = !second;
        } else {
            auto document = parse(input);
            if (!document.root.grid) throw std::runtime_error("grid stream expects a CellGrid document");
            grid.apply(*document.root.grid);
            continue;
        }
        responses << "ok" << std::endl;
    }
    if (interrupted) return 128 + interrupted;
    if (commands.fail() && !commands.eof()) throw std::runtime_error("could not read grid stream");
    return 0;
}

std::optional<int> showKitty(Component& tree, Backend backend, int sessionFd) {
    if (backend == Backend::Ansi) return std::nullopt;
    if (sessionFd >= 0) {
        int type = 0;
        socklen_t length = sizeof(type);
        if (getsockopt(sessionFd, SOL_SOCKET, SO_TYPE, &type, &length) != 0 || type != SOCK_STREAM)
            throw std::runtime_error("--session-fd requires a stream socket");
    }
    Signals signals;
    Terminal terminal;
    if (!isatty(STDOUT_FILENO) || !terminal.available()) {
        if (backend == Backend::Kitty) throw std::runtime_error("Kitty requires a foreground terminal");
        return std::nullopt;
    }
    terminal.inputMode();
    std::random_device entropy;
    const auto base = std::uniform_int_distribution<std::uint32_t>(1, 0x7ffffff0)(entropy);
    auto size = terminal.size();
    auto response = probe(terminal, base + 2, backend == Backend::Auto,
                          size.ws_xpixel == 0 || size.ws_ypixel == 0);
    if (interrupted) return 128 + interrupted;
    if (backend == Backend::Auto && !response.kitty) return std::nullopt;
    terminal.enter(response.pasteEnabled);

    auto view = dimensions(size, response.pixels);
    int scroll = 0;
    int maxScroll = 0;
    bool light = false;
    bool redraw = true;
    bool second = false;
    std::string pending;
    std::optional<std::size_t> pasteEndMatch;
    std::vector<ButtonHit> buttons;
    std::optional<std::size_t> focus;
    std::optional<std::size_t> pressed;
    bool newPage = false;
    const auto selectedCalculator = [&]() -> Calculator* {
        if (focus && buttons[*focus].component->calculator) return buttons[*focus].component->calculator.get();
        const auto first = std::find_if(buttons.begin(), buttons.end(), [](const ButtonHit& hit) {
            return hit.component->calculator != nullptr;
        });
        return first != buttons.end() ? first->component->calculator.get() : nullptr;
    };
    const auto calculate = [&](Calculator& calculator, char key) {
        const auto previous = calculator.display();
        calculator.press(key);
        redraw = redraw || previous != calculator.display();
    };
    const auto activateButton = [&](std::size_t index) {
        const auto& button = *buttons[index].component;
        if (button.exits) return true;
        if (button.event && sessionFd >= 0) {
            auto replacement = requestPage(sessionFd, *button.event);
            if (!replacement) return true;
            tree = std::move(*replacement);
            buttons.clear();
            pending.clear();
            focus.reset();
            pressed.reset();
            scroll = 0;
            redraw = newPage = true;
        } else if (button.calculator) {
            calculate(*button.calculator, button.calculatorKey);
        }
        return false;
    };
    const auto resizeView = [&](Pixels pixels) {
        const auto next = dimensions(size, pixels);
        if (next == view) return false;
        view = next;
        redraw = true;
        pressed.reset();
        return true;
    };
    while (!interrupted) {
        if (redraw) {
            auto frame = render(tree, view.width, view.height, scroll, light, focus);
            scroll = frame.scroll;
            maxScroll = std::max(0, frame.contentHeight - view.height);
            if (interrupted) break;
            buttons = std::move(frame.buttons);
            if (!buttons.empty()) terminal.enableMouse();
            terminal.frame(frame.image.png, base + (second ? 1 : 0), view.columns, view.rows);
            second = !second;
            redraw = false;
        }
        pending += terminal.readInput(120);
        const auto current = terminal.size();
        bool resized = false;
        if (current.ws_col != size.ws_col || current.ws_row != size.ws_row ||
            current.ws_xpixel != size.ws_xpixel || current.ws_ypixel != size.ws_ypixel) {
            size = current;
            // Read the reply through the normal decoder so resizing cannot swallow paste markers.
            if (!size.ws_xpixel || !size.ws_ypixel) terminal.send("\x1b[14t");
            resized = resizeView({});
        }
        int nextScroll = scroll;
        newPage = false;
        for (const auto& event : keys(pending, pasteEndMatch, terminal)) {
            switch (event.key) {
                case Key::Quit: return event.exitSignal ? 128 + event.exitSignal : 0;
                case Key::PixelSize:
                    if (!size.ws_xpixel || !size.ws_ypixel)
                        resized = resizeView({event.column, event.row}) || resized;
                    break;
                case Key::Up: nextScroll -= 36; break;
                case Key::Down: nextScroll += 36; break;
                case Key::PageUp: nextScroll -= view.height; break;
                case Key::PageDown: nextScroll += view.height; break;
                case Key::Home: nextScroll = 0; break;
                case Key::End: nextScroll = maxScroll; break;
                case Key::Theme: light = !light; redraw = true; break;
                case Key::Redraw: redraw = true; break;
                case Key::NextFocus: case Key::PreviousFocus: {
                    if (buttons.empty()) break;
                    const bool forward = event.key == Key::NextFocus;
                    const auto count = buttons.size();
                    focus = focus ? (*focus + (forward ? 1 : count - 1)) % count : (forward ? 0 : count - 1);
                    if (!resized) {
                        const auto& box = buttons[*focus].rect;
                        if (box.y < nextScroll) nextScroll = box.y;
                        else if (box.y + box.height > nextScroll + view.height)
                            nextScroll = std::min(box.y, box.y + box.height - view.height);
                    }
                    redraw = true;
                    break;
                }
                case Key::Activate:
                    if (focus) {
                        if (activateButton(*focus)) return interrupted ? 128 + interrupted : 0;
                    } else if (auto* calculator = selectedCalculator()) {
                        calculate(*calculator, '=');
                    }
                    break;
                case Key::CalculatorInput:
                    if (auto* calculator = selectedCalculator()) calculate(*calculator, event.calculatorKey);
                    break;
                case Key::Press: case Key::Release: {
                    if (resized || buttons.empty()) break;
                    const auto hit = hitButton(buttons, event, view, scroll);
                    if (event.key == Key::Press) {
                        pressed = hit;
                    } else {
                        if (hit && pressed == hit) {
                            if (activateButton(*hit)) return interrupted ? 128 + interrupted : 0;
                        }
                        pressed.reset();
                    }
                    break;
                }
                case Key::Ignored: break;
            }
            if (newPage) break;
        }
        if (newPage) continue;
        nextScroll = std::clamp(nextScroll, 0, maxScroll);
        if (nextScroll != scroll) pressed.reset();
        redraw = redraw || nextScroll != scroll;
        scroll = nextScroll;
    }
    return 128 + interrupted;
}

}
