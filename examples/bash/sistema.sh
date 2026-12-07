#!/usr/bin/env bash
set -euo pipefail

# Mostra la scheda su un terminale. Su una pipe o un file emette OpenUI.
output='cat'
if [[ -t 1 ]]; then
    output="$(dirname -- "$0")/../../build/kittyui"
    [[ -x "$output" ]] || output=kittyui
fi

read -r uptime _ < /proc/uptime
read -r load1 load5 load15 _ < /proc/loadavg
seconds=${uptime%%.*}
printf -v elapsed '%d g · %02d h %02d min' \
    "$((seconds / 86400))" "$((seconds / 3600 % 24))" "$((seconds / 60 % 60))"

"$output" <<OPENUI
root = Card([
  CardHeader("Sistema", "Tempo dall’avvio e carico medio"),
  TextContent("$elapsed", "large-heavy"),
  TextContent("1 min: $load1   ·   5 min: $load5   ·   15 min: $load15")
])
OPENUI
