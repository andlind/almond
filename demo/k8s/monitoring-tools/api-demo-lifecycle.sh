#!/bin/bash

check_api_demo() {
  local tool="$1" namespace="$2" admin_secret="$3"
  local exists pvc_count=0 pvc expected=1 api_secret admin
  [[ "$tool" != librenms ]] || expected=2
  exists="$(kubectl get namespace "$namespace" --ignore-not-found -o name)" || return
  fresh=true
  [[ -n "$exists" ]] || return 0
  for pvc in database data; do
    [[ "$pvc" != data || "$tool" == librenms ]] || continue
    exists="$(kubectl -n "$namespace" get pvc "$pvc" --ignore-not-found -o name)" || return
    if [[ -n "$exists" ]]; then
      pvc_count=$((pvc_count + 1))
    fi
  done
  if (( pvc_count == 0 )); then
    for pvc in database-credentials "almond-$tool-api" "$admin_secret"; do
      exists="$(kubectl -n "$namespace" get secret "$pvc" --ignore-not-found -o name)" || return
      if [[ -n "$exists" ]]; then
        echo "$tool credentials exist without data; refusing to reuse them with a new database." >&2
        return 1
      fi
    done
    return 0
  fi
  fresh=false
  if (( pvc_count != expected )); then
    echo "$tool data is incomplete; refusing to initialize over it." >&2
    return 1
  fi
  exists="$(kubectl -n "$namespace" get secret database-credentials --ignore-not-found -o name)" || return
  if [[ -z "$exists" ]]; then
    echo "$tool database credentials are missing; refusing to replace them." >&2
    return 1
  fi
  api_secret="$(kubectl -n "$namespace" get secret "almond-$tool-api" --ignore-not-found -o name)" || return
  admin="$(kubectl -n "$namespace" get secret "$admin_secret" --ignore-not-found -o name)" || return
  if [[ -z "$api_secret" && -z "$admin" ]]; then
    echo "$tool API token and bootstrap credentials are missing; restore them before starting." >&2
    return 1
  fi
}

start_api_demo() {
  local tool="$1" namespace="$2" admin_secret="$3"
  local bootstrap_container="$4" bootstrap_command="$5"
  local bootstrap_exec="$6"
  local database_password root_password token api_secret
  check_api_demo "$tool" "$namespace" "$admin_secret"
  kubectl create namespace "$namespace" --dry-run=client -o yaml | kubectl apply -f -
  if [[ "$fresh" == true ]]; then
    database_password="$(openssl rand -hex 24)"
    root_password="$(openssl rand -hex 24)"
    kubectl -n "$namespace" create secret generic database-credentials \
      --from-literal="password=$database_password" --from-literal="root-password=$root_password"
    openssl rand -hex 24 | tr -d '\n' |
      kubectl -n "$namespace" create secret generic "$admin_secret" --from-file=password=/dev/stdin
  fi
  kubectl -n "$namespace" create configmap "almond-$tool-bootstrap" \
    --from-file="$dir/run-$tool-integration.sh" \
    --from-file="$dir/$bootstrap_command" \
    --dry-run=client -o yaml | kubectl apply -f -
  kubectl -n "$namespace" create configmap "almond-$tool-config" \
    --from-literal=proxyurls.conf=howru-api.howru-proxy.svc.cluster.local:80 \
    --dry-run=client -o yaml | kubectl apply -f -
  api_secret="$(kubectl -n "$namespace" get secret "almond-$tool-api" --ignore-not-found -o name)" || return
  if [[ -z "$api_secret" ]]; then
    kubectl create --dry-run=client -f "$dir/$tool.yaml" -o json |
      jq -s --arg tool "$tool" '{apiVersion:"v1",kind:"List",items:map(
        if .kind == "Deployment" and .metadata.name == $tool then
          .spec.template.spec.containers |= map(select(.name != "almond-integration"))
        else . end
      )}' | kubectl apply -f -
    kubectl -n "$namespace" rollout status deployment/database --timeout=300s
    kubectl -n "$namespace" rollout status "deployment/$tool" --timeout=600s
    token="$(kubectl -n "$namespace" exec "deployment/$tool" -c "$bootstrap_container" -- \
      /bin/sh -c "$bootstrap_exec")"
    if [[ ! "$token" =~ ^[0-9a-f]{64}$ && ! "$token" =~ ^[0-9]+\|[[:alnum:]]+$ ]]; then
      echo "$tool bootstrap returned an invalid API token; not storing it." >&2
      return 1
    fi
    printf '%s' "$token" |
      kubectl -n "$namespace" create secret generic "almond-$tool-api" --from-file=token=/dev/stdin
  fi
  kubectl apply -f "$dir/$tool.yaml"
  kubectl -n "$namespace" rollout status deployment/database --timeout=300s
  kubectl -n "$namespace" rollout restart "deployment/$tool"
  kubectl -n "$namespace" rollout status "deployment/$tool" --timeout=600s
}
