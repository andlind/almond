FROM zabbix/zabbix-server-mysql:alpine-7.0-latest

USER root
RUN apk add --no-cache json-c jsoncpp libstdc++ socat
COPY private/zabbix/almond-zabbix-integration /opt/almond/almond-zabbix-integration
COPY private/zabbix/check_howru /usr/lib/zabbix/externalscripts/check_howru.py
COPY private/zabbix/almond_howru.sh /usr/lib/zabbix/externalscripts/almond_howru.sh
RUN chmod 755 /opt/almond/almond-zabbix-integration /usr/lib/zabbix/externalscripts/check_howru.py /usr/lib/zabbix/externalscripts/almond_howru.sh \
    && mkdir -p /var/log/almond && chown 1997:1995 /var/log/almond
USER 1997
