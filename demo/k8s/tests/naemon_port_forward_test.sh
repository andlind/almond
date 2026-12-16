#!/bin/bash
set -euo pipefail

dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
test_dir="$(mktemp -d "${TMPDIR:-/tmp}/almond-forward-test.XXXXXX")"
supervisor=
unrelated=
cleanup() {
  if [[ -n "$supervisor" ]]; then
    kill "$supervisor" 2>/dev/null || true
    wait "$supervisor" 2>/dev/null || true
  fi
  if [[ -n "$unrelated" ]]; then
    kill "$unrelated" 2>/dev/null || true
    wait "$unrelated" 2>/dev/null || true
  fi
  rm -f "$test_dir/kubectl" "$test_dir/calls" "$test_dir/child" \
    "$test_dir/almond-demo-naemon-port-forward.pid"
  rmdir "$test_dir"
}
trap cleanup EXIT

export TMPDIR="$test_dir"
export PATH="$test_dir:$PATH"
export TEST_DIR="$test_dir"
cat > "$test_dir/kubectl" <<'EOF'
#!/bin/bash
if [[ "$*" == *"port-forward"* ]]; then
  echo attempt >> "$TEST_DIR/calls"
  if [[ "$(wc -l < "$TEST_DIR/calls")" -eq 1 ]]; then
    exit 1
  fi
  echo "$$" > "$TEST_DIR/child"
  exec sleep 300
fi
EOF
chmod +x "$test_dir/kubectl"

bash "$dir/monitoring-tools/naemon-port-forward.sh" &
supervisor=$!
echo "$supervisor" > "$test_dir/almond-demo-naemon-port-forward.pid"
for ((attempt=0; attempt<20; attempt++)); do
  [[ -s "$test_dir/child" ]] && break
  sleep 1
done
[[ -s "$test_dir/child" ]] || { echo "Forward did not retry." >&2; exit 1; }
read -r child < "$test_dir/child"
bash "$dir/switch_monitoring_k8s.sh" stop
wait "$supervisor"
supervisor=
if kill -0 "$child" 2>/dev/null; then
  echo "Stopping the forward left its child running." >&2
  exit 1
fi

sleep 300 &
unrelated=$!
echo "$unrelated" > "$test_dir/almond-demo-naemon-port-forward.pid"
bash "$dir/switch_monitoring_k8s.sh" stop
if ! kill -0 "$unrelated" 2>/dev/null; then
  echo "Stopping the forward killed an unrelated process." >&2
  exit 1
fi
echo "Naemon port-forward tests passed."
