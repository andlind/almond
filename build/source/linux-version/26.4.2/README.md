# HowRU installation keys

Generate HOWRU_SECRET_KEY and HOWRU_FERNET_KEY once on the target machine.
Distribute the initializer, never a populated howru-secrets.env. Do not generate
keys during configure, compilation, make dist, or package staging.

This addition is for the Makefile.am that installs HowRU. The earlier uploaded
Makefile.am builds Almond's C executable and has no HowRU install rules. These
files are an addition; they do not replace that Makefile or your package scripts.

## Source installation

1. Copy tools/howru-init-secrets into your source tree at that relative path.
2. Append Makefile.am.fragment to the appropriate Makefile.am. Merge into an
   existing install-exec-hook if present; do not define that recipe twice.
3. Regenerate and install, keeping your other configure options:

```sh
autoreconf -fi
./configure --prefix /opt/almond --sysconfdir=/etc
make
sudo make install
```

You can also add avro to standard Kafka installation or compile without Kafka support.

```sh
autoreconf -fi
./configure --prefix /opt/almond --sysconfdir=/etc --enable-avro
make
sudo make install
```

```sh
autoreconf -fi
./configure --prefix /opt/almond --sysconfdir=/etc --disable-kafka
make
sudo make install
```

The helper is installed at $(libexecdir)/howru/howru-init-secrets. Direct install
then creates /etc/almond/howru-secrets.env, owned by the installing user (root in
the command above), with mode 0600. Its contents have this form:

```sh
HOWRU_SECRET_KEY="<64 random hexadecimal characters>"
HOWRU_FERNET_KEY="<URL-safe base64 encoding of 32 independent random bytes>"
```

The script requires /usr/bin/python3 and uses only the standard library. It does
not require cryptography to be installed at generation time. HowRU itself still
needs its existing cryptography runtime dependency.

Existing valid keys are preserved byte for byte. Permissions are set to 0600.
An existing invalid/incomplete file is reported rather than overwritten. Restore
or repair it using the original keys; this helper intentionally does not rotate
keys. If the file is absent but default 2FA data files exist, initialization stops
and requests key recovery. For custom AUTH2FA_SECRET_FILE/AUTH2FA_STATE_FILE paths,
also preserve the associated keys during migration; those paths are not probed.

Keep the generated file outside EXTRA_DIST, *_DATA, and package payloads. Do not
add it to uninstall/clean recipes: deleting the Fernet key loses access to saved
2FA secrets. Back it up with the encrypted 2FA data using your protected backup
process. For multiple hosts sharing that data, provision the same existing keys
on those hosts before starting HowRU.

## DEB/RPM packages

make DESTDIR=... install installs the helper into the staging tree and skips key
generation. This avoids distributing a shared secret in every copy of a package.
Call the installed helper from the package's configuration/post-install script
on the target host, before starting or restarting HowRU. Add Python 3 as a runtime
dependency. Merge the calls below into existing scripts.

For example, configure with --prefix=/usr --libexecdir=/usr/libexec
--sysconfdir=/etc so the helper path below matches. If using another libexecdir,
adjust the package call to the actual installed path.

Debian: add to debian/postinst before service activation:

```sh
#!/bin/sh
set -e
case "$1" in
    configure)
        /usr/libexec/howru/howru-init-secrets --config-dir /etc/almond
        ;;
esac
# Keep your existing debhelper marker and other configuration here.
#DEBHELPER#
exit 0
```

Do not add the generated env file to debian/conffiles or ship it in the .deb;
preserve it on ordinary removal/upgrades. Any purge of it should be an explicit
decision to discard the associated 2FA enrollment too.

RPM: append the call to the existing %post section, before service activation:

```spec
Requires(post): /usr/bin/python3

# ... existing package sections ...

%post
%{_libexecdir}/howru/howru-init-secrets --config-dir %{_sysconfdir}/almond || exit 1
```

Put Requires(post) in the spec preamble, not inside %post. Keep existing %post
commands. Add the installed helper to the package's %files list if it is not
already covered. Do not generate keys in %install or install an env file payload.
RPM %post failure does not roll back the package; fix initialization before
starting HowRU.

## Supervisor

The generated file is shell-compatible. Keep the already working command:

```ini
command=/bin/sh -c 'set -a && . /etc/almond/howru-secrets.env && exec /usr/bin/python3 -m gunicorn --bind 0.0.0.0:80 --chdir=/opt/almond/www --log-file /var/log/almond/gunicorn.log --log-level info api.wsgi:app'
```

With the existing user=root, root-owned mode 0600 is sufficient. If you change the
service account, arrange narrowly scoped read access for that account.

