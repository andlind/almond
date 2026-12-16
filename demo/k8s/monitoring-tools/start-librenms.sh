#!/bin/bash
set -euo pipefail

dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
namespace=almond-integrations-librenms

kubectl create namespace "$namespace" --dry-run=client -o yaml | kubectl apply -f -
if [[ -z "$(kubectl -n "$namespace" get secret database-credentials --ignore-not-found -o name)" ]]; then
  password="$(openssl rand -hex 24)"
  root_password="$(openssl rand -hex 24)"
  kubectl -n "$namespace" create secret generic database-credentials \
    --from-literal="password=$password" \
    --from-literal="root-password=$root_password"
fi

kubectl apply -f "$dir/librenms.yaml"
kubectl -n "$namespace" rollout status deployment/database --timeout=300s
kubectl -n "$namespace" rollout status deployment/librenms --timeout=600s
echo "LibreNMS: kubectl -n $namespace port-forward svc/librenms 8088:8000"
