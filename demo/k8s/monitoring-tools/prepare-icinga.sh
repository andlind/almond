#!/bin/sh
set -eu

site=/omd/sites/demo
ca="$site/var/icinga2/certs/ca.crt"
users="$site/etc/icinga2/conf.d/api-users.conf"
listener="$site/etc/icinga2/features-available/api.conf"
plugin="$site/lib/monitoring-plugins/check_howru.py"

for value in "$ICINGA_API_PASSWORD" "$ICINGAWEB_API_PASSWORD" "$ICINGADB_REDIS_PASSWORD"; do
  case "$value" in
    ''|*[!0-9a-f]*) echo "Icinga credentials must be nonempty hexadecimal strings." >&2; exit 1 ;;
  esac
done

if [ ! -f "$ca" ]; then
  if [ -e "$users" ] || [ -e "$site/etc/icinga2/features-enabled/api.conf" ]; then
    echo "Icinga API is partially configured; refusing to overwrite it." >&2
    exit 1
  fi
  su - demo -c 'icinga2 api setup --cn localhost'
  umask 027
  printf 'object ApiUser "almond-integration" {\n  password = "%s"\n  permissions = [ "config/*" ]\n}\n' \
    "$ICINGA_API_PASSWORD" > "$users"
  chown root:demo "$users"
  chmod 640 "$users"
  sed -i '/object ApiListener "api" {/a\  bind_host = "127.0.0.1"' "$listener"
fi

if ! grep -Eq '^[[:space:]]*bind_host[[:space:]]*=[[:space:]]*"127\.0\.0\.1"' "$listener"; then
  echo "Icinga API must be bound to localhost: $listener" >&2
  exit 1
fi

install -d -m 755 /etc/almond/integrations /var/log/almond \
  "$site/local/bin" "$site/local/lib/monitoring-plugins"
install -m 600 /opt/almond/config/integration.conf /etc/almond/integrations/integration.conf
install -m 600 /opt/almond/config/proxyurls.conf /etc/almond/integrations/proxyurls.conf
install -o demo -g demo -m 755 /opt/almond/bundle/check_howru "$site/local/lib/monitoring-plugins/check_howru"
install -o demo -g demo -m 755 /opt/almond/bootstrap/reload-icinga.sh "$site/local/bin/almond-icinga-reload.sh"

if [ -e "$plugin" ] || [ -L "$plugin" ]; then
  if [ ! -L "$plugin" ] || [ "$(readlink "$plugin")" != "$site/local/lib/monitoring-plugins/check_howru" ]; then
    echo "Not replacing unrelated Icinga check plugin: $plugin" >&2
    exit 1
  fi
else
  ln -s "$site/local/lib/monitoring-plugins/check_howru" "$plugin"
fi

web_config="$site/etc/icinga2/conf.d/almond-web.conf"
if [ -e "$web_config" ] && ! grep -q '^// Managed by the Almond Kubernetes demo$' "$web_config"; then
  echo "Not replacing unrelated Icinga configuration: $web_config" >&2
  exit 1
fi
umask 027
printf '// Managed by the Almond Kubernetes demo\nobject IcingaDB "icingadb" {\n  host = "icinga-redis"\n  port = 6379\n  password = "%s"\n}\nobject ApiUser "almond-web" {\n  password = "%s"\n  permissions = [ "actions/*", "objects/modify/*", "objects/query/*", "status/query" ]\n}\n' \
  "$ICINGADB_REDIS_PASSWORD" "$ICINGAWEB_API_PASSWORD" > "$web_config"
chown root:demo "$web_config"
chmod 640 "$web_config"
