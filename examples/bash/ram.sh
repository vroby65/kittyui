#!/usr/bin/env bash
set -euo pipefail

# Render in a terminal and emit OpenUI when stdout is redirected.
output='cat'
if [[ -t 1 ]]; then
    output="$(dirname -- "$0")/../../build/kittyui"
    [[ -x "$output" ]] || output=kittyui
fi

LC_ALL=C awk '
    /^MemTotal:/     { total = $2 }
    /^MemAvailable:/ { available = $2 }
    END {
        if (!total || available == "") exit 1
        used = total - available
        printf "root = Card([\n"
        printf "  CardHeader(\"Memory\"),\n"
        printf "  TextContent(\"%.1f GiB available\", \"large-heavy\"),\n", available / 1048576
        printf "  TextContent(\"%.1f / %.1f GiB used · %.0f%%\")\n", used / 1048576, total / 1048576, 100 * used / total
        printf "])\n"
    }
' /proc/meminfo | "$output"
