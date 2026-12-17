#!/bin/bash

show_monitoring_access() {
  case "$1" in
    naemon)
      echo "Naemon Thruk: https://localhost:8443/demo/thruk/"
      echo "Username: omdadmin"
      echo "Password: kubectl -n almond-integrations-naemon get secret naemon-credentials -o jsonpath='{.data.password}' | base64 -d; echo"
      echo "Legacy sites without that Secret use the password set in monitoring-tools/private/htpasswd."
      echo "The Naemon certificate is self-signed."
      ;;
    icinga)
      echo "Icinga Web: http://localhost:8089/"
      echo "Username: omdadmin"
      echo "Password: kubectl -n almond-integrations-icinga get secret icinga-web-credentials -o jsonpath='{.data.web-password}' | base64 -d; echo"
      ;;
    checkmk)
      echo "Checkmk: http://localhost:8087/cmk/"
      echo "Username: cmkadmin"
      echo "Password: kubectl -n almond-integrations-checkmk get secret checkmk-credentials -o jsonpath='{.data.password}' | base64 -d; echo"
      ;;
    zabbix)
      local credentials
      credentials="$(kubectl -n almond-integrations-zabbix get secret zabbix-credentials --ignore-not-found -o name)" || return
      echo "Zabbix: http://localhost:8086/"
      echo "Username: Admin"
      if [[ -n "$credentials" ]]; then
        echo "Password: kubectl -n almond-integrations-zabbix get secret zabbix-credentials -o jsonpath='{.data.password}' | base64 -d; echo"
      else
        echo "Password: use your existing administrator password (the original demo default is zabbix, unless changed)."
        echo "This legacy installation has no zabbix-credentials Secret; startup has not changed its password."
      fi
      ;;
    librenms)
      echo "LibreNMS: http://localhost:8088/"
      echo "Username: almond-admin"
      echo "Initial password: kubectl -n almond-integrations-librenms get secret librenms-credentials -o jsonpath='{.data.password}' | base64 -d; echo"
      ;;
  esac
}
