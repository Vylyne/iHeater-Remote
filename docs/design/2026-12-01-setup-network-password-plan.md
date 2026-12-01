# Setup-network password Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A Remote with an OLED secures its setup network with a generated
12-character WPA2 password, kept in NVS and renewed by the 10 s BOOT hold.

**Architecture:** The pure parts live in a new
`lib/remote-policy/src/SetupPassword.*`: the alphabet, bytes-to-password
mapping, validation, and the choice between the build-time, generated and
no password. `NetLink` owns the stored password and passes it to
`softAP()`. The app tells `NetLink` whether the display is present, shows
the password on the OLED and reports `apOpen` from what actually runs.

**Tech Stack:** Arduino-ESP32 3.3.12 (pioarduino), Preferences (NVS), U8g2,
Unity native tests.

**Spec:** `docs/design/2026-12-01-setup-network-password-design.md`

## Global Constraints

- Order: a build-time `IHEATER_AP_PASSWORD` of 8 or more characters wins;
  otherwise the generated password if the OLED was found at boot; otherwise
  no password (open network, as today).
- Generated password: 12 characters, no look-alikes (no 0/O, 1/l/I). Made
  once, the first time the setup network opens with a screen; saved in NVS
  namespace `iheater-remote`, key `ap-pass`.
- The 10 s BOOT hold deletes `ap-pass`; a new one is made the next time the
  setup network opens.
- The OLED setup screen shows the password as text under the network name,
  beside the QR code.
- `/api/auth/me` `apOpen` reports the network as it actually runs.
- Never log the password and never return it from the web API or the status
  JSON.
- Canadian English in comments and docs; LF line endings; run all five gates
  (AGENTS.md) before each commit; commits end with a blank line and a
  `Co-Authored-By` trailer naming the model.

## Review Focus

- A corrupt or wrong-length `ap-pass` in NVS: the Remote must make a new
  valid password, not start WPA2 with a bad one (Task 1
  `test_valid_rejects_*`; Task 2 loads through `validSetupPassword`).
- The NVS write fails: the setup network still opens with the new password
  for this boot (Task 2 step 3).
- The setup network opens more than once in a boot (Station → SetupAp
  retries): the password must not change between openings (Task 2 caches
  it in `setupPassword_`).
- The BOOT hold while the setup network is up: the running network keeps its
  password until the restart (Task 2 step 3: `renewSetupPassword` only
  deletes the key and the cache is left alone).
- The 12-character password beside the QR code with the largest burn-in
  shift must stay on screen (Task 1 step 5: 60 px from x = 65 + dx, dx ≤ 3).

---

### Task 1: Password policy and display

**Files:**
- Create: `lib/remote-policy/src/SetupPassword.h`, `lib/remote-policy/src/SetupPassword.cpp`
- Create: `test/test_setup_password/test_main.cpp`
- Modify: `lib/remote-policy/src/DisplayModel.cpp` (`buildSetup`, QR branch)
- Modify: `src/standalone/OledDisplay.cpp` (`drawQrScreen`)
- Test: `test/test_display_model/test_main.cpp`

**Interfaces:**
- Produces, in `namespace iheaterlink::policy`:

```cpp
constexpr size_t kSetupPasswordLen = 12;
// No 0/O/o, 1/l/I: 24 lower + 24 upper + 8 digits = 56 symbols.
constexpr char kSetupPasswordAlphabet[] =
    "abcdefghijkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789";

enum class ApSecurity : uint8_t { BuildTime, Generated, Open };

// BuildTime when buildPassword has 8 or more characters; else Generated
// when displayPresent; else Open. A null buildPassword counts as "".
ApSecurity chooseApSecurity(const char *buildPassword, bool displayPresent);

// Fills out with kSetupPasswordLen characters by rejection sampling: a byte
// b is used only when b < 224 (4 * 56), as kSetupPasswordAlphabet[b % 56].
// Returns false, out unspecified, when the bytes run out first.
bool setupPasswordFromBytes(const uint8_t *bytes, size_t n,
                            char out[kSetupPasswordLen + 1]);

// Exactly kSetupPasswordLen characters, all from the alphabet.
bool validSetupPassword(const char *s);
```

- [ ] **Step 1: Write the failing tests** in `test/test_setup_password/test_main.cpp`:
  - `test_choose_build_time_wins`: `("hunter22", true)` and `("hunter22", false)` → `BuildTime`.
  - `test_choose_short_build_password_ignored`: `("short", true)` → `Generated`; `("short", false)` → `Open`.
  - `test_choose_null_build_password`: `(nullptr, true)` → `Generated`; `(nullptr, false)` → `Open`.
  - `test_alphabet_has_no_lookalikes`: `strlen(kSetupPasswordAlphabet) == 56`; none of `0 O o 1 l I` in it; no repeats.
  - `test_from_bytes_maps_in_order`: bytes `{0,1,2,...,11}` → `"abcdefghijkm"`; bytes all `55` → twelve `'9'`; bytes all `56` → twelve `'a'`.
  - `test_from_bytes_skips_224_and_up`: `{224,255,0, 230,1, ...}` (twelve usable bytes between rejects) → the rejected bytes leave no trace.
  - `test_from_bytes_runs_out`: 11 usable bytes, or 12 bytes where one is ≥ 224 → `false`.
  - `test_from_bytes_result_is_valid`: any successful output passes `validSetupPassword`.
  - `test_valid_rejects_wrong_length`: `""`, 11 and 13 characters, `nullptr` → false.
  - `test_valid_rejects_lookalike`: `"abcdefghijk0"`, `"abcdefghijkl"` → false; `"abcdefghijkm"` → true.

  In `test/test_display_model/test_main.cpp`, add:
  - `test_setup_qr_shows_password`: `setupMode()` with `apPassword = "abcdefghijkm"` → `showQr` true, payload `"WIFI:T:WPA;S:iHeater Remote 1A2B;P:abcdefghijkm;;"`, rows `"Scan to join", "iHeater Remote 1A2B", "abcdefghijkm", "192.168.4.1"`.
  - `test_setup_qr` keeps row 2 `""` for the open network (unchanged).

- [ ] **Step 2: Run to see them fail**

Run: `export PATH="$HOME/scoop/apps/mingw/current/bin:$PATH"; pio test -e native -f test_setup_password -f test_display_model`
Expected: `test_setup_password` fails to compile (`SetupPassword.h` not found); `test_setup_qr_shows_password` fails on row 2.

- [ ] **Step 3: Implement** `SetupPassword.cpp` to the interface above. In
  `buildSetup`'s QR branch, set row 2 to the password when it has 8 or more
  characters (the same rule as the text branch). In `drawQrScreen`, draw
  `v.lines[2]` in the small font at `(tx, 40 + dy)`, between the network
  name (up to three rows from y 14) and the address at y 50.

- [ ] **Step 4: Run the native suite**

Run: `pio test -e native > .pio/native.log 2>&1; tail -3 .pio/native.log`
Expected: all suites pass.

- [ ] **Step 5: Check the fit and run the gates.** The password is 12 × 5 px
  = 60 px from x = 65 + dx with dx ≤ 3, so it ends at x 128 at most. Note
  this in a comment beside the draw call. Run all five gates, then commit:

```bash
git add lib/remote-policy/src/SetupPassword.* lib/remote-policy/src/DisplayModel.cpp test/test_setup_password test/test_display_model src/standalone/OledDisplay.cpp
git commit -m "feat(policy): setup-network password rules and display"
```

### Task 2: NetLink password, BOOT renewal and docs

**Files:**
- Modify: `src/standalone/NetLink.h`, `src/standalone/NetLink.cpp` (`startAccessPoint`, new members)
- Modify: `src/standalone/StandaloneApp.cpp` (boot order near line 2878, `displayInput()` near 1090, `handleAuthMe()` near 2330, BOOT `AuthReset` step near 2546)
- Modify: `README.md` (the "Wi-Fi" section near line 216 and the access-point note near line 409)

> Ruling (2026-12-01): `renewSetupPassword()` also clears the cached
> generated password (not the running network's), so the next opening, even
> in the same boot, makes a new one, per the spec. The "cache is left alone"
> and "after a restart" wording below and above is superseded.

**Interfaces:**
- Consumes from Task 1: `chooseApSecurity`, `setupPasswordFromBytes`, `validSetupPassword`, `kSetupPasswordLen`.
- Produces on `NetLink` (public):

```cpp
void setDisplayPresent(bool present);  // call before begin()
// The password the running setup network uses; "" when it is open or down.
const char *setupPassword() const;
// Deletes the saved generated password (NVS key "ap-pass"). The running
// network keeps its password; a new one is made at the next opening after a
// restart. True when the key is gone.
bool renewSetupPassword();
```

- [ ] **Step 1: Wire the display flag.** In `setup()`, call
  `s_net.setDisplayPresent(s_display.present())` before `s_net.begin(...)`.

- [ ] **Step 2: Password in `startAccessPoint`.** After
  `WiFi.mode(WIFI_AP)` (the radio is on, so `esp_random()` is truly random):
  - `chooseApSecurity(IHEATER_AP_PASSWORD, displayPresent_)`.
  - `BuildTime`: use `IHEATER_AP_PASSWORD`, as today.
  - `Generated`: if the member cache `setupPassword_` is empty, read
    `ap-pass` from `iheater-remote`. If it fails `validSetupPassword`, fill
    32 bytes from `esp_random()` and call `setupPasswordFromBytes`, retrying
    with new bytes until it succeeds, then save it to `ap-pass`. On a failed
    save, log `[REMOTE] Setup password not saved; it will change at the next
    restart` and still use it. Cache it in `setupPassword_`.
  - `Open`: `softAP(ssid)` with no password.
  - Track what runs in a member (`activeApPassword_`), so `setupPassword()`
    returns it while `setupApUp_` and `""` otherwise.
  - Extend the existing AP log line with `secured=yes|no`. Never print the
    password.

- [ ] **Step 3: `renewSetupPassword()`** removes `ap-pass` from
  `iheater-remote` and returns true when the key is absent afterwards. It
  leaves `setupPassword_` and the running network alone. In the BOOT
  `AuthReset` step, call it after `resetAuth`; log
  `[AUTH] BOOT reset: setup-network password renewed (applies after a
  restart)`, or `... could not renew the setup-network password` on false.

- [ ] **Step 4: Use what runs.** In `displayInput()` set
  `in.apPassword = s_net.setupPassword()`. In `handleAuthMe()`,
  `apOpen = s_net.setupApUp() && strlen(s_net.setupPassword()) < 8`. Remove
  `StandaloneApp.cpp`'s now-unused `IHEATER_AP_PASSWORD` fallback define if
  nothing else there uses it.

- [ ] **Step 5: README.** In "Wi-Fi": with a screen, the setup network has
  a password, shown on the screen and in its QR code; it stays the same
  until a 10 s BOOT hold renews it (after a restart); without a screen the
  network is open. Adjust the access-point note near line 409 to match.

- [ ] **Step 6: Gates and commit.** Run all five gates. Grep that no
  `Serial.print*` in `NetLink.cpp` or `StandaloneApp.cpp` takes
  `setupPassword_`, `activeApPassword_` or `setupPassword()`. Then:

```bash
git add src/standalone/NetLink.* src/standalone/StandaloneApp.cpp README.md
git commit -m "feat(remote): generated setup-network password with a screen"
```

Bench checks (owner): with the OLED, the setup network asks for a password
and the QR joins it; the password survives a restart; a 10 s BOOT hold then
a restart gives a new one; with no OLED the network is open; the password
text fits beside the QR at every shift.
