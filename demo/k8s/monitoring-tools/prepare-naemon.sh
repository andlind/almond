#!/bin/sh
set -eu

site=/omd/sites/demo
commands="$site/etc/naemon/conf.d/commands.cfg"
resources="$site/etc/naemon/resource.cfg"
plugin_dir="$site/local/lib/monitoring-plugins"

install -d -m 755 /etc/almond/integrations /var/log/almond "$plugin_dir" \
  "$site/local/bin" /opt/almond/integration/naemon/scripts
install -m 600 /opt/almond/config/integration.conf /etc/almond/integrations/integration.conf
install -m 600 /opt/almond/config/proxyurls.conf /etc/almond/integrations/proxyurls.conf
install -o demo -g demo -m 644 /opt/almond/config/htpasswd "$site/etc/htpasswd"
install -o demo -g demo -m 755 /opt/almond/bundle/check_howru "$plugin_dir/check_howru"
install -o demo -g demo -m 755 /opt/almond/bootstrap/reload-naemon.sh \
  "$site/local/bin/almond-naemon-reload.sh"

target=/opt/almond/integration/naemon/scripts/restart_nagios_process.sh
source="$site/local/bin/almond-naemon-reload.sh"
if [ -e "$target" ] || [ -L "$target" ]; then
  if [ ! -L "$target" ] || [ "$(readlink "$target")" != "$source" ]; then
    echo "Not replacing an unrelated reload script: $target" >&2
    exit 1
  fi
else
  ln -s "$source" "$target"
fi

if grep -q '^\$USER2\$=' "$resources"; then
  if ! grep -Fxq "\$USER2\$=$plugin_dir" "$resources" ||
     [ "$(grep -c '^\$USER2\$=' "$resources")" -ne 1 ]; then
    echo "Conflicting USER2 definition in $resources" >&2
    exit 1
  fi
else
  printf '\n$USER2$=%s\n' "$plugin_dir" >> "$resources"
fi

count="$(grep -Ec '^[[:space:]]*command_name[[:space:]]+check_howru_service_by_id([[:space:]]|$)' "$commands" || true)"
if [ "$count" -eq 0 ]; then
  cat >> "$commands" <<'EOF'

define command{
    command_name    check_howru_service_by_id
    command_line    $USER2$/check_howru -H $ARG1$ -P $ARG2$ -A $ARG3$ -i $ARG4$ -e $ARG5$
}
EOF
elif [ "$count" -ne 1 ] || ! grep -Fq 'command_line    $USER2$/check_howru -H $ARG1$ -P $ARG2$ -A $ARG3$ -i $ARG4$ -e $ARG5$' "$commands"; then
  echo "Conflicting check_howru_service_by_id definition in $commands" >&2
  exit 1
fi

install -d -o demo -g demo -m 755 "$site/etc/naemon/conf.d/almond"
