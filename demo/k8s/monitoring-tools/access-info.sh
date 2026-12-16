#!/bin/bash

show_monitoring_access() {
  case "$1" in
    naemon)
      echo "Naemon Thruk: https://localhost:8443/demo/thruk/"
      echo "Username: omdadmin"
      echo "Password: the one set in monitoring-tools/private/htpasswd (stored as a hash)."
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
  esac
}
