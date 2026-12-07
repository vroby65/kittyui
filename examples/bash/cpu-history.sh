#!/usr/bin/env bash
set -euo pipefail

output='cat'
if [[ -t 1 ]]; then
    output="$(dirname -- "$0")/../../build/kittyui"
    [[ -x "$output" ]] || output=kittyui
    printf 'Collecting six CPU samples, one per second…\n' >&2
fi

read_cpu() {
    local user nice system idle iowait irq softirq steal
    read -r _ user nice system idle iowait irq softirq steal _ < /proc/stat
    busy=$((user + nice + system + irq + softirq))
    total=$((busy + idle + iowait + steal))
}

labels=()
samples=()
read_cpu
for second in {1..6}; do
    previous_busy=$busy
    previous_total=$total
    sleep 1
    read_cpu
    active=$((busy - previous_busy))
    elapsed=$((total - previous_total))

    sample=null
    if (( elapsed > 0 && active >= 0 && active <= elapsed )); then
        tenths=$(((1000 * active + elapsed / 2) / elapsed))
        printf -v sample '%d.%d' "$((tenths / 10))" "$((tenths % 10))"
    fi
    labels+=("\"$second s\"")
    samples+=("$sample")
done

IFS=,
"$output" <<OPENUI
root = Card([
  CardHeader("CPU usage over time", "Percentage across all cores · automatic scale"),
  LineChart([${labels[*]}], [Series("CPU (%)", [${samples[*]}])]),
  Button("Exit", @Exit())
])
OPENUI
