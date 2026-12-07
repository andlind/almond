# Build Almond 26.4.1 on Alpine

Use the same 26.4.1 source tree for glibc and Alpine. The patch checks for `mallinfo2` and `posix_spawn_file_actions_addclosefrom_np` in the build environment. On musl, Almond omits the two allocator heap metrics and continues to report RSS, uptime, threads, and file descriptors. Both builds keep the existing `unsigned short` worker flags alongside separate `pthread_t` handles.

## Build with your bundled libjwt

Run the following steps in the Alpine environment where you compile Almond. On a bare-metal Alpine host, use the local paths. For a container build, make the bundle and source tree available in the container and use the paths visible there.

### Prepare the build files

Keep the bundle in this layout. Use a musl build of libjwt for the architecture that will run Almond, together with the matching legacy `jwt.h`.

```text
almond-26.4.1-alpine-musl.patch
jwt.h
libjwt/libjwt.so.2.11.2
```

Set the paths to the bundle and the extracted Almond source in your shell.

```sh
bundle_dir=/absolute/path/to/build-files
source_dir=/absolute/path/to/almond-26.4.1
```

### Install the Alpine dependencies

Run these commands with root privileges. The two directories are needed by Almond's configure script. For a Kafka build, also install `librdkafka-dev`.

```sh
apk add build-base autoconf automake pkgconf patch \
    curl-dev json-c-dev openssl-dev zlib-dev
mkdir -p /etc/almond /opt/almond/data
```

Install the bundled libjwt and create its runtime symlink. If `/usr/lib/libjwt.so.2` already points to your bundled library, continue with the build.

```sh
install -m 0755 "$bundle_dir/libjwt/libjwt.so.2.11.2" /usr/lib/libjwt.so.2.11.2 &&
ln -s libjwt.so.2.11.2 /usr/lib/libjwt.so.2
```

### Patch and build Almond

Copy `jwt.h` into the source directory, apply the patch from the bundle, and regenerate the build files.

```sh
cd "$source_dir" &&
cp "$bundle_dir/jwt.h" ./jwt.h &&
patch --dry-run -p1 < "$bundle_dir/almond-26.4.1-alpine-musl.patch" &&
patch -p1 < "$bundle_dir/almond-26.4.1-alpine-musl.patch" &&
autoreconf -fi
```

From the same source directory, run the minimal build. `CPPFLAGS` points to the local header and `JWT_LIBS` selects `libjwt.so.2` from `/usr/lib`.

```sh
CPPFLAGS="-I$PWD" \
JWT_LIBS="-l:libjwt.so.2" \
./configure --prefix=/opt/almond --sysconfdir=/etc --disable-kafka &&
make -j"$(nproc)"
```

For a Kafka build, use a clean source tree and omit `--disable-kafka`. Configure checks that the selected header and library expose the legacy JWT decoding API used by Almond.

## If the binary builds but rejects valid bearer tokens

On musl, libjwt can resolve a Jansson call to a same-named json-c function when both libraries are loaded. I reproduced this with Alpine's older packaged libjwt and a valid signed token. The tested remedy keeps Jansson private inside the legacy libjwt shared library. If your bundle already does that, use it as-is.

The commands below use the Autotools source releases of Jansson 2.14.1 and libjwt 1.17.2. Install `libtool` to regenerate the build files. Set the four paths to absolute locations before running the commands. The Jansson archive needs position-independent code because it will be linked into a shared library.

```sh
(
    cd "$JANSSON_SOURCE" &&
    autoreconf -fi &&
    CFLAGS="-O2 -fPIC" \
    ./configure --prefix="$JANSSON_PREFIX" --disable-shared --enable-static &&
    make -j"$(nproc)" &&
    make install
) &&
(
    cd "$LIBJWT_SOURCE" &&
    autoreconf -fi &&
    JANSSON_CFLAGS="-I$JANSSON_PREFIX/include" \
    JANSSON_LIBS="$JANSSON_PREFIX/lib/libjansson.a" \
    LDFLAGS="-Wl,--exclude-libs,libjansson.a" \
    ./configure --prefix="$JWT_PREFIX" --disable-static --without-examples &&
    make -j"$(nproc)" &&
    make install
)
```

Use the rebuilt library from `$JWT_PREFIX/lib` and the matching `jwt.h` from `$JWT_PREFIX/include` in the library installation and header copy steps above. Adjust the versioned filename in the installation and symlink commands to match the rebuilt library. For this recipe, `readelf -d "$JWT_PREFIX/lib/libjwt.so.2"` shows no shared dependency on libjansson, and `readelf --dyn-syms -W "$JWT_PREFIX/lib/libjwt.so.2"` shows no public Jansson `json_object_get` symbol.

## Verification

The patch applied cleanly to the 26.4.1 source used for the previous daemon build. The minimal and Kafka-enabled dynamic builds compiled on Alpine 3.23.8 x86_64 and Debian 13 glibc. Both Alpine builds passed a smoke test covering a scheduled check, the metrics endpoint, a signed bearer request, Heal recovery and recheck, and clean shutdown. The older branch diff was from aarch64. The Alpine runtime verification here used x86_64.
