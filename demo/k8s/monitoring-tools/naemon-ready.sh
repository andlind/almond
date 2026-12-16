#!/bin/sh
set -eu
test -s /run/almond-naemon-integration.pid
kill -0 "$(cat /run/almond-naemon-integration.pid)"
omd status demo naemon | grep -Eq '^naemon:[[:space:]]+running'
curl --silent --insecure --output /dev/null https://127.0.0.1/demo/thruk/
