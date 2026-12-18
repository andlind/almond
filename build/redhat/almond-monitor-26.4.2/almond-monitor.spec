%global _hardened_build 1
%global _annotated_build 1
%global _package_note_flags -Wl,--build-id
%global _lto_cflags -flto -fno-fat-lto-objects
%global optflags -O2 -g -pipe -Wall -Wp,-D_FORTIFY_SOURCE=2 -fexceptions -fstack-protector-strong -fPIE

%define name almond-monitor
%define version 26.4.2
%define _build_id_links none

Name:           %{name}
Version:        %{version}
Release:        %{?with_avro:2.avro}%{!?with_avro:2}%{?dist}
Summary:        Almond monitoring

Group:          Applications/System
License:        GPL
URL:            https://github.com/andlind/howru
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  gcc
BuildRequires:  make, json-c-devel, librdkafka-devel, openssl-devel, zlib-devel, libcurl
# Conditional BuildRequires
%{?with_avro:BuildRequires: libserdes}
Requires:       python3, python3-yaml, python3-simplejson, python3-flask, python3-gunicorn, python3-cryptography, python3-jose, ksh, sysstat, json-c, librdkafka, libjwt
Requires:       python3dist(pyotp)
Requires:       python3dist(qrcode)
Requires:       python3dist(pillow)
Requires(pre):  shadow-utils
Requires(pre): /usr/sbin/useradd, /usr/bin/getent, /usr/sbin/groupadd
Requires(post): /usr/bin/python3
Requires(postun): /usr/sbin/userdel

%description
Almond scheduler and Howru API, compatible with Nagios plugins

%global debug_package %{nil}

%prep
%setup -q

%build
%configure %{?with_avro:--enable-avro} \
    --prefix=/opt/almond \
    --bindir=/opt/almond \
    --sysconfdir=%{_sysconfdir}
make %{?_smp_mflags}

%install
make install DESTDIR=%{?buildroot}
mkdir -p %{buildroot}/etc/almond/
mkdir -p %{buildroot}/var/log/almond/
mkdir -p %{buildroot}/opt/almond/
mkdir -p %{buildroot}/opt/almond/plugins/
mkdir -p %{buildroot}/opt/almond/scripts/
mkdir -p %{buildroot}/opt/almond/templates/
mkdir -p %{buildroot}/opt/almond/utilities/
mkdir -p %{buildroot}/opt/almond/www
mkdir -p %{buildroot}/opt/almond/api_cmd/
mkdir -p %{buildroot}/lib/systemd/system/
install -m 0644 -D almond.conf %{buildroot}/etc/almond/almond.conf
install -m 0644 -D plugins.conf %{buildroot}/etc/almond/plugins.conf
install -m 0644 -D aliases.conf %{buildroot}/etc/almond/aliases.conf
install -m 0644 -D users.conf %{buildroot}/etc/almond/users.conf
install -m 0644 -D memalloc.conf %{buildroot}/etc/almond/memalloc.conf
install -m 0644 -D kafka.conf.example %{buildroot}/etc/almond/kafka.conf.example
install -m 0644 -D alerting.conf %{buildroot}/etc/almond/alerting.conf
install -m 0644 -D proxyalert.conf %{buildroot}/etc/almond/proxyalert.conf
install -m 0644 -D alerts.conf.template %{buildroot}/etc/almond/alerting.conf.template
install -m 0644 -D heal.conf.example %{buildroot}/etc/almond/heal.conf.example
install -m 0644 -D tokens %{buildroot}/etc/almond/tokens
install -m 0755 -D gardener.py %{buildroot}/opt/almond/gardener.py
install -m 0644 -D metrics.template %{buildroot}/opt/almond/templates/metrics.template
install -m 0755 -D howru %{buildroot}/opt/almond/howru
install -m 0600 -D apicmd.inf %{buildroot}/opt/almond/api_cmd/apicmd.inf
cp -r www/* %{buildroot}/opt/almond/www/
cp rs.sh %{buildroot}/opt/almond/www/api/
cp -r system/* %{buildroot}/lib/systemd/system/
cp -a plugins/* %{buildroot}/opt/almond/plugins/
cp -r utilities/* %{buildroot}/opt/almond/utilities/
cp scripts/* %{buildroot}/opt/almond/scripts/
# Remove executable bit from library files and documentation
find %{buildroot}/opt/almond/www -type f -name "*.py" -exec chmod 0640 {} +
find %{buildroot}/opt/almond/www -type f -name "*.html*" -exec chmod 0640 {} +
chmod 0640 %{buildroot}/opt/almond/www/api/mods/README

#Enable mods
cp -p www/api/mods/modxml.py %{buildroot}/opt/almond/www/api/mods/enabled/modxml.py
cp -p www/api/mods/modyaml.py %{buildroot}/opt/almond/www/api/mods/enabled/modyaml.py

%pre
/usr/bin/getent group almond >/dev/null || /usr/sbin/groupadd -r almond
if ! /usr/bin/getent passwd almond >/dev/null ; then
   /usr/sbin/useradd -r -g almond -d /opt/almond -s /sbin/nologin -c "User running the almomnd monitoring process" almond
fi

%files
%global default_attr 0640 almond almond
%defattr(755,almond,almond,755)

# --- WEB FILES ---
# We include the directory, but exclude the specific files we want to 
# give unique permissions to later.
/opt/almond/www/
%exclude /opt/almond/www/api/rs.sh
%exclude /opt/almond/www/api/mods/enabled/modxml.py
%exclude /opt/almond/www/api/mods/enabled/modyaml.py

# Now we "re-add" them with their specific attributes
%attr(0755,almond,almond) /opt/almond/www/api/rs.sh
%attr(0750,almond,almond) /opt/almond/www/api/mods/enabled/modxml.py
%attr(0750,almond,almond) /opt/almond/www/api/mods/enabled/modyaml.py

# --- CONFIG FILES ---
%config(noreplace) %attr(0644,almond,almond) /etc/almond/almond.conf
%config(noreplace) %attr(0644,almond,almond) /etc/almond/users.conf
%config(noreplace) %attr(0644,almond,almond) /etc/almond/plugins.conf
%config(noreplace) %attr(0644,almond,almond) /etc/almond/alerting.conf
%config(noreplace) %attr(0644,almond,almond) /etc/almond/alerting.conf.template
%config(noreplace) %attr(0644,almond,almond) /etc/almond/proxyalert.conf
%config(noreplace) %attr(0644,almond,almond) /etc/almond/memalloc.conf
%config(noreplace) %attr(0644,almond,almond) /etc/almond/aliases.conf
%config(noreplace) %attr(0644,almond,almond) /etc/almond/kafka.conf.example
%config(noreplace) %attr(0644,almond,almond) /etc/almond/heal.conf.example
%config(noreplace) %attr(0644,almond,almond) /etc/almond/tokens
%ghost %config(noreplace,missingok) %attr(0600,almond,almond) /etc/almond/auth2fa.enc
%dir %attr(0750,almond,almond) /etc/almond

# --- BINARIES & SCRIPTS ---
%attr(0750, almond, almond) /opt/almond/almond
%attr(0750, almond, almond) /opt/almond/howru
%attr(0600, almond, almond) /opt/almond/api_cmd/apicmd.inf
%attr(0755, almond, almond) /opt/almond/gardener.py
%attr(0755, almond, almond) /opt/almond/scripts/HEAL
%attr(0755, almond, almond) /opt/almond/scripts/almond_discovery_agent.py
%attr(0755, almond, almond) /opt/almond/scripts/almond_memalloc_autosize.py
%attr(0755, almond, almond) /opt/almond/scripts/gardener.py
%attr(0755,root,root) /opt/almond/howru-init-secrets

# --- UTILITIES ---
%attr(0755,almond,almond) /opt/almond/utilities/almond-token-generator
%attr(0755,almond,almond) /opt/almond/utilities/almond-collector
%attr(0755,almond,almond) /opt/almond/utilities/check_almond
%attr(0755,almond,almond) /opt/almond/utilities/ncpa2almond
%attr(0750,almond,almond) /opt/almond/utilities/howru-user-admin.py
%attr(0750,almond,almond) /opt/almond/utilities/token-to-user.py
%attr(0644,almond,almond) /opt/almond/templates/metrics.template

# --- LOGS & SYSTEMD ---
%attr(0755,almond,almond) /var/log/almond/
%attr(0644,root,root) /lib/systemd/system/almond.service
%attr(0644,root,root) /lib/systemd/system/howru.service

# --- PLUGINS ---
# Instead of listing 50 files, we use a wildcard. 
# This automatically includes check_apt and any others!
%attr(-,almond,almond) /opt/almond/plugins/*

%doc

%post
# Older packages shipped an empty enrollment placeholder.
# Remove only an empty regular file when no key file exists.
if [ ! -e /etc/almond/howru-secrets.env ] && \
   [ ! -L /etc/almond/howru-secrets.env ] && \
   [ -f /etc/almond/auth2fa.enc ] && \
   [ ! -L /etc/almond/auth2fa.enc ] && \
   [ ! -s /etc/almond/auth2fa.enc ]; then
    rm -f /etc/almond/auth2fa.enc || exit 1
fi

# Create keys on fresh installations; preserve existing valid keys.
/opt/almond/howru-init-secrets \
    --config-dir %{_sysconfdir}/almond || exit 1

# Restrict existing enrollment data to the application account.
if [ -f /etc/almond/auth2fa.enc ] && \
   [ ! -L /etc/almond/auth2fa.enc ]; then
    chown almond:almond /etc/almond/auth2fa.enc || exit 1
    chmod 0600 /etc/almond/auth2fa.enc || exit 1
fi

%postun
if [ "$1" -eq 0 ]; then
	/usr/sbin/userdel almond 
fi

%changelog
* Thu Dec 17 2026 26.4.2
<andreas.lindell@almondmonitor.com>
- Additional buggfixes
* Mon Dec 07 2026 26.4.1
<andreas.lindell@almondmonitor.com>
- Buggfixes and improvements
* Fri Nov 27 2026 26.3.2
<andreas.lindell@almondmonitor.com>
- HowRU GUI update
- HowRU secrets updates 
- Buggfixes
* Mon Nov 09 2026 26.3.1
<andreas.lindell@almondmonitor.com>
- Almond auto discovery script
- Almond memory tune script
- HowRU admin_page refactor
- Buggfixes and improvements
* Mon Nov 02 2026 26.3.0
<andreas.lindell©almondmonitor.com>
- Almond Prometheus exporter
- Template updates to view metrics
- Buggfixes
* Mon Oct 05 2026 26.2.0
<andreas.lindell@almondmonitor.com>
- New collector API calls for Almond
- Improved check state data structure
- New heal trigger module
- HowRU GUI label option
- Buggfixes
* Wed Sep 16 2026 26.1.2
<andreas.lindell@almondmonitor.com>
- Update admin_page and templates
* Thu Sep 03 2026 26.1.1-2
<anddreas.lindell@almondmonitor.com>
- Adding alerting to HowRU proxy
- Adding tool and check 
* Mon Aug 31 2026 26.1.1
<andreas.lindell@almondmonitor.com>
- Adding alert module to Almond
* Thu Aug 27 2026 26.1.0
<andreas.lindell@almondmonitor.com>
- New versioning
- Buggfixes
* Thu Jul 16 2026 0.9.30-2
<andreaslindell@almondmonitor.com>
- HowRU API for labels
- Updated templates
* Tue Jun 02 2026 0.9.30
<andreas.lindell@almondmonitor.com>
- Almond labels
- Code enhancements
* Tue Apr 21 2026 0.9.28
<andreas.lindell@almondmonitor.com>
- Almond API iam enhanced
- Almond some code refactoring
- Updated look howru
- HowRU iam and roles
- Minor buffixes
* Tue Mar 24 2026 0.9.26
<andreas.lindell@almondmonitor.com>
- HowRU otel implementation
- Almond push function with API
- Buggfix Kafka producer function
* Mon Mar 16 2026 0.9.25
<andreas.lindell@almondmonitor.com>
- Fix HowRU api action
- Implementing reload hard API call
* Fri Feb 13 2026 0.9.24
<andreas.lindell@almondmonitor.com>
- Adding api commands for monitoring
* Tue Jan 27 2026 0.9.23
<andreas.lindell@almondmonitor.com>
- Code break out and modulization
- Code refactoring
- Added metric to Almond API (0.9.22)
* Mon Jan 19 2026 0.9.21
<andreas.lindell@almondmonitor.com>
- Buggfixes, scheduler update
- Code refactoring
* Wed Jan 14 2026 0.9.20-3
<andreas.lindell@almondmonitor.com>
- Buggfix update_plugins
* Wed Dec 10 2025 0.9.20
<andreas.lindell@almondmonitor.com>
- New monitoring API:s for Almond and HowRU
- Updated HowRU templates
* Mon Nov 24 2025 0.9.19
<andreas.lindell@almondmonitor.com>
- Almond API allowed_hosts file option
- New dashboard for howru proxy
- New monitoring API for howru
* Tue Oct 28 2025 0.9.18
<andreaslindell@almondmonitor.com>
- New parameter for HowRU plugin API call
- Buggfixes
* Thu Oct 09 2025 0.9.17-3
<andreas.lindell@almondmonitor.com>
- Buggfix enableKafkaSSL
* Tue Oct 07 2025 0.9.17
<andreas.lindell@almondmonitor.com>
- Buggfix API Kafka topic
- Refactor configs to booleans where applicable
* Thu Oct 02 2025 0.9.16
<andreas.lindell@almondmonitor.com>
- Enhanced options for Kafka producer
* Tue Sep 23 2025 0.9.15
<andreas.lindell@almondmonitor.com>
- Buggfix Almond API calls
- Improved build flow
* Wed Sep 17 2025 0.9.14
<andreas.lindell@almondmonitor.com>
- Rewritten data structure
- Security enhancements
* Tue Aug 19 2025 0.9.12
<andreas.lindell@almondmonitor.com>
- Making build secure
* Mon Aug 04 2025 0.9.11
<andreas.lindell@almondmonitor.com>
- Remove all build warnings
* Fri Jul 25 2025 0.9.10
<andreas.lindell@almondmonitor.com>
- Memory leaks covered
- Bugg fixes, updated build
* Fri Jun 27 2025 0.9.9.6-3
<andreas.lindell@almondmonitor.com>
- New status API for Almond
- Improved child thread handling
* Mon Jun 16 2025 0.9.9.6
<andreas.lindell@almondmonitor.com>
- HowRu two-factor auth
- New tools in utilities
- Buggfixes
* Fri May 30 2025 0.9.9.5
<andreas.lindell@almondmonitor.com>
- Almond option to use external scheduler
- Source code change logging as own code element
* Wed May 28 2025 0.9.9.4
<andreas.lindell@almondmonitor.com>
- Bugfix and improved code in Almond
* Fri May 23 2025 0.9.9.3
<andreas.lindell@almondmonitor.com>
- Adding log tab to Howru API admin page
- Adding howru token to installation
- Small buggfixes
* Mon Jan 20 2025 0.9.9
<andreas.lindell@almondmonitor.com
- Code refactoring, bugg fixes
- HowRU updates, integration API:s
* Mon Jan 13 2025 0.9.8
<andreas.lindell@almondmonitor.com>
- New Almond API commands
* Thu Dec 19 2024 0.9.7.2
<andreas.lindell@almondmonitor.com>
- Update config read in HowRu
- HowRu now run in Gunicorn
* Wed Dec 11 2024 0.9.7
<andreas.lindell@almondmonitor.com>
- HowRU admin page update
- HowRU prom file export in multi mode
*Thu Nov 28 2024 0.9.6.4
<andreas.lindell@almondmonitor.com>
- Improvements clock based scheduler
- Improved rpm build
*Thu Nov 21 2024 0.9.6
<andreas.lindell@almondmonitor.com>
- New clock based scheduler
- 0.9.5 Code refactor
- Buggfixes
*Thu Sep 26 2024 0.9.4-3
- Bugg fixes
<andreas.lindell@almondmonitor.com>
*Tue Sep 17 2024 0.9.4
<andreas.lindell@almondmonitor.com>
- New mods function for HowRU API
*Fri Sep 06 2024 0.9.3
<andreas.lindell@almondmonitor.com>
- HowRU admin page update API calls
* Tue Aug 20 2024 0.9.2
<andreas.lindell@almondmonitor.com>
- New API:s for HowRU integration
- TLS option for Almond API
* Thu Jul 11 2024 0.9.1
<andreas.lindell@almondmonitor.com>
- Rewritten memalloc function
- Buggfixes
* Thu Jun 27 2024 0.9.0
<andreas.lindell@almondmonitor.com>
- apicmd function
- extended Almond API
* Thu May 23 2024 0.8.3
<andreas.lindell@almondmonitor.com>
- Buggfixes
- Some updates in documentation
* Mon Mar 25 2024 0.8.0
<andreas.lindell@almondmonitor.com>
- Added items to Almond API
- Dynamic memory allocation
- Bugg fixes
- Hard reload of conf, temp feature
* Tue Mar 05 2024 0.7.1
<andreas.lindell@almondmonitor.com>
- Bugg fixes
- API query search in multimode
- Extended Kafka features
* Fri Mar 01 2024 Version 0.7.0
<andreas.lindell@almondmonitor.com>
- New features in Almond API
- New utilities
* Wed Feb 28 2024 Version 0.6.3
<andreas.lindell@almondmonitor.com>
- Almond data cache clear
- Buggfixes
* Tue Feb 20 2024 Version 0.6.2
<andreas.lindell@hotmail.com>
- Kafka producer SSL
- Kafka tags 
- Buggfixes
* Thu Aug 10 2023 Version 0.6
<andreas.lindell@hotmail.com>
- Kafka producer functionality
- Buggfixes
* Thu May 04 2023 Version 0.5
<andreas.lindell@hotmail.com>
- Almond socket api
- Quick start
- Run plugins from admin gui
- Buggfixes
* Wed Apr 12 2023 Update
<andreas.lindell@hotmail.com>
- Metrics multimode
- Buggfixes and improvements
* Tue Mar 14 2023 Almond
<andreas.lindell@hotmail.com>
- Admin gui
- Bugg fixes
- Rename scheduler to almond
- Run almond as user
* Fri Feb 03 2023 Update
<andreas.lindell@hotmail.com>
- Prometheus export
- Update small gui
- Bugg fixes
* Tue Nov 29 2022 Metrics collection
<andreas.lindell@hotmail.com>
- Option to collect metrics instead of json
* Wed Jun 29 2022 Docker logs option
<andreas.lindell@hotmail.com>
- Option to log to stdout
* Wed Jun 22 2022 Api server flag added
<andreas.lindell@hotmail.com>
- Option to use servername argument with api
* Fri Jun 03 2022 Store feature
<andreas.lindell@hotmail.com>
- Option to store plugin results
* Tue May 31 2022 Serverfile
<andreas.lindell@hotmail.com>
- Adding server file feature
* Wed Feb 09 2022 Multimode
<andreas.lindell@hotmail.com>
- Multimode added
* Fri Sep 10 2021 Startup
<andreas.lindell@hotmail.com>
- HowRU rpmbuid set up
