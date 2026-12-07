#!/usr/bin/env bash
set -euo pipefail

output='cat'
if [[ -t 1 ]]; then
    output="$(dirname -- "$0")/../../build/kittyui"
    [[ -x "$output" ]] || output=kittyui
fi

"$output" <<'OPENUI'
root = Stack([CardHeader("Calcolatrice"), Calculator()], "column", "s", "center")
OPENUI
