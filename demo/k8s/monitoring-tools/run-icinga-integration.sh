#!/bin/sh
set -eu

password_file=/omd/sites/demo/local/etc/almond/icinga-api-password
if [ ! -r "$password_file" ] || [ ! -s "$password_file" ]; then
  echo "Icinga API password file is missing, empty, or unreadable: $password_file" >&2
  exit 1
fi

ICINGA_API_PASSWORD="$(cat "$password_file")"
export ICINGA_API_PASSWORD
cd /opt/almond/integrations
exec ./almond-icinga-integration "$@"
