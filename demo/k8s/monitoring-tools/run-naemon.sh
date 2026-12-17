#!/bin/bash
set -euo pipefail

omd_pid=
integration_pid=
cleanup() {
  rm -f /run/almond-naemon-integration.pid
  if [[ -n "$integration_pid" ]]; then
    kill "$integration_pid" 2>/dev/null || true
  fi
  if [[ -n "$omd_pid" ]]; then
    kill "$omd_pid" 2>/dev/null || true
  fi
}
trap cleanup EXIT
trap 'exit 0' TERM INT

/root/start.sh &
omd_pid=$!
for ((attempt=0; attempt<300; attempt++)); do
  if ! kill -0 "$omd_pid" 2>/dev/null; then
    echo "OMD exited before Naemon started." >&2
    exit 1
  fi
  if omd status demo naemon 2>/dev/null | grep -Eq '^naemon:[[:space:]]+running'; then
    break
  fi
  sleep 2
done
if (( attempt == 300 )); then
  echo "Timed out waiting for Naemon." >&2
  exit 1
fi

cd /opt/almond/integrations
./almond-naemon-integration &
integration_pid=$!
printf '%s\n' "$integration_pid" > /run/almond-naemon-integration.pid

while kill -0 "$omd_pid" 2>/dev/null && kill -0 "$integration_pid" 2>/dev/null; do
  sleep 5
done
echo "OMD or the Almond Naemon integration exited unexpectedly." >&2
exit 1
