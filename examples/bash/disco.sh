#!/usr/bin/env bash
set -euo pipefail

# Mostra la scheda su un terminale. Su una pipe o un file emette OpenUI.
output='cat'
if [[ -t 1 ]]; then
    output="$(dirname -- "$0")/../../build/kittyui"
    [[ -x "$output" ]] || output=kittyui
fi

path=${1:-/}
usage=$(LC_ALL=C df -Pk -- "$path" | LC_ALL=C awk '
    NR == 2 {
        printf "  TextContent(\"%.1f GiB liberi\", \"large-heavy\"),\n", $4 / 1048576
        printf "  TextContent(\"%.1f GiB totali · %s occupato\")\n", $2 / 1048576, $5
        found = 1
    }
    END { if (!found) exit 1 }
')
label=$(printf '%s' "$path" | sed 's/[\\"]/\\&/g')

printf 'root = Card([\n  CardHeader("Spazio su disco", "%s"),\n%s\n])\n' "$label" "$usage" | "$output"
