#!/bin/bash
set -euo pipefail

dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
test_dir="$(mktemp -d "${TMPDIR:-/tmp}/almond-credentials-test.XXXXXX")"
cleanup() {
  find "$test_dir" -type f -delete
  find "$test_dir" -depth -type d -exec rmdir {} \;
}
trap cleanup EXIT
mkdir -p "$test_dir/demo/private/icinga" "$test_dir/demo/private/checkmk"
for file in start-omd.sh start-checkmk.sh access-info.sh; do
  cp "$dir/monitoring-tools/$file" "$test_dir/demo/"
done
for file in almond-naemon-integration check_howru libjsoncpp.so.26 integration.conf proxyurls.conf \
  icinga/almond-icinga-integration icinga/check_howru icinga/integration.conf icinga/proxyurls.conf \
  checkmk/almond-checkmk-integration checkmk/check_howru checkmk/integration.conf checkmk/proxyurls.conf; do
  printf 'fixture\n' > "$test_dir/demo/private/$file"
done
export TEST_DIR="$test_dir" PATH="$test_dir:$PATH"
export TMPDIR="$test_dir"
cat > "$test_dir/docker" <<'EOF'
#!/bin/bash
exit 0
EOF
cat > "$test_dir/kubectl" <<'EOF'
#!/bin/bash
set -euo pipefail
printf '%s\n' "$*" >> "$TEST_DIR/calls"
case "$*" in
  *' get secret '*)
    if [[ "$SCENARIO" == secret-read-error ]]; then
      echo "Secret access denied." >&2
      exit 42
    fi
    if [[ "$SCENARIO" == existing || ( "$SCENARIO" == missing-automation && "$*" == *'get secret checkmk-credentials '* ) ]]; then
      if [[ "$*" == *jsonpath* ]]; then
        printf 'omdadmin:examplehash' | base64
      else
        echo secret/present
      fi
    fi
    ;;
  *' get pvc '*)
    if [[ "$SCENARIO" == pvc-read-error ]]; then
      echo "PVC access denied." >&2
      exit 42
    fi
    [[ "$SCENARIO" != existing && "$SCENARIO" != missing && "$SCENARIO" != missing-automation ]] ||
      echo persistentvolumeclaim/present
    ;;
  *'create secret generic '*)
    [[ "$*" != *'/dev/stdin'* ]] || cat >/dev/null
    ;;
  *' apply -f -')
    cat >/dev/null
    ;;
  *' rollout status '*)
    exit 77
    ;;
esac
exit 0
EOF
chmod +x "$test_dir/docker" "$test_dir/kubectl"

for tool in naemon icinga checkmk; do
  for scenario in fresh existing missing secret-read-error pvc-read-error missing-automation; do
    [[ "$scenario" != missing-automation || "$tool" == checkmk ]] || continue
    : > "$test_dir/calls"
    set +e
    if [[ "$tool" == checkmk ]]; then
      SCENARIO="$scenario" bash "$test_dir/demo/start-checkmk.sh"
    else
      SCENARIO="$scenario" bash "$test_dir/demo/start-omd.sh" "$tool"
    fi
    status=$?
    set -e
    case "$scenario" in
      fresh|existing) expected_status=77 ;;
      missing|missing-automation) expected_status=1 ;;
      *) expected_status=42 ;;
    esac
    [[ "$status" == "$expected_status" ]] || { echo "$tool returned unexpected status $status ($scenario)." >&2; exit 1; }
    if [[ "$scenario" == fresh ]]; then
      case "$tool" in
        naemon) grep -q 'create secret generic naemon-credentials' "$test_dir/calls" ;;
        icinga) grep -q 'create secret generic icinga-web-credentials' "$test_dir/calls" ;;
        checkmk)
          grep -q 'create secret generic checkmk-credentials' "$test_dir/calls"
          grep -q 'create secret generic almond-checkmk-automation' "$test_dir/calls"
          ;;
      esac
    elif grep -Eq 'create secret generic (naemon-credentials|icinga-web-credentials|checkmk-credentials|almond-checkmk-automation)' "$test_dir/calls"; then
      echo "$tool replaced existing credentials." >&2
      exit 1
    fi
  done
done
echo "Monitoring credential generation and reuse tests passed."
