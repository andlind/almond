#!/bin/sh
set -eu
test -s /run/almond-icinga-integration.pid
kill -0 "$(cat /run/almond-icinga-integration.pid)"
omd status demo icinga2 | grep -Eq '^icinga2:[[:space:]]+running'
