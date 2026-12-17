#!/bin/bash
set -euo pipefail

source_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../monitoring-tools" && pwd)"
case "${1:-}" in
  zabbix|librenms) tool="$1" ;;
  *) echo "Usage: $0 zabbix|librenms" >&2; exit 2 ;;
esac
namespace="almond-lifecycle-test-$tool-$$"
dir="$(mktemp -d "${TMPDIR:-/tmp}/almond-runtime-test.XXXXXX")"
cleanup() {
  local status=$? volumes volume
  if (( status != 0 )); then
    kubectl -n "$namespace" get pods >&2 || true
    for container in server web dispatcher almond-integration; do
      kubectl -n "$namespace" logs "deployment/$tool" -c "$container" --tail=35 >&2 || true
    done
    kubectl -n "$namespace" get events --sort-by=.lastTimestamp >&2 || true
  fi
  volumes="$(kubectl -n "$namespace" get pvc --ignore-not-found -o jsonpath='{.items[*].spec.volumeName}')" || status=1
  kubectl delete namespace "$namespace" --ignore-not-found --wait=true --timeout=180s || status=1
  for volume in $volumes; do
    kubectl wait --for=delete "pv/$volume" --timeout=180s || status=1
  done
  rm -f "$dir/$tool.yaml" "$dir/run-$tool-integration.sh" \
    "$dir/bootstrap-zabbix.sh" "$dir/bootstrap-librenms.php"
  rmdir "$dir"
  exit "$status"
}
trap cleanup EXIT

kubectl create --dry-run=client -f "$source_dir/$tool.yaml" -o json |
  jq -s --arg namespace "$namespace" '{apiVersion:"v1",kind:"List",items:map(
    if .kind == "Namespace" then .metadata.name = $namespace
    else .metadata.namespace = $namespace end
  )}' > "$dir/$tool.yaml"
ln -s "$source_dir/run-$tool-integration.sh" "$dir/run-$tool-integration.sh"
ln -s "$source_dir/bootstrap-zabbix.sh" "$dir/bootstrap-zabbix.sh"
ln -s "$source_dir/bootstrap-librenms.php" "$dir/bootstrap-librenms.php"
source "$source_dir/api-demo-lifecycle.sh"
start() {
  if [[ "$tool" == zabbix ]]; then
    start_api_demo zabbix "$namespace" zabbix-credentials server bootstrap-zabbix.sh \
      'exec /bin/sh /opt/almond/bootstrap/bootstrap-zabbix.sh'
  else
    start_api_demo librenms "$namespace" librenms-credentials web bootstrap-librenms.php \
      "exec su -s /bin/sh librenms -c 'php /opt/almond/bootstrap/bootstrap-librenms.php'"
  fi
}
credentials() {
  kubectl -n "$namespace" get secret "almond-$tool-api" "$tool-credentials" -o json |
    jq -Sc '[.items[].data]' | shasum -a 256
}

docker buildx build --platform linux/arm64 --load -f "$source_dir/$tool.Dockerfile" \
  -t "almond-$tool:local" "$source_dir"
start
before="$(credentials)"
if [[ "$tool" == zabbix ]]; then
  kubectl -n "$namespace" exec deployment/zabbix -c server -- sh -c '
    password="$(cat /opt/almond/admin/password)"
    jq -nc --arg password "$password" \
      '\''{jsonrpc:"2.0",method:"user.login",params:{username:"Admin",password:$password},id:1}'\'' |
      curl -fsS -H "Content-Type: application/json-rpc" --data-binary @- http://localhost:8080/api_jsonrpc.php |
      jq -e '\''.result | type == "string"'\'' >/dev/null
  '
fi
start
[[ "$before" == "$(credentials)" ]] || { echo "Restart changed credentials." >&2; exit 1; }
kubectl -n "$namespace" logs "deployment/$tool" -c almond-integration --tail=20
echo "$tool fresh installation and retained-credential restart passed."
