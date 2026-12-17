#!/bin/bash
set -euo pipefail

dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
test_dir="$(mktemp -d "${TMPDIR:-/tmp}/almond-icinga-test.XXXXXX")"
supervisor=
cleanup() {
  if [[ -n "$supervisor" ]]; then
    kill "$supervisor" 2>/dev/null || true
    wait "$supervisor" 2>/dev/null || true
  fi
  rm -f "$test_dir/kubectl" "$test_dir/calls" "$test_dir/child" \
    "$test_dir/almond-demo-icinga-web-port-forward.pid"
  rmdir "$test_dir"
}
trap cleanup EXIT

export TMPDIR="$test_dir"
export PATH="$test_dir:$PATH"
export TEST_DIR="$test_dir"
cat > "$test_dir/kubectl" <<'EOF'
#!/bin/bash
printf '%s\n' "$*" >> "$TEST_DIR/calls"
case " $* " in
  *" port-forward "*)
    if [[ "$(grep -c 'port-forward' "$TEST_DIR/calls")" -eq 1 ]]; then
      exit 1
    fi
    echo "$$" > "$TEST_DIR/child"
    exec sleep 300
    ;;
  *" get namespace almond-integrations-icinga "*) echo namespace/almond-integrations-icinga ;;
  *" -n almond-integrations-icinga get deployment "*) echo deployment/present ;;
esac
EOF
chmod +x "$test_dir/kubectl"

bash "$dir/monitoring-tools/icinga-web-port-forward.sh" &
supervisor=$!
echo "$supervisor" > "$test_dir/almond-demo-icinga-web-port-forward.pid"
for ((attempt=0; attempt<20; attempt++)); do
  [[ -s "$test_dir/child" ]] && break
  sleep 1
done
[[ -s "$test_dir/child" ]] || { echo "Icinga Web forward did not retry." >&2; exit 1; }
read -r child < "$test_dir/child"
bash "$dir/switch_monitoring_k8s.sh" stop
wait "$supervisor"
supervisor=
if kill -0 "$child" 2>/dev/null; then
  echo "Stopping Icinga Web left its forward running." >&2
  exit 1
fi
for deployment in omd icingadb icinga-redis icinga-database; do
  grep -Fq -- "-n almond-integrations-icinga scale deployment/$deployment --replicas=0" "$test_dir/calls"
done
echo "Icinga Web lifecycle tests passed."
