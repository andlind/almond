# Almond Monitor 26.4.1 release notes

_Changes since 26.3.2_

Almond Monitor 26.4.1 improves the reliability of plugin scheduling, reloads, shutdown, and API access in both the Kafka-enabled and minimal builds. Process metrics, status, and version can now respond during plugin execution once the API listener is up. Soft reloads carry forward results for checks that still run the same executable.

## Scheduler and plugin reloads

- **Soft reload preserves check state by service name.** Almond rebuilds the check list in the order defined in the new `plugins.conf`, so numeric IDs follow the new order. Checks with the same service name and executable retain their last result, history, and next scheduled run. Updated descriptions and arguments are loaded for subsequent checks. A newly added active check or an active check whose executable changes runs immediately. Removed checks are dropped.
- **Hard reload starts with a fresh check set.** Almond discards the previous results and runs all active checks in the new file. The loader validates declarations, unique service names, labels, and active executables before replacing the current set. If validation fails, Almond keeps the last valid set.
- **Plugin runs have a deadline.** Scheduled and API-triggered checks share a subprocess runner that bounds output and reports `UNKNOWN` when execution times out. Plugin execution runs outside the scheduler state lock for scheduled checks. Shutdown cancels running checks and waits for workers before freeing shared state, including when a signal arrives during startup.
- **Scheduler timing is more precise.** The classic scheduler honors millisecond sleep settings, and export pushes use elapsed time to determine when they are due. Startup now handles hostname lookup and buffer allocation failures more predictably.

## API behavior and audit logging

- **Concurrent connections with ordered writes.** The API handles multiple connections with bounded I/O and request queues. Requests that touch plugin state go through a single dispatcher, and the server returns HTTP 503 when its command queue is full. Existing HTTP POST and legacy raw JSON requests remain supported.
- **Independent process endpoints.** The `almond metrics`, `almond status`, and `almond version` responses bypass the plugin dispatcher. The listener still starts after the initial collection of checks.
- **Reliable command submission.** Each accepted asynchronous command gets its own file, published atomically. Back-to-back run requests can both be processed, and a failure to queue a command is reported to the caller. Legacy command and plugin update files are still accepted.
- **Safer request handling.** Improved parameter validation and JSON responses for reads, runs, dry runs, and monitor actions. Hard monitor checks and maintenance changes now require authorization. Numeric settings such as the push port and interval retain their entered values. Also fixed a memory leak in the minimal build's plugin-name lookup.
- **Credential-free audit entries.** Authenticated requests log the account name or JWT subject, the authentication method, and the operation. Check-specific events include the check ID when available. Local token entries support both single-word and multi-word account names.

## Bearer token validation

- Almond validates the RS256 signature, issuer, API audience, token expiry, and subject using a configured RSA public key. Local Almond API tokens remain available.
- **Keycloak** is the default bearer policy. With role enforcement enabled, Almond checks the configured roles under `resource_access.almond-api.roles`.
- **Microsoft Entra ID** supports delegated access through the configured `scp` permission and application access through a configured role with `idtyp=app`. A second trusted PEM key can be configured for a planned signing-key overlap.

## Collector, metrics, and configuration

- **Consistent check performance data.** JSON collection and metrics export use the same Nagios performance-data parser. It handles quoted labels, units, threshold ranges, and unknown values. Metrics files are published atomically so scrapers can read a complete snapshot while results are being updated.
- **More accurate process metrics.** Uptime uses a monotonic clock, live thread and file-descriptor counts come from the running process, and the cumulative thread count tracks threads started by Almond. Prometheus rendering preserves integer precision and uses a locale-independent decimal point. Existing process metric names are retained.
- **More robust inventory collection.** Improved handling of unavailable or empty system information on hosts with limited hardware visibility.
- **Configuration and logging.** Configuration parsing validates boolean, numeric, and push settings and handles the API host allowlist consistently. API changes to the hostname, export filenames, and quick-start mode save `almond.conf` with atomic replacement. Log writes, rotation, flushing, and shutdown now share synchronized access to the log stream.

## Heal recovery actions

- Heal runs recovery actions on a bounded worker queue. It reacts when a check crosses the configured warning or critical threshold and deduplicates recovery work for the same failure.
- Recovery rules are validated before replacing the active rules. A malformed `heal.conf` leaves the previous valid rules in place. Recovery commands must be executable files specified by absolute path. They have a default 30-second timeout, configurable per rule with `timeout_seconds`.
- After a recovery action, Almond schedules a follow-up check with recovery disabled for that run. Reloads discard pending rechecks tied to the previous check list.

## Companion HowRU updates

- **Entra compatibility.** HowRU can request a delegated access token scoped to the Almond API and retain that scope through refresh. Set `HOWRU_ENTRA_ALMOND_SCOPE` to the full delegated permission URI. Configure Almond with the API audience and matching scope name.
- **OIDC sign-in hardening.** The companion authentication update uses authorization-code login with PKCE, verifies ID tokens, and stores OAuth session tokens encrypted on the server. It tightens role checks for administrative actions and removes the built-in Almond execution token. HowRU supports Keycloak, Entra ID, Okta, and Auth0 for sign-in. Privileged Almond calls use a compatible Keycloak or Entra access token, or an explicitly supplied Almond API token.
- **Separate admin overview update.** Installations using the companion overview get a live summary of check states, links to checks needing attention, and a visible last-known status when refresh fails.
- **Optional API self-check.** The companion check can probe the Almond API in the background and return `UNKNOWN - API loading` or indicate a stale sample while it waits for fresh data.

## Upgrade notes

- Set `scheduler.pluginTimeoutSeconds` if a check legitimately needs more than the default **120 seconds**.
- Restrict execution credentials to trusted administrators. Custom API arguments are interpreted by the shell under the Almond service account. Rotate API tokens that appeared in logs from older builds.
- Restart Almond to apply bearer-policy and signing-key changes. Verify the configured issuer and API audience before switching callers to bearer tokens.
- If deploying the HowRU authentication update, retain the existing `HOWRU_SECRET_KEY` and `HOWRU_FERNET_KEY`, give at least one local account an explicit `admin` role, and set `HOWRU_PUBLIC_ORIGIN` to the browser-facing origin. Users sign in again after the update. Existing external 2FA users must re-enroll under the new identity mapping.
- For source builds, regenerate the Autotools files with `autoreconf -fi` before configuring. The minimal build continues to use `--disable-kafka`.

The Kafka-enabled and minimal builds passed integration tests under AddressSanitizer and UndefinedBehaviorSanitizer, including API queue ordering, configuration updates, plugin timeouts, responsive process metrics, and shutdown during startup and normal operation. Keycloak and Entra validation was exercised with signed token fixtures. A short Valgrind run covering API calls and scheduled checks reported zero errors and zero lost bytes.
