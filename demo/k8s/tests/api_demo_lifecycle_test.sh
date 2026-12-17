#!/bin/bash
set -euo pipefail

dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
test_dir="$(mktemp -d "${TMPDIR:-/tmp}/almond-api-lifecycle-test.XXXXXX")"
cleanup() {
  rm -f "$test_dir/kubectl" "$test_dir/calls" "$test_dir/manifest" "$test_dir/token-created"
  rmdir "$test_dir"
}
trap cleanup EXIT
export REAL_KUBECTL
REAL_KUBECTL="$(command -v kubectl)"
export TEST_DIR="$test_dir" SOURCE_DIR="$dir/monitoring-tools"
export PATH="$test_dir:$PATH"
cat > "$test_dir/kubectl" <<'EOF'
#!/bin/bash
set -euo pipefail
printf '%s\n' "$*" >> "$TEST_DIR/calls"
case "$*" in
  'get namespace '*)
    [[ "$SCENARIO" == fresh || "$SCENARIO" == bootstrap-failed ]] || echo namespace/demo
    ;;
  *' get pvc database '*)
    if [[ "$SCENARIO" == pvc-read-error ]]; then
      echo "PVC access denied." >&2
      exit 1
    fi
    [[ "$SCENARIO" == fresh || "$SCENARIO" == bootstrap-failed || "$SCENARIO" == stale-credentials ]] ||
      echo persistentvolumeclaim/database
    ;;
  *' get pvc data '*)
    [[ "$SCENARIO" == existing || "$SCENARIO" == missing-db-secret || "$SCENARIO" == missing-api-secret || "$SCENARIO" == secret-read-error ]] &&
      echo persistentvolumeclaim/data
    ;;
  *' get secret database-credentials '*)
    if [[ "$SCENARIO" == secret-read-error ]]; then
      echo "Secret access denied." >&2
      exit 1
    fi
    [[ "$SCENARIO" == missing-db-secret ]] || echo secret/database-credentials
    ;;
  *' get secret almond-'*'-api '*)
    if [[ "$SCENARIO" == existing || "$SCENARIO" == missing-db-secret || -e "$TEST_DIR/token-created" ]]; then
      echo secret/api
    fi
    ;;
  *' get secret '*'-credentials '*)
    [[ "$SCENARIO" != missing-api-secret ]] && echo secret/admin
    ;;
  'create namespace '*)
    printf 'apiVersion: v1\nkind: Namespace\nmetadata:\n  name: demo\n'
    ;;
  'create --dry-run=client -f '*)
    exec "$REAL_KUBECTL" "$@"
    ;;
  *'create secret generic '*)
    if [[ "$*" == *'/dev/stdin'* ]]; then
      value="$(cat)"
      [[ -n "$value" ]] || { echo "Empty Secret" >&2; exit 1; }
    fi
    if [[ "$*" == *"almond-$TOOL-api "* ]]; then
      touch "$TEST_DIR/token-created"
    fi
    ;;
  *' exec '*)
    [[ "$SCENARIO" != bootstrap-failed ]] || exit 1
    if [[ "$TOOL" == zabbix ]]; then
      printf '%064d' 1
    else
      printf '1|exampletoken'
    fi
    ;;
  'apply -f -')
    input="$(cat)"
    if [[ "$input" == *'"kind": "List"'* ]]; then
      printf '%s\n' "$input" > "$TEST_DIR/manifest"
    fi
    ;;
esac
exit 0
EOF
chmod +x "$test_dir/kubectl"

run_start() {
  TOOL="$1" SCENARIO="$2" bash -c '
    set -euo pipefail
    dir="$SOURCE_DIR"
    source "$dir/api-demo-lifecycle.sh"
    if [[ "$TOOL" == zabbix ]]; then
      start_api_demo zabbix almond-integrations-zabbix zabbix-credentials server bootstrap-zabbix.sh bootstrap
    else
      start_api_demo librenms almond-integrations-librenms librenms-credentials web bootstrap-librenms.php bootstrap
    fi
  '
}

for tool in zabbix librenms; do
  : > "$test_dir/calls"
  run_start "$tool" fresh
  test -f "$test_dir/token-created"
  jq -e --arg tool "$tool" '
    [.items[] | select(.kind == "Deployment" and .metadata.name == $tool) |
      .spec.template.spec.containers[] | select(.name == "almond-integration")] | length == 0
  ' "$test_dir/manifest" >/dev/null
  grep -q "create secret generic $tool-credentials\\|create secret generic librenms-credentials" "$test_dir/calls"
  rm -f "$test_dir/token-created" "$test_dir/manifest"

  : > "$test_dir/calls"
  run_start "$tool" existing
  if grep -Eq 'create secret generic| exec ' "$test_dir/calls"; then
    echo "$tool restart replaced credentials." >&2
    exit 1
  fi

  for scenario in missing-db-secret missing-api-secret stale-credentials bootstrap-failed pvc-read-error secret-read-error; do
    : > "$test_dir/calls"
    if run_start "$tool" "$scenario"; then
      echo "$tool should refuse scenario: $scenario" >&2
      exit 1
    fi
    if [[ -e "$test_dir/token-created" ]]; then
      echo "$tool stored an API token after failed bootstrap." >&2
      exit 1
    fi
    if [[ "$scenario" != bootstrap-failed ]] && grep -q '^create namespace ' "$test_dir/calls"; then
      echo "$tool changed resources after failed preflight." >&2
      exit 1
    fi
  done
  rm -f "$test_dir/manifest"
done
echo "API demo fresh-start, restart and credential-safety tests passed."
