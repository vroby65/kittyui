# KittyUI

English · [Italiano](https://github.com/vroby65/kittyui/tree/italiano)

KittyUI renders OpenUI Lang documents directly in terminals that support the Kitty graphics protocol. It uses C++20, Cairo and Pango. It runs in Kitty and Kitilix, including over SSH, with an ANSI text fallback.

## Install on Linux

The [v0.1.1 release](https://github.com/vroby65/kittyui/releases/tag/v0.1.1) provides standalone executable files for x86-64 and ARM64. They require glibc 2.35 or later, the C++ runtime, Cairo and Pango. On Debian, Ubuntu and Linux Mint, install the runtime dependencies.

```bash
sudo apt install curl openssh-client libstdc++6 libcairo2 libpango-1.0-0 libpangocairo-1.0-0 fonts-dejavu-core
```

This installer uses a fixed v0.1.1 download URL, verifies the signed manifest and the executable's SHA-256, and installs it at `~/.local/bin/kittyui`.

```bash
curl -fsSL https://raw.githubusercontent.com/vroby65/kittyui/f2698290b1b9e6c39ad703bd1961ccdf44e6e9b1/scripts/install-binary.sh -o kittyui-install.sh
sh kittyui-install.sh
"$HOME/.local/bin/kittyui" --help
```

The installer accepts an optional installation prefix. The [release signing key](keys/kittyui-release.pub) has the OpenSSH fingerprint `SHA256:SU3I5fiVb2ksD6dlT+UqkEQRfcPJYwAGa4eocbwVCUU`.

## Try the examples

Clone the examples and make the installed command available in the current shell.

```bash
git clone https://github.com/vroby65/kittyui.git
cd kittyui
export PATH="$HOME/.local/bin:$PATH"

kittyui examples/hello.oui
kittyui examples/dashboard.oui
kittyui < examples/dashboard.oui
cat examples/dashboard.oui | kittyui
kittyui --backend ansi examples/dashboard.oui
kittyui --validate examples/dashboard.oui
```

Use the arrow and page keys to scroll. **F4** changes the color theme, **F5** redraws the view, and **F10** or `q` exits. Click a button or focus it with **Tab** and press **Enter**. SSH sessions need a PTY, for example `ssh -t host 'kittyui dashboard.oui'`.

### Bash dashboards and interactive examples

Run these scripts directly in Kitty or Kitilix. Each script can use the installed `kittyui` command or the build in this checkout.

```bash
./examples/bash/overview.sh
./examples/bash/disk.sh "$HOME"
./examples/bash/ram.sh
TZ=UTC ./examples/bash/clock.sh
./examples/bash/system.sh
./examples/bash/load.sh
./examples/bash/cpu-history.sh
./examples/bash/button.sh
./examples/bash/calculator.sh
```

`load.sh` compares the 1-, 5-, and 15-minute load averages. `cpu-history.sh` samples CPU usage once per second and draws the line chart after six seconds. The calculator accepts clicks or keyboard input and supports decimal numbers. Press **C** to clear it.

With redirected output the scripts emit OpenUI, which can be piped to KittyUI or saved for later.

```bash
./examples/bash/overview.sh > monitor.oui
kittyui --validate monitor.oui
watch -n 1 'examples/bash/clock.sh | kittyui --backend ansi'
```

### Disk usage treemap in Python

The disk explorer needs Python 3.10 or later and its standard library.

```bash
./examples/python/ncdu.py "$HOME"
```

After the scan, click a colored directory tile to open it. Click **Up** to go back and use **Previous** or **Next** for additional pages. Neutral tiles represent files. The map uses allocated disk space, stays on the starting filesystem and displays symbolic links without following them. With no path argument it scans the current directory.

## Build from source

You need a C++20 compiler, CMake 3.16+, pkg-config and the Cairo and Pango development libraries. Python 3.9+ enables the CLI and PTY tests.

| Distribution | Build dependencies |
| --- | --- |
| Debian, Ubuntu, Linux Mint | `build-essential cmake pkg-config libcairo2-dev libpango1.0-dev fonts-dejavu-core` |
| Arch Linux | `base-devel cmake pkgconf cairo pango ttf-dejavu` |
| Alpine Linux | `build-base cmake pkgconf cairo-dev pango-dev font-dejavu` |

```bash
./scripts/build.sh
ctest --test-dir build --output-on-failure
./scripts/install.sh
```

Use `./build/kittyui` to run the build before installation. The source installer defaults to `~/.local` and accepts a different prefix as its first argument.

## Component catalog

KittyUI reads a static subset of OpenUI Lang and supports `Stack`, `Card`, `CardHeader`, `TextContent`, `Text`, `Separator`, one-series `BarChart` and `LineChart`, and `Button`. The KittyUI catalog adds `Heading`, `Row`, `Column`, `Divider`, `Calculator` and `Treemap`.

`CellGrid(columns, rows, runs, caret?, surfaces?)` fills the viewport with positioned text and color. OpenUI `Surface` components add rounded shapes behind the text. Applications such as `fm.kui` send OpenUI documents to `kittyui --grid-stream` to update panes and dialogs. The caller handles keyboard and mouse input. The ANSI backend prints the content of a static grid.

`@Exit()` closes the view. `@Emit(id)` sends a numeric event to the host application when a session socket is configured. The [architecture notes](docs/architecture.md) list supported signatures, terminal behavior and compatibility limits.

## License

MIT. See [LICENSE](LICENSE).
