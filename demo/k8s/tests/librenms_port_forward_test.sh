#!/bin/bash
set -euo pipefail

dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
test_dir="$(mktemp -d "${TMPDIR:-/tmp}/almond-librenms-forward-test.XXXXXX")"
supervisor=
unrelated=
cleanup() {
  for pid in "$supervisor" "$unrelated"; do
    if [[ -n "$pid" ]]; then
      kill "$pid" 2>/dev/null || true
      wait "$pid" 2>/dev/null || true
    fi
  done
  rm -f "$test_dir/kubectl" "$test_dir/calls" "$test_dir/child" \
    "$test_dir/almond-demo-librenms-port-forward.pid"
  rmdir "$test_dir"
}
trap cleanup EXIT

export TMPDIR="$test_dir" TEST_DIR="$test_dir"
export PATH="$test_dir:$PATH"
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
  *" get namespace almond-integrations-librenms "*) echo namespace/almond-integrations-librenms ;;
  *" -n almond-integrations-librenms get deployment "*) echo deployment/librenms ;;
esac
EOF
chmod +x "$test_dir/kubectl"

bash "$dir/monitoring-tools/librenms-port-forward.sh" &
supervisor=$!
echo "$supervisor" > "$test_dir/almond-demo-librenms-port-forward.pid"
for ((attempt=0; attempt<20; attempt++)); do
  [[ -s "$test_dir/child" ]] && break
  sleep 1
done
[[ -s "$test_dir/child" ]] || { echo "LibreNMS forward did not retry." >&2; exit 1; }
read -r child < "$test_dir/child"
bash "$dir/switch_monitoring_k8s.sh" stop
wait "$supervisor"
supervisor=
if kill -0 "$child" 2>/dev/null; then
  echo "Stopping LibreNMS left its forward running." >&2
  exit 1
fi

sleep 300 &
unrelated=$!
echo "$unrelated" > "$test_dir/almond-demo-librenms-port-forward.pid"
bash "$dir/switch_monitoring_k8s.sh" stop
if ! kill -0 "$unrelated" 2>/dev/null; then
  echo "Stopping LibreNMS killed an unrelated process." >&2
  exit 1
fi
echo "LibreNMS port-forward lifecycle tests passed."
