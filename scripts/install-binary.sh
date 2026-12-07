#!/bin/sh
set -eu

if [ "$(uname -s)" != Linux ]; then
    printf '%s\n' 'I binari di KittyUI sono disponibili per Linux.' >&2
    exit 1
fi

case "$(uname -m)" in
    x86_64) arch=x86_64 ;;
    aarch64|arm64) arch=aarch64 ;;
    *)
        printf '%s\n' 'Architettura non disponibile. Consulta le istruzioni per compilare KittyUI.' >&2
        exit 1
        ;;
esac

prefix=${1:-$HOME/.local}
download=$(mktemp)
trap 'rm -f -- "$download"' EXIT
curl -fsSL "https://github.com/vroby65/kittyui/releases/latest/download/kittyui-linux-$arch" -o "$download"
install -D -m 755 "$download" "$prefix/bin/kittyui"
printf 'KittyUI installato in %s/bin/kittyui\n' "$prefix"
