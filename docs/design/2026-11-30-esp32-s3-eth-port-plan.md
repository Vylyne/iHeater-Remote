# ESP32-S3-ETH Port Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A second Remote build for the Waveshare ESP32-S3-ETH that runs on
W5500 Ethernet first, falls back to Wi-Fi, and keeps every feature of the
C3 build, which itself behaves as today.

**Architecture:**
- A pure `NetPolicy` in `lib/remote-policy/` decides which link to run;
  native tests cover it.
- A new `src/standalone/NetLink` carries out the decision. It owns Ethernet,
  the Wi-Fi station, the setup network and its captive DNS. Every `WiFi`
  call in the app moves behind it.
- Ethernet code compiles only with `IHEATER_ETH_W5500`.
- Pure helpers also check static Ethernet settings and the chip ID of an
  uploaded firmware image.
- The display model and the event tracker learn the link kind.

**Tech Stack:**
- Arduino-ESP32 3.3.12 via pioarduino 55.03.312-1, PlatformIO.
- The framework's `ETH` (W5500 over SPI), `Network` and `WiFi`.
- U8g2. `rgbLedWrite`. ESP-IDF `bootloader_random`.
- Unity native tests.

**Spec:** `docs/design/2026-11-30-esp32-s3-eth-port-design.md` (approved 2026-11-30).

## Global Constraints

- **S3 pins:**

  | Job | Pin |
  | --- | --- |
  | UART TX | 17 |
  | UART RX and pulse output | 16 |
  | OLED SDA / SCL | 1 / 2 |
  | BOOT button | 0 |
  | Status LED (WS2812) | 21 |
  | W5500 | MOSI 11, MISO 12, SCLK 13, CS 14, INT 10, RST 9 |

  Never use 3, 45, 46, 19/20, 26-37, 4-7, 43/44.
- **C3 build:** pins, flags, partitions and behaviour unchanged. It is still
  the default env and contains no Ethernet code.
- **Policy timings:**
  - Boot: up to 5 s for an Ethernet link. With a link by then, up to 20 s
    from boot for an address.
  - Ethernet lost: after 30 s down.
  - Ethernet back: after 5 s up.
  - Station join timeout: 15 s.
  - Station reconnect: every 30 s.
  - Setup-network retry of the saved network: every 2 min.
- **Setup network:** opens only while Ethernet has not been up since power-up.
  It never opens after a loss.
- **Wi-Fi is off whenever Ethernet is the active link.** Nothing runs both
  at once.
- **Static settings:**
  - Gateway and DNS optional; a blank one is stored as 0.
  - The mask is contiguous, /1 to /30.
  - The address is neither the network address nor the broadcast address.
  - A gateway is inside the subnet and is not the address itself.
- **Secure random:** on Ethernet builds, the SAR-ADC entropy source is on
  whenever the Wi-Fi radio is off. It is switched off before any Wi-Fi
  start.
- **Firmware chip check:** the web update refuses an image whose header chip
  ID differs from this build's, before `Update.begin`. The message is
  `This firmware is for a different board (ESP32-C3).` with the image's
  chip name in the brackets.
- **General rules:**
  - Canadian English.
  - Pure decisions in `lib/remote-policy/` with native tests.
  - Never log or return the login verifier, a proof or a session token.
  - LF line endings.
- **Gates.** Run all five before every commit:
  - S3 and C3 builds from Task 7 on; C3 only before that.
  - `export PATH="$HOME/scoop/apps/mingw/current/bin:$PATH"; pio test -e native`
  - The three `python -m unittest discover` commands from AGENTS.md.

  Run builds through PowerShell without `MSYSTEM`:
  `powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$TEMP/pio-nomsys.ps1")" run -e <env> > <log> 2>&1`,
  then read the log's tail.
- **Commits** end with a blank line, then
  `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.
- **Never flash or upload to a device.** The owner runs the bench checks.

## Review Focus

1. **A loose cable that drops for a few seconds at a time.** The Remote
   stays on Ethernet and never starts Wi-Fi. Pinned in Task 1
   (`test_flapping_cable_stays_on_ethernet`).
2. **`millis()` wraps during the 30 s hold or the 5 s return.** The timers
   still fire on time. Pinned in Task 1 (`test_loss_timer_wraps`).
3. **A static address typed as `192.168.1`, `192.168.1.256`,
   `192.168.010.5` or with spaces.** It is refused with the field's message
   and nothing is saved. Pinned in Task 2 (`test_parse_ipv4_rejects`) and
   in Task 9's save order.
4. **A web-update file shorter than an image header, or not an ESP image at
   all.** Refused with "This file is not Remote firmware." and nothing
   erased. Pinned in Task 3 (`test_app_image_too_short`,
   `test_app_image_not_esp`).
5. **After a loss, the saved Wi-Fi password is wrong.** The Remote keeps
   retrying every 30 s and never opens the setup network. Pinned in Task 1
   (`test_loss_station_never_opens_setup`).

---

### Task 1: Link-choice policy

**Files:**
- Create: `lib/remote-policy/src/NetPolicy.h`, `lib/remote-policy/src/NetPolicy.cpp`
- Modify: `lib/remote-policy/src/RemotePolicy.h/.cpp`: remove
  `WifiAction`, `wifiSupervisorAction`, `kStaReconnectMs` and `kApRetryMs`,
  which move to NetPolicy.
- Modify: `src/standalone/StandaloneApp.cpp:681-703`: keep it compiling by
  calling NetPolicy. Task 6 replaces this code entirely; here only the
  supervisor's decision moves.
- Test: `test/test_net_policy/test_main.cpp`. Remove `test_wifi_*` from
  `test/test_remote_policy/test_main.cpp`; they are ported here.

**Interfaces:**
- Produces, in `namespace iheaterlink::policy`:

```cpp
constexpr uint32_t kEthLinkWaitMs = 5000;
constexpr uint32_t kEthBootAddressMs = 20000;  // from start(), when a link came up in time
constexpr uint32_t kEthLossMs = 30000;
constexpr uint32_t kEthReturnMs = 5000;
constexpr uint32_t kStaJoinTimeoutMs = 15000;
constexpr uint32_t kStaReconnectMs = 30000;
constexpr uint32_t kApRetryMs = 120000;

enum class NetMode : uint8_t { WaitEthernet, Ethernet, Station, SetupAp };

struct NetInputs {
  bool ethLink = false;  // cable link up
  bool ethUp = false;    // link up and an address (DHCP lease, or static)
  bool hasCredentials = false;
  bool staJoined = false;
};

struct NetStep {
  NetMode mode;
  bool join;  // start a join of the saved network now (begin, reconnect, or AP+STA retry)
};

class NetPolicy {
 public:
  NetStep start(bool hasEthernet, bool hasCredentials, uint32_t nowMs);
  NetStep update(const NetInputs &in, uint32_t nowMs);
  NetMode mode() const;
  bool ethernetEverUp() const;
  bool ethernetHolding() const;  // Ethernet mode, down, inside kEthLossMs
};
```

Rules (the tests pin each one):
- **`start`:**
  - With Ethernet: `{WaitEthernet, false}`.
  - Without Ethernet, with saved credentials: `{Station, true}`.
  - Otherwise: `{SetupAp, false}`.
- **`WaitEthernet` before Ethernet has ever been up:**
  - `ethUp` gives `Ethernet` at once.
  - Otherwise it falls back once there was no link by `kEthLinkWaitMs`, or
    `kEthBootAddressMs` has passed.
  - With credentials it falls back to `{Station, true}`; without, to
    `SetupAp`.
- **`Station`:**
  - Joined: remember it, and reset the attempt clock.
  - Not joined, never joined, and Ethernet never up: `SetupAp` after
    `kStaJoinTimeoutMs`.
  - Otherwise: `join` every `kStaReconnectMs`.
- **`SetupAp`:**
  - Joined: `Station`.
  - Credentials and `kApRetryMs` since the last attempt: `join`.
- **`Ethernet`:**
  - Not `ethUp` for `kEthLossMs` in a row: `{Station, true}` with
    credentials, else `WaitEthernet`.
- **Any non-`Ethernet` mode on an Ethernet build, after boot:** `ethUp`
  for `kEthReturnMs` in a row gives `Ethernet`.

- [ ] **Step 1: Write the failing tests**

Use a small helper `NetStep run(NetPolicy &p, NetInputs in, uint32_t from, uint32_t to, uint32_t stepMs)` that calls `update` every `stepMs` and returns the last step. Tests, each asserting `mode` (and `join` where named):
- `test_boot_ethernet_up_immediately`: start(true,false,0); update ethLink+ethUp at 800 → `Ethernet`.
- `test_boot_no_link_falls_back_to_setup`: no link to 4999 → `WaitEthernet`; at 5000 → `SetupAp`.
- `test_boot_no_link_with_credentials_joins`: at 5000 → `{Station, true}`.
- `test_boot_link_no_address_waits_20s`: ethLink from 1000, no ethUp; 19999 → `WaitEthernet`; 20000 → fallback.
- `test_boot_station_times_out_to_setup`: no Ethernet, credentials; at 5000 `Station`; not joined at 19999 → `Station`; 20000 → `SetupAp`.
- `test_late_lease_returns_to_ethernet`: after fallback to `Station`, ethUp from 40000; 44999 → `Station`; 45000 → `Ethernet`.
- `test_return_needs_5s_steady`: ethUp 4 s, down, ethUp 5 s → `Ethernet` only at the end of the second run.
- `test_loss_29s_no_change` / `test_loss_30s_falls_back`: on `Ethernet`, down from 100000; 129999 → `Ethernet` and `ethernetHolding()` true; 130000 → `Station` (credentials) or `WaitEthernet` (none).
- `test_flapping_cable_stays_on_ethernet`: down 3 s / up 1 s repeated for 5 min → always `Ethernet`.
- `test_loss_without_credentials_never_opens_setup`: after the loss, run 10 min with nothing → `WaitEthernet` throughout.
- `test_loss_station_never_opens_setup`: after the loss with credentials, never joined, 10 min → `Station`; `join` true at 30 s intervals after the loss.
- `test_setup_ap_stops_when_ethernet_returns`: boot to `SetupAp`, ethUp 5 s → `Ethernet`.
- `test_loss_timer_wraps`: the loss starts at `0xFFFFFFF0u - 10000`; falls back exactly 30 s later across the wrap.
- Ported C3 cases (`start(false, …)`): `test_c3_joined_none`, `test_c3_reconnect_due_30s`, `test_c3_reconnect_not_due_29999`, `test_c3_ap_retry_due_120s`, `test_c3_ap_retry_not_due`, `test_c3_ap_no_credentials_no_retry`, `test_c3_wraparound`, `test_c3_joined_from_ap_goes_station`.

- [ ] **Step 2: Run to see them fail**

Run: `export PATH="$HOME/scoop/apps/mingw/current/bin:$PATH"; pio test -e native -f test_net_policy`
Expected: FAIL to compile (`NetPolicy.h` not found).

- [ ] **Step 3: Implement `NetPolicy`** in `NetPolicy.cpp`. Use wrap-safe
  `static_cast<uint32_t>(now - since)` for every timer, as
  `RemotePolicy.cpp` does. Remove `wifiSupervisorAction` and move its
  constants. In `updateWifiSupervisor` (StandaloneApp.cpp), use a static
  `NetPolicy` started with `hasEthernet=false`. Map:
  - `Station` with `join` to `WiFi.reconnect()`.
  - `SetupAp` with `join` to the AP+STA retry.
  - `Station` while the setup network is up to the existing "joined from
    AP" block.

- [ ] **Step 4: Run the native suite**

Run: `pio test -e native > .pio/native.log 2>&1; tail -5 .pio/native.log`
Expected: all suites PASS.

- [ ] **Step 5: Run the gates and commit**

```bash
git add lib/remote-policy/src/NetPolicy.* lib/remote-policy/src/RemotePolicy.* test/test_net_policy test/test_remote_policy src/standalone/StandaloneApp.cpp
git commit -m "feat(policy): Ethernet-first link choice"
```

### Task 2: Static Ethernet settings

**Files:**
- Create: `lib/remote-policy/src/NetConfig.h`, `lib/remote-policy/src/NetConfig.cpp`
- Test: `test/test_net_config/test_main.cpp`

**Interfaces:**
- Produces, in `namespace iheaterlink::policy`:

```cpp
// Dotted IPv4, four decimal octets 0-255, no spaces, no leading zeros
// ("0" alone is fine). Host order: "10.0.0.5" -> 0x0A000005.
bool parseIpv4(const char *text, uint32_t &out);
void formatIpv4(uint32_t ip, char out[16]);  // 0 gives ""
enum class EthConfigError : uint8_t { None, Address, Mask, Gateway, Dns };
struct EthStatic { uint32_t ip = 0, mask = 0, gateway = 0, dns = 0; };  // 0 = none
EthConfigError parseEthStatic(const char *ip, const char *mask, const char *gateway,
                              const char *dns, EthStatic &out);
const char *ethConfigErrorMessage(EthConfigError e);
```

Messages:
- `Address`: "Enter a valid IP address, for example 192.168.10.20."
- `Mask`: "Enter a valid subnet mask, for example 255.255.255.0."
- `Gateway`: "The gateway must be blank or an address in the same subnet."
- `Dns`: "The DNS server must be blank or a valid IP address."
- `None`: "".

- [ ] **Step 1: Write the failing tests**
- `test_parse_ipv4_accepts`: "10.0.0.5" → 0x0A000005; "0.0.0.0" → 0; "255.255.255.255".
- `test_parse_ipv4_rejects`: "", "192.168.1", "192.168.1.256", "192.168.010.5", " 192.168.1.5", "192.168.1.5 ", "1.2.3.4.5", "a.b.c.d", "1..2.3", "-1.2.3.4".
- `test_format_ipv4`: 0x0A000005 → "10.0.0.5"; 0 → "".
- `test_static_minimal`: ("192.168.50.10", "255.255.255.0", "", "") → `None`; gateway 0, dns 0.
- `test_static_full`: gateway "192.168.50.1", dns "1.1.1.1" → `None`, values stored.
- `test_static_bad_mask`: "255.0.255.0", "0.0.0.0", "255.255.255.254", "255.255.255.255" → `Mask`.
- `test_static_network_or_broadcast_address`: ".0" and ".255" on /24 → `Address`.
- `test_static_gateway_outside_subnet`: "192.168.51.1" → `Gateway`; gateway equal to the address → `Gateway`.
- `test_static_bad_dns`: "8.8.8" → `Dns`; "0.0.0.0" → `Dns`.
- `test_error_messages`: each enum maps to the exact text above.

- [ ] **Step 2: Run** `pio test -e native -f test_net_config`. Expected: FAIL to compile.
- [ ] **Step 3: Implement** in `NetConfig.cpp`. A mask is valid when `m != 0` and `(~m & (~m + 1)) == 0` and its prefix is ≤ 30.
- [ ] **Step 4: Run** the native suite. Expected: PASS.
- [ ] **Step 5: Gates, then commit** `feat(policy): static Ethernet address checks`.

### Task 3: Firmware chip check

**Files:**
- Create: `lib/remote-policy/src/AppImage.h`, `lib/remote-policy/src/AppImage.cpp`
- Modify: `src/standalone/StandaloneApp.cpp`, the OTA upload handler
  (around 1660-1720)
- Test: `test/test_app_image/test_main.cpp`

**Interfaces:**
- Produces:

```cpp
// ESP app image header: byte 0 magic 0xE9; chip ID little-endian at bytes 12-13.
constexpr size_t kAppHeaderLen = 24;
enum class AppImageCheck : uint8_t { Ok, TooShort, NotEspImage, WrongChip };
AppImageCheck checkAppImage(const uint8_t *data, size_t len, uint16_t expectedChip,
                            uint16_t &foundChip);
const char *espChipName(uint16_t chipId);  // 0 ESP32, 2 ESP32-S2, 5 ESP32-C3, 9 ESP32-S3,
                                           // 12 ESP32-C2, 13 ESP32-C6, 16 ESP32-H2, else "another chip"
size_t appImageMessage(AppImageCheck r, uint16_t foundChip, char *out, size_t cap);
```

Messages:
- `WrongChip`: `This firmware is for a different board (<name>).`
- `TooShort` and `NotEspImage`: `This file is not Remote firmware.`
- `Ok`: "".

- [ ] **Step 1: Write the failing tests**
- `test_app_image_ok`: a 24-byte header with 0xE9 and chip 9, expected 9 → `Ok`, found 9.
- `test_app_image_wrong_chip`: chip 5, expected 9 → `WrongChip`; the message is exactly `This firmware is for a different board (ESP32-C3).`
- `test_app_image_too_short`: 23 bytes → `TooShort`.
- `test_app_image_not_esp`: byte 0 0x7F → `NotEspImage`.
- `test_chip_names`: 5, 9 and 200 map to "ESP32-C3", "ESP32-S3" and "another chip".
- `test_message_truncates_safely`: `cap` 8 gives a terminated string with no overflow.

- [ ] **Step 2: Run** `pio test -e native -f test_app_image`. Expected: FAIL to compile.
- [ ] **Step 3: Implement**, then wire it into the OTA handler:
  - Move `Update.begin` from `UPLOAD_FILE_START` to the first
    `UPLOAD_FILE_WRITE`.
  - Before calling it, run `checkAppImage(upload.buf, upload.currentSize, CONFIG_IDF_FIRMWARE_CHIP_ID, found)`.
  - When the check fails: set `s_otaError` to the message, set
    `s_otaRefused = true`, record a `feedRecord(EventKind::Error, "Remote update failed: %s", …)`,
    and never call `Update.begin`.
  - An upload that ends with no data counts as `TooShort`.
- [ ] **Step 4: Run** the native suite and the C3 build. Expected: PASS, and the build succeeds.
- [ ] **Step 5: Gates, then commit** `feat(remote): refuse firmware for another chip`.

### Task 4: Display: Ethernet mark and no-link line

**Files:**
- Modify: `lib/remote-policy/src/DisplayModel.h/.cpp`, `src/standalone/OledDisplay.cpp`
- Test: `test/test_display_model/test_main.cpp`

**Interfaces:**
- Produces:
  - `DisplayInput` gains:
    - `bool ethernet = false;  // the active link is Ethernet`
    - `bool ethNoLink = false;  // Ethernet build, Ethernet down, not on Wi-Fi or the setup network`
  - `DisplayView` gains `bool ethMark = false;  // Status: "ETH" where the bars go`.
  - `LastLine` gains `Ethernet`.
- Last-line order:
  1. Update.
  2. Ethernet: `Ethernet: no link`.
  3. Wi-Fi reconnecting. Only when `!ethernet && !ethNoLink`.
  4. iHeater.
  5. Klipper.
  6. Timer.
  7. IP.

- [ ] **Step 1: Write the failing tests**
- `test_status_ethernet_shows_mark`: `ethernet`, ip "10.0.0.5" → `ethMark` true, `bars` 0, `lines[3]` "10.0.0.5", `lastLine` `Ip`.
- `test_status_wifi_has_no_mark`: `wifiUp`, rssi -60 → `ethMark` false, `bars` > 0.
- `test_status_ethernet_no_link_line`: `ethNoLink` → `lines[3]` "Ethernet: no link", `lastLine` `Ethernet`; no "Wi-Fi: reconnecting".
- `test_update_beats_ethernet_no_link`.
- `test_ethernet_no_link_beats_iheater_lost`.
- `test_meaningful_change_to_ethernet_line`: `Ip` → `Ethernet` is meaningful.
- [ ] **Step 2: Run** `pio test -e native -f test_display_model`. Expected: FAIL to compile.
- [ ] **Step 3: Implement.** In `OledDisplay.cpp`:
  - When `v.ethMark`, draw "ETH" in `kSmallFont` at x `108 + dx`, y `2 + dy`, instead of `drawBars`.
  - Add `ethMark` to `sameFrame`.
- [ ] **Step 4: Run** the native suite and the C3 build. Expected: PASS.
- [ ] **Step 5: Gates, then commit** `feat(policy): display Ethernet link`.

### Task 5: Network events

**Files:**
- Modify: `lib/remote-policy/src/EventTracker.h/.cpp`
- Test: `test/test_event_tracker/test_main.cpp`

**Interfaces:**
- Produces:
  - `WifiState` gains `Off`: Wi-Fi stopped because Ethernet is the link.
  - `TrackedState` gains:
    - `bool ethBuild = false;`
    - `bool ethUp = false;`
    - `char ethIp[16] = {};`
- Rules, checked before the Wi-Fi block:
  - `ethUp` false→true: `Info` `Ethernet back at <ip>, Wi-Fi off` when the
    previous Wi-Fi state was `Joined` or `Ap`, otherwise `Info`
    `Ethernet connected at <ip>`.
  - `ethUp` true→false: `Warn` `Ethernet lost`.
- Wi-Fi block:
  - →`Off`: nothing.
  - →`Joined`: `Warn` `Switched to Wi-Fi` when `ethBuild`, else the existing
    `Wi-Fi connected`.
  - →`Ap`: `Warn` `Switched to the setup network` when `ethBuild`, else
    `Hotspot started`.
  - Joined→`Off` never logs `Wi-Fi lost`.

- [ ] **Step 1: Write the failing tests**
  - `test_ethernet_connected_event`
  - `test_ethernet_lost_event`
  - `test_switched_to_wifi_on_eth_build`
  - `test_switched_to_setup_on_eth_build`
  - `test_ethernet_back_wifi_off`: from `Joined` to ethUp with wifi `Off`
    gives exactly one event.
  - `test_wifi_off_logs_nothing`
  - `test_c3_wifi_texts_unchanged`: `ethBuild` false keeps
    `Wi-Fi connected` and `Hotspot started`.
- [ ] **Step 2: Run** `pio test -e native -f test_event_tracker`. Expected: FAIL.
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run** the native suite. Expected: PASS.
- [ ] **Step 5: Gates, then commit** `feat(policy): Ethernet and fallback events`.

### Task 6: NetLink (Wi-Fi), the C3 refactor

**Files:**
- Create: `src/standalone/NetLink.h`, `src/standalone/NetLink.cpp`
- Modify: `src/standalone/StandaloneApp.cpp`, `src/standalone/MoonrakerLink.cpp:251`

**Interfaces:**
- Consumes: `NetPolicy` (Task 1).
- Produces:

```cpp
enum class ActiveLink : uint8_t { None, Ethernet, Wifi, SetupAp };
class NetLink {
 public:
  using ChangeCallback = void (*)(ActiveLink now);
  void begin(int txPowerQuarterDbm);  // loads credentials, applies NetPolicy::start; never blocks
  void update(uint32_t nowMs);        // policy step, setup-network DNS, link-change callback
  void onChange(ChangeCallback cb);
  ActiveLink active() const;
  bool setupApUp() const;
  bool staJoined() const;
  String ip() const;                  // the active link's address; "0.0.0.0" for None
  String ssid() const;                // station SSID on Wifi, setup SSID on SetupAp, else ""
  const String &setupSsid() const;
  int rssi();                         // Wifi only, sampled every 5 s; 0 otherwise
  const String &configuredSsid() const;
  const char *credentialSource() const;  // "stored", "build", "none"
  bool loadStoredPassword(String &password) const;
  bool saveCredentials(const String &ssid, const String &password);
  int txPower() const;
};
```

- [ ] **Step 1: Move the Wi-Fi code into `NetLink`, unchanged in behaviour.**
  - What moves:
    - the AP constants and `kDnsPort`;
    - `s_dnsServer`, `applyTxPower`, `wifiRssi`, `localIpString`;
    - `loadStoredWifiCredentials`, `loadWifiCredentials`,
      `saveStoredWifiCredentials`;
    - `startAccessPoint`, `configureWiFi`, `updateWifiSupervisor`.
  - `configureWiFi`'s blocking 15 s wait is removed. `NetPolicy`'s
    `kStaJoinTimeoutMs` replaces it.
  - Log lines keep their text.
  - In `MoonrakerLink.cpp`, `WiFi.hostByName` becomes `Network.hostByName`.
- [ ] **Step 2: Point the app at `NetLink`.**
  - `s_apMode` (19 uses) becomes `s_net.setupApUp()`.
  - `WiFi.status() == WL_CONNECTED` becomes `s_net.staJoined()`.
  - `statusJson`, `displayInput`, the event tracker's Wi-Fi state, the setup
    page and `handleSetupPost` read `NetLink`.
  - `setup()` calls `s_net.begin(s_txPower)` where `configureWiFi()` was, so
    Wi-Fi is started before `loadRemoteSettings`. `loop()` calls
    `s_net.update(millis())` where the DNS server and the supervisor ran.
  - `onChange` restarts Moonraker with `s_moonraker.configure(...)` when the
    source is Klipper, and logs `[NET] link=<kind> ip=<ip>`.
- [ ] **Step 3: Verify that no `WiFi` call is left outside `NetLink`.**
  Run: `grep -n "WiFi\.\|WL_CONNECTED" src/standalone/StandaloneApp.cpp src/standalone/MoonrakerLink.cpp`
  Expected: no output.
- [ ] **Step 4: Native suite and C3 build.** Expected: PASS, and the
  build succeeds. Record the C3 flash size in the commit message.
- [ ] **Step 5: Gates, then commit** `refactor(remote): NetLink owns Wi-Fi`.
  The C3 needs a bench recheck by the owner, listed in the final report:
  - joins Wi-Fi;
  - setup network and QR with no saved network;
  - setup network after 15 s with a wrong password;
  - retries every 2 min;
  - reconnects after a router restart.

### Task 7: S3 build env, RGB LED and release

**Files:**
- Modify: `platformio.ini`, `src/standalone/StandaloneApp.cpp` (LED,
  transmit-power default label, C3-only note), `.github/workflows/release.yml`,
  `README.md`

**Interfaces:**
- Produces:
  - Env `esp32-s3-eth-remote`.
  - The S3 flag set that Task 8 extends with `IHEATER_ETH_W5500`.

- [ ] **Step 1: Restructure `platformio.ini`.**
  - Add a `[remote_common]` section holding platform, framework, monitor
    settings, filesystem, extra_scripts, lib_deps and the shared
    build_flags:
    - `DEBUG_SERIAL`
    - `-Iinclude`
    - `PIO_ENV`
    - `ARDUINO_USB_MODE=1`
    - `ARDUINO_USB_CDC_ON_BOOT=1`
    - `IHEATER_REMOTE_LOCAL=1`
    - `CORE_DEBUG_LEVEL=3`
    - `WEBSOCKETS_TCP_TIMEOUT=3000`
  - Both envs use `extends = remote_common`.
  - The C3 env keeps its board, partitions, `upload_speed` and pin, LED and
    transmit-power flags as today.
  - The S3 env:
    - `board = esp32-s3-devkitc-1`
    - `board_upload.flash_size = 16MB`
    - `board_build.arduino.memory_type = qio_opi`
    - `board_build.partitions = default_16MB.csv`
    - flags:
      - `-DBOARD_HAS_PSRAM`
      - UART TX 17, RX 16, trigger output 16
      - OLED 1 and 2
      - `IHEATER_BOOT_BUTTON_PIN=0`
      - `IHEATER_STATUS_LED_PIN=21`
      - `IHEATER_STATUS_LED_RGB=1`
      - `IHEATER_WIFI_TX_POWER=WIFI_POWER_15dBm`
- [ ] **Step 2: Drive the RGB LED.** Under `IHEATER_STATUS_LED_RGB`:
  - `writeLed(on)` calls `rgbLedWrite(IHEATER_STATUS_LED_PIN, r, g, b)`:
    - `(16,16,16)` when on and `s_ledSolid`;
    - `(24,10,0)` when on otherwise;
    - `(0,0,0)` when off.
  - `setup()` skips `pinMode` for the LED.
- [ ] **Step 3: Fix the Setup page per board.**
  - The "(default)" label follows `kDefaultTxPower`.
  - The "some C3 Super Mini boards fail above 8.5 dBm" note appears only
    under `CONFIG_IDF_TARGET_ESP32C3`.
- [ ] **Step 4: Build both envs.**
  Run each env through `pio-nomsys.ps1` and redirect to a log.
  Expected: both end with `SUCCESS`. Fix any S3 compile issue found here,
  and record each as a ruling.
- [ ] **Step 5: Update `release.yml`.**
  - Add a job matrix of two entries:
    - `{env: esp32c3-super-mini-remote, board: esp32c3-super-mini, chip: esp32c3, chipName: ESP32-C3}`
    - `{env: esp32-s3-eth-remote, board: esp32-s3-eth, chip: esp32s3, chipName: ESP32-S3}`
  - `merge_bin` and the manifest use `matrix.chip` and `matrix.chipName`.
    Offsets stay as they are.
- [ ] **Step 6: Add a README "Waveshare ESP32-S3-ETH" section** covering:
  - the pin table;
  - `pio run -e esp32-s3-eth-remote`;
  - holding BOOT at power-up enters USB download mode;
  - the power advice from the spec's Power section, verbatim in meaning.
- [ ] **Step 7: Gates (both builds), then commit** `feat(remote): ESP32-S3-ETH build`.

### Task 8: Ethernet in NetLink

**Files:**
- Modify: `src/standalone/NetLink.h/.cpp`, `platformio.ini` (S3:
  `-DIHEATER_ETH_W5500=1`), `src/standalone/StandaloneApp.cpp` (callback
  wiring)

**Interfaces:**
- Consumes: `NetPolicy` (Task 1), `EthStatic`/`formatIpv4` (Task 2).
- Produces (all only under `IHEATER_ETH_W5500`, except `ethernetBuild`):

```cpp
struct EthSettings { bool staticIp = false; policy::EthStatic addr; };
bool loadEthSettings(EthSettings &out);        // NVS "iheater-remote": eth-mode (u8 0/1), eth-ip, eth-mask, eth-gw, eth-dns (u32)
bool saveEthSettings(const EthSettings &s);
// NetLink members:
bool ethernetBuild() const;                    // false on the C3
bool ethLink() const;                          // ETH.linkUp()
bool ethUp() const;                            // link and ETH.hasIP()
String ethIp() const;
String ethMac() const;
const EthSettings &ethSettings() const;
```

- [ ] **Step 1: Start the W5500 in `begin()`.**
  - `ETH.begin(ETH_PHY_W5500, 1, 14, 10, 9, SPI2_HOST, 13, 12, 11)`, with
    pins from `IHEATER_ETH_*` flags that default to these values.
  - When `staticIp`, apply `ETH.config(ip, gateway, mask, dns)`.
  - Start the policy with `hasEthernet = true`.
  - Each `update()` polls `ETH.linkUp()` and `ETH.hasIP()` for
    `NetInputs`. No event callbacks are needed for the policy.
- [ ] **Step 2: Apply the modes.**
  - `Ethernet` and `WaitEthernet`: `WiFi.mode(WIFI_OFF)`, stop DNS, then
    `bootloader_random_enable()`.
  - `Station` and `SetupAp`: `bootloader_random_disable()` first, then the
    Wi-Fi start from Task 6.
  - Track the entropy state, so enable and disable are never called twice.
  - `active()`:
    - `Ethernet` gives `ActiveLink::Ethernet`.
    - `WaitEthernet` gives `None`.
    - Otherwise as Task 6.
  - Ruling if `bootloader_random.h` does not link in this framework: put
    the radio in `WIFI_STA` mode with no join while on Ethernet instead.
    Ledger it, because it keeps the radio powered.
- [ ] **Step 3: Pass `ethernetHolding()` and `ethernetEverUp()`** through
  NetLink. Task 9 uses them for the display.
- [ ] **Step 4: Builds and native suite.**
  - Both envs build.
  - Confirm the C3 build has no W5500 code: run
    `grep -ci "w5500" .pio/build/esp32c3-super-mini-remote/firmware.map`.
    Expected: 0.
  - Native suite PASS.
- [ ] **Step 5: Gates, then commit** `feat(remote): W5500 Ethernet first, Wi-Fi fallback`.

### Task 9: Setup page, status, dashboard, diag, OLED and events

**Files:**
- Modify: `src/standalone/StandaloneApp.cpp`, `src/standalone/RemoteDashboard.h`, `README.md`

**Interfaces:**
- Consumes:
  - NetLink (Tasks 6 and 8).
  - `parseEthStatic`, `ethConfigErrorMessage` and `formatIpv4` (Task 2).
  - `DisplayInput.ethernet` and `ethNoLink` (Task 4).
  - `TrackedState.ethBuild`, `ethUp`, `ethIp` and `WifiState::Off`
    (Task 5).
- Produces:
  - Status JSON:
    - `network`: `"ethernet"`, `"wifi"`, `"ap"` or `"none"`.
    - `ethernetBuild: true`, on Ethernet builds only.
    - `wifiMode` reads `"eth"`, `ssid` `""` and `wifiRssi` 0 when the
      link is Ethernet.

- [ ] **Step 1: The Setup page, on Ethernet builds.**
  - Title: `Network &amp; printer setup`.
  - An Ethernet card comes before the Wi-Fi card, with:
    - The state line: `Connected, <ip> (DHCP)`, `Connected, <ip>
      (static)`, `No cable` or `Waiting for an address`.
    - `select name=ethMode` with `dhcp` and `static`.
    - Inputs `ethIp`, `ethMask`, `ethGateway` and `ethDns`, shown only for
      static.
    - The note: "Gateway and DNS server are optional. With no DNS server,
      the Klipper host must be an IP address, and TLS can't be used with
      an IP address: use ws:// on port 7125 with the API key. Changing
      these settings restarts the Remote."
  - The Wi-Fi card gains the note "Wi-Fi is used only when Ethernet has no
    link."
  - C3 page: byte-for-byte as before Task 7.
- [ ] **Step 2: `handleSetupPost`, on Ethernet builds.**
  - Parse and validate Ethernet first, before `applySetupForm`, so a bad
    address saves nothing. Reply 400 with `ethConfigErrorMessage`.
  - Save with `saveEthSettings`, and `scheduleRestart()` only when the
    settings changed.
- [ ] **Step 3: Status JSON, dashboard footer and diag.**
  - Status JSON fields as in Interfaces.
  - The footer at `RemoteDashboard.h:48` reads:
    - `Ethernet at <ip>` on Ethernet;
    - otherwise as today, plus ` (Ethernet down)` when
      `s.ethernetBuild && s.network !== "ethernet"`.
  - On Ethernet builds, diag gains
    `eth: {link, ip, mode: "dhcp"|"static", mac}`.
- [ ] **Step 4: OLED and events.**
  - `displayInput()` sets:
    - `ethernet = active() == Ethernet`;
    - `ethNoLink = ethernetBuild() && !ethUp() && active() != Wifi && active() != SetupAp`.
  - The tracker sets:
    - `ethBuild` and `ethUp`;
    - `ethIp`, with `formatIpv4` or `ethIp()`;
    - `wifi = WifiState::Off` when `active()` is `Ethernet` or `None`
      after Ethernet was ever up.
- [ ] **Step 5: README.**
  - Add the Ethernet settings, the fallback rules (setup network only at
    boot), and the TLS-with-no-DNS note.
  - Add to the "Login and security" section: on Wi-Fi, proxy-only still
    applies, and holding BOOT for 10 s clears it.
- [ ] **Step 6: Builds and native suite.**
  Expected: both envs build, and the native suite PASSES.
- [ ] **Step 7: Gates, then commit** `feat(remote): Ethernet setup, status and display`.

## Bench checks for the owner (final report)

- **C3:** the list in Task 6.
- **S3:**
  - DHCP boot;
  - static boot with no gateway;
  - a pulled cable goes to Wi-Fi after 30 s, and comes back 5 s after the
    cable is plugged in;
  - with no saved Wi-Fi, a cable pulled after boot opens no setup
    network;
  - a power-up with the cable out opens the setup network and the QR;
  - Klipper through the reverse proxy;
  - the UART and pulse outputs;
  - an iHeater update;
  - LED colours;
  - OLED "ETH" and `Ethernet: no link`;
  - a C3 image is refused on the S3 and an S3 image on the C3.
