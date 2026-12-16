FROM consol/omd-labs-debian:latest

RUN apt-get update \
    && apt-get install -y --no-install-recommends iputils-ping libjsoncpp26 \
    && rm -rf /var/lib/apt/lists/*
COPY private/icinga/almond-icinga-integration /opt/almond/integrations/almond-icinga-integration
COPY private/icinga/check_howru /opt/almond/bundle/check_howru
RUN chmod 755 /opt/almond/integrations/almond-icinga-integration /opt/almond/bundle/check_howru
