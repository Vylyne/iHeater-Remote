# OLED Status Display Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Show the Remote's status, iHeater faults, the pairing token and a
setup-network Wi-Fi QR code on an optional 128x64 I2C OLED.

**Architecture:** A pure model in `lib/remote-policy/` (`DisplayModel`)
does the following, all covered by native tests:

- turns a plain input struct into a screen description;
- builds the Wi-Fi QR payload;
- decides burn-in shift and dimming.

A thin driver in `src/standalone/OledDisplay` probes the bus at boot, draws
the description with U8g2, and draws the QR code with the framework's
`esp_qrcode`. `StandaloneApp` fills the input from its state twice a second.

**Tech Stack:**
- ESP32-C3, Arduino-ESP32 3.3.12 (pioarduino 55.03.312-1), PlatformIO.
- U8g2 for the display.
- ESP-IDF `espressif__qrcode` (`qrcode.h`, already in the framework).
- Unity native tests.

**Spec:** `docs/design/2026-11-25-oled-status-display-design.md` (approved 2026-11-25).

## Global Constraints

- SDA on GPIO5, SCL on GPIO6, as build flags `IHEATER_OLED_SDA_PIN=5` and `IHEATER_OLED_SCL_PIN=6`. GPIO3/4/8/9 keep their jobs.
- I2C at 400 kHz; probe address 0x3C once at boot; no reply means no display for that boot, one log line `[OLED] no display at 0x3C`, no retries.
- SSD1306 by default; build flag `IHEATER_OLED_SH1106=1` selects SH1106.
- Screen order, first match: Fault, Setup, Pairing, Status.
- QR: version 3 at most, error-correction level L, 2 px per module, dark modules on a lit 64x64 square, at least 1 px light border on every side at any shift. Payload fits when it is 53 bytes or fewer.
- Payload `WIFI:T:nopass;S:<ssid>;;`, or `WIFI:T:WPA;S:<ssid>;P:<password>;;` when the password is 8 characters or more; `\ ; , : "` escaped with a backslash.
- Shift every 60 s through a small offset cycle; dim after 5 min with no meaningful change; never turn the screen off.
- Redraw at most twice a second, and only when the description or the shift changes.
- No login verifier, proof or session token on the screen or in its log lines. The pairing token appears on the pairing screen only.
- Canadian English. Pure decisions in `lib/remote-policy/` with native tests. All five AGENTS.md gates pass before each commit. Commits end with a blank line, then `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.
- Never flash or upload to a device; the owner runs the bench checks.

## Review Focus

1. **The station Wi-Fi drops (not AP mode):** the status screen must not keep showing a stale IP. The bottom line says `Wi-Fi: reconnecting` and the bars show 0. Pinned in Task 2 (`test_status_wifi_down_replaces_ip`).
2. **An SSID or password containing `;`, `:`, `\`, `,` or `"`:** the QR payload escapes them, otherwise phones join the wrong network. Pinned in Task 1 (`test_payload_escapes_specials`).
3. **The `millis()` counter wraps (about 49.7 days):** the shift and dim timers keep working. Pinned in Task 3 (`test_burnin_wraps`).
4. **A fault name longer than two lines:** it is cut to two lines, not drawn over the hint. Pinned in Task 1 (`test_wrap_truncates_to_max_lines`).
5. **Klipper source, unpaired, but the Remote is in AP mode:** the setup screen wins, because there is no Klipper to pair with. Pinned in Task 2 (`test_setup_beats_pairing`).

---

### Task 1: Display text helpers

**Files:**
- Create: `lib/remote-policy/src/DisplayModel.h`, `lib/remote-policy/src/DisplayModel.cpp`
- Test: `test/test_display_model/test_main.cpp`

**Interfaces:**
- Produces, in `namespace iheaterlink::policy`:
  - `constexpr size_t kQrMaxPayload = 53;`
  - `size_t wifiQrPayload(const char *ssid, const char *password, char *out, size_t outLen);` returns the payload length, or 0 when `out` is too small. A null or shorter-than-8 password gives the `nopass` form.
  - `bool wifiQrFits(size_t payloadLen);` (`0 < len <= kQrMaxPayload`)
  - `uint8_t rssiBars(int rssiDbm, bool connected);` 0..4: 0 when not connected; otherwise ≥ -55 → 4, ≥ -65 → 3, ≥ -75 → 2, else 1.
  - `constexpr size_t kLineChars = 32;`
  - `size_t wrapText(const char *text, size_t width, char out[][kLineChars], size_t maxLines);` word-wraps on spaces into lines of at most `width` characters (a word longer than `width` is cut), returns the number of lines used, never more than `maxLines`; text that does not fit is dropped.

- [ ] **Step 1: Write the failing tests** in `test/test_display_model/test_main.cpp` (Unity, `using namespace iheaterlink::policy;`, same layout as `test/test_feed_cursor/test_main.cpp`):

```cpp
void test_payload_open_network() {
  char out[80];
  const size_t n = wifiQrPayload("iHeater Remote 1A2B", "", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("WIFI:T:nopass;S:iHeater Remote 1A2B;;", out);
  TEST_ASSERT_EQUAL_UINT32(strlen(out), n);
}
void test_payload_short_password_is_open() {  // matches startAccessPoint: < 8 chars = open
  char out[80];
  wifiQrPayload("Net", "1234567", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("WIFI:T:nopass;S:Net;;", out);
}
void test_payload_with_password() {
  char out[80];
  wifiQrPayload("iHeater Remote 1A2B", "abcd2345", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:iHeater Remote 1A2B;P:abcd2345;;", out);
}
void test_payload_escapes_specials() {
  char out[80];
  wifiQrPayload("a;b:c", "p\\w,\"x\"yz", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:a\\;b\\:c;P:p\\\\w\\,\\\"x\\\"yz;;", out);
}
void test_payload_too_small_buffer() {
  char out[10];
  TEST_ASSERT_EQUAL_UINT32(0, wifiQrPayload("iHeater Remote 1A2B", "", out, sizeof out));
}
void test_qr_fit_limit() {
  TEST_ASSERT_TRUE(wifiQrFits(53));
  TEST_ASSERT_FALSE(wifiQrFits(54));
  TEST_ASSERT_FALSE(wifiQrFits(0));
}
void test_rssi_bars() {
  TEST_ASSERT_EQUAL_UINT8(0, rssiBars(-40, false));
  TEST_ASSERT_EQUAL_UINT8(4, rssiBars(-55, true));
  TEST_ASSERT_EQUAL_UINT8(3, rssiBars(-56, true));
  TEST_ASSERT_EQUAL_UINT8(2, rssiBars(-75, true));
  TEST_ASSERT_EQUAL_UINT8(1, rssiBars(-90, true));
}
void test_wrap_words() {
  char lines[3][kLineChars];
  TEST_ASSERT_EQUAL_UINT32(2, wrapText("heater over-temperature", 21, lines, 3));
  TEST_ASSERT_EQUAL_STRING("heater", lines[0]);
  TEST_ASSERT_EQUAL_STRING("over-temperature", lines[1]);
}
void test_wrap_truncates_to_max_lines() {
  char lines[2][kLineChars];
  TEST_ASSERT_EQUAL_UINT32(2, wrapText("No remote clears left: power-cycle the iHeater now please", 21, lines, 2));
  TEST_ASSERT_EQUAL_STRING("No remote clears", lines[0]);
  TEST_ASSERT_EQUAL_STRING("left: power-cycle the", lines[1]);
}
void test_wrap_cuts_long_word() {
  char lines[2][kLineChars];
  TEST_ASSERT_EQUAL_UINT32(2, wrapText("abcdefghij", 4, lines, 2));
  TEST_ASSERT_EQUAL_STRING("abcd", lines[0]);
  TEST_ASSERT_EQUAL_STRING("efgh", lines[1]);
}
```

- [ ] **Step 2: Run** `export PATH="$HOME/scoop/apps/mingw/current/bin:$PATH"; pio test -e native -f test_display_model`
Expected: build FAIL, `DisplayModel.h` not found.

- [ ] **Step 3: Implement** the five declarations in `DisplayModel.h/.cpp`. `wrapText` takes `width` ≤ `kLineChars - 1`.

- [ ] **Step 4: Run** the same command. Expected: all tests PASS.

- [ ] **Step 5: Commit** `feat(policy): display text helpers and Wi-Fi QR payload`

### Task 2: Screen model

**Files:**
- Modify: `lib/remote-policy/src/DisplayModel.h`, `lib/remote-policy/src/DisplayModel.cpp`
- Test: `test/test_display_model/test_main.cpp`

**Interfaces:**
- Consumes: Task 1 helpers; `policy::ClearPhase` (`UartPollPolicy.h`); `policy::kNoReading` (`UartRegisters.h`).
- Produces:

```cpp
enum class Screen : uint8_t { Status, Setup, Fault, Pairing };
enum class KlipperLink : uint8_t { Ready, Connecting, NotReady };
enum class UpdateKind : uint8_t { None, Remote, Iheater };
enum class LastLine : uint8_t { Ip, Timer, Klipper, Wifi, Update };

struct DisplayInput {
  bool apMode = false;
  const char *apSsid = "";      // AP mode
  const char *apPassword = "";  // IHEATER_AP_PASSWORD
  const char *apIp = "";
  bool wifiUp = false;          // station joined
  int rssiDbm = 0;
  const char *ip = "";
  bool klipperSource = false;
  bool overrideActive = false;
  KlipperLink klipper = KlipperLink::Connecting;
  bool unpaired = false;
  const char *pairToken = "";   // formatted XXXX-XXXX
  bool heating = false;
  int targetC = 0;
  int16_t airT10 = kNoReading;  // kNoReading on the pulse link or no snapshot
  bool hasFault = false;        // UART snapshot with activeFault != 0
  const char *faultName = "";
  ClearPhase clear = ClearPhase::Idle;
  bool clearAllowed = true;     // the dashboard's `allowed`
  uint8_t clearsLeft = 1;
  bool timerActive = false;
  uint32_t timerRemainingS = 0;
  UpdateKind update = UpdateKind::None;
  int updatePct = -1;           // -1: unknown (the Remote's own OTA)
};

struct DisplayView {
  Screen screen = Screen::Status;
  char lines[4][kLineChars] = {};  // text rows; Setup uses them for the right column
  uint8_t bars = 0;                // Status only
  bool showQr = false;             // Setup only
  char qrPayload[kQrMaxPayload + 12] = {};
  LastLine lastLine = LastLine::Ip;
};

DisplayView buildDisplayView(const DisplayInput &in);
```

The rows for each screen are fixed below. The tests pin them, and the renderer draws `lines[0]` as the heading.

| Screen | lines[0] | lines[1] | lines[2] | lines[3] |
|---|---|---|---|---|
| Fault | `FAULT` | fault name, wrapped to 2 rows over lines[1..2] | | hint (renderer wraps it with `wrapText`) |
| Setup, QR fits | `Scan to join` | apSsid | | apIp |
| Setup, no fit | `Join the Wi-Fi` | apSsid | `Password:` | apPassword |
| Pairing | `NOT PAIRED` | `Klipper needs` | `remote_token:` | pairToken |
| Status | `MANUAL` / `KLIPPER` / `OVERRIDE` | `Off` or `Heating to 55°C` | `Air 48°C` or empty | last line (below) |

Notes on the table:
- **Fault hint:** first match:
  1. `clear == AwaitRestart` → `Waiting for the iHeater to restart`
  2. `Blocked` → `Could not erase it: power-cycle the iHeater`
  3. `!clearAllowed` → `Needs MODE at power-on`
  4. `clearsLeft == 0` → `No remote clears left: power-cycle the iHeater`
  5. otherwise → `Clearing when safe`
- **Setup:** the renderer wraps the SSID in the right column.
- **Pairing:** shown only when `klipperSource && unpaired`.
- **Status:**
  - `OVERRIDE` is used while `klipperSource && overrideActive`.
  - The ° is UTF-8 (`\xC2\xB0`).
  - The air temperature is rounded to the nearest whole degree (`airT10` 475 → 48, -15 → -2, half away from zero).

**Status last line,** first match:
1. `update == Remote`: `Updating Remote` plus ` 42%` when `updatePct >= 0`.
2. `update == Iheater`: `Updating iHeater 42%`.
3. `!wifiUp`: `Wi-Fi: reconnecting`.
4. `klipperSource && klipper != Ready`: `Klipper: connecting` or `Klipper: not ready`.
5. `timerActive`: `1h 23m left`, `23m left`, or `45s left`.
6. Otherwise: `ip`.

Ruling: the spec has no wording for a dropped station Wi-Fi, so `Wi-Fi: reconnecting` is added (Review Focus 1). The spec's `→` is written as `to`, because U8g2's Latin-1 fonts have no arrow.

- [ ] **Step 1: Write the failing tests.** Use a helper `DisplayInput base()` that returns a Manual, Wi-Fi-up input with `ip = "192.168.81.77"` and `rssiDbm = -60`. Each test changes `base()` and asserts on `screen` and the rows:
  - `test_status_manual_off`: `MANUAL`, `Off`, `""`, `192.168.81.77`, bars 3.
  - `test_status_heating_with_air`: heating, target 55, `airT10` 475 → `Heating to 55°C`, `Air 48°C`.
  - `test_status_air_rounds_negative`: `airT10` -15 → `Air -2°C`.
  - `test_status_override_label`: klipperSource + overrideActive → `OVERRIDE`.
  - `test_status_klipper_label`: klipperSource → `KLIPPER`.
  - `test_status_wifi_down_replaces_ip`: `wifiUp = false` → `Wi-Fi: reconnecting`, bars 0, `lastLine == LastLine::Wifi`.
  - `test_status_klipper_not_ready`: klipperSource, `NotReady` → `Klipper: not ready`.
  - `test_status_timer_formats`: 5000 s → `1h 23m left`; 1380 s → `23m left`; 45 s → `45s left`.
  - `test_status_update_beats_everything`: Remote update with `updatePct` -1 and `wifiUp` false → `Updating Remote`; iHeater at 42 → `Updating iHeater 42%`.
  - `test_fault_hint_order`: one assertion per hint row of the table, including `AwaitRestart` winning over `!clearAllowed`.
  - `test_fault_beats_setup`: `apMode` and `hasFault` → `Screen::Fault`.
  - `test_setup_qr`: `apMode`, SSID `iHeater Remote 1A2B`, no password → `showQr`, payload `WIFI:T:nopass;S:iHeater Remote 1A2B;;`, rows `Scan to join` / SSID / `` / `192.168.4.1`.
  - `test_setup_no_fit_shows_text`: a 40-character password → `showQr` false, rows `Join the Wi-Fi`, SSID, `Password:`, the password.
  - `test_setup_beats_pairing`: `apMode`, klipperSource, unpaired → `Screen::Setup`.
  - `test_pairing_screen`: klipperSource, unpaired, token `ABCD-2345` → `NOT PAIRED`, `Klipper needs`, `remote_token:`, `ABCD-2345`.

- [ ] **Step 2: Run** `pio test -e native -f test_display_model`. Expected: build FAIL (`buildDisplayView` undeclared).

- [ ] **Step 3: Implement** the types and `buildDisplayView` as tabled.

- [ ] **Step 4: Run** the same command. Expected: PASS, and Task 1's tests still pass.

- [ ] **Step 5: Commit** `feat(policy): display screen model`

### Task 3: Burn-in guard

**Files:**
- Modify: `lib/remote-policy/src/DisplayModel.h`, `lib/remote-policy/src/DisplayModel.cpp`
- Test: `test/test_display_model/test_main.cpp`

**Interfaces:**
- Consumes: `DisplayView`, `LastLine` (Task 2).
- Produces:

```cpp
constexpr uint32_t kShiftPeriodMs = 60000;
constexpr uint32_t kDimAfterMs = 300000;
struct ShiftOffset { uint8_t dx, dy; };
// Status: meaningful = screen, lines[0], lines[1], lastLine. Fault, Pairing
// and Setup: screen or any row. Air temperature, bars and the timer text are
// not meaningful.
bool meaningfulChange(const DisplayView &before, const DisplayView &after);
class BurnInGuard {
 public:
  void start(uint32_t nowMs);              // first frame
  void noteMeaningfulChange(uint32_t nowMs);
  bool dimmed(uint32_t nowMs) const;       // now - lastChange >= kDimAfterMs
  ShiftOffset offset(uint32_t nowMs) const;
};
```

- **Shift cycle:** `offset` steps once per `kShiftPeriodMs` since `start`, through 8 positions: (0,0) (1,0) (2,0) (3,0) (3,1) (2,1) (1,1) (0,1), then repeats. Every timer uses unsigned subtraction, so it is wrap-safe.
- **Setup screen:** the renderer uses `dx % 3` and `dy`, so the 58 px QR in its 64 px square keeps at least a 1 px border. The 64 px square itself does not move.

- [ ] **Step 1: Write the failing tests:**
  - `test_meaningful_ignores_air_bars_timer`: two Status views that differ only in `lines[2]`, `bars`, and the `lines[3]` timer text with `lastLine == Timer` on both → false.
  - `test_meaningful_heating_change`: `lines[1]` `Off` → `Heating to 55°C` → true.
  - `test_meaningful_lastline_kind`: `lastLine` changes from Ip to Klipper → true.
  - `test_meaningful_screen_change`: Status → Fault → true.
  - `test_burnin_shift_cycle`: after `start(0)`, `offset(59999)` is (0,0), `offset(60000)` is (1,0), `offset(4*60000)` is (3,1), and `offset(8*60000)` is (0,0).
  - `test_burnin_dims_after_5_min`: `start(0)`, `dimmed(299999)` false, `dimmed(300000)` true; `noteMeaningfulChange(300000)` → `dimmed(300001)` false.
  - `test_burnin_wraps`: `start(0xFFFFF000)`; `dimmed(0xFFFFF000 + 300000)` (wrapped) true, `offset(0xFFFFF000 + 60000)` is (1,0).

- [ ] **Step 2: Run** `pio test -e native -f test_display_model`. Expected: build FAIL.

- [ ] **Step 3: Implement.**

- [ ] **Step 4: Run** the same command. Expected: PASS.

- [ ] **Step 5: Commit** `feat(policy): display burn-in shift and dim`

### Task 4: OLED driver and wiring

**Files:**
- Modify: `platformio.ini` (`lib_deps` gains `olikraus/U8g2 @ 2.35.30`, or a newer 2.x the registry has that builds; pin it exactly; `build_flags` gains `-DIHEATER_OLED_SDA_PIN=5`, `-DIHEATER_OLED_SCL_PIN=6`)
- Create: `src/standalone/OledDisplay.h`, `src/standalone/OledDisplay.cpp`
- Modify: `src/standalone/MoonrakerLink.h` (add `bool unpaired() const;`, true when `phase_ == Phase::Unpaired`)
- Modify: `src/standalone/StandaloneApp.cpp` (setup, loop, `displayInput()`)
- Modify: `README.md` (wiring: SDA GPIO5, SCL GPIO6, 3V3, GND; optional; SH1106 flag)

**Interfaces:**
- Consumes: `buildDisplayView`, `meaningfulChange`, `BurnInGuard`, `wrapText`, `DisplayInput`/`DisplayView` (Tasks 1–3); `esp_qrcode_generate`, `esp_qrcode_get_size` and `esp_qrcode_get_module` from `<qrcode.h>` (framework component `espressif__qrcode`).
- Produces:

```cpp
class OledDisplay {
 public:
  bool begin();                       // Wire on the pins at 400 kHz, probe 0x3C, init U8g2
  bool present() const;
  bool due(uint32_t nowMs) const;     // present() && 500 ms since the last update
  void update(const policy::DisplayInput &in, uint32_t nowMs);
};
```

- **`begin()`:**
  - Call `Wire.begin(IHEATER_OLED_SDA_PIN, IHEATER_OLED_SCL_PIN, 400000)` and `Wire.setTimeOut(20)`.
  - Probe with `Wire.beginTransmission(0x3C)` and `endTransmission() == 0`.
  - If the probe fails, log `[OLED] no display at 0x3C` and return false.
  - Otherwise use `U8G2_SSD1306_128X64_NONAME_F_HW_I2C`, or `U8G2_SH1106_128X64_NONAME_F_HW_I2C` under `IHEATER_OLED_SH1106`.
  - Log `[OLED] display found`.
- **`update()`:**
  - Build the view. On the first frame call `guard.start`; on a `meaningfulChange` call `noteMeaningfulChange`.
  - Redraw only when the rows, bars or QR differ from the last frame, the shift offset changed, or dimming changed. Set contrast from `dimmed()`, for example 255 normally and 8 when dimmed.
  - Draw with `u8g2_font_6x10_tf`, or similar Latin-1 `_tf` fonts, using `drawUTF8`.
  - **Pairing:** draw the token in a larger font.
  - **Fault:** wrap the hint to the rows the layout leaves.
  - **Status:** draw the bars as 4 rising rectangles, top right.
- **QR drawing (Setup, `showQr`):**
  - Encode with `esp_qrcode_config_t{display_func, max_qrcode_version = 3, qrcode_ecc_level = ESP_QRCODE_ECC_LOW}`. The `display_func` callback copies the modules into a static 29x29 bit buffer and records the size. The callback runs inside `esp_qrcode_generate`.
  - Encode only when the payload changes, not on every frame.
  - Draw a lit 64x64 box at x 0, then each dark module as a 2x2 black box, centred, plus the `dx % 3`, `dy` shift.
  - If `esp_qrcode_generate` fails, draw the text-only Setup layout (`Join the Wi-Fi` rows).
- **`StandaloneApp.cpp`:**
  - Add a static `OledDisplay s_display`. Call `s_display.begin()` in `setup()` after the LED and button pins are set.
  - In `loop()`, before `pushStatusIfChanged()`, add `if (s_display.due(millis())) s_display.update(displayInput(), millis());`.
  - `displayInput()` fills every field from the state `statusJson()` already reads:
    - `wifiUp`: `WiFi.status() == WL_CONNECTED`.
    - `klipper`: mapped from `stateString()`. `ready` → Ready, `klippy-not-ready` → NotReady, otherwise Connecting.
    - `pairToken`: `formatPairToken` of the stored token, in a static buffer.
    - `airT10`, `hasFault`, `faultName`, `clear`, `clearAllowed`, `clearsLeft`: from `s_uart.view()` when `s_outputKind == OutputKind::Uart` and `hasSnapshot`, using the same expressions as `fillIheaterJson`.
    - `update`: Remote while `s_otaActive`, with `updatePct` -1. Iheater while `s_uart.flashBusy()`, with `progressPermille / 10`.
  - Every string pointer must stay valid until `update` returns: use statics or members, not temporaries.

- [ ] **Step 1: Build** with the AGENTS.md command (from PowerShell or `cmd`, not Git Bash). Expected: SUCCESS. Record RAM and flash use; flash must stay under 90% of the slot.
- [ ] **Step 2: Run all five gates.** Expected: all pass. Native includes Tasks 1–3.
- [ ] **Step 3: Commit** `feat(remote): optional OLED status display`
- [ ] **Step 4: Bench checks for the owner** (do not flash):
  - With no display fitted, the Remote boots and works as before, and logs `[OLED] no display at 0x3C` once.
  - Each screen appears when expected.
  - Android and iPhone cameras scan the setup QR and join.
  - The image shifts every minute and dims after 5 minutes.
