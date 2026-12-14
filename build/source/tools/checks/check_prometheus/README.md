# check_prometheus

Run a PromQL instant query against Prometheus and turn its numeric result into a
Nagios check state. Use a scalar or an instant vector with exactly one series.
Filter by label to select one series or use a PromQL aggregation to combine
series. Evaluate native histograms with a PromQL function that returns a numeric
sample, such as `histogram_quantile()`.

## Build

Use CMake 3.14 or later, a C++17 compiler, and libcurl development files
(version 7.62 or later). CMake uses installed copies of nlohmann/json and
cxxopts when available and fetches checksum-verified versions otherwise.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

The default install path is `/opt/almond/plugins/check_prometheus`. Set
`-DCMAKE_INSTALL_PREFIX=/your/prefix` to change it, or use `DESTDIR` to stage a
package. For a build that links a static libcurl, point `CURL_DIR` at a
static libcurl installation's CMake package directory. The resulting binary
may still have shared dependencies, such as libraries used by libcurl.

## Examples

Check disk usage against upper thresholds:

```sh
./build/check_prometheus -H http://prometheus.example.net:9090 \
  -q '100 * (1 - node_filesystem_avail_bytes{instance="node01:9100",mountpoint="/"} / node_filesystem_size_bytes{instance="node01:9100",mountpoint="/"})' \
  -w 80 -c 90 -t '>='
```

Check whether the smallest available disk fraction falls below a threshold:

```sh
./build/check_prometheus -H http://prometheus.example.net:9090 \
  -q 'min(node_filesystem_avail_bytes{mountpoint="/"} / node_filesystem_size_bytes{mountpoint="/"})' \
  -w 0.15 -c 0.10 -t '<'
```

The default comparison is `>=`, with warning at `0.10` and critical at
`0.15`. For lower comparisons, the defaults are warning at `0.15` and
critical at `0.10`. The operators `>` and `<` (also `gt` and `lt`) are strict.
Use `>=` or `<=` to include equality.

The check prints a single status line to stdout. Exit status `3` (`UNKNOWN`)
covers request failures, invalid responses, and queries without exactly one
finite number. The connection timeout is five seconds and the overall request
timeout defaults to ten seconds. Set `-T SECONDS` to override the overall limit.
Supply the base URL where the query endpoint is served. If a proxy redirects
requests, use the HTTPS destination directly.

## Bearer authentication

If an authentication proxy protects the Prometheus endpoint, make a valid API
access token available to the check as `PROMETHEUS_ACCESS_TOKEN` and use the
proxy's HTTPS base URL. The check forwards the token in the
`Authorization: Bearer` header. The proxy handles token validation and access
policy. For a scheduled check, arrange for the scheduler or a wrapper to
supply and renew the token.

```sh
./build/check_prometheus -H https://prometheus.example.net/prometheus \
  -q 'sum(up{job="almond"})' -w 3 -c 2 -t '<'
```

The client verifies the certificate and hostname. Set `CURL_CA_BUNDLE` to a
PEM CA bundle for a private CA. `--bearer-token` also accepts an explicit token
and overrides the environment variable. Use the environment form to keep
credentials out of process arguments.
