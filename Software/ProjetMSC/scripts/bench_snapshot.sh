#!/usr/bin/env bash
set -euo pipefail

PORT="${1:-/dev/ttyUSB0}"
BAUD="${2:-115200}"

if [[ ! -e "$PORT" ]]; then
  echo "Usage: $0 [serial_port=/dev/ttyUSB0] [baud=115200]" >&2
  echo "Serial port not found: $PORT" >&2
  exit 1
fi

stty -F "$PORT" "$BAUD" raw -echo -echoe -echok

TMP_OUT="$(mktemp)"
trap 'rm -f "$TMP_OUT"' EXIT

cat "$PORT" > "$TMP_OUT" &
READER_PID=$!
trap 'kill "$READER_PID" 2>/dev/null || true; wait "$READER_PID" 2>/dev/null || true; rm -f "$TMP_OUT"' EXIT

sleep 0.15
for cmd in status tmc imu gnss; do
  printf '%s\r' "$cmd" > "$PORT"
  sleep 0.35
done
sleep 0.35

kill "$READER_PID" 2>/dev/null || true
wait "$READER_PID" 2>/dev/null || true

cat "$TMP_OUT"
