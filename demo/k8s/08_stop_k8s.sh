#!/bin/bash
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
bash "$script_dir/switch_monitoring_k8s.sh" stop

monitoring_pvs=""
for namespace in almond-integrations-icinga almond-integrations-naemon almond-integrations-checkmk \
  almond-integrations-zabbix almond-integrations-librenms; do
  namespace_exists="$(kubectl get namespace "$namespace" --ignore-not-found -o name)"
  [[ -n "$namespace_exists" ]] || continue
  volumes="$(kubectl -n "$namespace" get pvc -o jsonpath='{range .items[*]}{.spec.volumeName}{"\n"}{end}')"
  while IFS= read -r volume; do
    [[ -n "$volume" ]] || continue
    reclaim_policy="$(kubectl get pv "$volume" -o jsonpath='{.spec.persistentVolumeReclaimPolicy}')"
    monitoring_pvs+="${volume} ${reclaim_policy}"$'\n'
  done <<< "$volumes"
done

pid_file="${TMPDIR:-/tmp}/almond-demo-redpanda-port-forwards.pids"
if [[ -f "$pid_file" ]]; then
  while IFS= read -r pid; do
    [[ "$pid" =~ ^[0-9]+$ ]] || continue
    command_line="$(ps -p "$pid" -o args= || true)"
    case " $command_line " in
      *kubectl*" port-forward -n redpanda service/redpanda 18081:18081 18082:18082 19092:19092 19644:9644 "*|\
      *kubectl*" port-forward -n redpanda service/redpanda-console 8080:8080 "*|\
      *kubectl*" port-forward -n microservice service/webapp-access 8070:8070 "*|\
      *kubectl*" -n microservice port-forward service/webapp-access 8070:8070 "*|\
      *kubectl*" port-forward -n microservice service/customapp 8076:8099 9909:9909 "*|\
      *kubectl*" port-forward -n microservice service/redis 6379:6379 "*|\
      *kubectl*" port-forward -n howru-proxy service/howru-api 8085:80 "*|\
      *kubectl*" port-forward -n prometheus service/prometheus 9090:9090 "*|\
      *kubectl*" port-forward -n grafana service/grafana 3000:3000 "*|\
      *kubectl*" -n quick-pizza port-forward svc/quickpizza 3333:3333 "*)
        kill "$pid"
        ;;
    esac
  done < "$pid_file"
fi
rm -f "$pid_file"

if kubectl get deployment/webapp2 -n microservice >/dev/null 2>&1; then
  kubectl delete --ignore-not-found=true --wait=true --cascade=foreground --timeout=180s \
    deployment/webapp2 -n microservice
  if kubectl get deployment/redis -n microservice >/dev/null 2>&1; then
    kubectl exec -n microservice deployment/redis -- rm -f /opt/almond/data/webapp02.json
    echo "Removed stale Almond snapshot for webapp2."
  fi
fi

kubectl delete --ignore-not-found=true --wait=true --cascade=foreground --timeout=180s -n microservice \
  deployment/redis deployment/customapp deployment/webapp deployment/webapp2 deployment/webapp-proxy \
  service/redis service/customapp service/webapp service/webapp-access service/webapp2 service/redpanda-10
kubectl delete --ignore-not-found=true --wait=true --cascade=foreground --timeout=180s -n redpanda \
  service/redpanda-headless service/redpanda statefulset/redpanda \
  service/redpanda-console deployment/redpanda-console
kubectl delete --ignore-not-found=true --wait=true --cascade=foreground --timeout=180s -n howru-proxy \
  service/howru-api deployment/howru-api
kubectl delete --ignore-not-found=true --wait=true --cascade=foreground --timeout=180s -n nagios \
  service/nagios deployment/nagios configmap/nagios-plugins configmap/nagios-integration
kubectl delete --ignore-not-found=true --wait=true --cascade=foreground --timeout=180s -n prometheus \
  service/prometheus deployment/prometheus configmap/prometheus-config
kubectl delete --ignore-not-found=true --wait=true --cascade=foreground --timeout=180s -n grafana \
  service/grafana deployment/grafana configmap/grafana-datasource

kubectl delete namespace --ignore-not-found=true --wait=true --timeout=180s \
  grafana howru-proxy microservice nagios prometheus quick-pizza redpanda \
  almond-integrations-icinga almond-integrations-naemon almond-integrations-checkmk \
  almond-integrations-zabbix almond-integrations-librenms

retained_pvs=""
while read -r volume reclaim_policy; do
  [[ -n "$volume" ]] || continue
  if [[ "$reclaim_policy" == Delete ]]; then
    kubectl wait --for=delete "pv/$volume" --timeout=180s
  else
    retained_pvs+="${volume} (${reclaim_policy})"$'\n'
  fi
done <<< "$monitoring_pvs"

cleanup_pod="almond-demo-data-cleanup"
kubectl delete pod "$cleanup_pod" --ignore-not-found=true --wait=true
kubectl apply -f - <<'EOF'
apiVersion: v1
kind: Pod
metadata:
  name: almond-demo-data-cleanup
  namespace: default
spec:
  restartPolicy: Never
  containers:
    - name: cleanup
      image: busybox:1.36
      imagePullPolicy: IfNotPresent
      command: ["/bin/sh", "-c"]
      args:
        - |
          set -eu
          find /almond-data -mindepth 1 -maxdepth 1 -exec rm -rf {} \;
          find /prometheus-data -mindepth 1 -maxdepth 1 -exec rm -rf {} \;
      securityContext:
        runAsUser: 0
      volumeMounts:
        - name: almond-data
          mountPath: /almond-data
        - name: prometheus-data
          mountPath: /prometheus-data
  volumes:
    - name: almond-data
      hostPath:
        path: /var/lib/almond-demo/data
        type: DirectoryOrCreate
    - name: prometheus-data
      hostPath:
        path: /var/lib/almond-demo/prometheus
        type: DirectoryOrCreate
EOF

if ! kubectl wait --for=jsonpath='{.status.phase}'=Succeeded "pod/$cleanup_pod" --timeout=180s; then
  kubectl logs "$cleanup_pod" >&2 || true
  kubectl describe pod "$cleanup_pod" >&2 || true
  kubectl delete pod "$cleanup_pod" --ignore-not-found=true --wait=true
  echo "Failed to remove the persisted Almond and Prometheus data." >&2
  exit 1
fi
kubectl delete pod "$cleanup_pod" --wait=true
echo "Removed persisted Almond and Prometheus data."

rm -f "$script_dir/monitoring-tools/private/htpasswd" \
  "$script_dir/monitoring-tools/private/icinga/icinga-api-password" \
  "$script_dir/monitoring-tools/private/checkmk/automation-secret" \
  "$script_dir/monitoring-tools/private/zabbix/api-token" \
  "$script_dir/monitoring-tools/private/librenms/api-token" \
  "$script_dir/monitoring-tools/private/librenms/admin-password"
echo "Removed generated credential files; kept private installation binaries, configuration and source backups."

workload_images="$(kubectl get pods,deployments,statefulsets,daemonsets,jobs,cronjobs,replicasets,replicationcontrollers \
  --all-namespaces -o jsonpath='{range .items[*]}{.spec.containers[*].image}{"\n"}{.spec.initContainers[*].image}{"\n"}{.spec.ephemeralContainers[*].image}{"\n"}{.spec.template.spec.containers[*].image}{"\n"}{.spec.template.spec.initContainers[*].image}{"\n"}{.spec.template.spec.ephemeralContainers[*].image}{"\n"}{.spec.jobTemplate.spec.template.spec.containers[*].image}{"\n"}{.spec.jobTemplate.spec.template.spec.initContainers[*].image}{"\n"}{end}' |
  tr ' ' '\n' | sort -u)"

remove_image() {
  local image="$1"
  local output
  local image_ids
  local repo_digests
  local used_image
  local used_ids
  local digest
  local containers

  image_ids="$(docker image ls --quiet --no-trunc "$image")"
  if [[ -z "$image_ids" ]]; then
    return
  fi
  repo_digests="$(docker image inspect --format '{{range .RepoDigests}}{{println .}}{{end}}' "$image")"

  while IFS= read -r used_image; do
    [[ -n "$used_image" ]] || continue
    if [[ "$used_image" == "$image" ]] || grep -Fxq "$used_image" <<< "$image_ids"; then
      echo "Keeping ${image}: referenced by another Kubernetes workload."
      return
    fi
    if [[ "$used_image" == *@sha256:* ]]; then
      digest="${used_image##*@}"
      if grep -Fq "@${digest}" <<< "$repo_digests"; then
        echo "Keeping ${image}: its digest is referenced by another Kubernetes workload."
        return
      fi
    fi
    used_ids="$(docker image ls --quiet --no-trunc "$used_image")"
    if [[ -n "$used_ids" ]] && grep -Fxq -f <(printf '%s\n' "$image_ids") <<< "$used_ids"; then
      echo "Keeping ${image}: its image is referenced by another Kubernetes workload (${used_image})."
      return
    fi
  done <<< "$workload_images"

  containers="$(docker ps --all --quiet --filter "ancestor=$image")"
  if [[ -n "$containers" ]]; then
    echo "Keeping ${image}: used by a Docker container."
    return
  fi

  for attempt in 1 2 3 4 5 6; do
    if output="$(docker image rm "$image" 2>&1)"; then
      printf '%s\n' "$output"
      return
    fi
    if (( attempt < 6 )); then
      sleep 5
    fi
  done

  printf '%s\n' "$output" >&2
  echo "Failed to remove image ${image} after waiting for its containers to stop." >&2
  return 1
}

remove_sidecar_build_images() {
  local images
  local image

  images="$(docker image ls --format '{{.Repository}}:{{.Tag}}' |
    awk '$0 ~ /^almond-sidecar:local-[[:xdigit:]]+$/')"

  if [[ -n "$images" ]]; then
    while IFS= read -r image; do
      remove_image "$image"
    done <<< "$images"
  fi
}

remove_image redisdemo:local
remove_image custapplication:local
remove_image webapp:local
remove_image webapp-proxy-k8s:local
remove_image almond-sidecar:local
remove_image webapp-proxy-almond:local
remove_image custapplication-k8s-base:local
remove_image webapp-k8s-base:local
remove_image howruapi:local
remove_image nagios:local
remove_image almond-naemon:local
remove_image almond-icinga:local
remove_image almond-checkmk:local
remove_image almond-zabbix:local
remove_image almond-librenms:local
remove_image checkmk/check-mk-raw:2.4.0-latest
remove_image zabbix/zabbix-server-mysql:alpine-7.0-latest
remove_image librenms/librenms:latest
remove_image my-prometheus-k8s:local
remove_image my-prometheus-k8s-base:local
remove_image grafana-almond-k8s:local
remove_image webapp2-k8s:local
remove_image webapp2-k8s-base:local
remove_image quickpizza-almond:local
remove_sidecar_build_images

demo_images="$(awk '$1 == "image:" {print $2}' \
  "$script_dir/monitoring-tools/omd.yaml" \
  "$script_dir/monitoring-tools/icinga-web.yaml" \
  "$script_dir/monitoring-tools/icinga-web-patch.yaml" \
  "$script_dir/monitoring-tools/checkmk.yaml" \
  "$script_dir/monitoring-tools/zabbix.yaml" \
  "$script_dir/monitoring-tools/librenms.yaml" \
  "$script_dir/redpanda/kubernetes.yaml" "$script_dir/07-stage7.yaml" |
  sort -u)"
while IFS= read -r image; do
  [[ -n "$image" ]] && remove_image "$image"
done <<< "$demo_images"

remove_image andreaslindell72/almond-monitor:latest
remove_image redis:latest
remove_image nginx:alpine
remove_image debian:bookworm
remove_image grafana/grafana-oss:latest
remove_image jasonrivers/nagios:latest
remove_image prom/prometheus:latest
remove_image ubuntu:24.04
remove_image busybox:1.36


if [[ -n "$retained_pvs" ]]; then
  echo "The following monitoring volumes use a non-Delete reclaim policy and require manual cleanup:" >&2
  printf '%s' "$retained_pvs" >&2
  exit 1
fi
