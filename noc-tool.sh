#!/usr/bin/env bash
set -eu
root=$(cd "$(dirname "$0")" && pwd)
bin=${NOC_BIN:-"$root/bin/linux-x86_64/noc-tool"}
if [[ -z ${NOC_BIND:-} && -s "$root/.run/bind" ]]; then read -r NOC_BIND < "$root/.run/bind"; fi
bind=${NOC_BIND:-0.0.0.0}
port=${NOC_PORT:-8765}
threads=${NOC_THREADS:-4}
sessions=${NOC_MAX_SESSIONS:-64}
timeout=${NOC_TIMEOUT:-1200}
action=start
if [[ $# -gt 0 && $1 != -* ]]; then action=$1; shift; fi
usage(){
  echo "Usage: ./noc-tool.sh [start|stop|status|restart|foreground] [--bind IP] [--port 8765] [--threads 4] [--max-sessions 64] [--timeout 1200]"
}
while (($#)); do
  case $1 in -h|--help) usage; exit 0;; esac
  (($#>=2)) || { usage; exit 2; }
  case $1 in
    --bind) bind=$2;; --port) port=$2;; --threads) threads=$2;;
    --max-sessions) sessions=$2;; --timeout) timeout=$2;;
    *) usage; exit 2;;
  esac
  shift 2
done
range(){
  [[ $1 =~ ^[1-9][0-9]{0,5}$ ]] && (( $1 <= $2 )) || { echo "Invalid $3 (1-$2)" >&2; exit 2; }
}
range "$port" 65535 port
range "$threads" 32 threads
range "$sessions" 128 max-sessions
range "$timeout" 86400 timeout
umask 077
dir=${NOC_RUN_DIR:-"$root/.run"}
mkdir -p "$dir"
pidfile="$dir/$port.pid"
log="$dir/$port.log"
args=(--bind "$bind" --port "$port" --threads "$threads" --max-sessions "$sessions" --timeout "$timeout")
running(){
  [[ -s $pidfile ]] && read -r pid birth < "$pidfile" && [[ $pid =~ ^[0-9]+$ && -r /proc/$pid/stat ]] &&
  [[ $(awk '{print $22}' "/proc/$pid/stat" 2>/dev/null) == "$birth" ]] &&
  [[ $(readlink "/proc/$pid/exe") == "$(readlink -f "$bin")" ]]
}
stop(){
  if running; then
    kill -TERM "$pid"
    for i in {1..50}; do running || break; sleep .1; done
    if running; then echo "Process still running" >&2; exit 1; fi
  fi
  rm -f "$pidfile"
}
case $action in
  status) if running; then echo "Running PID $pid, port $port"; else echo "Stopped"; exit 1; fi; exit 0;;
  stop) stop; exit 0;;
  restart) stop;;
  start|foreground) ;;
  *) usage; exit 2;;
esac
if running; then echo "Already running PID $pid"; exit 0; fi
[[ -x $bin ]] || { echo "Missing executable: $bin" >&2; exit 1; }
if [[ $action == foreground ]]; then exec "$bin" "${args[@]}"; fi
nohup "$bin" "${args[@]}" </dev/null >>"$log" 2>&1 &
pid=$!
sleep .5
if ! kill -0 "$pid" 2>/dev/null; then tail -5 "$log" >&2; exit 1; fi
echo "$pid $(awk '{print $22}' "/proc/$pid/stat")" > "$pidfile"
echo "Started PID $pid, $bind:$port, log $log"
