#!/bin/sh
set -eu

work="$(mktemp -d /tmp/almond-librenms.XXXXXX)"
proxy_pid=
integration_pid=
cleanup() {
  rm -f /tmp/almond-librenms-proxy.pid /tmp/almond-librenms-integration.pid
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
librenmsApiUrl = https://localhost:5446/api/v0
librenmsApiCa = $work/cert.pem
librenmsServiceType = howru.py
logFile = /tmp/librenms_integration.log
EOF

socat "OPENSSL-LISTEN:5446,bind=127.0.0.1,reuseaddr,fork,cert=$work/cert.pem,key=$work/key.pem,verify=0" \
  TCP:127.0.0.1:8000 &
proxy_pid=$!
printf '%s\n' "$proxy_pid" > /tmp/almond-librenms-proxy.pid
for attempt in $(seq 1 150); do
  if ! kill -0 "$proxy_pid" 2>/dev/null; then
    echo "LibreNMS HTTPS proxy exited." >&2
    exit 1
  fi
  if curl -fsS --cacert "$work/cert.pem" --connect-timeout 2 --max-time 5 \
    -H "Authorization: Bearer $LIBRENMS_API_TOKEN" \
    https://localhost:5446/api/v0/system 2>/dev/null | jq -e '.status == "ok"' >/dev/null; then
    break
  fi
  if [ "$attempt" -eq 150 ]; then
    echo "Timed out waiting for the authenticated LibreNMS API; check the API token and database." >&2
    exit 1
  fi
  sleep 2
done

/opt/almond/almond-librenms-integration "$work/integration.conf" &
integration_pid=$!
printf '%s\n' "$integration_pid" > /tmp/almond-librenms-integration.pid
while kill -0 "$proxy_pid" 2>/dev/null && kill -0 "$integration_pid" 2>/dev/null; do
  sleep 5
done
echo "The LibreNMS integration or its HTTPS proxy exited unexpectedly." >&2
exit 1
