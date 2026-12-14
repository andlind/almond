# check_almond

`check_almond` is a Nagios-compatible client for the Almond API.

| Mode | What Almond returns | Execution credential |
| --- | --- | --- |
| Passive (`-p`) | The last stored result | None |
| Active (default) | A new result, saved in Almond | Required |
| Dry run (`-d`) | A new result without saving it in Almond | Required |

Select the check by name with `-c` or by its one-based Almond ID with `-i`. Active mode uses the check's configured arguments when you omit `-a`, through Almond's `runread` action. Supply `-a` with dry run so the Almond 26.4.1 API returns the exit code with its output. Use `-a ''` if you want to run the executable with no arguments.

## Build

Install a C++17 compiler and the development packages for libcurl and JsonCpp.

```sh
cmake -S . -B build
cmake --build build
```

To build directly with a compiler and pkg-config:

```sh
c++ -std=c++17 -Wall -Wextra main.cpp -o check_almond $(pkg-config --cflags --libs libcurl jsoncpp)
```

## Examples

Read Almond's last result for a check:

```sh
./build/check_almond -H almond.example.net -P 90 -c check_memory -p
```

Execute a check with its configured arguments. Set `ALMOND_LOCAL_TOKEN` in the scheduler's environment beforehand:

```sh
./build/check_almond -H almond.example.net -P 443 --https -c check_memory
```

Dry-run a disk check with updated thresholds. The result is returned to the calling monitoring system:

```sh
./build/check_almond -H almond.example.net -P 443 --https -c check_home \
    --dry-run -a '-w 20% -c 10% -p /home'
```

With a compatible external IAM configured in Almond, set `ALMOND_ACCESS_TOKEN` in place of `ALMOND_LOCAL_TOKEN` and use the same active or dry-run command over HTTPS. The client sends the IAM access token in the `Authorization: Bearer` header and a local Almond token in the JSON body's `token` field. Supply one credential for execution. The `--token` and `--bearer-token` options accept a credential on the command line and override environment-provided credentials. Use the environment form to avoid exposing the token in process arguments.

HTTPS verifies the server certificate and hostname. Set `CURL_CA_BUNDLE` to a PEM CA bundle if the Almond server uses a private CA. The connection timeout is five seconds and the overall request timeout defaults to 60 seconds. Use `-T SECONDS` to fit the budget of the calling scheduler.

On success, the check forwards the plugin output and its Nagios exit code (0–3). Client, HTTP, and response errors return `UNKNOWN` (3). Use `--verbose` for request diagnostics on stderr.
