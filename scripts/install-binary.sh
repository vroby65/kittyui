#!/bin/sh
set -eu

if [ "$(uname -s)" != Linux ]; then
    printf '%s\n' 'KittyUI release binaries are available for Linux.' >&2
    exit 1
fi

case "$(uname -m)" in
    x86_64) arch=x86_64 ;;
    aarch64|arm64) arch=aarch64 ;;
    *)
        printf '%s\n' 'Unsupported architecture. See the README for build instructions.' >&2
        exit 1
        ;;
esac

prefix=${1:-$HOME/.local}
download=$(mktemp)
trap 'rm -f -- "$download"' EXIT
curl -fsSL "https://github.com/vroby65/kittyui/releases/latest/download/kittyui-linux-$arch" -o "$download"
install -D -m 755 "$download" "$prefix/bin/kittyui"
printf 'Installed KittyUI at %s/bin/kittyui\n' "$prefix"
