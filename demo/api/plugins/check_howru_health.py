#!/usr/bin/env python3
"""Check a Supervisor-managed HowRU instance and its JSON summary endpoint."""

import argparse
from concurrent.futures import Future, TimeoutError as DeadlineExpired
from dataclasses import dataclass
from http.client import HTTPException
import json
import math
from pathlib import Path
import re
import ssl
import subprocess
import sys
from threading import TIMEOUT_MAX, Thread
import time
from typing import Optional
from urllib.error import HTTPError, URLError
from urllib.parse import urlsplit
from urllib.request import HTTPRedirectHandler, ProxyHandler, Request, build_opener


OK, WARNING, CRITICAL, UNKNOWN = range(4)
STATUS_NAMES = ("OK", "WARNING", "CRITICAL", "UNKNOWN")
SEVERITY = {OK: 0, WARNING: 1, UNKNOWN: 2, CRITICAL: 3}
SUPERVISOR_TIMEOUT = 3
MAX_SUMMARY_BYTES = 2 * 1024 * 1024
STATES = {"RUNNING", "STARTING", "BACKOFF", "STOPPING", "STOPPED", "EXITED", "FATAL", "UNKNOWN"}
COUNTS = ("ok", "warning", "critical", "unknown")
PROCESS_DETAILS = re.compile(
    r"pid\s+(?P<pid>[1-9]\d*),\s+uptime\s+"
    r"(?:(?P<days>\d+)\s+days?,\s+)?(?P<hours>\d+):(?P<minutes>[0-5]\d):(?P<seconds>[0-5]\d)"
)


class CheckError(Exception):
    def __init__(self, message, http_status=None):
        super().__init__(message)
        self.http_status = http_status


class PluginArguments(argparse.ArgumentParser):
    def error(self, message):
        raise CheckError(f"{message}. See --help.")


@dataclass(frozen=True)
class SupervisorStatus:
    state: str
    pid: Optional[int] = None
    uptime: Optional[int] = None


class DirectResponse(HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None


def seconds(text):
    try:
        value = float(text)
    except ValueError:
        raise argparse.ArgumentTypeError("Use a positive number of seconds") from None
    if not math.isfinite(value) or not 0 < value <= TIMEOUT_MAX:
        raise argparse.ArgumentTypeError("Use a positive number of seconds within the platform limit")
    return value

def parse_args(argv):
    parser = PluginArguments(description=__doc__)
    parser.add_argument("-H", "--url", required=True, help="Local HowRU URL ending in /api/v1/summary")
    parser.add_argument("-p", "--program", default="howru", help="Supervisor process name (default: howru)")
    parser.add_argument("--supervisorctl", default="supervisorctl", help="Path to the supervisorctl executable")
    parser.add_argument("--supervisor-config", type=Path, help="Optional Supervisor config file")
    parser.add_argument("-w", "--warning", type=seconds, default=0.5, help="API response time warning in seconds (default: 0.5)")
    parser.add_argument("-c", "--critical", type=seconds, default=2.0, help="API response time critical in seconds (default: 2)")
    parser.add_argument("-t", "--timeout", type=seconds, default=5.0, help="Overall API request timeout in seconds (default: 5)")
    parser.add_argument("--data-file", type=Path, help="Optional local HowRU JSON data file to measure for freshness")
    parser.add_argument("--max-data-age", type=seconds, help="Warn if the data file is older than this many seconds")
    args = parser.parse_args(argv)
    if args.warning > args.critical:
        raise CheckError("Warning response time must be less than or equal to critical response time")
    if args.max_data_age is not None and args.data_file is None:
        raise CheckError("--max-data-age requires --data-file")
    if not re.fullmatch(r"[a-zA-Z0-9_.-]+(?::[a-zA-Z0-9_.-]+)?", args.program):
        raise CheckError("Specify a single Supervisor program name")

    try:
        url = urlsplit(args.url)
        port = url.port
    except ValueError:
        raise CheckError("Invalid HowRU URL") from None
    if (url.scheme not in {"http", "https"} or not url.hostname or port == 0
            or url.username is not None or url.fragment):
        raise CheckError("Specify an HTTP or HTTPS HowRU summary URL")
    return args


def supervisor_status(args):
    command = [args.supervisorctl]
    if args.supervisor_config is not None:
        command.extend(["-c", str(args.supervisor_config)])
    command.extend(["status", args.program])

    try:
        result = subprocess.run(command, capture_output=True, text=True, errors="replace",
                                timeout=SUPERVISOR_TIMEOUT, check=False)
    except FileNotFoundError:
        raise CheckError("supervisorctl was not found") from None
    except subprocess.TimeoutExpired:
        raise CheckError("supervisorctl timed out") from None
    except OSError:
        raise CheckError("Could not run supervisorctl") from None

    names = {args.program, f"{args.program}:{args.program}"}
    group, separator, name = args.program.partition(":")
    if separator and group == name:
        names.add(name)
    rows = [line.split(maxsplit=2) for line in result.stdout.splitlines()]
    rows = [row for row in rows if len(row) >= 2 and row[0] in names and row[1] in STATES]
    if len(rows) != 1:
        message = result.stdout + result.stderr
        if "no such process" in message.lower():
            raise CheckError(f"Supervisor has no program named {args.program}")
        raise CheckError(f"Could not read Supervisor status (exit {result.returncode})")

    row = rows[0]
    state = row[1]
    if state != "RUNNING":
        return SupervisorStatus(state)
    if result.returncode != 0:
        raise CheckError(f"supervisorctl reported RUNNING with exit {result.returncode}")
    details = PROCESS_DETAILS.fullmatch(row[2]) if len(row) == 3 else None
    if details is None:
        raise CheckError("Supervisor reported RUNNING without a usable PID and uptime")
    pid = int(details["pid"])
    uptime = (int(details["days"] or 0) * 86400
              + int(details["hours"]) * 3600
              + int(details["minutes"]) * 60
              + int(details["seconds"]))
    return SupervisorStatus(state, pid, uptime)

def summary_counts(payload):
    if isinstance(payload, list):
        hosts = payload
    elif isinstance(payload, dict) and isinstance(payload.get("server"), list):
        hosts = [
            entry[0] if isinstance(entry, list) and len(entry) == 1 else entry
            for entry in payload["server"]
        ]
    else:
        raise ValueError("Invalid summary")

    checks = 0
    for host in hosts:
        counts = host.get("monitor_results") if isinstance(host, dict) else None
        if not isinstance(counts, dict) or any(
            type(counts.get(key)) is not int or counts[key] < 0 for key in COUNTS
        ):
            raise ValueError("Invalid monitoring counts")
        checks += sum(counts[key] for key in COUNTS)
    return len(hosts), checks


def read_summary(url, timeout):
    try:
        request = Request(url, headers={"Accept": "application/json"}, method="GET")
        opener = build_opener(ProxyHandler({}), DirectResponse())
        with opener.open(request, timeout=timeout) as response:
            status = response.status
            if status != 200:
                raise CheckError(f"API returned HTTP {status}", status)
            length = response.getheader("Content-Length")
            length = int(length) if length is not None else None
            if length is not None and length > MAX_SUMMARY_BYTES:
                raise CheckError("API response exceeded 2 MiB", status)
            data = response.read(MAX_SUMMARY_BYTES + 1)
    except HTTPError as exc:
        exc.close()
        raise CheckError(f"API returned HTTP {exc.code}", exc.code) from None
    except (TimeoutError, URLError) as exc:
        reason = exc.reason if isinstance(exc, URLError) else exc
        if isinstance(reason, TimeoutError):
            raise CheckError(f"API request timed out after {timeout:g}s") from None
        if isinstance(reason, ConnectionRefusedError):
            raise CheckError("API connection refused") from None
        if isinstance(reason, ssl.SSLCertVerificationError):
            raise CheckError("Could not verify the HowRU API TLS certificate") from None
        raise CheckError("Could not connect to the HowRU API") from None
    except (HTTPException, OSError, ValueError):
        raise CheckError("Could not read the HowRU API response") from None
    if len(data) > MAX_SUMMARY_BYTES:
        raise CheckError("API response exceeded 2 MiB", status)
    if length is not None and len(data) != length:
        raise CheckError("API response did not match Content-Length", status)

    try:
        hosts, checks = summary_counts(json.loads(data))
    except (UnicodeDecodeError, ValueError, RecursionError):
        raise CheckError("API returned an invalid HowRU summary", status) from None
    return status, hosts, checks

def probe_summary(url, timeout):
    result = Future()

    def request():
        try:
            result.set_result(read_summary(url, timeout))
        except Exception as exc:
            result.set_exception(exc)

    # A slow response can keep a socket active beyond its inactivity timeout.
    Thread(target=request, daemon=True).start()
    try:
        return result.result(timeout)
    except DeadlineExpired:
        raise CheckError(f"API request timed out after {timeout:g}s") from None


def report(state, details, perfdata):
    line = f"{STATUS_NAMES[state]} - " + "; ".join(details)
    if perfdata:
        line += " | " + " ".join(perfdata)
    print(line)
    return state

def check(args):
    issues = []
    details = []
    perfdata = []
    try:
        supervisor = supervisor_status(args)
    except CheckError as exc:
        issues.append((UNKNOWN, str(exc)))
    else:
        if supervisor.state in {"STARTING", "UNKNOWN"}:
            return report(UNKNOWN, [f"{args.program} is {supervisor.state} in Supervisor"], [])
        if supervisor.state != "RUNNING":
            return report(CRITICAL, [f"{args.program} is {supervisor.state} in Supervisor"], [])
        details.append(f"Supervisor PID {supervisor.pid}, uptime {supervisor.uptime}s")
        perfdata.extend([f"pid={supervisor.pid}", f"uptime={supervisor.uptime}s;;;0;"])

    http_status = None
    started = time.monotonic()
    try:
        http_status, hosts, checks = probe_summary(args.url, args.timeout)
    except CheckError as exc:
        elapsed = time.monotonic() - started
        http_status = exc.http_status
        issues.append((CRITICAL, str(exc)))
    else:
        elapsed = time.monotonic() - started
        details.insert(0, f"HowRU returned {hosts} host(s), {checks} check(s)")
        perfdata.extend([f"hosts={hosts};;;0;", f"checks={checks};;;0;"])
        if checks == 0:
            issues.append((UNKNOWN, "HowRU summary contains no checks"))
        if elapsed > args.critical:
            issues.append((CRITICAL, f"API response time above {args.critical:g}s"))
        elif elapsed > args.warning:
            issues.append((WARNING, f"API response time above {args.warning:g}s"))
    details.append(f"API {elapsed * 1000:.0f} ms")
    perfdata.insert(0, f"http_time={elapsed:.6f}s;{args.warning};{args.critical};0;")
    if http_status is not None:
        perfdata.insert(1, f"http_code={http_status}")
    if args.data_file is not None:
        try:
            age = time.time() - args.data_file.stat().st_mtime
        except OSError:
            issues.append((UNKNOWN, "Could not stat the HowRU data file"))
        else:
            if age < 0:
                issues.append((UNKNOWN, "HowRU data file timestamp is in the future"))
            else:
                limit = args.max_data_age
                perfdata.append(f"data_age={age:.3f}s;{limit if limit is not None else ''};;0;")
                if limit is not None and age > limit:
                    issues.append((WARNING, f"HowRU data file is {age:.0f}s old"))

    issues.sort(key=lambda issue: SEVERITY[issue[0]], reverse=True)
    state = issues[0][0] if issues else OK
    return report(state, [message for _, message in issues] + details, perfdata)


def main(argv=None):
    try:
        return check(parse_args(argv))
    except CheckError as exc:
        message = " ".join(str(exc).split()).replace("|", r"\x7c")
        return report(UNKNOWN, [message], [])


if __name__ == "__main__":
    sys.exit(main())
                                                 
