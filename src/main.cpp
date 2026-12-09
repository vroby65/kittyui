#include "kittyui/ansi.hpp"
#include "kittyui/parser.hpp"
#include "kittyui/terminal.hpp"
#include "graphics/text.hpp"

#include <unistd.h>

#include <charconv>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <optional>
#include <string_view>

namespace {

constexpr auto usage = "KittyUI " KITTYUI_VERSION "\n" R"(Usage: kittyui [--backend auto|kitty|ansi] [--validate] [--session-fd FD] [FILE|-]
       kittyui --grid-stream
       kittyui --help

Read an OpenUI Lang document from FILE or stdin.
In Kitty: arrows and Page Up/Down scroll, F4 changes theme, F5 redraws,
and F10 or q exits.
Activate buttons with a click, or with Tab and Enter.
)";

struct Options {
    kittyui::Backend backend = kittyui::Backend::Auto;
    std::optional<std::string> file;
    int sessionFd = -1;
    bool validate = false;
    bool help = false;
};

Options options(int argc, char** argv) {
    Options result;
    bool positional = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        if (!positional && (argument == "--help" || argument == "-h")) {
            result.help = true;
        } else if (!positional && argument == "--") {
            positional = true;
        } else if (!positional && argument == "--validate") {
            result.validate = true;
        } else if (!positional && argument == "--session-fd") {
            if (++i == argc) throw std::invalid_argument("--session-fd requires an inherited socket descriptor");
            const std::string_view number = argv[i];
            const auto last = number.data() + number.size();
            const auto [end, error] = std::from_chars(number.data(), last, result.sessionFd);
            if (error != std::errc{} || end != last || result.sessionFd < 3)
                throw std::invalid_argument("--session-fd requires an inherited socket descriptor (FD >= 3)");
        } else if (!positional && argument == "--backend") {
            if (++i == argc) throw std::invalid_argument("--backend requires auto, kitty, or ansi");
            const std::string_view name = argv[i];
            if (name == "auto") result.backend = kittyui::Backend::Auto;
            else if (name == "kitty") result.backend = kittyui::Backend::Kitty;
            else if (name == "ansi") result.backend = kittyui::Backend::Ansi;
            else throw std::invalid_argument("unknown backend: " + std::string(name));
        } else {
            if (!positional && argument.starts_with('-') && argument != "-")
                throw std::invalid_argument("unknown option: " + std::string(argument));
            if (result.file) throw std::invalid_argument("expected at most one input file");
            result.file = argument;
        }
    }
    return result;
}

std::string readSource(std::istream& stream) {
    std::string result;
    char buffer[8192];
    while (stream.read(buffer, sizeof(buffer)) || stream.gcount() > 0) {
        result.append(buffer, static_cast<std::size_t>(stream.gcount()));
        if (result.size() > kittyui::maxSourceBytes) throw std::runtime_error("source exceeds 1 MiB");
    }
    if (!stream.eof() || stream.bad()) throw std::runtime_error("could not read source");
    return result;
}

}

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--grid-stream")
            return kittyui::showGrid(std::cin, std::cout);
        const auto config = options(argc, argv);
        if (config.help) {
            std::cout << usage;
            return 0;
        }
        const bool fromStdin = !config.file || *config.file == "-";
        std::ifstream file;
        if (fromStdin) {
            if (isatty(STDIN_FILENO)) throw std::invalid_argument("pass an OpenUI file or redirect stdin");
        } else {
            file.open(*config.file, std::ios::binary);
            if (!file) throw std::runtime_error("could not open source file " + *config.file);
        }
        auto document = kittyui::parse(fromStdin ? readSource(std::cin) : readSource(file));
        if (document.inferredRoot) std::cerr << "kittyui: no root statement; using the first Stack\n";
        if (config.validate) {
            std::cout << "Valid OpenUI document for KittyUI\n";
            return 0;
        }
        if (const auto status = kittyui::showKitty(document.root, config.backend, config.sessionFd)) return *status;
        if (config.sessionFd >= 0) throw std::runtime_error("interactive session requires a Kitty-compatible terminal");
        const char* term = std::getenv("TERM");
        const bool color = isatty(STDOUT_FILENO) && term && std::string_view(term) != "dumb" &&
            !std::getenv("NO_COLOR");
        kittyui::printAnsi(std::cout, document.root, color);
        return std::cout ? 0 : 1;
    } catch (const std::invalid_argument& error) {
        std::cerr << "kittyui: " << kittyui::detail::safeText(error.what(), kittyui::detail::TextMode::Diagnostic)
                  << "\nTry kittyui --help.\n";
        return 2;
    } catch (const std::exception& error) {
        std::cerr << "kittyui: " << kittyui::detail::safeText(error.what(), kittyui::detail::TextMode::Diagnostic) << '\n';
        return 1;
    }
}
