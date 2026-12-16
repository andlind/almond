#!/bin/sh
set -eu

MYSQL_PWD="$MARIADB_ROOT_PASSWORD" mariadb --protocol=socket -u root <<'SQL'
CREATE DATABASE IF NOT EXISTS icingaweb CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;
GRANT ALL PRIVILEGES ON icingaweb.* TO 'icinga'@'%';
SQL
