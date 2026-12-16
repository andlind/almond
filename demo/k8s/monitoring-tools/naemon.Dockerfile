FROM consol/omd-labs-debian:latest

COPY private/almond-naemon-integration /opt/almond/integrations/almond-naemon-integration
COPY private/check_howru /opt/almond/bundle/check_howru
COPY private/libjsoncpp.so.26 /usr/local/lib/libjsoncpp.so.26
RUN chmod 755 /opt/almond/integrations/almond-naemon-integration /opt/almond/bundle/check_howru \
    && chmod 644 /usr/local/lib/libjsoncpp.so.26 \
    && ldconfig
