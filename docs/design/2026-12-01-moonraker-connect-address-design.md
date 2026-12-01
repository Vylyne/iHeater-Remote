# Moonraker connect-to address (short design)

Status: approved by the owner, 2026-12-01.

## Intent

The Remote reaches Moonraker by the host name on the Setup page and, with
TLS on, checks the certificate against that name. On a private network the
name either does not resolve or resolves to the public address, so wss://
cannot work there today. The owner wants the Remote on the private network
and still using wss://: connect to a private address while keeping the real
name for TLS.

## Behaviour

- The Setup page gets one optional field under "Host / IP": **Connect to
  address** (IPv4). Empty means today's behaviour.
- When it is set, a lookup of exactly the Moonraker host name (case
  insensitive) returns that address. TLS still sends the name (SNI) and
  checks the certificate against it, so the check stays as strict as now.
- Every other lookup goes to DNS as before.
- It applies only when the host is a name; a host that is an IPv4 address
  with a connect-to address is refused on save with a clear message.
- Changing it counts as an endpoint change: the Remote reconnects, the
  stored API key is cleared unless re-entered (as for host, port and TLS),
  and the automatic trusted-proxy entry follows the new address.
- The connect log line names the address it goes through.

## Approaches

- **One override for the Moonraker host (chosen by the owner).** The Remote
  only ever connects to one external service at a time, so one field covers
  it.
- A general hosts list: more UI and storage with nothing else to use it.
  Not chosen.
- A DNS server setting pointing at a split-horizon resolver: needs such a
  server on the private network. Not chosen.

## Builder's calls

- The firmware defines lwIP's `lwip_hook_netconn_external_resolve` (weak in
  the framework, reached through `Network.hostByName` → `lwip_getaddrinfo`),
  so the WebSockets library and `NetworkClientSecure` need no changes.
- For a matching name, an IPv4 or either-family lookup is answered with the
  address; an IPv6-only lookup fails, so Arduino's IPv6-first lookup falls
  back to the either-family one instead of finding a public IPv6 address.
- The matching rule and address checks are pure, in `lib/remote-policy/`,
  with native tests.
- Stored in NVS `iheater-remote`, key `moon-addr` (uint32, 0 = none). A
  missing key means none, so no migration and `CONFIG_VERSION` stays.
- The TLS layer does not check certificate dates
  (`CONFIG_MBEDTLS_HAVE_TIME_DATE` is off), so the private network needs
  neither internet access nor a clock. The certificate must still chain to
  a root in `MoonrakerCa.h`.
