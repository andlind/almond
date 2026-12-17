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
  kubectl -n almond-integrations-librenms port-forward --address 127.0.0.1 service/librenms 8088:8000 &
  child=$!
  wait "$child" || true
  child=
  sleep 2 &
  child=$!
  wait "$child" || true
  child=
done
