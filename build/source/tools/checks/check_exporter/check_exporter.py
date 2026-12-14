#!/usr/bin/env python3
"""Evaluate selected exporter samples and return a Nagios check result."""

import argparse
from concurrent.futures import Future, TimeoutError as DeadlineExpired
from dataclasses import dataclass
from decimal import Decimal
from http.client import HTTPException
from itertools import chain, combinations
import json
import math
from pathlib import Path
import re
import sys
from threading import TIMEOUT_MAX, Thread
from typing import Optional, Union
from urllib.error import HTTPError, URLError
from urllib.parse import urlsplit
from urllib.request import Request, urlopen

try:
    import yaml
    from prometheus_client.parser import text_string_to_metric_families
    from prometheus_client.samples import Sample
except ImportError:
    print("UNKNOWN: script_failure Install PyYAML and prometheus-client")
    sys.exit(3)


MAX_RESPONSE_BYTES = 16 * 1024 * 1024
MAX_DIAGNOSTICS = 3
EXPORTER_HEALTHY = "exporter_healthy"
LEGACY_METRIC_NAME = re.compile(r"[a-zA-Z_:][a-zA-Z0-9_:]*")
COMPARISONS = {"above", "below", "equal", "not_equal", "outside", "inside"}
RANGE_COMPARISONS = {"outside", "inside"}
EXIT_CODES = {"OK": 0, "WARNING": 1, "CRITICAL": 2, "UNKNOWN": 3}
Number = Union[int, float]
Threshold = Union[Number, tuple[Number, Number]]


class CheckError(ValueError):
    """An error that can be shown in monitoring output."""


class ArgumentParser(argparse.ArgumentParser):
    def error(self, message):
        raise CheckError(f"{message}. See --help.")


class ConfigLoader(yaml.SafeLoader):
    def flatten_mapping(self, node):
        if not getattr(node, "_exporter_checked_keys", False):
            seen = set()
            for key_node, _ in node.value:
                # Check explicit keys before PyYAML expands merges into the node.
                if key_node.tag in {"tag:yaml.org,2002:merge", "tag:yaml.org,2002:value"}:
                    key = key_node.value
                else:
                    key = self.construct_object(key_node)
                try:
                    if key in seen:
                        line = key_node.start_mark.line + 1
                        raise CheckError(f"Duplicate YAML key {key!r} at line {line}")
                    seen.add(key)
                except TypeError as exc:
                    raise CheckError("YAML mapping keys must be scalar") from exc
            node._exporter_checked_keys = True
        super().flatten_mapping(node)


@dataclass(frozen=True)
class Rule:
    name: str
    labels: tuple[tuple[str, str], ...]
    comparison: str
    warning: Optional[Threshold]
    critical: Optional[Threshold]
    required: bool

    def matches(self, labels):
        return all(labels.get(key) == value for key, value in self.labels)

    @property
    def has_thresholds(self):
        return self.warning is not None or self.critical is not None


def is_finite_number(value):
    if not isinstance(value, (int, float)) or isinstance(value, bool):
        return False
    try:
        return math.isfinite(value)
    except OverflowError:
        return False


def require_finite_number(value, description):
    if not is_finite_number(value):
        raise CheckError(f"{description} must be a finite number")
    return value


def read_threshold(value, comparison, description):
    if comparison not in RANGE_COMPARISONS:
        return require_finite_number(value, description)

    if not isinstance(value, dict) or set(value) != {"min", "max"}:
        raise CheckError(f"{description} must contain min and max")
    low = require_finite_number(value["min"], f"{description} min")
    high = require_finite_number(value["max"], f"{description} max")
    if low > high:
        raise CheckError(f"{description} min must be <= max")
    return low, high


def read_rule(name, raw, location):
    if not isinstance(raw, dict):
        raise CheckError(f"{location} must be a mapping")
    allowed = {"enabled", "required", "labels", "type", "thresholds"}
    for key in raw.keys() - allowed:
        raise CheckError(f"Unknown property {key!r} in {location}")

    enabled = raw.get("enabled", True)
    if not isinstance(enabled, bool):
        raise CheckError(f"'enabled' in {location} must be boolean")

    labels = raw.get("labels", {})
    if not isinstance(labels, dict):
        raise CheckError(f"'labels' in {location} must be a mapping")
    if any(not isinstance(key, str) or not key or
           not isinstance(value, (str, bool, int, float))
           for key, value in labels.items()):
        raise CheckError(f"'labels' in {location} requires string keys and scalar values")

    comparison = raw.get("type", "above")
    if not isinstance(comparison, str) or comparison not in COMPARISONS:
        raise CheckError(f"Unsupported comparison in {location}")

    thresholds = raw.get("thresholds", {})
    if not isinstance(thresholds, dict) or thresholds.keys() - {"warning", "critical"}:
        raise CheckError(f"'thresholds' in {location} may contain warning and critical only")
    thresholds = {
        level: read_threshold(value, comparison, f"{level} threshold in {location}")
        for level, value in thresholds.items()
    }

    required = raw.get("required", bool(thresholds))
    if not isinstance(required, bool):
        raise CheckError(f"'required' in {location} must be boolean")
    if not enabled:
        return None
    return Rule(name, tuple(sorted((key, str(value)) for key, value in labels.items())),
                comparison, thresholds.get("warning"), thresholds.get("critical"), required)


def load_config(path):
    with path.open(encoding="utf-8") as file:
        config = yaml.load(file, Loader=ConfigLoader)
    if not isinstance(config, dict) or not isinstance(config.get("metrics"), dict):
        raise CheckError("Config must contain a 'metrics' mapping")

    rules_by_name = {}
    for name, entries in config["metrics"].items():
        if not isinstance(name, str) or not name:
            raise CheckError("Metric names in the config must be nonempty strings")
        if isinstance(entries, dict):
            entries = [entries]
        if not isinstance(entries, list):
            raise CheckError(f"Config for {name!r} must be a mapping or list of rules")

        rules = []
        for number, entry in enumerate(entries, start=1):
            rule = read_rule(name, entry, f"rule {number} for {name!r}")
            if rule is not None:
                rules.append(rule)

        for first, second in combinations(rules, 2):
            first_labels = dict(first.labels)
            if not any(key in first_labels and first_labels[key] != value
                       for key, value in second.labels):
                raise CheckError(
                    f"Overlapping enabled rules for {name!r}: "
                    f"{first_labels!r} and {dict(second.labels)!r}"
                )

        if rules:
            rules_by_name[name] = rules

    if not rules_by_name:
        raise CheckError("Config has no enabled metric rules")
    return rules_by_name


def read_exporter(url, timeout):
    request = Request(url, headers={"Accept": "text/plain; version=0.0.4; charset=utf-8"})
    with urlopen(request, timeout=timeout) as response:
        if not 200 <= response.status < 300:
            raise CheckError(f"Unexpected exporter HTTP status {response.status}")
        length = response.getheader("Content-Length")
        length = int(length) if length is not None else None
        if length is not None and length > MAX_RESPONSE_BYTES:
            raise CheckError("Exporter response exceeded 16 MiB")
        body = response.read(MAX_RESPONSE_BYTES + 1)
        if len(body) > MAX_RESPONSE_BYTES:
            raise CheckError("Exporter response exceeded 16 MiB")
        if length is not None and length != len(body):
            raise CheckError("Exporter response body did not match Content-Length")
        return body.decode("utf-8")


def fetch_metrics(url, timeout):
    try:
        parts = urlsplit(url)
        port = parts.port
    except ValueError as exc:
        raise CheckError("Invalid exporter URL") from exc
    if parts.scheme not in {"http", "https"} or not parts.hostname or port == 0:
        raise CheckError("Exporter URL must be an HTTP or HTTPS endpoint")

    response = Future()

    def request():
        try:
            response.set_result(read_exporter(url, timeout))
        except Exception as exc:
            response.set_exception(exc)

    # A socket timeout alone allows a server to keep sending small pieces indefinitely.
    Thread(target=request, daemon=True).start()
    try:
        return response.result(timeout=timeout)
    except HTTPError as exc:
        exc.close()
        raise CheckError(f"Exporter returned HTTP {exc.code}") from exc
    except URLError as exc:
        raise CheckError(f"Could not reach exporter: {exc.reason}") from exc
    except (DeadlineExpired, TimeoutError) as exc:
        raise CheckError(f"Exporter request timed out after {timeout:g}s") from exc
    except UnicodeDecodeError as exc:
        raise CheckError("Exporter response is not valid UTF-8") from exc
    except HTTPException as exc:
        raise CheckError("Exporter returned an incomplete or invalid HTTP response") from exc


def parse_metrics(body):
    found = False
    try:
        for family in text_string_to_metric_families(body):
            for sample in family.samples:
                found = True
                yield sample
    except (ValueError, TypeError) as exc:
        raise CheckError("Invalid Prometheus text response") from exc
    if not found:
        raise CheckError("Endpoint returned no metric samples")


def perfdata_name(name, labels):
    # Preserve the names already published by Almond for legacy Prometheus names.
    if not LEGACY_METRIC_NAME.fullmatch(name):
        name = f"_metric_{name.encode('utf-8').hex()}"
    if not labels:
        return name
    encoded = "_".join(f"{key.encode('utf-8').hex()}_{value.encode('utf-8').hex()}"
                       for key, value in sorted(labels.items()))
    return f"{name}_labels_{encoded}"


def describe_metric(name, labels):
    if not labels:
        return name
    pairs = ",".join(f"{key}={json.dumps(value)}" for key, value in sorted(labels.items()))
    return f"{name}{{{pairs}}}"


def crosses(value, comparison, threshold):
    if comparison == "above":
        return value > threshold
    if comparison == "below":
        return value < threshold
    if comparison == "equal":
        return value == threshold
    if comparison == "not_equal":
        return value != threshold
    low, high = threshold
    inside = low <= value <= high
    return inside if comparison == "inside" else not inside


def check_samples(samples, rules_by_name):
    problems = {state: [] for state in ("CRITICAL", "UNKNOWN", "WARNING")}
    matched = set()
    selected = {}
    duplicate_names = set()

    scraped = (sample for sample in samples if sample.name != EXPORTER_HEALTHY)
    for sample in chain(scraped, (Sample(EXPORTER_HEALTHY, {}, 1.0),)):
        rules = rules_by_name.get(sample.name, ())
        rule = next((rule for rule in rules if rule.matches(sample.labels)), None)
        if rule is None:
            continue

        matched.add(rule)
        name = perfdata_name(sample.name, sample.labels)
        if name in selected:
            if name not in duplicate_names:
                problems["UNKNOWN"].append(f"Ambiguous samples for performance-data name {name}")
                duplicate_names.add(name)
        else:
            selected[name] = (sample, rule)

    perfdata = []
    skipped = 0

    for name, (sample, rule) in selected.items():
        if name in duplicate_names:
            continue
        value = sample.value
        if not is_finite_number(value):
            if rule.required or rule.has_thresholds:
                detail = describe_metric(sample.name, sample.labels)
                problems["UNKNOWN"].append(f"{detail} has a non-finite value")
            else:
                skipped += 1
            continue

        # Nagios expects a decimal number. Decimal keeps the float's shortest digits.
        perfdata.append(f"{name}={Decimal(str(value)):f}")
        for level, threshold in (("CRITICAL", rule.critical), ("WARNING", rule.warning)):
            if threshold is not None and crosses(value, rule.comparison, threshold):
                limit = "..".join(map(str, threshold)) if isinstance(threshold, tuple) else str(threshold)
                detail = describe_metric(sample.name, sample.labels)
                problems[level].append(
                    f"{detail}={value} {rule.comparison} {level.lower()} limit {limit}"
                )
                break

    for rules in rules_by_name.values():
        for rule in rules:
            if rule.required and rule not in matched:
                detail = describe_metric(rule.name, dict(rule.labels))
                problems["UNKNOWN"].append(f"Missing required sample for {detail}")

    if not perfdata and not problems["UNKNOWN"]:
        problems["UNKNOWN"].append("No enabled rule matched a usable sample")

    state = next((state for state, issues in problems.items() if issues), "OK")
    issues = [issue for group in problems.values() for issue in group]
    message = f"{state}: {len(perfdata)} metrics processed"
    if skipped:
        message += f" ({skipped} non-finite optional samples skipped)"
    if issues:
        message += "; " + "; ".join(safe_text(issue)[:200] for issue in issues[:MAX_DIAGNOSTICS])
        if len(issues) > MAX_DIAGNOSTICS:
            message += f"; {len(issues) - MAX_DIAGNOSTICS} more issues"
    if perfdata:
        message += " | " + " ".join(perfdata)
    return state, message


def safe_text(text):
    return "".join(
        r"\x7c" if char == "|" else char if char.isprintable() else ascii(char)[1:-1]
        for char in text
    )


def main(argv=None):
    parser = ArgumentParser(description="Check exporter metrics and thresholds")
    parser.add_argument("-H", dest="url", required=True, help="Exporter endpoint URL")
    parser.add_argument("-c", dest="config", type=Path, help="Path to YAML configuration")
    parser.add_argument("-l", "--list-metrics", action="store_true", help="List exporter metric names")
    parser.add_argument("-t", "--timeout", type=float, default=10.0, help="HTTP deadline in seconds")
    try:
        args = parser.parse_args(argv)
        timeout = require_finite_number(args.timeout, "HTTP timeout")
        if not 0 < timeout <= TIMEOUT_MAX:
            raise CheckError("HTTP timeout must be positive and within the platform limit")

        if args.list_metrics:
            samples = parse_metrics(fetch_metrics(args.url, timeout))
            names = sorted({sample.name for sample in samples})
            print("Available metrics:\n" + "\n".join(map(safe_text, names)))
            return EXIT_CODES["OK"]

        if args.config is None:
            raise CheckError("-c CONFIG is required unless --list-metrics is used")
        rules_by_name = load_config(args.config)
        samples = parse_metrics(fetch_metrics(args.url, timeout))
        state, message = check_samples(samples, rules_by_name)
        print(message)
        return EXIT_CODES[state]
    except (OSError, ValueError, yaml.YAMLError, OverflowError) as exc:
        print(f"UNKNOWN: script_failure {safe_text(str(exc))[:400]}")
        return EXIT_CODES["UNKNOWN"]


if __name__ == "__main__":
    sys.exit(main())
