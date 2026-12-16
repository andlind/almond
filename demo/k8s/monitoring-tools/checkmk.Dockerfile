FROM checkmk/check-mk-raw:2.4.0-latest

USER root
RUN apt-get update \
    && apt-get install -y --no-install-recommends jq libjsoncpp25 socat \
    && rm -rf /var/lib/apt/lists/*

COPY private/checkmk/almond-checkmk-integration /opt/almond/integrations/almond-checkmk-integration
COPY private/checkmk/check_howru /opt/almond/bundle/check_howru
RUN chmod 755 /opt/almond/integrations/almond-checkmk-integration /opt/almond/bundle/check_howru
