#!/usr/bin/env bash
set -euo pipefail

# Render in a terminal and emit OpenUI when stdout is redirected.
output='cat'
if [[ -t 1 ]]; then
    output="$(dirname -- "$0")/../../build/kittyui"
    [[ -x "$output" ]] || output=kittyui
fi

snapshot=$(date '+%H:%M:%S|%Y-%m-%d · UTC%z')
IFS='|' read -r time day <<< "$snapshot"

"$output" <<OPENUI
root = Card([
  CardHeader("Clock"),
  TextContent("$time", "large-heavy"),
  TextContent("$day")
])
OPENUI
