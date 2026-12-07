#!/usr/bin/env bash
set -euo pipefail

output='cat'
if [[ -t 1 ]]; then
    output="$(dirname -- "$0")/../../build/kittyui"
    [[ -x "$output" ]] || output=kittyui
    printf 'Raccolgo 6 campioni della CPU, uno al secondo…\n' >&2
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
  CardHeader("Utilizzo della CPU nel tempo", "Percentuale su tutti i core · scala automatica"),
  LineChart([${labels[*]}], [Series("CPU (%)", [${samples[*]}])]),
  Button("Esci", @Exit())
])
OPENUI
