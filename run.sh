#!/bin/bash
# Listen for the SE/30's WiFi232 and hand each call to the bridge.
# Usage: ./run.sh [bridge options]   e.g.  ./run.sh --cwd ~/code/myproject
#                                         ./run.sh --projects ~/code --files ro
# bridge.py does the listening itself (--listen), one bridge per call.
# An --allow of your own replaces WIFI232_IP.
DIR="$(cd "$(dirname "$0")" && pwd)"
WIFI232_IP="${WIFI232_IP:-192.168.0.9}"
PORT="${PORT:-2324}"

ALLOW=(--allow "$WIFI232_IP")
for arg in "$@"; do
  case "$arg" in --allow|--allow=*) ALLOW=() ;; esac
done

exec "$DIR/.venv/bin/python" -u "$DIR/bridge.py" --listen "$PORT" "${ALLOW[@]}" "$@"
