#!/bin/sh
set -eu

if [ "$(id -un)" = demo ]; then
  exec /usr/bin/omd reload naemon
fi

exec /usr/bin/omd reload demo naemon
