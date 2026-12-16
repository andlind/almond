#!/bin/bash
set -euo pipefail

site=/omd/sites/cmk
cert_dir="$site/etc/almond-api"
plugin="$site/local/lib/nagios/plugins/check_howru.py"
api=https://localhost:5444/cmk/check_mk/api/1.0
work="$(mktemp -d /tmp/almond-checkmk.XXXXXX)"
integration_pid=
proxy_pid=
cleanup() {
  rm -f /run/almond-checkmk-integration.pid /run/almond-checkmk-proxy.pid
  for pid in "$integration_pid" "$proxy_pid"; do
    [[ -z "$pid" ]] || kill "$pid" 2>/dev/null || true
  done
  for pid in "$integration_pid" "$proxy_pid"; do
    [[ -z "$pid" ]] || wait "$pid" 2>/dev/null || true
  done
  rm -f "$work/admin" "$work/automation" "$work/body" "$work/response" "$work/headers"
  rmdir "$work"
}
trap cleanup EXIT
trap 'exit 0' TERM INT

for value in "$CMK_PASSWORD" "$CHECKMK_API_SECRET"; do
  case "$value" in
    ''|*[!0-9a-f]*) echo "Checkmk credentials must be nonempty lowercase hexadecimal strings." >&2; exit 1 ;;
  esac
done
umask 077
printf 'header = "Authorization: Bearer cmkadmin %s"\n' "$CMK_PASSWORD" > "$work/admin"
printf 'header = "Authorization: Bearer almond-integration %s"\n' "$CHECKMK_API_SECRET" > "$work/automation"

for ((attempt=0; attempt<300; attempt++)); do
  status="$(curl -sS -o /dev/null -w '%{http_code}' --connect-timeout 2 --max-time 5 \
    http://localhost:5000/cmk/check_mk/api/1.0/version 2>/dev/null || true)"
  [[ "$status" == 401 ]] && break
  sleep 2
done
if (( attempt == 300 )); then
  echo "Timed out waiting for the Checkmk API." >&2
  exit 1
fi

install -d -m 755 /etc/almond/integrations /var/log/almond
install -m 600 /opt/almond/config/integration.conf /etc/almond/integrations/integration.conf
install -m 600 /opt/almond/config/proxyurls.conf /etc/almond/integrations/proxyurls.conf
site_uid="$(stat -c '%u' "$site")"
site_gid="$(stat -c '%g' "$site")"
install -d -o "$site_uid" -g "$site_gid" -m 750 "$site/local/lib/nagios/plugins"
if [[ -e "$plugin" ]] && ! cmp -s /opt/almond/bundle/check_howru "$plugin"; then
  echo "Refusing to overwrite an existing different Checkmk plugin: $plugin" >&2
  exit 1
fi
install -o "$site_uid" -g "$site_gid" -m 755 /opt/almond/bundle/check_howru "$plugin"

if [[ ! -e "$cert_dir/localhost.crt" && ! -e "$cert_dir/localhost.key" ]]; then
  install -d -o "$site_uid" -g "$site_gid" -m 700 "$cert_dir"
  openssl req -x509 -newkey rsa:2048 -nodes -days 365 \
    -subj /CN=localhost -addext subjectAltName=DNS:localhost \
    -keyout "$cert_dir/localhost.key" -out "$cert_dir/localhost.crt" >/dev/null 2>&1
  chown "$site_uid:$site_gid" "$cert_dir/localhost.key" "$cert_dir/localhost.crt"
  chmod 600 "$cert_dir/localhost.key"
  chmod 644 "$cert_dir/localhost.crt"
elif [[ ! -s "$cert_dir/localhost.crt" || ! -s "$cert_dir/localhost.key" ]]; then
  echo "Checkmk localhost TLS configuration is incomplete." >&2
  exit 1
fi
if ! openssl x509 -in "$cert_dir/localhost.crt" -noout -checkend 0 >/dev/null; then
  echo "The Checkmk localhost TLS certificate has expired." >&2
  exit 1
fi

socat "OPENSSL-LISTEN:5444,bind=127.0.0.1,reuseaddr,fork,cert=$cert_dir/localhost.crt,key=$cert_dir/localhost.key,verify=0" \
  TCP:127.0.0.1:5000 &
proxy_pid=$!
printf '%s\n' "$proxy_pid" > /run/almond-checkmk-proxy.pid
for ((attempt=0; attempt<30; attempt++)); do
  if ! kill -0 "$proxy_pid" 2>/dev/null; then
    echo "Checkmk localhost TLS proxy exited." >&2
    exit 1
  fi
  status="$(curl -sS --cacert "$cert_dir/localhost.crt" -o /dev/null -w '%{http_code}' \
    --connect-timeout 2 --max-time 5 "$api/version" 2>/dev/null || true)"
  [[ "$status" == 401 ]] && break
  sleep 1
done
if (( attempt == 30 )); then
  echo "Timed out waiting for the verified Checkmk HTTPS API." >&2
  exit 1
fi

request() {
  local user="$1" method="$2" path="$3"
  shift 3
  curl -sS --config "$work/$user" --cacert "$cert_dir/localhost.crt" \
    --connect-timeout 5 --max-time 30 -X "$method" \
    -H 'Accept: application/json' -o "$work/response" -D "$work/headers" \
    -w '%{http_code}' "$@" "$api$path"
}

status="$(request automation GET /version)"
if [[ "$status" != 200 ]]; then
  if [[ "$status" != 401 ]]; then
    echo "Checkmk automation authentication failed: HTTP $status." >&2
    exit 1
  fi
  status="$(request admin GET /objects/user_config/almond-integration)"
  if [[ "$status" != 404 ]]; then
    echo "Automation user exists or administrator access failed (HTTP $status); refusing to replace credentials." >&2
    exit 1
  fi
  status="$(request admin GET /domain-types/activation_run/collections/pending_changes)"
  if [[ "$status" != 200 ]] || [[ "$(jq '.value | length' "$work/response")" != 0 ]]; then
    echo "Cannot create the automation user while Checkmk has pending changes (HTTP $status)." >&2
    exit 1
  fi
  printf '{"username":"almond-integration","fullname":"Almond integration","roles":["admin"],"auth_option":{"auth_type":"automation","secret":"%s"}}' \
    "$CHECKMK_API_SECRET" > "$work/body"
  status="$(request admin POST /domain-types/user_config/collections/all \
    -H 'Content-Type: application/json' --data-binary "@$work/body")"
  if [[ "$status" != 200 && "$status" != 201 ]]; then
    echo "Could not create the Checkmk automation user (HTTP $status)." >&2
    exit 1
  fi
  status="$(request admin GET /domain-types/activation_run/collections/pending_changes)"
  if [[ "$status" != 200 ]] || ! jq -e \
    '.value | length == 1 and .[0].user_id == "cmkadmin" and .[0].action_name == "edit-users" and (.[0].text | contains("almond-integration"))' \
    "$work/response" >/dev/null; then
    echo "Unexpected pending Checkmk changes; not activating them." >&2
    exit 1
  fi
  etag="$(awk 'tolower($1) == "etag:" {sub(/\r$/, "", $2); print $2; exit}' "$work/headers")"
  if [[ ! "$etag" =~ ^\"[[:xdigit:]]+\"$ ]]; then
    echo "Checkmk did not provide a valid pending-changes ETag." >&2
    exit 1
  fi
  printf '{"redirect":false,"sites":["cmk"],"force_foreign_changes":false}' > "$work/body"
  status="$(request admin POST /domain-types/activation_run/actions/activate-changes/invoke \
    -H "If-Match: $etag" -H 'Content-Type: application/json' --data-binary "@$work/body")"
  if [[ "$status" != 200 && "$status" != 202 ]]; then
    echo "Could not activate the Checkmk automation user (HTTP $status)." >&2
    exit 1
  fi
  for ((attempt=0; attempt<150; attempt++)); do
    status="$(request admin GET /domain-types/activation_run/collections/pending_changes)"
    if [[ "$status" == 200 ]] && [[ "$(jq '.value | length' "$work/response")" == 0 ]]; then
      break
    fi
    sleep 2
  done
  if (( attempt == 150 )); then
    echo "Timed out waiting for the Checkmk automation user activation." >&2
    exit 1
  fi
  status="$(request automation GET /version)"
  if [[ "$status" != 200 ]]; then
    echo "New Checkmk automation credentials failed verification (HTTP $status)." >&2
    exit 1
  fi
fi

cd /opt/almond/integrations
./almond-checkmk-integration &
integration_pid=$!
printf '%s\n' "$integration_pid" > /run/almond-checkmk-integration.pid
while kill -0 "$integration_pid" 2>/dev/null && kill -0 "$proxy_pid" 2>/dev/null; do
  sleep 5
done
echo "The Checkmk integration or its TLS proxy exited unexpectedly." >&2
exit 1
