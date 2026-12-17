#!/bin/bash
set -euo pipefail

dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
source "$dir/monitoring-tools/access-info.sh"

output="$(show_monitoring_access naemon)"
grep -Fq 'https://localhost:8443/demo/thruk/' <<< "$output"
grep -Fq 'Username: omdadmin' <<< "$output"
grep -Fq 'monitoring-tools/private/htpasswd' <<< "$output"

output="$(show_monitoring_access icinga)"
grep -Fq 'http://localhost:8089/' <<< "$output"
grep -Fq 'Username: omdadmin' <<< "$output"
grep -Fq 'get secret icinga-web-credentials' <<< "$output"

output="$(show_monitoring_access checkmk)"
grep -Fq 'http://localhost:8087/cmk/' <<< "$output"
grep -Fq 'Username: cmkadmin' <<< "$output"
grep -Fq 'get secret checkmk-credentials' <<< "$output"

output="$(show_monitoring_access zabbix)"
grep -Fq 'http://localhost:8086/' <<< "$output"
grep -Fq 'Username: Admin' <<< "$output"
grep -Fq 'get secret zabbix-credentials' <<< "$output"

output="$(show_monitoring_access librenms)"
grep -Fq 'http://localhost:8088/' <<< "$output"
grep -Fq 'Username: almond-admin' <<< "$output"
grep -Fq 'get secret librenms-credentials' <<< "$output"

echo "Monitoring access tests passed."
