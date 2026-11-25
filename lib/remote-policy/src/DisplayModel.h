#pragma once

#include <stddef.h>
#include <stdint.h>

#include "UartPollPolicy.h"
#include "UartRegisters.h"

namespace iheaterlink::policy {

// What the optional OLED shows, as plain text and flags: the driver only
// draws it. See docs/design/2026-11-25-oled-status-display-design.md.

// A Wi-Fi QR payload fits QR version 3 at error-correction level L (byte
// mode) when it is this long or shorter.
constexpr size_t kQrMaxPayload = 53;

// The phone Wi-Fi join text for the setup network:
//   WIFI:T:nopass;S:<ssid>;;            (open: no password, or under 8 chars)
//   WIFI:T:WPA;S:<ssid>;P:<password>;;
// with \ ; , : " escaped by a backslash. Returns the length written, or 0
// when `out` (outLen bytes, NUL included) is too small.
size_t wifiQrPayload(const char *ssid, const char *password, char *out, size_t outLen);

bool wifiQrFits(size_t payloadLen);

// Signal bars 0..4 for the status screen; 0 when not connected.
uint8_t rssiBars(int rssiDbm, bool connected);

// Room for one row of text, NUL included: a 63-character Wi-Fi password
// fits one row (the renderer wraps it).
constexpr size_t kLineChars = 64;

// Characters per row at the status font's width (6 px on 128 px).
constexpr size_t kRowWidth = 21;

// Word-wraps `text` on spaces into rows of at most `width` characters
// (width < kLineChars); a word longer than `width` is cut. Returns the rows
// used, at most `maxLines`; text past the last row is dropped.
size_t wrapText(const char *text, size_t width, char out[][kLineChars], size_t maxLines);

enum class Screen : uint8_t { Status, Setup, Fault, Pairing };
enum class KlipperLink : uint8_t { Ready, Connecting, NotReady };
enum class UpdateKind : uint8_t { None, Remote, Iheater };
// What the status screen's last row says, for dimming: a change of kind is
// meaningful, a timer counting down is not.
enum class LastLine : uint8_t { Ip, Timer, Klipper, Wifi, Update };

// The app's state as the display needs it. Pointers must stay valid until
// buildDisplayView returns; null counts as "".
struct DisplayInput {
  bool apMode = false;
  const char *apSsid = "";
  const char *apPassword = "";  // IHEATER_AP_PASSWORD
  const char *apIp = "";
  bool wifiUp = false;  // station joined
  int rssiDbm = 0;
  const char *ip = "";
  bool klipperSource = false;
  bool overrideActive = false;
  KlipperLink klipper = KlipperLink::Connecting;
  bool unpaired = false;
  const char *pairToken = "";  // formatted XXXX-XXXX
  bool heating = false;
  int targetC = 0;
  int16_t airT10 = kNoReading;  // kNoReading on the pulse link or no snapshot
  bool hasFault = false;        // UART snapshot with an active fault
  const char *faultName = "";
  ClearPhase clear = ClearPhase::Idle;
  bool clearAllowed = true;  // the dashboard's `allowed`
  uint8_t clearsLeft = 1;
  bool timerActive = false;
  uint32_t timerRemainingS = 0;
  UpdateKind update = UpdateKind::None;
  int updatePct = -1;  // -1: unknown (the Remote's own OTA)
};

// One screen: up to four rows (lines[0] is the heading) and flags.
//   Fault:   FAULT / fault name over rows 1-2 / hint (the renderer wraps it)
//   Setup:   Scan to join / SSID / - / setup IP          (QR fits)
//            Join the Wi-Fi / SSID / Password: / password (no QR)
//   Pairing: NOT PAIRED / Klipper needs / remote_token: / token
//   Status:  source / Off or Heating to N°C / Air N°C or - / last line
struct DisplayView {
  Screen screen = Screen::Status;
  char lines[4][kLineChars] = {};
  uint8_t bars = 0;     // Status only
  bool showQr = false;  // Setup only
  char qrPayload[kQrMaxPayload + 12] = {};
  LastLine lastLine = LastLine::Ip;
};

// Screen order, first match: Fault, Setup, Pairing, Status.
DisplayView buildDisplayView(const DisplayInput &in);

}  // namespace iheaterlink::policy
