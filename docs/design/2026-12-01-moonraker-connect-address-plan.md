# Moonraker connect-to address Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** An optional "Connect to address" makes lookups of the Moonraker
host name return a private IPv4 address, so wss:// keeps the real name for
SNI and the certificate check.

**Architecture:** The pure rules (does this lookup match, is this address
usable, is the Setup input valid) live in a new
`lib/remote-policy/src/HostOverride.*`. The firmware defines lwIP's weak
`lwip_hook_netconn_external_resolve` in a new `src/standalone/HostResolve.*`,
which answers from a one-entry table that `MoonrakerLink::configure` sets.
The WebSockets library and `NetworkClientSecure` are untouched.

**Tech Stack:** Arduino-ESP32 3.3.12 (pioarduino), lwIP netconn resolve
hook, Preferences (NVS), Unity native tests.

**Spec:** `docs/design/2026-12-01-moonraker-connect-address-design.md`

## Global Constraints

- One optional field, **Connect to address** (IPv4), under "Host / IP" on
  the Setup page. Empty means today's behaviour.
- Only a lookup of exactly the Moonraker host name (case insensitive) is
  answered; every other lookup goes to DNS as before.
- For a matching name: an IPv4 or either-family lookup gets the address;
  an IPv6-only lookup fails.
- A host that is an IPv4 address together with a connect-to address is
  refused on save with a clear message.
- Changing it is an endpoint change: reconnect, clear the stored API key
  unless re-entered, and the automatic trusted-proxy entry follows it.
- The connect log line names the address it goes through.
- NVS `iheater-remote`, key `moon-addr`, uint32, 0 = none; a missing key is
  none; no migration, `CONFIG_VERSION` unchanged.
- Canadian English in comments and docs; LF line endings; run all five
  gates (AGENTS.md) before each commit; commits end with a blank line and a
  `Co-Authored-By` trailer naming the model.

## Review Focus

- A host typed with different case or a trailing dot ("Printer.Example.com.")
  must still match (Task 1 `test_match_*`).
- A network with global IPv6: Arduino's `hostByName` tries an IPv6-only
  lookup first; it must fail for the matching name so the IPv4 answer wins
  (Task 1 `test_ipv6_only_refused`).
- The Moonraker host is changed to another name while an address is set:
  the old name must stop matching (Task 2 sets the table on every
  `configure`, including with Klipper off, where it is cleared).
- Saving the same address again must not clear the API key; changing or
  removing it must (Task 2 `endpointChanged`).
- The hook runs on whatever task calls `getaddrinfo`; the table must never
  be read half-written (Task 2 copies under a spinlock).

---

### Task 1: Override rules

**Files:**
- Create: `lib/remote-policy/src/HostOverride.h`, `lib/remote-policy/src/HostOverride.cpp`
- Create: `test/test_host_override/test_main.cpp`

**Interfaces:**
- Consumes: `parseIpv4(const char *, uint32_t &)` from `NetConfig.h`
  (`"a.b.c.d"` → `a<<24|b<<16|c<<8|d`).
- Produces, in `namespace iheaterlink::policy`:

```cpp
enum class LookupFamily : uint8_t { V4, V6, Any };
enum class OverrideAnswer : uint8_t { NotMine, Answer, Refuse };

// NotMine when overrideHost is empty or an IPv4 literal, overrideIp is 0,
// or name differs from overrideHost (ASCII case-insensitive; one trailing
// '.' on either side is ignored). Otherwise Answer for V4 and Any, Refuse
// for V6.
OverrideAnswer hostOverrideAnswer(const char *overrideHost, uint32_t overrideIp,
                                  const char *name, LookupFamily family);

// False for 0.0.0.0/8, 127.0.0.0/8, 224.0.0.0 and above (multicast,
// reserved, broadcast); true otherwise.
bool validConnectAddress(uint32_t ip);

enum class ConnectAddrCheck : uint8_t { None, Ok, BadAddress, HostIsAddress };
// addrText is trimmed by the caller. "" → None (out = 0). Not parseable or
// !validConnectAddress → BadAddress. host parses as IPv4 → HostIsAddress.
// Otherwise Ok with out set.
ConnectAddrCheck checkConnectAddress(const char *host, const char *addrText,
                                     uint32_t &out);
```

Null pointers count as "".

- [ ] **Step 1: Write the failing tests** in `test/test_host_override/test_main.cpp` (`kIp` = `parseIpv4("192.168.81.20")`):
  - `test_match_exact`: `("printer.example.com", kIp, "printer.example.com", V4)` → `Answer`; `Any` → `Answer`.
  - `test_match_case_and_trailing_dot`: name `"Printer.Example.COM."` → `Answer`; override host `"printer.example.com."`, name `"printer.example.com"` → `Answer`.
  - `test_other_name_not_mine`: `"printer.example.co"`, `"xprinter.example.com"`, `"printer.example.com.evil"` → `NotMine`.
  - `test_ipv6_only_refused`: matching name, `V6` → `Refuse`.
  - `test_inactive_not_mine`: ip `0`; override host `""`; override host `nullptr`; override host `"192.168.81.5"` → all `NotMine`.
  - `test_valid_connect_address`: `10.0.0.1`, `192.168.81.20`, `223.255.255.254` true; `0.0.0.0`, `0.1.2.3`, `127.0.0.1`, `224.0.0.1`, `255.255.255.255` false.
  - `test_check_empty`: `("printer.example.com", "")` → `None`, out `0`.
  - `test_check_ok`: `("printer.example.com", "192.168.81.20")` → `Ok`, out = `kIp`.
  - `test_check_bad`: `"192.168.81"`, `"abc"`, `"127.0.0.1"`, `"256.1.1.1"` → `BadAddress`.
  - `test_check_host_is_address`: `("192.168.81.5", "192.168.81.20")` → `HostIsAddress`.

- [ ] **Step 2: Run to see them fail**

Run: `export PATH="$HOME/scoop/apps/mingw/current/bin:$PATH"; pio test -e native -f test_host_override`
Expected: fails to compile (`HostOverride.h` not found).

- [ ] **Step 3: Implement** `HostOverride.cpp` to the interface above.

- [ ] **Step 4: Run the native suite**

Run: `pio test -e native > .pio/native.log 2>&1; tail -3 .pio/native.log`
Expected: all suites pass.

- [ ] **Step 5: Gates and commit.** Run all five gates, then:

```bash
git add lib/remote-policy/src/HostOverride.* test/test_host_override
git commit -m "feat(policy): Moonraker connect-to address rules"
```

### Task 2: Resolve hook, setting, Setup page and docs

**Files:**
- Create: `src/standalone/HostResolve.h`, `src/standalone/HostResolve.cpp`
- Modify: `src/standalone/MoonrakerLink.h` (`MoonrakerSettings`), `src/standalone/MoonrakerLink.cpp` (`configure`)
- Modify: `src/standalone/RemoteSettings.cpp` (load and `saveSourceAndMoonraker`)
- Modify: `src/standalone/StandaloneApp.cpp` (Setup page HTML near line 734, its replacements near 789, the save handler near 1375-1415)
- Modify: `README.md` (the Setup / Moonraker host description, and the trusted-proxy note near line 516)

**Interfaces:**
- Consumes from Task 1: `hostOverrideAnswer`, `LookupFamily`, `OverrideAnswer`, `checkConnectAddress`, `ConnectAddrCheck`, and `formatIpv4` from `NetConfig.h`.
- Produces:

```cpp
// MoonrakerSettings gains:
uint32_t connectAddr = 0;  // policy byte order; 0 = none

// HostResolve.h, namespace iheaterlink::standalone:
// Sets the one-entry table (host copied, up to 63 characters). An empty
// host or ip 0 clears it.
void setHostOverride(const char *host, uint32_t ip);
```

- [ ] **Step 1: The hook.** `HostResolve.cpp` keeps a static `char host[64]`
  and `uint32_t ip`, written by `setHostOverride` and read by the hook, both
  under one `portMUX_TYPE` spinlock (copy out, then decide outside it). It
  defines, with C linkage:

  `int lwip_hook_netconn_external_resolve(const char *name, ip_addr_t *addr, u8_t addrtype, err_t *err)`

  Map `NETCONN_DNS_IPV4` → `V4`, `NETCONN_DNS_IPV6` → `V6`, the two mixed
  values → `Any`. `NotMine` returns 0. `Answer` sets `addr` to the IPv4
  address (`ip_addr_set_ip4_u32(addr, lwip_htonl(ip))`), `*err = ERR_OK`,
  returns 1. `Refuse` sets `*err = ERR_VAL` and returns 1. No logging in
  the hook.

- [ ] **Step 2: Setting.** Add `connectAddr` to `MoonrakerSettings`. Load
  `moon-addr` with `getULong(key, 0)`; save it in `saveSourceAndMoonraker`
  with `putULong`, checked like the other keys.

- [ ] **Step 3: `configure`.** First thing, after `stop()`: call
  `setHostOverride(s.host, s.connectAddr)` (so an empty host clears it).
  Add `s.connectAddr != settings_.connectAddr` to the `connectedAddress_`
  reset. Extend the `[MOON] connecting` line with ` via a.b.c.d` when
  `connectAddr` is set and the host is not an IPv4 literal.

  `StandaloneApp.cpp` calls `configure` only with Klipper selected; where
  the source becomes Manual and the link is stopped, also call
  `setHostOverride("", 0)`.

- [ ] **Step 4: Setup page.** Under the Host / IP label add
  `<label>Connect to address (optional)<input name=connectAddr value="__MOON_ADDR__" maxlength=15 placeholder="192.168.1.20" inputmode=decimal></label><p class=note>For a host name that resolves elsewhere: the Remote connects here and still checks TLS against the host name.</p>`.
  `__MOON_ADDR__` is `formatIpv4(connectAddr)` or `""` when 0.

  In the save handler, inside the Klipper branch after the host is set:
  trim `connectAddr`, call `checkConnectAddress(next.moon.host, text, ip)`:
  - `BadAddress` → error `"Connect to address must be an IPv4 address such as 192.168.1.20."`
  - `HostIsAddress` → error `"Connect to address is only for a host name: leave it blank when the host is an IP address."`
  - `None`/`Ok` → `next.moon.connectAddr = ip`.

  Add `next.moon.connectAddr != s_settings.moon.connectAddr` to
  `endpointChanged`, and add ", connect-to address" to the API-key-cleared
  notice's list ("host, port, TLS or connect-to address changed").

- [ ] **Step 5: README.** Describe the field where the Moonraker host is
  documented: when to use it, that TLS still checks the host name, that the
  certificate must chain to a root in `MoonrakerCa.h`, and that no internet
  or clock is needed. In the trusted-proxy note, say the automatic entry
  uses the connect-to address when one is set.

- [ ] **Step 6: Gates and commit.** Run all five gates. Then:

```bash
git add src/standalone/HostResolve.* src/standalone/MoonrakerLink.* src/standalone/RemoteSettings.cpp src/standalone/StandaloneApp.cpp README.md
git commit -m "feat(remote): connect-to address for the Moonraker host"
```

Bench checks (owner): with a public name and a private connect-to address,
wss:// connects and the log shows `via`; clearing the field returns to DNS;
a wrong address fails with the TLS/host hint; the Security page's
Moonraker host shows the connect-to address.
