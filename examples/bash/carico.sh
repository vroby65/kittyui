#!/usr/bin/env bash
set -euo pipefail

output='cat'
if [[ -t 1 ]]; then
    output="$(dirname -- "$0")/../../build/kittyui"
    [[ -x "$output" ]] || output=kittyui
fi

read -r load1 load5 load15 _ < /proc/loadavg

"$output" <<OPENUI
root = Card([
  CardHeader("Carico di sistema", "Medie degli ultimi 1, 5 e 15 minuti"),
  BarChart(["1 minuto", "5 minuti", "15 minuti"], [Series("Carico medio", [$load1, $load5, $load15])]),
  Button("Esci", @Exit())
])
OPENUI
