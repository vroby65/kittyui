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
  CardHeader("System load", "Averages over the last 1, 5, and 15 minutes"),
  BarChart(["1 minute", "5 minutes", "15 minutes"], [Series("Load average", [$load1, $load5, $load15])]),
  Button("Exit", @Exit())
])
OPENUI
