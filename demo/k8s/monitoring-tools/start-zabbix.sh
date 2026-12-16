#!/bin/bash
set -euo pipefail

dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
namespace=almond-integrations-zabbix

kubectl create namespace "$namespace" --dry-run=client -o yaml | kubectl apply -f -
if [[ -z "$(kubectl -n "$namespace" get secret database-credentials --ignore-not-found -o name)" ]]; then
  password="$(openssl rand -hex 24)"
  root_password="$(openssl rand -hex 24)"
  kubectl -n "$namespace" create secret generic database-credentials \
    --from-literal="password=$password" \
    --from-literal="root-password=$root_password"
fi

kubectl apply -f "$dir/zabbix.yaml"
kubectl -n "$namespace" rollout status deployment/database --timeout=300s
kubectl -n "$namespace" rollout status deployment/zabbix --timeout=600s
echo "Zabbix: kubectl -n $namespace port-forward svc/zabbix 8086:8080"
