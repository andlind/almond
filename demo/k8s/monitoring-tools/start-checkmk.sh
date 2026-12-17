#!/bin/bash
set -euo pipefail

dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
source "$dir/access-info.sh"
namespace=almond-integrations-checkmk

for file in almond-checkmk-integration check_howru integration.conf proxyurls.conf; do
  if [[ ! -s "$dir/private/checkmk/$file" ]]; then
    echo "Missing private Checkmk file: $dir/private/checkmk/$file" >&2
    exit 1
  fi
done
docker buildx build --platform linux/amd64 --load \
  -f "$dir/checkmk.Dockerfile" -t almond-checkmk:local "$dir"

kubectl create namespace "$namespace" --dry-run=client -o yaml | kubectl apply -f -
credentials="$(kubectl -n "$namespace" get secret checkmk-credentials --ignore-not-found -o name)"
if [[ -z "$credentials" ]]; then
  site="$(kubectl -n "$namespace" get pvc sites --ignore-not-found -o name)"
  if [[ -n "$site" ]]; then
    echo "Checkmk site data exists but its administrator Secret is missing; refusing to replace the password." >&2
    exit 1
  fi
  openssl rand -hex 24 | tr -d '\n' |
    kubectl -n "$namespace" create secret generic checkmk-credentials --from-file=password=/dev/stdin
fi
credentials="$(kubectl -n "$namespace" get secret almond-checkmk-automation --ignore-not-found -o name)"
if [[ -z "$credentials" ]]; then
  site="$(kubectl -n "$namespace" get pvc sites --ignore-not-found -o name)"
  if [[ -n "$site" ]]; then
    echo "Checkmk site data exists but its automation Secret is missing; restore it before starting." >&2
    exit 1
  fi
  openssl rand -hex 32 | tr -d '\n' |
    kubectl -n "$namespace" create secret generic almond-checkmk-automation --from-file=secret=/dev/stdin
fi

kubectl -n "$namespace" create configmap almond-checkmk-bootstrap \
  --from-file="$dir/run-checkmk-integration.sh" \
  --dry-run=client -o yaml | kubectl apply -f -
kubectl -n "$namespace" create secret generic almond-checkmk-config \
  --from-file="$dir/private/checkmk/integration.conf" \
  --from-file="$dir/private/checkmk/proxyurls.conf" \
  --dry-run=client -o yaml | kubectl apply -f -
kubectl apply -f "$dir/checkmk.yaml"
kubectl -n "$namespace" rollout restart deployment/checkmk
kubectl -n "$namespace" rollout status deployment/checkmk --timeout=600s

pid_file="${TMPDIR:-/tmp}/almond-demo-checkmk-port-forward.pid"
log_file="${TMPDIR:-/tmp}/almond-demo-checkmk-port-forward.log"
if [[ -f "$pid_file" ]]; then
  read -r old_pid < "$pid_file"
  if [[ "$old_pid" =~ ^[0-9]+$ ]]; then
    command_line="$(ps -p "$old_pid" -o args= || true)"
    if [[ "$command_line" == *bash*"$dir/checkmk-port-forward.sh"* ]]; then
      kill "$old_pid"
    fi
  fi
  rm -f "$pid_file"
fi
bash "$dir/checkmk-port-forward.sh" >"$log_file" 2>&1 &
pid=$!
printf '%s\n' "$pid" > "$pid_file"
for ((attempt=0; attempt<20; attempt++)); do
  if grep -q 'Forwarding from 127.0.0.1:8087' "$log_file"; then
    show_monitoring_access checkmk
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
echo "Checkmk port-forward failed; port 8087 may already be in use:" >&2
cat "$log_file" >&2
exit 1
