#!/bin/sh
set -eu

password="$(cat /opt/almond/admin/password)"
api=http://localhost:8080/api_jsonrpc.php
request() {
  curl -fsS --connect-timeout 5 --max-time 30 \
    -H 'Content-Type: application/json-rpc' --data-binary @- "$api"
}
call() {
  response="$(jq -nc --arg method "$1" --argjson params "$2" --arg auth "$session" \
    '{jsonrpc:"2.0",method:$method,params:$params,auth:$auth,id:1}' | request)"
  if ! printf '%s' "$response" | jq -e 'has("result")' >/dev/null; then
    printf 'Zabbix bootstrap %s failed: %s\n' "$1" "$(printf '%s' "$response" | jq -r '.error.message // "Invalid API response"')" >&2
    return 1
  fi
  printf '%s' "$response" | jq -c '.result'
}
login() {
  jq -nc --arg password "$1" \
    '{jsonrpc:"2.0",method:"user.login",params:{username:"Admin",password:$password},id:1}' |
    request | jq -r '.result // empty'
}

session="$(login "$password")"
change_password=false
if [ -z "$session" ]; then
  session="$(login zabbix)"
  change_password=true
fi
if [ -z "$session" ]; then
  echo "Zabbix bootstrap could not authenticate; refusing to replace existing credentials." >&2
  exit 1
fi
userid="$(call user.get '{"output":["userid"],"filter":{"username":["Admin"]}}' |
  jq -er 'select(length == 1) | .[0].userid')"
tokens="$(call token.get '{"output":["tokenid"],"filter":{"name":["Almond demo integration"]}}')"
if [ "$(printf '%s' "$tokens" | jq 'length')" = 0 ]; then
  tokenid="$(call token.create "$(jq -nc --arg userid "$userid" \
    '{name:"Almond demo integration",userid:$userid}')" | jq -er '.tokenids[0]')"
else
  tokenid="$(printf '%s' "$tokens" | jq -er 'select(length == 1) | .[0].tokenid')"
fi
token="$(call token.generate "$(jq -nc --arg id "$tokenid" '[$id]')" |
  jq -er 'select(length == 1) | .[0].token')"
if [ "$change_password" = true ]; then
  call user.update "$(jq -nc --arg id "$userid" --arg password "$password" \
    '{userid:$id,passwd:$password,current_passwd:"zabbix"}')" >/dev/null
fi
printf '%s' "$token"
