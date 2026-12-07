#!/bin/sh
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cmake --install "$root/build" --prefix "${1:-$HOME/.local}"
