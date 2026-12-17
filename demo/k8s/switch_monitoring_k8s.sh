#!/bin/bash
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
tool="${1:-}"
case "$tool" in
  nagios|icinga|checkmk|naemon|zabbix|librenms|stop) ;;
  *)
    echo "Usage: bash switch_monitoring_k8s.sh {nagios|icinga|checkmk|naemon|zabbix|librenms|stop}" >&2
    exit 2
    ;;
esac
if (( $# != 1 )); then
  echo "Specify exactly one monitoring tool." >&2
  exit 2
fi

if [[ "$tool" != stop ]]; then
  if [[ "$tool" == naemon ]]; then
    for file in almond-naemon-integration check_howru libjsoncpp.so.26 integration.conf proxyurls.conf; do
      if [[ ! -s "$script_dir/monitoring-tools/private/$file" ]]; then
        echo "Missing private Naemon file: $script_dir/monitoring-tools/private/$file" >&2
        exit 1
      fi
    done
  elif [[ "$tool" == icinga ]]; then
    for file in almond-icinga-integration check_howru integration.conf proxyurls.conf; do
      if [[ ! -s "$script_dir/monitoring-tools/private/icinga/$file" ]]; then
        echo "Missing private Icinga file: $script_dir/monitoring-tools/private/icinga/$file" >&2
        exit 1
      fi
    done
  elif [[ "$tool" == checkmk ]]; then
    for file in almond-checkmk-integration check_howru integration.conf proxyurls.conf; do
      if [[ ! -s "$script_dir/monitoring-tools/private/checkmk/$file" ]]; then
        echo "Missing private Checkmk file: $script_dir/monitoring-tools/private/checkmk/$file" >&2
        exit 1
      fi
    done
  elif [[ "$tool" == zabbix ]]; then
    bash "$script_dir/monitoring-tools/start-zabbix.sh" --check
  elif [[ "$tool" == librenms ]]; then
    bash "$script_dir/monitoring-tools/start-librenms.sh" --check
  fi
  if [[ -z "$(kubectl -n howru-proxy get service howru-api --ignore-not-found -o name)" ]]; then
    echo "HowRU API not found. Run 02_stage2_k8s.sh first." >&2
    exit 1
  fi
  kubectl -n howru-proxy rollout status deployment/howru-api --timeout=30s
fi

stop_deployments() {
  local namespace="$1"
  shift
  local deployment

  if [[ -z "$(kubectl get namespace "$namespace" --ignore-not-found -o name)" ]]; then
    return
  fi
  for deployment in "$@"; do
    if [[ -n "$(kubectl -n "$namespace" get deployment "$deployment" --ignore-not-found -o name)" ]]; then
      kubectl -n "$namespace" scale "deployment/$deployment" --replicas=0
    fi
    kubectl -n "$namespace" wait --for=delete pod -l "app=$deployment" --timeout=180s
  done
}

pid_file="${TMPDIR:-/tmp}/almond-demo-nagios-port-forward.pid"
if [[ -f "$pid_file" ]]; then
  read -r pid < "$pid_file"
  if [[ "$pid" =~ ^[0-9]+$ ]]; then
    command_line="$(ps -p "$pid" -o args= || true)"
    if [[ "$command_line" == *kubectl*port-forward*service/nagios* ]]; then
      kill "$pid"
    fi
  fi
  rm -f "$pid_file"
fi

pid_file="${TMPDIR:-/tmp}/almond-demo-naemon-port-forward.pid"
if [[ -f "$pid_file" ]]; then
  read -r pid < "$pid_file"
  if [[ "$pid" =~ ^[0-9]+$ ]]; then
    command_line="$(ps -p "$pid" -o args= || true)"
    if [[ "$command_line" == *kubectl*" -n almond-integrations-naemon port-forward --address 127.0.0.1 service/omd 8443:443"* ]] ||
       [[ "$command_line" == *bash*"${script_dir}/monitoring-tools/naemon-port-forward.sh"* ]]; then
      kill "$pid"
    fi
  fi
  rm -f "$pid_file"
fi
rm -f "${TMPDIR:-/tmp}/almond-demo-naemon-port-forward.log"

pid_file="${TMPDIR:-/tmp}/almond-demo-icinga-web-port-forward.pid"
if [[ -f "$pid_file" ]]; then
  read -r pid < "$pid_file"
  if [[ "$pid" =~ ^[0-9]+$ ]]; then
    command_line="$(ps -p "$pid" -o args= || true)"
    if [[ "$command_line" == *bash*"${script_dir}/monitoring-tools/icinga-web-port-forward.sh"* ]]; then
      kill "$pid"
    fi
  fi
  rm -f "$pid_file"
fi
rm -f "${TMPDIR:-/tmp}/almond-demo-icinga-web-port-forward.log"

pid_file="${TMPDIR:-/tmp}/almond-demo-checkmk-port-forward.pid"
if [[ -f "$pid_file" ]]; then
  read -r pid < "$pid_file"
  if [[ "$pid" =~ ^[0-9]+$ ]]; then
    command_line="$(ps -p "$pid" -o args= || true)"
    if [[ "$command_line" == *bash*"${script_dir}/monitoring-tools/checkmk-port-forward.sh"* ]]; then
      kill "$pid"
    fi
  fi
  rm -f "$pid_file"
fi
rm -f "${TMPDIR:-/tmp}/almond-demo-checkmk-port-forward.log"

pid_file="${TMPDIR:-/tmp}/almond-demo-zabbix-port-forward.pid"
if [[ -f "$pid_file" ]]; then
  read -r pid < "$pid_file"
  if [[ "$pid" =~ ^[0-9]+$ ]]; then
    command_line="$(ps -p "$pid" -o args= || true)"
    if [[ "$command_line" == *bash*"${script_dir}/monitoring-tools/zabbix-port-forward.sh"* ]]; then
      kill "$pid"
    fi
  fi
  rm -f "$pid_file"
fi
rm -f "${TMPDIR:-/tmp}/almond-demo-zabbix-port-forward.log"

pid_file="${TMPDIR:-/tmp}/almond-demo-librenms-port-forward.pid"
if [[ -f "$pid_file" ]]; then
  read -r pid < "$pid_file"
  if [[ "$pid" =~ ^[0-9]+$ ]]; then
    command_line="$(ps -p "$pid" -o args= || true)"
    if [[ "$command_line" == *bash*"${script_dir}/monitoring-tools/librenms-port-forward.sh"* ]]; then
      kill "$pid"
    fi
  fi
  rm -f "$pid_file"
fi
rm -f "${TMPDIR:-/tmp}/almond-demo-librenms-port-forward.log"

stop_deployments nagios nagios
stop_deployments almond-integrations-icinga omd icingadb icinga-redis icinga-database
stop_deployments almond-integrations-naemon omd
stop_deployments almond-integrations-checkmk checkmk
stop_deployments almond-integrations-zabbix zabbix database
stop_deployments almond-integrations-librenms librenms database

case "$tool" in
  stop) echo "Monitoring tools stopped; their persistent data is retained." ;;
  nagios) ALMOND_STAGE3_INTERNAL=1 bash "$script_dir/03_stage3_k8s.sh" ;;
  icinga|naemon) bash "$script_dir/monitoring-tools/start-omd.sh" "$tool" ;;
  checkmk|zabbix|librenms) bash "$script_dir/monitoring-tools/start-$tool.sh" ;;
esac
