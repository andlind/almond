#!/bin/sh
set -eu

if [ "$(id -un)" = demo ]; then
  exec /usr/bin/omd reload icinga2
fi

exec /usr/bin/omd reload demo icinga2
