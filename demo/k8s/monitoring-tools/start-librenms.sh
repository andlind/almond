#!/bin/bash
set -euo pipefail

dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
source "$dir/access-info.sh"
source "$dir/api-demo-lifecycle.sh"
namespace=almond-integrations-librenms
mode="${1:-}"
if (( $# > 1 )) || [[ -n "$mode" && "$mode" != --initialize && "$mode" != --check ]]; then
  echo "Usage: $0 [--initialize|--check]" >&2
  exit 2
fi

for file in almond-librenms-integration check_howru libjsoncpp.so.26; do
  if [[ ! -s "$dir/private/librenms/$file" ]]; then
    echo "Missing private LibreNMS file: $dir/private/librenms/$file" >&2
    exit 1
  fi
done
check_api_demo librenms "$namespace" librenms-credentials
[[ "$mode" != --check ]] || exit 0

docker buildx build --platform linux/arm64 --load -f "$dir/librenms.Dockerfile" -t almond-librenms:local "$dir"
start_api_demo librenms "$namespace" librenms-credentials web bootstrap-librenms.php \
  "exec su -s /bin/sh librenms -c 'php /opt/almond/bootstrap/bootstrap-librenms.php'"

pid_file="${TMPDIR:-/tmp}/almond-demo-librenms-port-forward.pid"
log_file="${TMPDIR:-/tmp}/almond-demo-librenms-port-forward.log"
if [[ -f "$pid_file" ]]; then
  read -r old_pid < "$pid_file"
  if [[ "$old_pid" =~ ^[0-9]+$ ]]; then
    command_line="$(ps -p "$old_pid" -o args= || true)"
    if [[ "$command_line" == *bash*"$dir/librenms-port-forward.sh"* ]]; then
      kill "$old_pid"
    fi
  fi
  rm -f "$pid_file"
fi
bash "$dir/librenms-port-forward.sh" >"$log_file" 2>&1 &
pid=$!
printf '%s\n' "$pid" > "$pid_file"
for ((attempt=0; attempt<20; attempt++)); do
  if grep -q 'Forwarding from 127.0.0.1:8088' "$log_file"; then
    show_monitoring_access librenms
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
echo "LibreNMS port-forward failed; port 8088 may already be in use:" >&2
cat "$log_file" >&2
exit 1
