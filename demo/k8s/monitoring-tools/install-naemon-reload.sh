#!/bin/bash
set -euo pipefail

dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
namespace=almond-integrations-naemon
pod="$(kubectl -n "$namespace" get pods -l app=omd -o jsonpath='{.items[0].metadata.name}')"
if [[ -z "$pod" ]]; then
  echo "Naemon pod not found in $namespace." >&2
  exit 1
fi

kubectl -n "$namespace" exec "$pod" -- sh -c '
  target=/opt/almond/integration/naemon/scripts/restart_nagios_process.sh
  source=/omd/sites/demo/local/bin/almond-naemon-reload.sh
  if [ -e "$target" ] || [ -L "$target" ]; then
    if [ ! -L "$target" ] || [ "$(readlink "$target")" != "$source" ]; then
      echo "Not replacing existing reload script: $target" >&2
      exit 1
    fi
  fi
'

kubectl -n "$namespace" cp "$dir/reload-naemon.sh" \
  "$pod:/omd/sites/demo/local/bin/almond-naemon-reload.sh"
kubectl -n "$namespace" exec "$pod" -- sh -c '
  set -eu
  target=/opt/almond/integration/naemon/scripts/restart_nagios_process.sh
  source=/omd/sites/demo/local/bin/almond-naemon-reload.sh
  chown demo:demo "$source"
  chmod 755 "$source"
  mkdir -p /opt/almond/integration/naemon/scripts
  if [ ! -L "$target" ]; then
    ln -s "$source" "$target"
  fi
'
