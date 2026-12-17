#!/bin/bash
set -euo pipefail

dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
source "$dir/access-info.sh"
source "$dir/api-demo-lifecycle.sh"
namespace=almond-integrations-zabbix

if (( $# > 1 )) || [[ -n "${1:-}" && "$1" != --initialize && "$1" != --check ]]; then
  echo "Usage: $0 [--initialize|--check]" >&2
  exit 2
fi

for file in almond-zabbix-integration check_howru almond_howru.sh; do
  if [[ ! -s "$dir/private/zabbix/$file" ]]; then
    echo "Missing private Zabbix file: $dir/private/zabbix/$file" >&2
    exit 1
  fi
done
check_api_demo zabbix "$namespace" zabbix-credentials
[[ "${1:-}" != --check ]] || exit 0
docker buildx build --platform linux/arm64 --load -f "$dir/zabbix.Dockerfile" -t almond-zabbix:local "$dir"
start_api_demo zabbix "$namespace" zabbix-credentials server bootstrap-zabbix.sh \
  'exec /bin/sh /opt/almond/bootstrap/bootstrap-zabbix.sh'

pid_file="${TMPDIR:-/tmp}/almond-demo-zabbix-port-forward.pid"
log_file="${TMPDIR:-/tmp}/almond-demo-zabbix-port-forward.log"
if [[ -f "$pid_file" ]]; then
  read -r old_pid < "$pid_file"
  if [[ "$old_pid" =~ ^[0-9]+$ ]]; then
    command_line="$(ps -p "$old_pid" -o args= || true)"
    if [[ "$command_line" == *bash*"$dir/zabbix-port-forward.sh"* ]]; then
      kill "$old_pid"
    fi
  fi
  rm -f "$pid_file"
fi
bash "$dir/zabbix-port-forward.sh" >"$log_file" 2>&1 &
pid=$!
printf '%s\n' "$pid" > "$pid_file"
for ((attempt=0; attempt<20; attempt++)); do
  if grep -q 'Forwarding from 127.0.0.1:8086' "$log_file"; then
    show_monitoring_access zabbix
    exit 0
  fi
  if ! kill -0 "$pid" 2>/dev/null; then
    break
  fi
  sleep 1
done
kill "$pid" 2>/dev/null || true
wait "$pid" 2>/dev/null || true
rm -f "$pid_file"
echo "Zabbix port-forward failed; port 8086 may already be in use:" >&2
cat "$log_file" >&2
exit 1
