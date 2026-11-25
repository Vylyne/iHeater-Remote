# OLED status display — design

Status: approved (2026-11-25).

## Why

The owner wants to see what the Remote is doing at a glance, without
opening the web page: whether it is heating, to what, who is in control,
and whether something is wrong. A 0.96" 128x64 I2C OLED on the C3 Super
Mini does that. The same screen can make first-time setup easier: in
setup mode it shows a QR code a phone scans to join the setup network.

## Goals

- A read-only status screen while the Remote is on the owner's Wi-Fi.
- In setup mode (the Remote's own access point), a Wi-Fi QR code for that
  network, with the network name and setup address beside it.
- A fault screen when the iHeater reports a fault (UART link only), with
  the fault name and how to clear it.
- A pairing screen when the Remote follows Klipper but Klipper has no
  `heater_iheater_remote` with this Remote's `remote_token`: it shows the
  pairing token.
- Burn-in care: the image moves by a pixel or two now and then so no pixel
  stays lit all the time, and the screen dims when nothing has changed for
  a while.
- A Remote without a display runs exactly as today.

## Non-goals

- Any input on the display. BOOT keeps its current jobs; it gains none.
- Settings pages or menus on the screen.
- A QR code on the status screen (for example to the dashboard).
- A generated setup-network password. That is a later, separate change,
  and only if the QR code proves to scan well on the bench (see "Later").

## Anti-goals

- Any login verifier, proof or session token on the screen or in its log
  lines. The pairing token is shown on purpose, on the pairing screen only.
- A display that slows the iHeater link or the web server: drawing must not
  hold the main loop for long or often.
- A missing or broken display stopping the Remote from booting or working.

## Constraints

- Pins: SDA on GPIO5, SCL on GPIO6 (agreed 2026-11-23). GPIO3/4 are the
  iHeater link, GPIO8 the status LED, GPIO9 the BOOT button; none of those
  change.
- ESP32-C3, Arduino-ESP32 3.3.12 via pioarduino. The app slot is 1.875 MB
  and the build uses 75.6% of it (1486575 B) before this change.
- Pure decisions live in `lib/remote-policy/` with native tests
  (`pio test -e native`).
- The pulse link reads nothing back from the iHeater: no measured
  temperature and no fault on that link.
- Canadian English on the screen and in comments.

## Approaches

1. **U8g2** (chosen). Drives both controllers these boards ship with
   (SSD1306 and SH1106), with many small, clear fonts. About 30-40 KB of
   flash and a 1 KB frame buffer.
2. Adafruit SSD1306 + GFX. Familiar, but SSD1306 only, and its built-in
   font is poor at this size. Similar cost.
3. Our own small SSD1306 driver and a built-in font. Least flash, but more
   code to own, and SH1106 would be extra work later.

The owner chose U8g2. The QR code comes from the framework's own
`esp_qrcode` component (Nayuki's qrcodegen), already in Arduino-ESP32 3.x.
(ricmoo/QRCode was the first pick, but its `qrcode.h` clashes with that
component's header.)

## The design

### Hardware and start-up

- `Wire` on SDA=5, SCL=6 at 400 kHz. Pins are build flags
  (`IHEATER_OLED_SDA_PIN=5`, `IHEATER_OLED_SCL_PIN=6`) like the others.
- At boot the Remote probes I2C address 0x3C. A reply means a display is
  fitted; no reply means no display, and the display code does nothing for
  the rest of that boot (no retries, no log spam: one line,
  `[OLED] no display at 0x3C`).
- Controller: SSD1306 by default. A build flag `IHEATER_OLED_SH1106=1`
  selects the SH1106 driver. (The two cannot be told apart reliably over
  I2C.)

### Screens

One screen at a time, chosen in this order (first match wins):

1. **Fault** — UART link, and the iHeater reports an active fault.
2. **Setup** — the Remote runs its own access point.
3. **Pairing** — the control source is Klipper and discovery finished
   with no matching heater (MoonrakerLink's `Unpaired` phase).
4. **Status** — everything else.

A firmware update in progress (the Remote's own, or the iHeater's over the
link) is shown on the status screen's last line, not as its own screen.

**Setup** (QR left, text right):

```
┌────────────┬──────────────┐
│ ▓▓ QR ▓▓   │ Scan to join │
│ ▓▓▓▓▓▓▓▓   │ iHeater      │
│ ▓▓▓▓▓▓▓▓   │ Remote 1A2B  │
│            │ 192.168.4.1  │
└────────────┴──────────────┘
```

- Payload: `WIFI:T:nopass;S:<ssid>;;` for an open network, or
  `WIFI:T:WPA;S:<ssid>;P:<password>;;` when `IHEATER_AP_PASSWORD` is set.
  `\ ; , : "` in the SSID or password are escaped with a backslash.
- QR version 3 (29x29 modules), drawn at 2 px per module: 58x58 px. The
  whole 64x64 left area is lit and the modules are dark, so the code reads
  dark-on-light as phones expect, with a 3 px light border.
- A payload that does not fit version 3 (a long `IHEATER_AP_PASSWORD`)
  shows no QR; the left area shows "Join the Wi-Fi" and the network name
  and password as text instead.
- The password follows `startAccessPoint`: one shorter than 8 characters
  means an open network, so the payload uses the `nopass` form.
- Error correction level L (version 3 holds 53 bytes). A clean screen does
  not need more, and L leaves room for a password of up to 16 characters.
- After joining, the phone's captive portal opens the setup page, as it
  does today.
- The access point is not always brief: a Remote that boots without
  reaching its saved Wi-Fi keeps the access point up and retries every
  2 minutes, which during an outage can last hours. The setup screen
  therefore gets the same burn-in care as the others (see below), and a
  fault outranks it.

**Status:**

```
┌───────────────────────────┐
│ KLIPPER        ▂▄▆        │
│ Heating  → 55°C           │
│ Air 48°C                  │
│ 1:23 left  192.168.81.77  │
└───────────────────────────┘
```

- Line 1: control source (`MANUAL`, `KLIPPER`, or `OVERRIDE` while a manual
  press overrides Klipper) and Wi-Fi signal bars.
- Line 2: `Off`, or `Heating → <target>°C`.
- Line 3: measured air temperature on the UART link (no "UART" label); on
  the pulse link, or while the UART link gets no reply, the line is blank.
- Line 4: what most needs saying, first match: Remote or iHeater update
  progress; `Wi-Fi: reconnecting`; `iHeater: no reply` (UART link lost:
  the last reading and any fault it held are stale, so neither is shown);
  a Klipper problem (`Klipper: connecting`, `Klipper: not ready`); timer
  remaining; otherwise the IP address.

**Fault:**

```
┌───────────────────────────┐
│ FAULT                     │
│ heater over-temperature   │
│                           │
│ Press MODE on the iHeater │
└───────────────────────────┘
```

- The fault name is the one the dashboard shows (`policy::faultName`),
  wrapped to two lines if needed.
- The last lines follow the dashboard's `faultInfo` rule in
  `RemoteDashboard.h`, first match, with the same fields (`clear`,
  `allowed`, `clearsLeft` from the UART snapshot and clear state):
  - clear state `waiting-restart`: "Waiting for the iHeater to restart"
  - clear state `blocked`: "Could not erase it: power-cycle the iHeater"
  - remote clear not allowed for this fault: "Needs MODE at power-on"
  - no remote clears left: "No remote clears left: power-cycle the iHeater"
  - otherwise: "Clearing when safe"

  Lines wrap to fit; the wording may be shortened to fit two lines as long
  as it says the same thing.

**Pairing:**

```
┌───────────────────────────┐
│ NOT PAIRED                │
│ Klipper needs             │
│ remote_token:             │
│ AB12CD34                  │
└───────────────────────────┘
```

- The token in a large font, in the setup page's form `XXXX-XXXX`
  (`formatPairToken`). A stored token is always 8 characters
  (`normalizePairToken`); the form's longer limit only allows for dashes
  and spaces while typing.

### Drawing and burn-in

- A pure model (`lib/remote-policy/`) turns a small input struct (mode,
  source, override, target, heating, air temperature or none, fault fields,
  Klipper state and phase, timer, Wi-Fi RSSI, IP, update progress, AP SSID,
  AP password) into a screen description: which screen and its text lines.
  Native tests cover each screen, the order between them, line 4's order
  and the fault wording.
- The display code builds that input about every 500 ms and redraws only
  when the description changes or the shift moves, at most twice a second.
  A full frame takes about 25 ms on I2C at 400 kHz; that is acceptable on
  the main loop, since the UART link polls in its own task and the pulse
  output is hardware.
- **Shift:** every 60 s the whole image moves to the next offset in a small
  cycle (for example 0..3 px right and 0..1 px down), so text never sits on
  the same pixels for long. On the setup screen the lit QR square moves
  too, by up to 2 px within the left half; the code keeps at least a 1 px
  light border on every side.
- **Dim:** after 5 minutes with no meaningful change, contrast drops to a
  low level; a meaningful change brings it back. Meaningful: the screen,
  the source, heating on or off, the target, the fault, or the kind of
  message on the status screen's last line. Not meaningful: the air
  temperature, the signal bars and the timer counting down, which change
  all the time. The screen is never turned off, so it still says what the
  Remote is doing.
- The shift cycle and dim timer are pure, wrap-safe and tested.

## Later: generated setup-network password

Only after the owner has confirmed on the bench that phones scan the QR
code reliably:

- With a display detected, the Remote generates a random password for its
  setup network that still fits QR version 3 (16 characters or fewer), keeps
  it in NVS, and puts it in the QR code and on the setup screen.
- With no display, the setup network stays open as today, since there
  would be no way to learn the password.

That is its own design and plan.

## Tests

- Native: screen choice and order, each screen's lines, the Wi-Fi QR
  payload and its escaping, the version-3 fit check, the shift cycle and
  the dim timer.
- Bench (owner):
  - with no display fitted, the Remote boots and behaves as before;
  - each screen appears when expected;
  - Android and iPhone cameras scan the setup QR and join the network;
  - the image shifts and dims as described.

## Left to the builder

- Fonts and exact pixel layout, within the sketches above.
- The exact shift cycle and the dim contrast level.
- Where the display code lives in `src/standalone/` and how it reads the
  status (directly from the app's state, not by parsing `statusJson`).
