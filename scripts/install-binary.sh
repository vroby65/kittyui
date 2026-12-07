#!/bin/sh
set -eu

version=v0.1.1
allowed_signer='kittyui-release namespaces="kittyui-release" ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIPpUTCkkmM2G4FZCL2jK5chS9RSfza3PrERSuB6yZ0Kx'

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
if ! command -v ssh-keygen >/dev/null; then
    printf '%s\n' 'Install openssh-client to verify the release signature.' >&2
    exit 1
fi

prefix=${1:-$HOME/.local}
asset="kittyui-linux-$arch"
release="https://github.com/vroby65/kittyui/releases/download/$version"
download=$(mktemp -d)
staged=
cleanup() {
    rm -rf -- "$download"
    if [ -n "$staged" ]; then rm -f -- "$staged"; fi
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

for file in SHA256SUMS SHA256SUMS.sig; do
    curl -fsSL "$release/$file" -o "$download/$file"
done
printf '%s\n' "$allowed_signer" > "$download/allowed-signers"
ssh-keygen -Y verify -f "$download/allowed-signers" -I kittyui-release -n kittyui-release \
    -s "$download/SHA256SUMS.sig" < "$download/SHA256SUMS" >/dev/null
IFS= read -r header < "$download/SHA256SUMS"
if [ "$header" != "# KittyUI $version" ]; then
    printf '%s\n' 'The signed manifest does not match the requested version.' >&2
    exit 1
fi

if ! hash=$(awk -v asset="$asset" '
    $2 == asset { count++; hash = $1 }
    END {
        if (count != 1 || length(hash) != 64 || hash !~ /^[0-9a-f]+$/) exit 1
        print hash
    }
' "$download/SHA256SUMS"); then
    printf '%s\n' 'The signed manifest has no unique SHA-256 entry for this executable.' >&2
    exit 1
fi
curl -fsSL "$release/$asset" -o "$download/$asset"
(
    cd -- "$download"
    printf '%s  %s\n' "$hash" "$asset" | sha256sum --strict -c -
)

mkdir -p -- "$prefix/bin"
staged=$(mktemp "$prefix/bin/.kittyui.XXXXXX")
install -m 755 -- "$download/$asset" "$staged"
mv -fT -- "$staged" "$prefix/bin/kittyui"
staged=
printf 'Installed KittyUI at %s/bin/kittyui\n' "$prefix"
