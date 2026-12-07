#!/usr/bin/env bash
set -euo pipefail

output='cat'
if [[ -t 1 ]]; then
    output="$(dirname -- "$0")/../../build/kittyui"
    [[ -x "$output" ]] || output=kittyui
fi

"$output" <<'OPENUI'
root = Card([
  CardHeader("Uscita interattiva"),
  TextContent("In Kitty o Kitilix, clicca su Esci oppure premi Tab e poi Invio."),
  Button("Esci", @Exit())
])
OPENUI
