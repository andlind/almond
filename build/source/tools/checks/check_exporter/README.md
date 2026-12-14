# check_exporter

Turn selected samples from a Prometheus exporter into Nagios check states and
performance data. Apply thresholds to the samples that should alert and leave
other rules without thresholds to forward measurements through Almond.

## Install and run

Use Python 3.9 or later with PyYAML and prometheus-client. Install both packages
in the Python environment that Almond uses to run the check.

```sh
python3 -m venv .venv
.venv/bin/python -m pip install PyYAML prometheus-client
.venv/bin/python check_exporter.py -H http://127.0.0.1:9100/metrics --list-metrics
.venv/bin/python check_exporter.py -H http://127.0.0.1:9100/metrics -c config.yaml
```

With the dependencies installed for the script's interpreter, you can invoke
`check_exporter.py` directly from `plugins.conf`.

| Option | Purpose |
| --- | --- |
| `-H URL` | HTTP or HTTPS exporter URL, including its metrics path |
| `-c FILE` | YAML configuration for a check |
| `-l`, `--list-metrics` | List unique scraped metric names. Configuration is optional for discovery. |
| `-t SECONDS`, `--timeout SECONDS` | Overall HTTP deadline. Defaults to 10 seconds. |
| `-h`, `--help` | Show help |

The check requests Prometheus text exposition and accepts up to 16 MiB per
scrape. HTTPS uses Python's default certificate and hostname verification.

## Configuration

Each name under `metrics` takes one rule or a list of rules. A sample must
match every label in a rule. Additional labels in the sample are allowed.
Quote label values in YAML to match their exact text, especially numeric
strings and words such as `yes`.

```yaml
metrics:
  node_filesystem_avail_bytes:
    labels:
      mountpoint: "/var"
    type: below
    thresholds:
      warning: 2147483648
      critical: 1073741824

  node_filesystem_size_bytes:
    labels:
      mountpoint: "/var"

  exporter_healthy:
    type: not_equal
    thresholds:
      critical: 1
```

In this example, available disk space below 2 GiB triggers a warning, and below
1 GiB triggers a critical alert. The filesystem size is forwarded as
performance data. The check supplies the reserved, unlabelled
`exporter_healthy=1` after a successful scrape containing samples. To include it
in check output, configure a rule for it. It represents reachability and
parseability of the exporter. Individual series are evaluated by their own
rules.

| Rule field | Purpose |
| --- | --- |
| `enabled` | Defaults to `true`. Disabled rules are ignored when checking samples. |
| `labels` | Exact-match filters. Leave empty to select every series with that metric name. |
| `type` | Comparison operator. Defaults to `above`. |
| `thresholds` | Optional `warning` and `critical` values. Leave empty for telemetry only. |
| `required` | Defaults to `true` for rules with thresholds and `false` for telemetry-only rules. |

Each required rule must match at least one sample. Add `required: false` to a
threshold rule for a series that may legitimately be absent. Add
`required: true` to a telemetry rule if its presence and a finite reading matter
to the check. A selected non-finite value produces `UNKNOWN` for threshold
rules and required telemetry rules. Non-finite values in optional telemetry are
skipped. A check with zero usable samples returns `UNKNOWN`.

Multiple enabled rules for a metric must be disjoint. For example, two
`quantile` filters for `"50"` and `"99"` are valid. A general rule with no
labels overlaps any labelled rule for that metric. The loader also rejects
duplicate YAML keys and unsupported rule properties.

| Comparison | Triggers when | Threshold format |
| --- | --- | --- |
| `above` | Value > threshold | Number |
| `below` | Value < threshold | Number |
| `equal` | Value equals threshold | Number |
| `not_equal` | Value differs from threshold | Number |
| `outside` | Value < min or value > max | `{min: 5, max: 40}` |
| `inside` | min ≤ value ≤ max | `{min: 5, max: 40}` |

Each sample is checked for critical first, then warning. The overall priority
is CRITICAL, UNKNOWN, WARNING, then OK. An observed critical reading therefore
stays visible when another rule has missing data. Use the accompanying example
as a starting point and select the metrics your exporter actually exposes.

## Performance data

Output is one line, with space-separated performance data after `|`.

```text
WARNING: 3 metrics processed; node_filesystem_avail_bytes{mountpoint="/var"}=1610612736 below warning limit 2147483648 | node_filesystem_avail_bytes_labels_6d6f756e74706f696e74_2f766172=1610612736 node_filesystem_size_bytes_labels_6d6f756e74706f696e74_2f766172=17179869184 exporter_healthy=1.0
```

Labelled samples retain Almond's existing hex-encoded labels in their
performance-data keys. Select a manageable number of series per check so the
full line fits the scheduler's plugin-output limit. The check evaluates the
current sample only. For a cumulative counter such as
`process_cpu_seconds_total`, forward it as telemetry or evaluate a rate in
Prometheus.

| Exit code | State |
| --- | --- |
| 0 | OK |
| 1 | WARNING |
| 2 | CRITICAL |
| 3 | UNKNOWN |
