# ESP32-S3-ETH port — design

Status: approved (2026-11-30).

## Why

The owner is building a new housing for the Remote with Ethernet, the OLED,
a 110 VAC to 5 VDC supply, a power switch and a fuse. It uses a Waveshare
ESP32-S3-ETH (W5500 Ethernet). A wired link is steadier than the C3 Super
Mini's Wi-Fi: the C3 measured 26 % TX retries at -69 dBm. The owner plans
to put the Remote on the printer's private subnet, behind the printer's
reverse proxy, with no Wi-Fi in normal use. Wi-Fi stays as a fallback and
for first-time setup; the S3 board's external antenna connector also makes
it a better Wi-Fi board than the C3.

## Goals

- A second firmware build for the ESP32-S3-ETH, from the same source as the
  C3 build, with every feature the C3 has (web UI, login, Klipper link,
  UART and pulse output, iHeater flashing, event log, OLED, BOOT button).
- Ethernet first. DHCP, or a static address with an optional gateway and
  DNS, chosen on the Setup page.
- Wi-Fi only as a fallback: with no Ethernet at boot, or Ethernet lost for
  30 s, the Remote joins its saved Wi-Fi network. The setup network (with
  the OLED QR code) opens only at boot, when Ethernet has not worked since
  power-up and no saved network joins. When Ethernet comes back, it takes
  over and Wi-Fi stops.
- The dashboard, the OLED, the status JSON and the event log say which link
  is in use.
- The onboard RGB LED gives the same status flashes as the C3's LED.
- The C3 build keeps working exactly as today (Wi-Fi only).

## Non-goals

- Ethernet and Wi-Fi at the same time (for example, the Remote on two
  networks). The owner does not need it.
- More than one button. GPIO0 (BOOT) stays the only button; spare GPIOs are
  left for later.
- PoE, the TF card slot, the camera connector.
- Internet access of any kind. The firmware still needs only the LAN.
- mDNS or a DHCP host name (the C3 has neither today).

## Anti-goals

- Wi-Fi and Ethernet flapping back and forth on a loose cable: the switch
  must wait out short drops in both directions.
- A C3 image installed on the S3 (or the reverse) through the web update:
  the Remote must refuse it before it erases anything.
- A static address that leaves the Remote unreachable with no way back:
  powering up with the cable out must always reach saved Wi-Fi or the
  setup network, where the setting can be fixed.
- Any change in how the C3 behaves, other than the refactor being
  invisible.

## Constraints

- Arduino-ESP32 3.3.12 via pioarduino 55.03.312-1, which has the W5500 in
  its `ETH` library (W5500 over SPI).
- Board: ESP32-S3R8 (8 MB octal PSRAM, on GPIO33-37), 16 MB quad flash
  (W25Q128).
- W5500 wiring is fixed on the board: MOSI 11, MISO 12, SCLK 13, CS 14,
  INT 10, RST 9.
- Other fixed board uses: TF card 4-7, WS2812 RGB LED on GPIO21, BOOT on
  GPIO0, USB on 19/20, UART0 on 43/44 (the ROM prints there at boot).
  Strapping pins 0, 3, 45, 46.
- Pure decisions live in `lib/remote-policy/` with native tests.
- Canadian English in the UI, on the OLED and in comments.

## Approaches

1. **A network module with tested switching logic** (chosen by the owner).
   A new `NetLink` owns Ethernet, the Wi-Fi station and the setup network.
   The app asks it which link is up, the IP and the Wi-Fi signal. The
   decision of which link to use is pure policy with native tests. All the
   app's direct `WiFi` calls move behind `NetLink`. Ethernet is compiled
   only into the S3 build. Cost: the C3's Wi-Fi code is refactored, so the
   C3 needs a bench recheck.
2. **Inline additions** in `StandaloneApp.cpp` under S3-only `#ifdef`s.
   Quicker and leaves the C3 code nearly untouched, but the fallback timers
   would be spread through the main loop with no tests, and the `#ifdef`s
   would land in dozens of places in a 2,900-line file.
3. **A separate S3 firmware.** Dropped: everything would be maintained
   twice.

## The design

### Build

- New env `esp32-s3-eth-remote`. The two envs share a common section
  (platform, libraries, shared flags), and each adds its board and pins.
  `esp32c3-super-mini-remote` stays the default env.
- Board `esp32-s3-devkitc-1`, with flash size 16 MB, `qio_opi` memory type
  (quad flash, octal PSRAM), PSRAM enabled.
- Partitions: the framework's 16 MB layout with two OTA app slots, NVS and
  a LittleFS data partition (for example `default_16MB.csv`; the builder
  confirms the LittleFS label matches what the app mounts).
- USB: the S3's native USB serial (`ARDUINO_USB_MODE=1`,
  `ARDUINO_USB_CDC_ON_BOOT=1`), as on the C3. The log stays on `Serial`.
- `-DIHEATER_ETH_W5500=1` turns on the Ethernet code; the C3 env leaves it
  off and builds no Ethernet code.
- `-DIHEATER_STATUS_LED_RGB=1` selects the RGB LED driver (below).

### Pins (S3)

| Job | Pin | Build flag |
| --- | --- | --- |
| iHeater UART TX | GPIO17 | `IHEATER_UART_TX_PIN=17` |
| iHeater UART RX, and the pulse output (shared, as on the C3) | GPIO16 | `IHEATER_UART_RX_PIN=16`, `IHEATER_TRIGGER_OUTPUT_PIN=16` |
| OLED SDA / SCL | GPIO1 / GPIO2 | `IHEATER_OLED_SDA_PIN=1`, `IHEATER_OLED_SCL_PIN=2` |
| Button | GPIO0 (BOOT) | `IHEATER_BOOT_BUTTON_PIN=0` |
| Status LED | GPIO21 (onboard WS2812) | `IHEATER_STATUS_LED_PIN=21` |
| Ethernet (W5500) | 9-14 (fixed) | `IHEATER_ETH_*` with these defaults |
| Spare for later buttons | GPIO38-42, 47, 48 | none |

Avoided: 3, 45, 46 (strapping), 19/20 (USB), 26-37 (flash and PSRAM), 4-7
(TF card), 43/44 (ROM boot output).

GPIO0 is a strapping pin: holding BOOT while the board powers up starts the
ROM's USB download mode. That is useful for a first USB flash, and harmless
otherwise; the README says so.

### Which link: the policy

A pure `NetPolicy` in `lib/remote-policy/` decides the link. It is given,
each call: whether this build has Ethernet, whether the Ethernet link is up,
whether Ethernet has an address (a DHCP lease, or immediately for a static
address once the link is up), whether a Wi-Fi network is saved, whether the
station is joined, and the time. It keeps its own timestamps and returns
the link to run:

- `Ethernet` — Ethernet only; Wi-Fi off.
- `Station` — the saved Wi-Fi network (Ethernet keeps trying underneath).
- `SetupAp` — the setup network, with the station retrying the saved
  network every 2 minutes when one is saved (today's AP+STA retry).
- `WaitEthernet` — boot only: nothing started yet while Ethernet gets its
  first chance.

Rules (numbers are constants in the policy, covered by tests):

- **Boot.** Wait up to 5 s for an Ethernet link. With a link, wait up to
  15 s more for an address. Ethernet up with an address in that time:
  `Ethernet`. Otherwise fall back (below).
- **Fallback at boot.** With a saved Wi-Fi network: `Station`, and if it
  has not joined within 15 s (today's connect timeout), `SetupAp`. With
  none: `SetupAp` at once.
- **Ethernet lost.** Link down, or the address gone, for 30 s in a row:
  join the saved Wi-Fi network if there is one. A drop shorter than 30 s
  changes nothing.
- **Setup network after a loss: never** (owner's choice, 2026-11-30). The
  setup network opens only when Ethernet has not worked since power-up.
  After a loss with no saved Wi-Fi, or a saved network that won't join, the
  Remote waits for the cable. This keeps an open hotspot from appearing
  every time the printer or its switch powers off. To reach the setup
  network, power-cycle the Remote with the cable out; a bad static address
  is fixed the same way.
- **Ethernet back.** Link up with an address for 5 s in a row, from any
  fallback: `Ethernet`, and Wi-Fi (station or setup network) stops.
- **No Ethernet in the build** (the C3): today's behaviour exactly, which
  is station first, setup network after 15 s, reconnect every 30 s while
  down, retry from the setup network every 2 min. The existing
  `wifiSupervisorAction` is folded into this policy, keeping its tests.
- **Wi-Fi drops during fallback.** Once the station has joined, a later
  drop retries every 30 s, as on the C3 today; it does not open the setup
  network. (My call, matching the C3.)
- A DHCP server that never answers counts as no Ethernet. DHCP keeps asking
  in the background, and a lease later counts as "Ethernet back".

### What the fallback is for

Wi-Fi is a way in, not a second home. The owner runs the Remote on the
printer's private subnet with no Wi-Fi; fallback exists so a pulled cable or
a bad Ethernet setting can still be fixed. So:

- There is one Moonraker host, as today. Over Wi-Fi the Remote tries the
  same host; whether it can reach it depends on the owner's network. No
  second host per link.
- Proxy-only login applies on the Wi-Fi station as it does on Ethernet
  (only the setup network skips it, as today). An owner locked out by it
  holds BOOT for 10 s, which already clears proxy-only and the password.
- Secure random numbers: session tokens, login nonces, salts and the
  first-boot pairing token come from the chip's RNG, which is only truly
  random on the S3 while the radio is on or the SAR-ADC entropy source is
  enabled. With Wi-Fi off on Ethernet, the firmware enables the SAR-ADC
  source (`bootloader_random_enable`) and disables it before starting Wi-Fi,
  since the two conflict. (My call; the C3 build, with Wi-Fi always on, is
  unchanged.)

### NetLink

`src/standalone/NetLink.{h,cpp}` runs what the policy decides:

- Starts the W5500 (`ETH.begin` with the pins above) on Ethernet builds, and
  applies the static address when one is set.
- Starts and stops the Wi-Fi station, the setup network and the captive
  DNS server, with today's code moved in (SSID `iHeater Remote XXXX`,
  192.168.4.1, `IHEATER_AP_PASSWORD`, TX power).
- Tracks link and address events from the framework's network events.
- Answers: the active link (Ethernet, Wi-Fi, setup network, none), the IP,
  the Wi-Fi SSID, the RSSI (Wi-Fi only, sampled as today), whether the
  setup network is up, and the Ethernet state for the Setup page.
- Tells the app when the active link changes, so the app can drop and
  reopen the Moonraker connection at once rather than waiting for it to
  time out, and log the change.
- `update()` is called from `loop()`; nothing in it blocks. Today's 15 s
  blocking connect wait at boot goes away (the policy's timer replaces it).
  The OLED therefore shows the status screen, not a blank one, during that
  time.

The app (`StandaloneApp.cpp`, `MoonrakerLink.cpp`) no longer calls `WiFi`
directly; `WiFi.hostByName` becomes the interface-neutral lookup.

### Settings

Stored in NVS under the existing namespace, read only by Ethernet builds:

- `eth-mode`: DHCP (default) or static.
- `eth-ip`, `eth-mask`: required for static.
- `eth-gw`: optional; blank means no gateway (the Remote reaches only its
  own subnet, which is what the owner's private printer network needs).
- `eth-dns`: optional; blank means none, so the Moonraker host must then be
  an IP address. The Setup page says so.
- TLS with no DNS: the Remote checks Moonraker's certificate against public
  roots and the host name, and a certificate almost never matches a bare IP
  address, so TLS to an IP fails. On a private printer subnet, use plain
  `ws://` (port 7125, with the API key), or give a DNS server. The Setup
  page's Ethernet note says so. No change to the TLS check (owner agreed,
  2026-11-30).

Validation is pure policy with tests: dotted IPv4; the mask is contiguous
and not /0, /31 or /32; the address is not the subnet's network or
broadcast address; a gateway, if given, is in the subnet. A bad value is
refused with a message naming the field, as the other Setup fields are.

### Setup page

- On Ethernet builds the page is titled "Network & printer setup", and an
  **Ethernet** card comes before the Wi-Fi card:
  - its state: "Connected, 10.0.0.5 (DHCP)", "No cable", or "Waiting for
    an address";
  - Address: DHCP or Static; for static, IP address, subnet mask, gateway
    (optional) and DNS server (optional).
  - Saving a change restarts the Remote, as a Wi-Fi change does today.
- The Wi-Fi card's note says Wi-Fi is used only when Ethernet has no link.
- The C3 note about failing above 8.5 dBm is shown on the C3 build only.
- The Output card shows the S3 pins (it already reads them from the build
  flags).
- On the C3 the page is unchanged.

### Dashboard, status JSON and diag

- Status JSON gains `network`: `"ethernet"`, `"wifi"` or `"ap"`. `wifiMode`,
  `ssid` and `wifiRssi` stay for existing pages and tools; on Ethernet
  `wifiMode` reads `"eth"`, `ssid` is empty and `wifiRssi` is 0.
- The dashboard footer reads "Ethernet at 10.0.0.5", "<ssid> at <ip>", or
  "Hotspot <ssid> at 192.168.4.1". On Wi-Fi in an Ethernet build it adds
  "(Ethernet down)".
- The diag page gains an Ethernet block: link, address, mode (DHCP or
  static), and the MAC.

### OLED

The display policy gains the link kind:

- Line 1: on Ethernet the signal bars give way to a small "ETH" mark; on
  Wi-Fi the bars show as today.
- Line 4 order gains one entry, after updates: `Ethernet: no link` during
  the 30 s before falling back. On Wi-Fi fallback the line shows the
  Wi-Fi IP as usual.
- The setup screen (QR code) appears whenever the setup network is up, as
  today.

### Event log

The tracked network state gains Ethernet. Logged: Ethernet connected (with
its address), Ethernet lost, switched to Wi-Fi, switched to the setup
network, and Ethernet back (Wi-Fi off). The policy-side tracker that
decides these is tested natively like the existing Wi-Fi events.

The tracker follows the policy's link decision, not the raw cable, so a cable
that drops for less than the 30 s hold logs nothing, and "Ethernet back at X,
Wi-Fi off" is logged when Wi-Fi actually stops (the mode change), not when the
cable returns. "Ethernet connected at X" is the first time Ethernet has worked
since power-up, whichever link it replaces. "Switched to Wi-Fi" is the first
Wi-Fi join after an Ethernet loss; a cable-less boot that joins Wi-Fi logs the
same "Wi-Fi connected" as the C3.

### Status LED

- The S3's LED is the onboard WS2812 on GPIO21, driven with the framework's
  `rgbLedWrite`. With `IHEATER_STATUS_LED_RGB`, `writeLed(on)` writes a
  dim colour or black; the flash patterns (mode count, the solid
  acknowledgement) are the same as on the C3.
- Colour (my call): amber for the mode flashes, white for the solid
  acknowledgement, at low brightness so it does not light the housing.

### Firmware update safety

- The web update checks the first block of the image before
  `Update.begin`: an ESP image's header carries a chip ID (ESP32-C3 = 5,
  ESP32-S3 = 9). An image for another chip is refused with "This firmware
  is for a different board (ESP32-C3)." and nothing is erased. Pure policy,
  with tests for both chips, a non-ESP file and a short first block.
- Release files are named per board, so the owner can tell them apart.

### Things that do not change

- The iHeater link, its flashing rules and timings.
- Login, sessions, the Klipper module, Moonraker component and installers.
- Heat safety: the 10-minute printer-link loss rule still applies. A link
  switch drops the Moonraker connection for a few seconds, well inside it,
  as long as the Moonraker host can be reached over the new link. If it
  can't (see "What the fallback is for"), the rule turns the heat off after
  10 minutes, as it does for any printer outage.

## Power (advice, not firmware)

- Don't feed the internal 5 V into USB-C or VBUS. Feed VSYS through an
  external Schottky diode (for example SS34).
- Before trusting USB while the internal supply is on: power through VSYS
  with USB unplugged and measure VBUS at the USB-C socket. Near 0 V means
  it is safe to plug USB in. About 5 V means use a USB cable or isolator
  that blocks power.
- After the first flash, updates go over the web, so USB is rarely needed.
- Never feed the iHeater's own 5 V and the Remote's 5 V into the same 5 V
  line at once.

## Tests

- Native:
  - `NetPolicy`: boot with a link, without, with a link but no lease, a
    lease after fallback, a 29 s drop (no change), a 30 s drop, a 4 s
    return (no change), a 5 s return, flapping, the setup-network retry,
    a loss with no saved Wi-Fi (no setup network), a saved network that
    won't join after a loss (no setup network),
    the C3 path with the old `wifiSupervisorAction` cases, and timer
    wrap-around.
  - Static settings validation.
  - Display: the ETH mark, `Ethernet: no link` and its order.
  - Event tracker: the new network events.
  - Firmware image chip check.
- Build: both envs build.
- Bench (owner):
  - C3: boots and joins Wi-Fi, setup network and QR, reconnects, as
    before.
  - S3:
    - boots on Ethernet with DHCP and with a static address with no
      gateway;
    - a pulled cable falls back to Wi-Fi after 30 s, and a plugged cable
      returns to Ethernet;
    - with no saved Wi-Fi it opens the setup network with the QR;
    - Klipper follows through the reverse proxy on Ethernet;
    - the UART and pulse outputs drive the iHeater;
    - flashing the iHeater works;
    - the LED and OLED work;
    - a C3 image is refused.

## Left to the builder

- The `NetLink` interface's exact names, and how the policy's state is
  held.
- The network event plumbing in Arduino-ESP32 3.x.
- The OLED's ETH mark (glyph or text) within the line-1 space the bars use
  today.
- The exact partition file, as long as it has two OTA slots and the
  LittleFS data partition the app expects.
