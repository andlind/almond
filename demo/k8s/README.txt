* Kubernetes stage 1 (Rancher Desktop)
  - Enable Kubernetes in Rancher Desktop and make sure kubectl uses the rancher-desktop context.
  - ./00_setup_k8s.sh deploys Redpanda and its Console to the redpanda namespace and starts local port-forwards:
    Console http://localhost:8080, Kafka localhost:19092, Schema Registry http://localhost:18081,
    HTTP Proxy http://localhost:18082, Admin API http://localhost:19644.
  - ./00_setup_optional_almond_on_redpanda_k8s.sh waits for Redpanda and Console, then installs Almond into those pods.
    It does not start or restart the other stages. The Redpanda, microservice, and HowRU workload manifests mount the same
    /var/lib/almond-demo/data directory at /opt/almond/data. The runtime Almond installation is lost if Redpanda or Console
    pods are recreated; rerun the script to restore it.
  - ./01_stage1_k8s.sh builds and deploys Redis, the backend, the web app, and a local-access proxy with an Almond monitoring sidecar to the microservice namespace; a service alias there
    keeps the existing Redpanda hostname working, while Redpanda advertises its cross-namespace DNS name to Kafka clients.
    These applications mount the Rancher Desktop node directory /var/lib/almond-demo/data. Kubernetes-specific app overrides
    are kept under k8s/overlays so the original Docker demo application sources remain unchanged. The local proxy forwards
    to the load-balanced webapp Service. Almond reads NGINX's localhost-only stub_status endpoint and pushes selected
    connection and request metrics to HowRU for Prometheus and Nagios; Prometheus does not scrape NGINX directly.
    Metric collection starts once stage 2's HowRU API is available. Stage 1 and stage 7 share the same Almond sidecar image;
    each supplies its own plugin list, hostname, and data-file prefix. Each build uses its immutable image ID as its Kubernetes
    tag so a rebuild cannot accidentally reuse a cached sidecar with the same local tag.
  - ./02_stage2_k8s.sh builds and deploys the HowRU API to the howru-proxy namespace, after applying the stage 1 manifest
    so both namespaces mount /var/lib/almond-demo/data at /opt/almond/data. It restarts port-forwards for stage 1 and starts
    a port-forward for HowRU at http://localhost:8085.
    The directory is inside the Rancher Desktop Kubernetes node, not the macOS host. The previous microservice/almond-data
    PVC is retained but no longer mounted; its contents are not copied automatically and remain available there for manual migration.
  - ./03_stage3_k8s.sh builds and deploys Nagios in the nagios namespace and forwards http://localhost:8180 to the Nagios UI.
    It requires stage 2 and configures the integration to call
    howru-api.howru-proxy.svc.cluster.local:80. Kubernetes namespace names use hyphens, so the existing namespace is
    howru-proxy (not howru_proxy). Nagios plugins are loaded from demo/nagios/plugins into a ConfigMap.
    Stage 3 can instead run Icinga, Naemon, Checkmk, Zabbix or LibreNMS; see "Switching monitoring tools" below.
  - ./04_stage4_k8s.sh builds and deploys Prometheus with Almond in the prometheus namespace. The existing Prometheus
    image installs and starts Almond, and shares /opt/almond/data through the Rancher Desktop node hostPath. A root init container
    makes existing files and directories in the shared Almond and Prometheus storage writable by the non-root Prometheus process.
    Prometheus scrapes HowRU through howru-api.howru-proxy.svc.cluster.local:80/metrics and is available at http://localhost:9090.
    Prometheus time-series data is stored separately at /var/lib/almond-demo/prometheus; the permission setup is intended only
    for the local demo.
  - ./05_stage5_k8s.sh builds and deploys Grafana with Almond in the grafana namespace and provisions the Prometheus datasource using
    http://prometheus.prometheus.svc.cluster.local:9090. This is the URL to use in Grafana's Prometheus datasource:
    Grafana reaches Prometheus through Kubernetes Service DNS across namespaces, rather than Docker's http://prometheus:9090
    alias. Grafana is available in your browser at http://localhost:3000 (default credentials: admin/admin; Grafana may
    require a password change on first login). The Almond image uses the bundled Alpine ARM64 package and therefore
    targets linux/arm64.
  - ./06_stage6_k8s.sh adds a second web app pod through its own Deployment in the microservice namespace. Its pod joins
    the existing webapp Service, so in-cluster requests to webapp:8070 (or webapp.microservice.svc.cluster.local:8070 from
    another namespace) can be load-balanced across both app pods. It uses the same shared Almond data directory and
    Redis Service, while its Almond config keeps separate webapp02.json and webapp02.metrics files alongside the first
    instance's webapp01 files. It requires stage 1 and ensures there is one local port-forward to webapp-access on port
    8070 after deployment.
    Open http://localhost:8070 to access the in-cluster proxy, which forwards requests through the webapp Service to either
    pod. A direct kubectl port-forward to a Service selects a single pod, so the proxy is used to retain load balancing
    for local browser requests.
  - ./07_stage7_k8s.sh starts QuickPizza with an Almond sidecar in the quick-pizza namespace, using the same shared image as stage 1.
    The sidecar pushes JSON data
    every 60 seconds to HowRU at howru-api.howru-proxy.svc.cluster.local:80/receive; HowRU listens on port 80 and has
    file receiving enabled. Run stage 2 first so the HowRU Service is available.
  - Stage 1 starts background forwards for webapp port 8070,
    customapp port 8076, Almond API port 9909, and Redis port 6379, then exits.
  - Run stage 2 after stage 1, then stages 3–7 as needed. Open http://localhost:8070 in a browser.
    Use ./08_stop_k8s.sh to remove the demo workloads and stop the forwards.
    It removes the demo and monitoring namespaces, including their PVCs and all monitoring configurations and database data,
    and clears the shared Almond and Prometheus data directories inside the Kubernetes node. It removes demo images after
    Kubernetes has finished deleting the workloads, except images referenced by another Kubernetes workload or Docker
    container. Docker build cache and images needed elsewhere are retained. The default Rancher Desktop local-path
    storage class deletes PVC-backed data; monitoring volumes with a different reclaim policy are reported for manual
    cleanup. Other retained volumes may also require manual cleanup. PVCs in other namespaces, including default,
    are not deleted.
    Demo-managed port-forwards are tracked by PID; older untracked forwards or separately started forwards may need
    to be stopped manually.
    It also removes webapp2's persisted Almond snapshot so Nagios does not briefly
    rediscover that optional instance on the next startup. Image removal is retried briefly if the container runtime is
    still releasing them.
  - To stop only Redpanda and Console while retaining their data, run:
    kubectl delete --ignore-not-found=true -n redpanda service/redpanda-headless service/redpanda statefulset/redpanda service/redpanda-console deployment/redpanda-console
    This command retains the Redpanda data PVC. The full ./08_stop_k8s.sh teardown deletes the redpanda namespace and its PVC,
    including its data.
  - The Redpanda Console can be opened using kubectl port-forward -n redpanda service/redpanda-console 8080:8080.
  - The Docker stage scripts and run_all.sh/stop_all.sh outside k8s remain part of the older Docker-based workflow and are not
    compatible with this Kubernetes setup.

* Switching monitoring tools
  - Start the existing demo with ./run_all_k8s.sh (Nagios is the default), or select a stage 3 tool:
      ./run_all_k8s.sh icinga
    The other choices are naemon, checkmk, zabbix, librenms, and none.
  - With stage 2 running, switch tools without restarting the microservice or HowRU:
      bash ./switch_monitoring_k8s.sh zabbix
    Use nagios, icinga, naemon, checkmk, zabbix, librenms or stop. Switching scales the previous
    demo-managed monitoring deployments to zero and waits for their pods to terminate before starting
    the selected tool. Stage 4 Prometheus continues scraping HowRU, and Grafana remains available.
    The switcher does not impose a Kubernetes NetworkPolicy on other workloads.
  - All integrations should connect to http://howru-api.howru-proxy.svc.cluster.local:80, not localhost.
    Nagios, Naemon, Icinga and Checkmk start their integrations automatically. Install integrations for Zabbix
    and LibreNMS yourself.
    Naemon requires the following local, Git-ignored files in monitoring-tools/private/:
      almond-naemon-integration  check_howru  libjsoncpp.so.26
      integration.conf  proxyurls.conf  htpasswd
    The first three are the ARM64 binaries and their runtime library; these files must be copied separately
    to another computer. The configuration must point to the HowRU service and the OMD paths used by this demo.
    The htpasswd file contains the omdadmin password hash. To create or change it, use an htpasswd tool,
    for example: htpasswd -c monitoring-tools/private/htpasswd omdadmin
    The demo builds a local image containing the binaries, and mounts the configuration and password hash
    as a Kubernetes Secret. Treat the private directory, the local image and the Secret as confidential.
    Docker build cache can also retain binary layers after the demo image is removed.
    It requires an ARM64 Kubernetes node and a container runtime sharing the local Docker image store.
    Naemon's reload wrapper is installed at /omd/sites/demo/local/bin/almond-naemon-reload.sh, with a
    compatibility symlink at /opt/almond/integration/naemon/scripts/restart_nagios_process.sh.
    The integration starts with OMD and a failed integration restarts the pod.
    Icinga requires these local, Git-ignored files in monitoring-tools/private/icinga/:
      almond-icinga-integration  check_howru  integration.conf  proxyurls.conf  icinga-api-password
    Copy them separately to another computer; the binaries target ARM64. The demo builds a local image,
    mounts the private configuration as a Kubernetes Secret, and restores the plugin when the pod starts.
    Icinga Web 2 runs alongside the core, with Icinga DB, Redis and MariaDB in the Icinga namespace.
    Its API stays bound to localhost. The integration uses that API to deploy and activate configuration;
    it does not call a reload script. For manual reloads, the wrapper is installed at
    /omd/sites/demo/local/bin/almond-icinga-reload.sh.
    The private Icinga backup and Docker build cache can contain source, binaries or credentials; protect
    them and transfer them separately. Full demo teardown does not remove these local private files or cache.
    Icinga host checks currently ping the Icinga container's 127.0.0.1, not the monitored hosts.
    Checkmk requires these local, Git-ignored files in monitoring-tools/private/checkmk/:
      almond-checkmk-integration  check_howru  integration.conf  proxyurls.conf  automation-secret
    The binaries are linux/amd64, so an ARM64 node needs amd64 emulation. Copy the private bundle separately
    to another computer and protect its configuration and automation secret. The image contains the binaries;
    the configuration and credentials are mounted as Kubernetes Secrets. The compiled check_howru is installed
    on the site volume as local/lib/nagios/plugins/check_howru.py, as required by the integration.
    A sidecar starts the integration and a TLS-verified API proxy bound to localhost. A fresh site gets a
    dedicated automation user; startup will not overwrite a different existing user or activate other users'
    pending changes. The integration configuration must use https://localhost:5444/cmk/check_mk/api/1.0 and
    checkmkApiCa = /omd/sites/cmk/etc/almond-api/localhost.crt. Checkmk host checks use 127.0.0.1, not the
    monitored hosts.
  - Nagios automatically forwards http://localhost:8180, Icinga automatically forwards
    http://localhost:8089/ (user omdadmin), and Naemon automatically forwards
    https://localhost:8443/demo/thruk/ (omdadmin; use the password set in the private htpasswd file).
    Checkmk automatically forwards http://localhost:8087/cmk/ (user cmkadmin).
    The Naemon certificate is self-signed. Managed forwards reconnect if their pod is replaced.
    Switching tools or stopping the demo stops them; separately started forwards must be stopped manually.
    Icinga Web's generated password is stored in its namespace's Kubernetes Secret:
      kubectl -n almond-integrations-icinga get secret icinga-web-credentials -o jsonpath='{.data.web-password}' | base64 -d; echo
    The startup and switching scripts print these URLs, usernames and password instructions. Naemon's password cannot
    be recovered from its hash; change it with htpasswd if it has been forgotten.
    For the other tools, run the relevant command in
    a separate terminal and leave it running:
      Zabbix:   kubectl -n almond-integrations-zabbix port-forward svc/zabbix 8086:8080
      LibreNMS: kubectl -n almond-integrations-librenms port-forward svc/librenms 8088:8000
    Stop a manual port-forward with Ctrl+C before starting another on the same local port.
    Open http://localhost:8086/ for Zabbix or http://localhost:8088/ for LibreNMS.
    Naemon uses OMD Labs with the Thruk UI.
    Checkmk's cmkadmin password is generated in a Kubernetes Secret:
      kubectl -n almond-integrations-checkmk get secret checkmk-credentials -o jsonpath='{.data.password}' | base64 -d; echo
    Zabbix starts with its vendor's default Admin / zabbix credentials; change that password immediately.
    LibreNMS prompts you to create an administrator on first access. These installations are local demos, not production
    configurations; keep port-forwards bound to localhost.
  - Tool databases and site data use PVCs and survive switching or switch_monitoring_k8s.sh stop, but full
    ./08_stop_k8s.sh teardown deletes the namespaces, PVCs and data, but leaves the Git-ignored private files.
    Back up integrations and configuration first.
    Changes inside a container outside its persistent volumes are lost when its pod is replaced;
    package integrations accordingly. Running multiple tools manually bypasses the switcher's one-at-a-time behavior.

Enjoy :)
