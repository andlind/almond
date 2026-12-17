#!/bin/bash
set -u

child=
stop() {
  if [[ -n "$child" ]]; then
    kill "$child" 2>/dev/null || true
    wait "$child" 2>/dev/null || true
  fi
  exit 0
}
trap stop TERM INT

while true; do
  kubectl -n almond-integrations-checkmk port-forward --address 127.0.0.1 service/checkmk 8087:5000 &
  child=$!
  wait "$child" || true
  child=
  sleep 2 &
  child=$!
  wait "$child" || true
  child=
done
