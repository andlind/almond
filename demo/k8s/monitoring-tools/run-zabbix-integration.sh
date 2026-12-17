#!/bin/sh
set -eu

work="$(mktemp -d /tmp/almond-zabbix.XXXXXX)"
proxy_pid=
integration_pid=
cleanup() {
  rm -f /tmp/almond-zabbix-proxy.pid /tmp/almond-zabbix-integration.pid
  for pid in "$integration_pid" "$proxy_pid"; do
    [ -z "$pid" ] || kill "$pid" 2>/dev/null || true
  done
  for pid in "$integration_pid" "$proxy_pid"; do
    [ -z "$pid" ] || wait "$pid" 2>/dev/null || true
  done
  rm -f "$work/cert.pem" "$work/key.pem" "$work/integration.conf"
  rmdir "$work"
}
trap cleanup EXIT
trap 'exit 0' TERM INT

openssl req -x509 -newkey rsa:2048 -nodes -days 1 \
  -subj /CN=localhost -addext subjectAltName=DNS:localhost \
  -keyout "$work/key.pem" -out "$work/cert.pem" >/dev/null 2>&1
chmod 600 "$work/key.pem"
cat > "$work/integration.conf" <<EOF
[application]
url_file = /opt/almond/config/proxyurls.conf
sleepTime = 5
zabbixApiUrl = https://localhost:5445/api_jsonrpc.php
zabbixApiCa = $work/cert.pem
zabbixHostGroup = Almond demo integration
zabbixScript = almond_howru.sh
logFile = /tmp/zabbix_integration.log
EOF

socat "OPENSSL-LISTEN:5445,bind=127.0.0.1,reuseaddr,fork,cert=$work/cert.pem,key=$work/key.pem,verify=0" \
  TCP:127.0.0.1:8080 &
proxy_pid=$!
printf '%s\n' "$proxy_pid" > /tmp/almond-zabbix-proxy.pid
for attempt in $(seq 1 150); do
  if ! kill -0 "$proxy_pid" 2>/dev/null; then
    echo "Zabbix HTTPS proxy exited." >&2
    exit 1
  fi
  if curl -fsS --cacert "$work/cert.pem" --connect-timeout 2 --max-time 5 \
    -H 'Content-Type: application/json-rpc' \
    -d '{"jsonrpc":"2.0","method":"apiinfo.version","params":[],"id":1}' \
    https://localhost:5445/api_jsonrpc.php 2>/dev/null | jq -e '.result | type == "string"' >/dev/null; then
    break
  fi
  if [ "$attempt" -eq 150 ]; then
    echo "Timed out waiting for the Zabbix API." >&2
    exit 1
  fi
  sleep 2
done

if ! curl -fsS --cacert "$work/cert.pem" --connect-timeout 2 --max-time 10 \
  -H 'Content-Type: application/json-rpc' -H "Authorization: Bearer $ZABBIX_API_TOKEN" \
  -d '{"jsonrpc":"2.0","method":"hostgroup.get","params":{"output":["groupid"],"limit":1},"id":1}' \
  https://localhost:5445/api_jsonrpc.php | jq -e '.result | type == "array"' >/dev/null; then
  echo "Zabbix API token authentication failed; check the token and database." >&2
  exit 1
fi

/opt/almond/almond-zabbix-integration "$work/integration.conf" &
integration_pid=$!
printf '%s\n' "$integration_pid" > /tmp/almond-zabbix-integration.pid
while kill -0 "$proxy_pid" 2>/dev/null && kill -0 "$integration_pid" 2>/dev/null; do
  sleep 5
done
echo "The Zabbix integration or its HTTPS proxy exited unexpectedly." >&2
exit 1
