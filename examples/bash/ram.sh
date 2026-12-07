#!/usr/bin/env bash
set -euo pipefail

# Mostra la scheda su un terminale. Su una pipe o un file emette OpenUI.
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
        printf "  CardHeader(\"Memoria RAM\"),\n"
        printf "  TextContent(\"%.1f GiB disponibili\", \"large-heavy\"),\n", available / 1048576
        printf "  TextContent(\"%.1f / %.1f GiB in uso · %.0f%%\")\n", used / 1048576, total / 1048576, 100 * used / total
        printf "])\n"
    }
' /proc/meminfo | "$output"
