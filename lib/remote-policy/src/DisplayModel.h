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

// The Wi-Fi fan icon, 16 x 12 px as XBM (two bytes a row, least significant
// bit first): a dot and three arcs. Arcs up to `bars` (0..4; 3 and 4 alike)
// are solid, the rest dotted (every other pixel).
constexpr size_t kWifiIconBytes = 24;
void composeWifiIcon(uint8_t bars, uint8_t out[kWifiIconBytes]);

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
enum class LastLine : uint8_t { Ip, Timer, Klipper, Update, Iheater };
// The connection icon on the status screen.
enum class LinkIcon : uint8_t { None, Wifi, WifiDown, Ethernet, EthernetDown };

// The app's state as the display needs it. Pointers must stay valid until
// buildDisplayView returns; null counts as "".
struct DisplayInput {
  bool apMode = false;
  const char *apSsid = "";
  const char *apPassword = "";  // the running setup network's password; "" when open
  const char *apIp = "";
  bool qrFailed = false;  // the driver could not encode the QR: show the text layout
  bool wifiUp = false;  // station joined
  int rssiDbm = 0;
  bool ethernet = false;   // the active link is Ethernet
  bool ethNoLink = false;  // Ethernet build, Ethernet down, not on Wi-Fi or the setup network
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
  // The UART link gets no reply: the snapshot (air, fault) is stale.
  bool iheaterLost = false;
  const char *faultName = "";
  ClearPhase clear = ClearPhase::Idle;
  bool clearAllowed = true;  // the dashboard's `allowed`
  uint8_t clearsLeft = 1;
  bool timerActive = false;
  uint32_t timerRemainingS = 0;
  UpdateKind update = UpdateKind::None;
  int updatePct = -1;  // -1: unknown (the Remote's own OTA)
  // millis(); alternates the fault and secured setup screens during a fault.
  uint32_t nowMs = 0;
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
  uint8_t bars = 0;     // Status only: Wi-Fi strength 0..4, 0 unless link is Wifi
  LinkIcon link = LinkIcon::None;  // Status only
  bool showQr = false;  // Setup only
  char qrPayload[kQrMaxPayload + 12] = {};
  LastLine lastLine = LastLine::Ip;
};

// Screen order, first match: Fault, Setup, Pairing, Status.
DisplayView buildDisplayView(const DisplayInput &in);

// Burn-in care: the image steps through a small offset cycle every
// kShiftPeriodMs, and the screen dims after kDimAfterMs with no meaningful
// change. It never turns off.
constexpr uint32_t kShiftPeriodMs = 60000;
constexpr uint32_t kDimAfterMs = 300000;

struct ShiftOffset {
  uint8_t dx, dy;
};

// Status: the screen, rows 0 and 1, the link icon and the kind of last row count; the air
// temperature, signal bars and a timer counting down do not. Other screens:
// the screen or any row.
bool meaningfulChange(const DisplayView &before, const DisplayView &after);

class BurnInGuard {
 public:
  void start(uint32_t nowMs);  // the first frame
  void noteMeaningfulChange(uint32_t nowMs);
  bool dimmed(uint32_t nowMs) const;
  ShiftOffset offset(uint32_t nowMs) const;  // wrap-safe

 private:
  uint32_t startMs_ = 0;
  uint32_t changeMs_ = 0;
};

}  // namespace iheaterlink::policy
