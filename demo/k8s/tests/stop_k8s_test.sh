#!/bin/bash
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
test_dir="$(mktemp -d "${TMPDIR:-/tmp}/almond-stop-test.XXXXXX")"
source_dir="$script_dir"
script_dir="$test_dir/demo"
mkdir -p "$script_dir/monitoring-tools/private/"{icinga,checkmk,zabbix,librenms} "$script_dir/redpanda"
cp "$source_dir/08_stop_k8s.sh" "$source_dir/switch_monitoring_k8s.sh" "$source_dir/07-stage7.yaml" "$script_dir/"
for file in omd.yaml icinga-web.yaml icinga-web-patch.yaml checkmk.yaml zabbix.yaml librenms.yaml; do
  cp "$source_dir/monitoring-tools/$file" "$script_dir/monitoring-tools/"
done
cp "$source_dir/redpanda/kubernetes.yaml" "$script_dir/redpanda/"
for file in htpasswd icinga/icinga-api-password checkmk/automation-secret zabbix/api-token \
  librenms/api-token librenms/admin-password almond-naemon-integration librenms/debug-build.tar; do
  printf 'fixture\n' > "$script_dir/monitoring-tools/private/$file"
done
test_pids=()
cleanup() {
  for pid in "${test_pids[@]}"; do
    kill "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
  done
  rm -f "$test_dir/kubectl" "$test_dir/docker" "$test_dir/ps" "$test_dir/calls" "$test_dir/output" \
    "$test_dir/processes" "$test_dir/almond-demo-redpanda-port-forwards.pids"
  find "$script_dir" -type f -delete
  find "$script_dir" -depth -type d -exec rmdir {} \;
  rmdir "$test_dir"
}
trap cleanup EXIT

export PATH="$test_dir:$PATH"
export TMPDIR="$test_dir"
export TEST_LOG="$test_dir/calls"

cat > "$test_dir/kubectl" <<'EOF'
#!/bin/bash
set -euo pipefail
printf 'kubectl %s\n' "$*" >> "$TEST_LOG"
case " $* " in
  *" get deployment/webapp2 "*) exit 1 ;;
  *" get namespace "*) echo namespace/demo ;;
  *" get deployment "*) ;;
  *" -n almond-integrations-checkmk get pvc "*) echo pv-demo ;;
  *" get pvc "*) ;;
  *" get pv pv-demo "*) echo "${TEST_RECLAIM:-Delete}" ;;
  *" get pods,deployments,statefulsets,daemonsets,jobs,cronjobs,replicasets,replicationcontrollers "*)
    printf '%s\n' 'used/alias:1' 'docker.io/library/mariadb@sha256:beef'
    ;;
  *" apply -f - "*) cat >/dev/null ;;
esac
EOF

cat > "$test_dir/docker" <<'EOF'
#!/bin/bash
set -euo pipefail
printf 'docker %s\n' "$*" >> "$TEST_LOG"
if [[ "${TEST_DOCKER_FAIL:-0}" == 1 && "$*" == "image ls --quiet --no-trunc redisdemo:local" ]]; then
  exit 1
fi
case " $* " in
  *" image ls --quiet --no-trunc checkmk/check-mk-raw:2.4.0-latest "*) echo sha256:common ;;
  *" image ls --quiet --no-trunc used/alias:1 "*) echo sha256:common ;;
  *" image ls --quiet --no-trunc mariadb:11.4 "*) echo sha256:database ;;
  *" image ls --quiet --no-trunc zabbix/zabbix-web-nginx-mysql:alpine-7.0-latest "*) echo sha256:web ;;
  *" image ls --quiet --no-trunc librenms/librenms:latest "*) echo sha256:libre ;;
  *" image ls --quiet --no-trunc almond-icinga:local "*) echo sha256:almondicinga ;;
  *" image ls --quiet --no-trunc almond-checkmk:local "*) echo sha256:almondcheckmk ;;
  *" image ls --quiet --no-trunc almond-zabbix:local "*) echo sha256:almondzabbix ;;
  *" image ls --quiet --no-trunc almond-librenms:local "*) echo sha256:almondlibrenms ;;
  *" image ls --quiet --no-trunc zabbix/zabbix-server-mysql:alpine-7.0-latest "*) echo sha256:zabbixserver ;;
  *" image ls --quiet --no-trunc icinga/icingadb:latest "*) echo sha256:icingadb ;;
  *" image ls --quiet --no-trunc icinga/icingaweb2:latest "*) echo sha256:icingaweb ;;
  *" image inspect --format "*" mariadb:11.4 "*) echo mariadb@sha256:beef ;;
  *" image inspect --format "*) ;;
  *" ps --all --quiet --filter ancestor=zabbix/zabbix-web-nginx-mysql:alpine-7.0-latest "*) echo in-use ;;
  *" image rm "*) echo removed ;;
  *" image ls "*) ;;
esac
EOF
cat > "$test_dir/ps" <<'EOF'
#!/bin/bash
if [[ "${1:-}" == -p && -f "$TMPDIR/processes" ]]; then
  awk -v pid="$2" '$1 == pid {sub(/^[^ ]+ /, ""); print}' "$TMPDIR/processes"
fi
EOF
chmod +x "$test_dir/kubectl" "$test_dir/docker" "$test_dir/ps"

pid_file="$test_dir/almond-demo-redpanda-port-forwards.pids"
owned_pids=()
for command in \
  'kubectl port-forward -n redpanda service/redpanda 18081:18081 18082:18082 19092:19092 19644:9644' \
  'kubectl port-forward -n howru-proxy service/howru-api 8085:80' \
  'kubectl port-forward -n prometheus service/prometheus 9090:9090' \
  'kubectl port-forward -n grafana service/grafana 3000:3000' \
  'kubectl -n quick-pizza port-forward svc/quickpizza 3333:3333'; do
  sleep 300 &
  pid=$!
  test_pids+=("$pid")
  owned_pids+=("$pid")
  printf '%s\n' "$pid" >> "$pid_file"
  printf '%s %s\n' "$pid" "$command" >> "$test_dir/processes"
done
sleep 300 &
reused_pid=$!
test_pids+=("$reused_pid")
printf '%s\n' "$reused_pid" >> "$pid_file"
printf '%s %s\n' "$reused_pid" 'kubectl port-forward -n other service/redis 6379:6379' >> "$test_dir/processes"
sleep 300 &
prefix_pid=$!
test_pids+=("$prefix_pid")
printf '%s\n' "$prefix_pid" >> "$pid_file"
printf '%s %s\n' "$prefix_pid" 'kubectl port-forward -n microservice service/redis 6379:63790' >> "$test_dir/processes"
sleep 300 &
untracked_pid=$!
test_pids+=("$untracked_pid")
printf '%s %s\n' "$untracked_pid" 'kubectl port-forward -n microservice service/redis 6379:6379' >> "$test_dir/processes"

: > "$TEST_LOG"
bash "$script_dir/08_stop_k8s.sh" > "$test_dir/output" 2>&1
for pid in "${owned_pids[@]}"; do
  for attempt in 1 2 3 4 5 6 7 8 9 10; do
    kill -0 "$pid" 2>/dev/null || break
    sleep 0.1
  done
  if kill -0 "$pid" 2>/dev/null; then
    echo "Teardown left a tracked demo port-forward running." >&2
    exit 1
  fi
  wait "$pid" 2>/dev/null || true
done
if ! kill -0 "$reused_pid" 2>/dev/null || ! kill -0 "$prefix_pid" 2>/dev/null ||
   ! kill -0 "$untracked_pid" 2>/dev/null; then
  echo "Teardown killed an unrelated or untracked process." >&2
  exit 1
fi
grep -q 'delete namespace .*almond-integrations-icinga.*almond-integrations-librenms' "$TEST_LOG"
grep -q 'wait --for=delete pv/pv-demo' "$TEST_LOG"
grep -q 'docker image rm librenms/librenms:latest' "$TEST_LOG"
grep -q 'docker image rm almond-icinga:local' "$TEST_LOG"
grep -q 'docker image rm almond-checkmk:local' "$TEST_LOG"
grep -q 'docker image rm almond-zabbix:local' "$TEST_LOG"
grep -q 'docker image rm almond-librenms:local' "$TEST_LOG"
grep -q 'docker image rm zabbix/zabbix-server-mysql:alpine-7.0-latest' "$TEST_LOG"
for file in htpasswd icinga/icinga-api-password checkmk/automation-secret zabbix/api-token \
  librenms/api-token librenms/admin-password; do
  if [[ -e "$script_dir/monitoring-tools/private/$file" ]]; then
    echo "Teardown left generated credentials: $file" >&2
    exit 1
  fi
done
test -s "$script_dir/monitoring-tools/private/almond-naemon-integration"
test -s "$script_dir/monitoring-tools/private/librenms/debug-build.tar"
grep -q 'docker image rm icinga/icingadb:latest' "$TEST_LOG"
grep -q 'docker image rm icinga/icingaweb2:latest' "$TEST_LOG"
if grep -Eq 'docker image rm (checkmk/check-mk-raw:2.4.0-latest|mariadb:11.4|zabbix/zabbix-web-nginx-mysql:alpine-7.0-latest)' "$TEST_LOG"; then
  echo "Teardown removed a shared image." >&2
  exit 1
fi

: > "$TEST_LOG"
if TEST_RECLAIM=Retain bash "$script_dir/08_stop_k8s.sh" > "$test_dir/output" 2>&1; then
  echo "Teardown did not report a retained volume." >&2
  exit 1
fi
grep -q 'pv-demo (Retain)' "$test_dir/output"
grep -q 'docker image rm librenms/librenms:latest' "$TEST_LOG"

if TEST_DOCKER_FAIL=1 bash "$script_dir/08_stop_k8s.sh" > "$test_dir/output" 2>&1; then
  echo "Teardown ignored a Docker failure." >&2
  exit 1
fi
echo "Teardown tests passed."
