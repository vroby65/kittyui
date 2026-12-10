# KittyUI 0.1 architecture

## Reference implementations

- The parser targets a static subset shared by OpenUI Lang 1.0 and the repository specification at commit `8c5d67df8ea34ecd9faffa43907274b861752f35`. Its stages follow the upstream parser's source cleanup, tokenization, expression parsing and catalog-driven materialization. [Language specification](https://www.openui.com/docs/openui-lang/specification) · [Repository specification](https://github.com/thesysdev/openui/blob/8c5d67df8ea34ecd9faffa43907274b861752f35/spec/language.md) · [Upstream parser](https://github.com/thesysdev/openui/tree/8c5d67df8ea34ecd9faffa43907274b861752f35/packages/lang-core/src/parser)
- Positional arguments follow the application catalog's Zod property order. `openuiLibrary` uses `Stack` as its root. The chat library uses `Card` as its root and has different signatures for some shared component names, including `Card(children, sources?)`. [Application catalog](https://github.com/thesysdev/openui/blob/8c5d67df8ea34ecd9faffa43907274b861752f35/packages/react-ui/src/genui-lib/openuiLibrary.tsx) · [Chat catalog](https://github.com/thesysdev/openui/blob/8c5d67df8ea34ecd9faffa43907274b861752f35/packages/react-ui/src/genui-lib/openuiChatLibrary.tsx)
- Kitilix commit `75c8c4092d2fb6cedc956e5f263de6860270481a` uses Kitty 0.51.0 and keeps Kitty's graphics path. KittyUI uses protocol operations shared with Kitty 0.32.2. [Kitilix architecture](https://github.com/vroby65/kitilix/blob/75c8c4092d2fb6cedc956e5f263de6860270481a/ARCHITECTURE.md) · [Kitty graphics protocol](https://sw.kovidgoyal.net/kitty/graphics-protocol/)

## From source to frame

| Module | Responsibility |
| --- | --- |
| `src/parser/` | Extracts source from text or OpenUI Markdown fences, skips script fences, parses expressions, resolves references and evaluates static values. |
| `src/components/` | Checks the supported positional signatures and creates the widget tree. |
| `src/layout/` | Assigns rectangles and handles margins, spacing, wrapping and alignment. Rows use equal-width columns. Baseline alignment uses the start edge. |
| `src/graphics/` | Measures and draws text with Pango, paints the visible frame with Cairo and encodes it in memory. |
| `src/backends/` | Encodes Kitty graphics packets or formats an ANSI text representation. |
| `src/events/` | Owns terminal input, geometry, scrolling and host events. |

The parser accepts forward references, last-definition-wins statements, initial `$state` values, nested positional calls, arrays, objects, field and index access, and arithmetic, comparison, logical and ternary expressions. The pure built-ins are `@Count`, `@First`, `@Last`, `@Sum`, `@Avg`, `@Min` and `@Max`. Array elements with unresolved or cyclic references are omitted. Source size is capped at 1 MiB, and the parser bounds depth and evaluation work.

`--validate` checks whether KittyUI can render a document and reports the first error with a line number. The official conformance suite also covers the full interaction runtime, streaming, structured diagnostics and ECMAScript coercions. KittyUI uses stricter checks for unsupported, invalid or truncated input. `@Exit()` closes the view. `@Emit(id)` sends a numeric event to an explicitly connected host. Documents cannot start processes or open network connections.

## Supported component signatures

| Component | Support |
| --- | --- |
| `TextContent(text, size?)` | Official application catalog signature. |
| `Text(variant, value, subtext?, subtextVariant?, size?)` | Official signature with approximate subtext styling. |
| `CardHeader(title?, subtitle?)` | Official signature. |
| `Stack(children, direction?, gap?, align?, justify?, wrap?)` | Official signature. |
| `Card(children, variant?, direction?, gap?, align?, justify?, wrap?)` | Official application catalog signature. |
| `Separator(orientation?, decorative?)` | Official signature. |
| `BarChart(labels, [Series(category, values)])` | One series. |
| `LineChart(labels, [Series(category, values)])` | One series with linear segments. A null value breaks the line. |
| `Button(label, action?)` | Supports `@Exit()` and `@Emit(id)`. |
| `Heading(text)`, `Row(children, gap?)`, `Column(children, gap?)`, `Divider()` | KittyUI extensions. |
| `Calculator()` | KittyUI keypad with local state and four operations, applied in entry order. |
| `Treemap([Tile(label, weight, caption?, action?)])` | KittyUI extension for proportional, clickable rectangles. |
| `CellGrid(columns, rows, [[row, column, style, text], ...], [row, column]?, surfaces?)` | KittyUI root component for text and color at fixed cell coordinates. |

The CPU history example samples successive readings of the aggregate `/proc/stat` counters. Chart scales adapt to the data and include zero. [Linux kernel documentation](https://docs.kernel.org/filesystems/proc.html)

The Python disk explorer scans the starting filesystem and counts allocated bytes. Hard-linked inodes are counted once. The treemap splits each page along the longer axis in proportion to item weight and keeps small tiles large enough to select where space allows.

## Host sessions

`--session-fd FD` uses an inherited stream socket alongside the initial document on stdin. Activating `@Emit(id)` sends a JSON line such as `{"id":42}`. The host replies with a complete UTF-8 OpenUI document on one newline-terminated line, capped at 1 MiB. The document replaces the current frame within the same alternate screen. Terminal input and graphics stay on `/dev/tty`.

## Cell grid stream

`CellGrid` is a root component. Coordinates start at 1. Each run writes text from a cell to the right edge. The style contains numeric SGR parameters with no escape bytes. An empty style uses the default colors. Omit the caret or set it to `null` to hide it.

`Surface(row, column, height, width, fill, stroke?, radius?)` draws a shape behind the text. Geometry accepts fractional cells. Colors use `#RRGGBB` and the radius is in pixels, with a default of 11. The renderer draws surfaces in array order. An array makes cell backgrounds transparent. In grid streams, an array replaces the previous surfaces. Omit the argument or pass `null` to retain the current array. Changing the grid dimensions resets the surfaces along with the cells.

`--grid-stream` reads one line at a time from stdin and acknowledges commands on stdout. It writes `ready` after probing the terminal. Each OpenUI document applies its runs to the grid. A change in dimensions starts an empty grid. `paint` sends the new frame to `/dev/tty` and replies `ok`. `reset` empties the grid while leaving the current frame visible. `hide` removes the frame, empties the grid and replies `ok`. `quit` or EOF closes the renderer and removes the frame. The caller owns keyboard and mouse input, alternate-screen state and terminal modes after the initial probe.

## Graphics and terminal behavior

KittyUI probes graphics support and reads cell and pixel dimensions with `TIOCGWINSZ`. If the pixel dimensions are missing, it asks the terminal with CSI 14t and falls back to 9×18 pixels per cell. The raster buffer preserves aspect ratio and is capped at 4096 pixels per side.

In `--grid-stream` mode, KittyUI waits up to eight seconds for the graphics probe so a console renderer has time to start. When `TERM_PROGRAM=bcon`, the stream sends CSI X after each image to update the text cell underneath and trigger a redraw in bcon 1.7.1.

The renderer sends in-memory PNG bytes with `t=d,f=100` in Base64 chunks up to 4096 characters. Two image identifiers allow a replacement frame to appear before the old image is removed. Geometry, scroll, theme and F5 can trigger a redraw.

The graphical view uses the alternate screen and enables SGR mouse reporting for interactive widgets. Hit testing uses the latest layout and scroll offset. Tab and Shift+Tab move focus. Enter or Space activates the focused control. Exit removes the application image and restores screen, mouse and terminal settings. A process killed with SIGKILL or an abruptly lost PTY cannot perform this cleanup.

The graphical view enables bracketed paste and restores the previous setting when the terminal reports it. Bytes between paste delimiters are discarded. Interrupt keys are interpreted outside those delimiters.

KittyUI needs no running X11 or Wayland server. The system Cairo package may load X11/XCB client libraries as transitive dependencies. SSH works through a PTY whose local terminal supports Kitty graphics. The ANSI backend preserves text, groups and basic chart summaries.

## Verification and releases

CTest covers parsing, rendering, Kitty chunks, input through pipes, resize, scroll, mouse, keyboard, host events, signal cleanup and the ANSI fallback. The renderer has also been checked in Kitty 0.32.2, Kitilix 0.51.0 and a local OpenSSH PTY session on Linux Mint.

Version tags build and test native Linux executables on Ubuntu 22.04 for x86-64 and ARM64. The workflow uploads the stripped executables to a draft release. The maintainer downloads those exact draft assets and generates `SHA256SUMS` with `# KittyUI <tag>` as its first line, followed by the two SHA-256 entries.

Sign the manifest locally with `ssh-keygen -Y sign -f "$signing_key" -n kittyui-release SHA256SUMS`. Verify the signature against the [pinned public key](../keys/kittyui-release.pub) and verify both asset hashes. Upload `SHA256SUMS` and `SHA256SUMS.sig` to the draft before publishing. The private key stays outside the repository and GitHub Actions. For each new version, update the installer and the README links on both branches.

Further work includes tables, embedded images, more chart series and widgets, watch mode, incremental parsing, and a public C++ library API.
