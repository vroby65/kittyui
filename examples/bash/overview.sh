#!/usr/bin/env bash
set -euo pipefail

# Render in a terminal and emit OpenUI when stdout is redirected.
output='cat'
if [[ -t 1 ]]; then
    output="$(dirname -- "$0")/../../build/kittyui"
    [[ -x "$output" ]] || output=kittyui
fi

path=${1:-/}
disk=$(LC_ALL=C df -Pk -- "$path" | LC_ALL=C awk '
    NR == 2 { printf "%.1f|%.1f|%s", $4 / 1048576, $2 / 1048576, $5; found = 1 }
    END { if (!found) exit 1 }
')
IFS='|' read -r disk_available disk_total disk_percent <<< "$disk"
label=$(printf '%s' "$path" | sed 's/[\\"]/\\&/g')
ram=$(LC_ALL=C awk '
    /^MemTotal:/     { total = $2 }
    /^MemAvailable:/ { available = $2 }
    END {
        if (!total || available == "") exit 1
        used = total - available
        printf "%.1f|%.1f|%.1f|%.0f", available / 1048576, used / 1048576, total / 1048576, 100 * used / total
    }
' /proc/meminfo)
IFS='|' read -r ram_available ram_used ram_total ram_percent <<< "$ram"
snapshot=$(date '+%H:%M:%S|%Y-%m-%d · UTC%z')
IFS='|' read -r time day <<< "$snapshot"
read -r uptime _ < /proc/uptime
read -r load1 load5 load15 _ < /proc/loadavg
seconds=${uptime%%.*}
printf -v elapsed '%d d · %02d h %02d min' \
    "$((seconds / 86400))" "$((seconds / 3600 % 24))" "$((seconds / 60 % 60))"

"$output" <<OPENUI
root = Stack([title, tiles], "column", "l")
title = Card([CardHeader("System overview", "Disk, memory, clock, and load at a glance")])
tiles = Stack([disk, ram, clock, system], "row", "m", "stretch", "start", true)
disk = Card([CardHeader("Disk space", "$label"), TextContent("$disk_available GiB free", "large-heavy"), TextContent("$disk_total GiB total · $disk_percent used")])
ram = Card([CardHeader("Memory"), TextContent("$ram_available GiB available", "large-heavy"), TextContent("$ram_used / $ram_total GiB used · $ram_percent%")])
clock = Card([CardHeader("Clock"), TextContent("$time", "large-heavy"), TextContent("$day")])
system = Card([CardHeader("System", "Uptime and load average"), TextContent("$elapsed", "large-heavy"), TextContent("1 min: $load1 · 5 min: $load5 · 15 min: $load15")])
OPENUI
