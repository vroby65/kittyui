# Maintaining KittyUI

KittyUI is a C++20 OpenUI Lang renderer for Kitty-compatible terminals. It builds with CMake, pkg-config, Cairo and Pango. See the [README](../README.md) for user commands and the [architecture notes](../docs/architecture.md) for compatibility limits.

- `src/main.cpp` reads the initial document from a file or stdin. `src/events/terminal.cpp` uses the controlling terminal for input and graphics. Keep these channels separate from the optional host session socket and preserve terminal restoration.
- Grammar and static evaluation live in `src/parser/`. Positional signatures and widgets live in `src/components/`. OpenUI documents are data. They cannot start processes or open network connections.
- Layout lives in `src/layout/`, Cairo/Pango drawing in `src/graphics/`, and Kitty and ANSI presentation in `src/backends/`. Kitty output uses direct in-memory transfers.
- `CellGrid` applies positioned runs in `src/components/grid.cpp`. An update may replace the surface array drawn behind those runs. The grid stream reads OpenUI documents and sends acknowledgments on stdout. The caller owns input and termios after the initial probe. The renderer clears the frame before the caller hands the terminal to an external command.
- `tests/unit.cpp` checks the parser, components, rendering and Kitty packets. `tests/cli.py` checks CLI and PTY behavior, including separate input, resizing, clicks, host events and terminal cleanup.
- GitHub Actions builds and tests version tags and uploads raw Linux binaries to a draft. Follow the [release procedure](../docs/architecture.md#verification-and-releases) before publishing.

Build with `./scripts/build.sh` and run `ctest --test-dir build --output-on-failure`. For terminal changes, open `./build/kittyui examples/dashboard.oui` in Kitty and Kitilix. Update the examples, tests and documentation when changing component signatures, CLI behavior or transport.
