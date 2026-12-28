# Changelog

Notable changes to 9NS are recorded here.

## [1.5.7] - 2026-12-28

- Preserve the previous DNS and HTTP services on failed reloads and settings updates. Restart HTTP outside the listener after sending its response, and reject nonpositive timeouts.
- Separate cached DNS responses by upstream route and outgoing client subnet. Reserve time for TCP fallback when UDP upstreams are silent.
- Verify personal server deployment files before replacing them and restore the previous service unit, defaults, binary and runtime on failure.
- Add context menus to the Public Resolvers & Relays Browser table (Test Latency (Ping), Copy Stamp, Add to My Servers, Create Pool from Selection...) and the Personal DNS Servers table (Test SSH, Deploy, Connect/Disconnect DNS, the Manage actions, and Create DNS Server), targeting the clicked row and preserving an existing multi-row selection.
- Add Edit, Test and Delete actions to the DNS server table context menu, with inline results in the Status column and inline validation/edit/delete errors instead of result dialogs.
- Add context menus to the Pools table (Edit…, Delete) and Rules table (Edit…, Move Up, Move Down, Delete), targeting only the clicked row and mirroring toolbar availability.
- Add **Personal DNS Servers** and **DNS Checker** tools to the sidebar above Public Resolvers; both open the DNS page directly.
- Add the DNS Checker tab: look up 13 DNS record types (A, AAAA, HTTPS, CNAME, MX, NS, TXT, SRV, SOA, CAA, DS, DNSKEY and PTR) for a URL or hostname through the running 9NS loopback engine, with per-type states shown in the sortable result table, copyable full values and atomic CSV export of answer rows.
- Decode TXT, SOA, CAA, DS, DNSKEY and HTTPS answers in the desktop packet codec.

## [1.5.5] - 2026-12-23

- Standardize help buttons across the UI.
- Add **Add to current saved rule** to the Query Log context menu and connect it to the selected rule.
- Improve selected pool members in the pool editor.
- Improve the Windows application icon with crisp 16–256 px artwork.
- Show service enable/disable state, clearer conflict errors, and footer status with an engine-unavailable note while the background service is running.
- Collapse the sidebar to icons only and show **Select Rule** in the tray menu with persisted selection.
- Run Public Resolvers web refresh off the UI thread with a progress indicator, cancellation, and safe close during refresh.
- Highlight non-responsive DNS servers and affected pools in red, and show failed query-log results in red.
- Report unsupported protocols and configuration keys.

## [1.5.4] - 2026-12-17

- Rework the Servers & Pools tables on one shared `SelectableTable`: a leading checkbox column with a tri-state select-all header, id-bound selection that survives sorting and rebuilds, typed sorting, resizable columns whose widths and order persist, and accessible selection/sort state.
- Add bulk Delete (with confirmation, dependent-aware skip list and a result report) to the servers and pools tables, and bulk Test (per-row progress, kept selection, aggregated summary naming every failure) to the servers table.
- Add per-upstream EDNS options (payload size, client subnet with prefixes, NSID, cookies, custom options) with validation and persistence, plus the `doh3` (DoH over HTTP/3) transport type; DoH3 is validated and saved but reports "not implemented in this build" until an HTTP/3 client exists.
- Add a per-user Query Log display setting (show/hide and default status filter) under Settings → General → Query Log.
- Fix the empty DNS server edit form: the tables now carry stable business ids instead of positional indexes, so editing always resolves the selected record (or refuses when it is stale) instead of opening the wrong/empty dialog.

## [1.5.2] - 2026-12-16

- Supply the three root DS reference defaults for DNSSEC validation.
- Allow focused multi-selection in both routing tables and mirror the selected row with additive checkmarks.
- Map sortable routing rows to their draft indices and keep native Unicode paths in configuration dialogs.
- Mask stop signals before spawning resolver workers and pass native backup paths to the engine explicitly.
- Activate, guard and restore the resolver file atomically in `9ns-dns`.
- Validate the systemd dynamic service credential and keep host DNS opt-in.
- Build and package Linux `rpm`, `deb` and AppImage plus Windows `zip`, `msi` and `exe` in the release workflow, with SHA-256 checksums for every package and a verified `SHA256SUMS.txt` on the release.
- Verify package metadata and payload versions against `VERSION` before uploading.

## [1.5.1] - 2026-12-16

- **Linux support:** native x86_64 builds of the desktop app and a new headless `9nsd` resolver daemon, with `9ns_1.5.1_amd64.deb` and `9ns-1.5.1.x86_64.rpm` packages.
- Build the shared resolver, transport and catalogue sources once and reuse them for the Qt desktop and the daemon. Windows output is unchanged.
- Add a verified HTTPS transport for DoH, ODoH and the public-resolver catalogue that pins bootstrap addresses explicitly and fails closed on an unusable upstream proxy.
- Verify DoT and DoQ peers against the platform trust store and require the `doq` ALPN on QUIC connections.
- Run the system resolver under systemd (`9ns.service`), with a separate opt-in `9ns-dns.service` that points host DNS at it. Nothing is enabled or started by package installation.
- Package the Qt desktop entry, scalable icon, sample service profile and AGPL-3.0 licence alongside the binaries.
- Require Qt 6.12.1, GCC 16.2.x and C++26 on Linux as well as UCRT64.

## [1.4.8] - 2026-12-15

- Save first-start wizard completion in the configuration, confirm before replacing an older configuration, and ask separately whether to start the DNS engine.
- Add an editable **Default** rule after setup. It stays last, initially matches all names, and inherits the default server or pool unless given an explicit target.
- Add a saved hostname for manual DNS server tests and a configurable concurrency limit for batched checks in the Public Resolvers browser.
- Evict DNS replies in insertion order at capacity and release the Fastest pool's latency lock while probing upstreams.
- Require Qt 6.12.1, GCC 16.2.x, and C++26 for native UCRT64 builds. Compile shared DNS wire, configuration, stamp, and proxy protocol sources once for the app and tests.

## [1.4.2] - 2026-12-15

- Add opt-in DNS cache clearing in Settings → DNS, off by default.
- When enabled, the desktop app clears its reply cache and attempts to clear the Windows DNS client cache after a changed configuration is saved, imported, or reloaded. The Windows service reads saved settings on restart.
- Injected-DNS interception and system-resolver TCP blocking are saved but not enforced. Captive portal detection and local DNS bypass are also saved but do not change routing in this release. These three settings cannot be changed in the UI.

## [1.4] - 2026-12-14

ui: show check for selected pool servers, improve routing, proxy status, and query inspection

- Show the routing-rule Quick guide once and let users reopen it on demand.
- Display forward-proxy status in the main window footer.
- Export full DNS Query Inspector details to UTF-8 text, including decoded fields and packet hex dumps.
- Show selected pool members with green check marks instead of checkboxes.
- Move the English installation guide to docs/install and update links across localized docs.
- Read the app and installer version from `VERSION` so the About dialog, window header, native setup and MSI all report the release version.

## [1.3.1] - 2026-12-13

rework settings into tabs and make the log searchable and Add translated README and install guides under docs

- Split Settings into General, DNS, Proxies and Windows Service tabs with
  card sections and a single Save/Reload action bar.
- Turn the Log page into a searchable view: text search, level filter,
  match count, Copy results and Latest button, with the last 5,000 entries
  kept in memory and level highlighting. Rename System Log to Log and route
  Ctrl+F to the visible page.
- Add a quick guide and per-action hints to the rule editor and hide
  irrelevant fields instead of disabling them.
- Show a start/port/system-DNS hint in the empty query log instead of a
  generic message.
- Reuse one WinHTTP session per DoH upstream (mutex-guarded), enable HTTP/2
  on the session and disable cookies on requests.
- Skip the DoH hostname loop warning when a bootstrap IP is set, and pass
  validate=no when installing loopback nameservers.
- Add FormFields helpers for technical inputs, combo selection and
  Save/Cancel buttons, and a shared resolver-checked icon.
- Add translated README and install guides under docs/, bump installer
  references to 1.3.1 and refresh translations.

## [1.2.4] - 2026-12-06

- move live metrics to the status bar and improve resolver and pool selection

## [1.2.3] - 2026-12-06

- Import public resolver and relay lists from Markdown, CSV, or TXT files. Use Refresh from Web to restore the built-in catalog.
- Sort latency results numerically in the Public Resolvers dialog and keep each result on the correct row when entries share a DNS stamp.
- Remove the duplicate Protection panel from Overview. Start/Stop, Save, and Flush Cache remain available in the main window header.
- Add a shared helper for classifying native Windows, Winsock, and WinHTTP errors, with regression tests.
- Keep the packet-loss benchmark available locally, but stop running it in GitHub Actions.

## [1.2.2] - 2026-12-05

- Fix the Rules tooltip test to expect the localized “[Hosts File]” label when the rule has a hosts file. No application behavior changes.

## [1.2.1] - 2026-12-05

- Add checkboxes beside resolver and relay names so users can select multiple entries without holding Ctrl.
- Keep checkboxes in sync with row selection and preserve selections that remain visible when filtering.
- Replace the MSI’s placeholder agreement with the full GNU AGPL v3.0 text from the repository’s LICENSE file.
- Add regression tests for checkbox selection, filtering, and importing checked entries.

## [1.2.0] - 2026-12-05

### Added

- Added a language selector with saved preference and English fallback, plus translations for German, Arabic, Persian, Chinese, Korean, Japanese, Spanish, Russian, Hindi, Malay, Armenian, Turkish, and French.
- Added right-to-left layout support for Arabic and Persian, with explicit left-to-right direction on supported technical address and input fields.
- Expanded the DNS Query Inspector with separate query/response views, CNAME, MX, and SRV decoding, raw packet hex, and decoded-field and hex-dump filters.
- Routed proxied plain-DNS queries through SOCKS5 and HTTP CONNECT TCP tunnels without falling back to direct UDP; added negotiation-failure and authentication-rejection regression tests.
- Made A/AAAA block rules family-scoped and allow an available IPv4 answer after transient AAAA lookup failures, while keeping security and malformed-response failures fail-closed.

### Improved

- Hardened Windows service install, rollback, and lifecycle handling, with expanded fake-SCM regression coverage.
- Added resolver packet-loss benchmark tooling and Windows/MSYS2 UCRT64 validation for translation extraction, localization, RTL, service-install, and Query Inspector targets.
- Updated native installer, MSI, package output names, and documentation to version 1.2.0.