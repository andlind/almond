#!/bin/bash
set -euo pipefail

dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
source "$dir/access-info.sh"
case "${1:-}" in
  icinga|naemon) tool="$1" ;;
  *) echo "Usage: bash start-omd.sh icinga|naemon" >&2; exit 2 ;;
esac
namespace="almond-integrations-$tool"

if [[ "$tool" == naemon ]]; then
  for file in almond-naemon-integration check_howru libjsoncpp.so.26 integration.conf proxyurls.conf htpasswd; do
    if [[ ! -s "$dir/private/$file" ]]; then
      echo "Missing private Naemon file: $dir/private/$file" >&2
      echo "See the Naemon setup instructions in README.txt." >&2
      exit 1
    fi
  done
  docker build -f "$dir/naemon.Dockerfile" -t almond-naemon:local "$dir"
else
  for file in almond-icinga-integration check_howru integration.conf proxyurls.conf icinga-api-password; do
    if [[ ! -s "$dir/private/icinga/$file" ]]; then
      echo "Missing private Icinga file: $dir/private/icinga/$file" >&2
      exit 1
    fi
  done
  docker build -f "$dir/icinga.Dockerfile" -t almond-icinga:local "$dir"
fi

kubectl create namespace "$namespace" --dry-run=client -o yaml | kubectl apply -f -
kubectl -n "$namespace" create configmap omd-setup \
  --from-file=playbook.yml="$dir/$tool-playbook.yaml" \
  --dry-run=client -o yaml | kubectl apply -f -
if [[ "$tool" == naemon ]]; then
  kubectl -n "$namespace" create configmap almond-naemon-bootstrap \
    --from-file="$dir/prepare-naemon.sh" \
    --from-file="$dir/run-naemon.sh" \
    --from-file="$dir/naemon-ready.sh" \
    --from-file="$dir/reload-naemon.sh" \
    --dry-run=client -o yaml | kubectl apply -f -
  kubectl -n "$namespace" create secret generic almond-naemon-config \
    --from-file="$dir/private/integration.conf" \
    --from-file="$dir/private/proxyurls.conf" \
    --from-file="$dir/private/htpasswd" \
    --dry-run=client -o yaml | kubectl apply -f -
  kubectl -n "$namespace" apply -k "$dir"
  kubectl -n "$namespace" rollout restart deployment/omd
else
  kubectl -n "$namespace" create configmap almond-icinga-bootstrap \
    --from-file="$dir/prepare-icinga.sh" \
    --from-file="$dir/run-icinga.sh" \
    --from-file="$dir/icinga-ready.sh" \
    --from-file="$dir/reload-icinga.sh" \
    --dry-run=client -o yaml | kubectl apply -f -
  kubectl -n "$namespace" create configmap icinga-db-init \
    --from-file=init.sh="$dir/icinga-db-init.sh" \
    --dry-run=client -o yaml | kubectl apply -f -
  kubectl -n "$namespace" create secret generic almond-icinga-config \
    --from-file="$dir/private/icinga/integration.conf" \
    --from-file="$dir/private/icinga/proxyurls.conf" \
    --dry-run=client -o yaml | kubectl apply -f -

  if [[ -z "$(kubectl -n "$namespace" get secret icinga-web-credentials --ignore-not-found -o name)" ]]; then
    secret_dir="$(mktemp -d "${TMPDIR:-/tmp}/almond-icinga-secrets.XXXXXX")"
    cleanup_secrets() {
      rm -f "$secret_dir/integration-password" "$secret_dir/web-api-password" \
        "$secret_dir/redis-password" "$secret_dir/database-password" \
        "$secret_dir/database-root-password" "$secret_dir/web-password"
      rmdir "$secret_dir"
    }
    trap cleanup_secrets EXIT
    chmod 700 "$secret_dir"
    tr -d '\r\n' < "$dir/private/icinga/icinga-api-password" > "$secret_dir/integration-password"
    for key in web-api-password redis-password database-password database-root-password web-password; do
      printf '%s' "$(openssl rand -hex 32)" > "$secret_dir/$key"
    done
    kubectl -n "$namespace" create secret generic icinga-web-credentials \
      --from-file="$secret_dir/integration-password" \
      --from-file="$secret_dir/web-api-password" \
      --from-file="$secret_dir/redis-password" \
      --from-file="$secret_dir/database-password" \
      --from-file="$secret_dir/database-root-password" \
      --from-file="$secret_dir/web-password"
    cleanup_secrets
    trap - EXIT
  else
    if ! kubectl -n "$namespace" get secret icinga-web-credentials \
      -o jsonpath='{.data.integration-password}' | base64 -d |
      cmp -s - <(tr -d '\r\n' < "$dir/private/icinga/icinga-api-password"); then
      echo "Existing Icinga API credentials differ from the private bundle." >&2
      exit 1
    fi
  fi

  kubectl kustomize "$dir/icinga-overlay" --load-restrictor LoadRestrictionsNone |
    kubectl -n "$namespace" apply -f -
  kubectl -n "$namespace" rollout restart deployment/omd
  kubectl -n "$namespace" rollout status deployment/icinga-database --timeout=600s
  kubectl -n "$namespace" rollout status deployment/icinga-redis --timeout=600s
  kubectl -n "$namespace" rollout status deployment/icingadb --timeout=600s
fi
kubectl -n "$namespace" rollout status deployment/omd --timeout=600s
kubectl -n "$namespace" exec deployment/omd -- omd status demo
if [[ "$tool" == naemon ]]; then
  pid_file="${TMPDIR:-/tmp}/almond-demo-naemon-port-forward.pid"
  log_file="${TMPDIR:-/tmp}/almond-demo-naemon-port-forward.log"
  bash "$dir/naemon-port-forward.sh" >"$log_file" 2>&1 &
  pid=$!
  printf '%s\n' "$pid" > "$pid_file"
  for ((attempt=0; attempt<20; attempt++)); do
    if grep -q 'Forwarding from 127.0.0.1:8443' "$log_file"; then
      show_monitoring_access naemon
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
  echo "Naemon port-forward failed; port 8443 may already be in use:" >&2
  cat "$log_file" >&2
  exit 1
fi
pid_file="${TMPDIR:-/tmp}/almond-demo-icinga-web-port-forward.pid"
log_file="${TMPDIR:-/tmp}/almond-demo-icinga-web-port-forward.log"
bash "$dir/icinga-web-port-forward.sh" >"$log_file" 2>&1 &
pid=$!
printf '%s\n' "$pid" > "$pid_file"
for ((attempt=0; attempt<20; attempt++)); do
  if grep -q 'Forwarding from 127.0.0.1:8089' "$log_file"; then
    show_monitoring_access icinga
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
echo "Icinga Web port-forward failed; port 8089 may already be in use:" >&2
cat "$log_file" >&2
exit 1
