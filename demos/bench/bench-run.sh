#!/usr/bin/env bash
# bench-run.sh — runs each pair, extracts metrics, writes markdown.
#
# For demos 01-06, 08-16: both binaries print "--- metrics ---" block.
# For demo 07 (HTTP server): both binaries accept 100 requests then exit;
#   metrics come from ab.
#
# Usage: bash demos/bench/bench-run.sh

set -uo pipefail
cd "$(dirname "$0")/../.."

OUT=/tmp/v133-bench
mkdir -p "$OUT"

[[ -x demos/bench/olsrt/01_hello_actor ]] || {
    echo "run first: make -C demos && make -C demos/bench"
    exit 1
}
command -v ab >/dev/null || { echo "need ab"; exit 1; }

# Parse a metrics key from a file that may contain a "--- metrics ---" block
get_metric() {
    awk -v k="$2" '$1==k":" {print $2; exit}' "$1"
}

# Extract the machine info
echo "## Machine spec"
echo
echo "| Field | Value |"
echo "|---|---|"
echo "| CPU | $(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2 | xargs) |"
echo "| Cores | $(nproc) |"
echo "| RAM | $(grep -m1 MemTotal /proc/meminfo | awk '{printf "%.1f GiB\n",$2/1024/1024}') |"
echo "| Kernel | $(uname -r) |"
echo "| Distro | $(. /etc/os-release && echo "$PRETTY_NAME") |"
echo "| Compiler | $(cc --version | head -1) |"
echo "| libuv | $(pkg-config --modversion libuv) |"
echo "| Date | $(date -u +%Y-%m-%dT%H:%M:%SZ) |"
echo

# Fairness annotation per demo
kind() {
    case "$1" in
        03_parallel|04_timers|07_http_server|12_semaphores) echo "native" ;;
        *) echo "built" ;;
    esac
}

# Non-server demos
DEMOS="01_hello_actor 02_channel 03_parallel 04_timers 05_promise 06_dataflow \
       08_coroutines 09_supervisor 10_reactive 11_streams 12_semaphores \
       13_actor_supervisor 14_actor_channel 15_reactive_loop 16_full_stack"

printf '\n## Results\n\n'
printf '| # | Demo | libuv kind | Wall OLSRT (ms) | Wall libuv (ms) | Ratio | Ops/s OLSRT | Ops/s libuv | RSS OLSRT (KB) | RSS libuv (KB) |\n'
printf '|---|---|---|---|---|---|---|---|---|---|\n'

for d in $DEMOS; do
    echo "  $d" >&2
    timeout 60 ./demos/bench/olsrt/$d > "$OUT/$d.olsrt.txt" 2>/dev/null || true
    timeout 60 ./demos/bench/libuv/$d > "$OUT/$d.libuv.txt" 2>/dev/null || true

    ow=$(get_metric "$OUT/$d.olsrt.txt" "wall_time_ms")
    lw=$(get_metric "$OUT/$d.libuv.txt" "wall_time_ms")
    oo=$(get_metric "$OUT/$d.olsrt.txt" "ops_per_sec")
    lo=$(get_metric "$OUT/$d.libuv.txt" "ops_per_sec")
    or_=$(get_metric "$OUT/$d.olsrt.txt" "rss_kb")
    lr=$(get_metric "$OUT/$d.libuv.txt" "rss_kb")

    ratio=$(awk -v a="${ow:-0}" -v b="${lw:-1}" 'BEGIN{ if (b>0) printf "%.2f", a/b; else print "NA" }')
    printf '| %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |\n' \
        "${d%%_*}" "$d" "$(kind $d)" \
        "${ow:-NA}" "${lw:-NA}" "$ratio" \
        "${oo:-NA}" "${lo:-NA}" "${or_:-NA}" "${lr:-NA}"
done

# Demo 07 server: use ab
echo " 07_http_server (via ab)" >&2
printf '| 07 | 07_http_server | native | '

# Run OLSRT server on 8180, libuv on 8181
./demos/bench/olsrt/07_http_server > "$OUT/07.olsrt.txt" 2>&1 &
P=$!; sleep 1
OLSRT_AB=$(ab -n 100 -c 10 -k http://127.0.0.1:8180/ 2>/dev/null || true)
wait $P 2>/dev/null || true
ol_07_wall=$(get_metric "$OUT/07.olsrt.txt" "wall_time_ms")
ol_07_rss=$(get_metric "$OUT/07.olsrt.txt" "rss_kb")
ow_rps=$(echo "$OLSRT_AB" | awk '/Requests per second/{print $4}')
ol_lat=$(echo "$OLSRT_AB" | awk '/Time per request/{print $4; exit}')

./demos/bench/libuv/07_http_server > "$OUT/07.libuv.txt" 2>&1 &
P=$!; sleep 1
LIBUV_AB=$(ab -n 100 -c 10 -k http://127.0.0.1:8181/ 2>/dev/null || true)
wait $P 2>/dev/null || true
lw_07_wall=$(get_metric "$OUT/07.libuv.txt" "wall_time_ms")
lw_07_rss=$(get_metric "$OUT/07.libuv.txt" "rss_kb")
lw_rps=$(echo "$LIBUV_AB" | awk '/Requests per second/{print $4}')
lw_lat=$(echo "$LIBUV_AB" | awk '/Time per request/{print $4; exit}')

ol_wall_ms=${ol_07_wall:-0}; lw_wall_ms=${lw_07_wall:-0}
ol_rss=${ol_07_rss:-0}; lw_rss=${lw_07_rss:-0}
# ratio here is latency ratio (lower is better, so libuv/olsrt means OLSRT faster if >1)
if [[ -z "${lw_rps:-}" || -z "${ow_rps:-}" ]]; then
    ratio07="NA (libuv or ab failed)"
else
    ratio07=$(awk -v a="${ol_lat:-0}" -v b="${lw_lat:-1}" 'BEGIN{ if (b>0) printf "%.2f", a/b; else print "NA" }')
fi
printf '%s | %s | %s | %s | %s | %s | %s |\n' \
    "$ol_wall_ms" "$lw_wall_ms" "$ratio07" "$ow_rps" "$lw_rps" "$ol_rss" "$lw_rss"

# Per-metric appendix
printf '\n## Per-demo detailed metrics\n\n'
for d in $DEMOS; do
    printf '### %s\n\n' "$d"
    printf '**OLSRT** (%s)\n\n```\n' "$(kind $d)"
    cat "$OUT/$d.olsrt.txt" 2>/dev/null || echo "(no output)"
    printf '```\n\n**libuv**\n\n```\n'
    cat "$OUT/$d.libuv.txt" 2>/dev/null || echo "(no output)"
    printf '```\n\n'
done

echo
echo "Report printed. For a saved file, redirect with: bash $0 > /tmp/BENCHMARK.md"
