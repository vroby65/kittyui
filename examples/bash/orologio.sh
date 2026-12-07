#!/usr/bin/env bash
set -euo pipefail

# Mostra la scheda su un terminale. Su una pipe o un file emette OpenUI.
output='cat'
if [[ -t 1 ]]; then
    output="$(dirname -- "$0")/../../build/kittyui"
    [[ -x "$output" ]] || output=kittyui
fi

snapshot=$(date '+%H:%M:%S|%d/%m/%Y · UTC%z')
IFS='|' read -r time day <<< "$snapshot"

"$output" <<OPENUI
root = Card([
  CardHeader("Orologio"),
  TextContent("$time", "large-heavy"),
  TextContent("$day")
])
OPENUI
