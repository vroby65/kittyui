#!/usr/bin/env bash
set -euo pipefail

output='cat'
if [[ -t 1 ]]; then
    output="$(dirname -- "$0")/../../build/kittyui"
    [[ -x "$output" ]] || output=kittyui
fi

"$output" <<'OPENUI'
root = Card([
  CardHeader("Interactive exit"),
  TextContent("In Kitty or Kitilix, click Exit or press Tab, then Enter."),
  Button("Exit", @Exit())
])
OPENUI
