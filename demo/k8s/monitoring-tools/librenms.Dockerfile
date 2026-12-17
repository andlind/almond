FROM librenms/librenms:latest

USER root
RUN apk add --no-cache jq socat
COPY private/librenms/libjsoncpp.so.26 /usr/lib/libjsoncpp.so.26
COPY private/librenms/almond-librenms-integration /opt/almond/almond-librenms-integration
COPY private/librenms/check_howru /usr/lib/monitoring-plugins/check_howru.py
COPY librenms-check-howru.inc.php /opt/librenms/includes/services/check_howru.py.inc.php
RUN chmod 644 /usr/lib/libjsoncpp.so.26 \
    && chmod 755 /opt/almond/almond-librenms-integration /usr/lib/monitoring-plugins/check_howru.py \
    && mkdir -p /var/log/almond && chown 1000:1000 /var/log/almond
