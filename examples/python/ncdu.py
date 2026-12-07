#!/usr/bin/env python3
"""Esplora l'uso del disco in una mappa interattiva di KittyUI."""

import argparse
import json
import os
from pathlib import Path
import socket
import stat
import subprocess
import sys
from dataclasses import dataclass

PAGE_SIZE = 12


@dataclass(slots=True)
class Entry:
    name: str
    size: int
    children: list["Entry"] | None = None


def scan(root: Path) -> tuple[Entry, int]:
    info = root.stat()
    if not stat.S_ISDIR(info.st_mode):
        raise NotADirectoryError(root)
    tree = Entry(root.name, info.st_blocks * 512, [])
    device = info.st_dev
    directories = {info.st_ino}
    hardlinks: set[int] = set()
    skipped = 0

    # Finish a directory after its descendants so the total is available for sorting.
    pending = [(root, tree, info.st_ino)]
    while pending:
        path, node, inode = pending.pop()
        if inode is None:
            node.size += sum(child.size for child in node.children)
            node.children.sort(key=lambda child: (-child.size, child.name))
            continue
        pending.append((path, node, None))
        try:
            fd = os.open(path, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
            try:
                current = os.fstat(fd)
                if (current.st_dev, current.st_ino) != (device, inode):
                    skipped += 1
                    continue
                with os.scandir(fd) as entries:
                    for entry in entries:
                        try:
                            data = entry.stat(follow_symlinks=False)
                        except OSError:
                            skipped += 1
                            continue
                        if data.st_dev != device:
                            skipped += 1
                            continue
                        size = data.st_blocks * 512
                        if stat.S_ISDIR(data.st_mode):
                            if data.st_ino in directories:
                                skipped += 1
                                continue
                            directories.add(data.st_ino)
                            child = Entry(entry.name, size, [])
                            pending.append((path / entry.name, child, data.st_ino))
                        else:
                            if data.st_nlink > 1:
                                if data.st_ino in hardlinks:
                                    size = 0
                                hardlinks.add(data.st_ino)
                            child = Entry(entry.name, size)
                        node.children.append(child)
            finally:
                os.close(fd)
        except OSError:
            skipped += 1
    return tree, skipped


def label(text: str) -> str:
    return "".join(char if char.isprintable() else "�" for char in text)


def size_label(size: int) -> str:
    if size < 1024:
        return f"{size} B"
    amount = float(size)
    for unit in ("KiB", "MiB", "GiB", "TiB", "PiB", "EiB"):
        amount /= 1024
        if amount < 1024 or unit == "EiB":
            return f"{amount:.1f} {unit}"


def quote(text: str) -> str:
    return json.dumps(label(text), ensure_ascii=False)


def page(root: Path, trail: list[tuple[Entry, int]], skipped: int) -> tuple[str, dict]:
    directory, index = trail[-1]
    location = root.joinpath(*(entry.name for entry, _ in trail[1:]))
    entries = directory.children
    count = len(entries)
    pages = max(1, (count + PAGE_SIZE - 1) // PAGE_SIZE)
    summary = f"{size_label(directory.size)} allocati · {count} elementi · pagina {index + 1}/{pages}"
    if skipped:
        summary += f" · {skipped} saltati nella scansione"

    actions = {}
    controls = []
    if len(trail) > 1:
        controls.append('Button("↑ Su", @Emit(0))')
        actions[0] = ("up", None)
    if index > 0:
        controls.append('Button("‹ Precedente", @Emit(1))')
        actions[1] = ("page", index - 1)
    if index + 1 < pages:
        controls.append('Button("Successiva ›", @Emit(2))')
        actions[2] = ("page", index + 1)
    controls.append('Button("Esci", @Exit())')

    children = [f'CardHeader("Spazio su disco", {quote(str(location))})',
                f'TextContent({quote(summary)}, "small")', f'Row([{", ".join(controls)}], "s")']
    tiles = []
    start = index * PAGE_SIZE
    for event_id, entry in enumerate(entries[start:start + PAGE_SIZE], start=10):
        action = ""
        if entry.children is not None:
            actions[event_id] = ("directory", entry)
            action = f", @Emit({event_id})"
        name = f"{entry.name}/" if entry.children is not None else entry.name
        tiles.append(f"Tile({quote(name)}, {max(1, entry.size)}, {quote(size_label(entry.size))}{action})")
    children.append(f'Treemap([{", ".join(tiles)}])' if tiles else 'TextContent("Cartella vuota")')
    return f'root = Stack([{", ".join(children)}], "column", "s")', actions


def show(renderer: str, root: Path, tree: Entry, skipped: int) -> int:
    trail = [(tree, 0)]
    source, actions = page(root, trail, skipped)
    if not sys.stdout.isatty():
        return subprocess.run([renderer, "--backend", "ansi"], input=source.encode()).returncode

    parent, child = socket.socketpair()
    with parent, child:
        fd = child.fileno()
        process = subprocess.Popen([renderer, "--session-fd", str(fd)], stdin=subprocess.PIPE, pass_fds=(fd,))
        child.close()
        try:
            with process.stdin as stdin:
                stdin.write(source.encode())
            with parent.makefile("rb") as events:
                for event in events:
                    action, target = actions[json.loads(event)["id"]]
                    if action == "up":
                        trail.pop()
                    elif action == "directory":
                        trail.append((target, 0))
                    else:
                        trail[-1] = (trail[-1][0], target)
                    source, actions = page(root, trail, skipped)
                    parent.sendall((source + "\n").encode())
        except BrokenPipeError:
            pass
        except BaseException:
            if process.poll() is None:
                process.terminate()
            process.wait()
            raise
        return process.wait()


def main() -> int:
    parser = argparse.ArgumentParser(description="Mappa di utilizzo del disco per Kitty e Kitilix")
    parser.add_argument("directory", nargs="?", type=Path, default=Path.cwd(), help="cartella da analizzare")
    args = parser.parse_args()
    binary = Path(__file__).resolve().parents[2] / "build" / "kittyui"
    renderer = str(binary) if os.access(binary, os.X_OK) else "kittyui"
    try:
        root = args.directory.expanduser().resolve(strict=True)
        if sys.stdout.isatty():
            print(f"Analisi di {label(str(root))}…", file=sys.stderr, flush=True)
        tree, skipped = scan(root)
        return show(renderer, root, tree, skipped)
    except KeyboardInterrupt:
        return 130
    except OSError as error:
        print(f"ncdu.py: {error.strerror or error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
