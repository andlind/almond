#!/bin/bash
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$script_dir"
monitor="${1:-nagios}"
case "$monitor" in
  nagios|icinga|checkmk|naemon|zabbix|librenms|none) ;;
  *) echo "Usage: $0 [nagios|icinga|checkmk|naemon|zabbix|librenms|none]" >&2; exit 2 ;;
esac
if (( $# > 1 )); then
  echo "Specify at most one monitoring tool." >&2
  exit 2
fi

echo "Starting everything in demo"
./00_setup_k8s.sh
sleep 5
./00_setup_optional_almond_on_redpanda_k8s.sh
sleep 5
./01_stage1_k8s.sh
sleep 5
./02_stage2_k8s.sh
sleep 5
if [[ "$monitor" != none ]]; then
  bash ./switch_monitoring_k8s.sh "$monitor"
else
  bash ./switch_monitoring_k8s.sh stop
fi
sleep 5
./04_stage4_k8s.sh
sleep 5
./05_stage5_k8s.sh
echo "Demo started."
source "$script_dir/monitoring-tools/access-info.sh"
show_monitoring_access "$monitor"
echo "Run ./08_stop_k8s.sh to shut down."
