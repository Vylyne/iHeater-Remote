#include "DisplayModel.h"

#include <stdio.h>
#include <string.h>

namespace iheaterlink::policy {

namespace {

// Appends to a bounded buffer; `ok` turns false once anything does not fit.
struct Writer {
  char *out;
  size_t cap;
  size_t len = 0;
  bool ok = true;

  void put(char c) {
    if (len + 1 >= cap) {
      ok = false;
      return;
    }
    out[len++] = c;
  }
  void text(const char *s) {
    while (*s) put(*s++);
  }
  void escaped(const char *s) {
    for (; *s; ++s) {
      if (strchr("\\;,:\"", *s) != nullptr) put('\\');
      put(*s);
    }
  }
};

}  // namespace

size_t wifiQrPayload(const char *ssid, const char *password, char *out, size_t outLen) {
  if (out == nullptr || outLen == 0) return 0;
  if (ssid == nullptr) ssid = "";
  const bool secured = password != nullptr && strlen(password) >= 8;
  Writer w{out, outLen};
  w.text(secured ? "WIFI:T:WPA;S:" : "WIFI:T:nopass;S:");
  w.escaped(ssid);
  if (secured) {
    w.text(";P:");
    w.escaped(password);
  }
  w.text(";;");
  if (!w.ok) {
    out[0] = '\0';
    return 0;
  }
  out[w.len] = '\0';
  return w.len;
}

bool wifiQrFits(size_t payloadLen) { return payloadLen > 0 && payloadLen <= kQrMaxPayload; }

uint8_t rssiBars(int rssiDbm, bool connected) {
  if (!connected) return 0;
  if (rssiDbm >= -55) return 4;
  if (rssiDbm >= -65) return 3;
  if (rssiDbm >= -75) return 2;
  return 1;
}

namespace {

const uint8_t kWifiDot[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x01, 0x80, 0x01};
const uint8_t kWifiArc1[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xE0, 0x07, 0x30, 0x0C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
const uint8_t kWifiArc2[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF0, 0x0F, 0x18, 0x18, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
const uint8_t kWifiArc3[] = {
    0xF8, 0x1F, 0x0C, 0x30, 0x06, 0x60, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
const uint8_t kWifiArc1Dim[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xA0, 0x02, 0x10, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
const uint8_t kWifiArc2Dim[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x50, 0x05, 0x08, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
const uint8_t kWifiArc3Dim[] = {
    0x50, 0x15, 0x08, 0x20, 0x04, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

}  // namespace

void composeWifiIcon(uint8_t bars, uint8_t out[kWifiIconBytes]) {
  const uint8_t *const parts[] = {kWifiDot,
                                  bars >= 1 ? kWifiArc1 : kWifiArc1Dim,
                                  bars >= 2 ? kWifiArc2 : kWifiArc2Dim,
                                  bars >= 3 ? kWifiArc3 : kWifiArc3Dim};
  for (size_t i = 0; i < kWifiIconBytes; ++i) {
    uint8_t b = 0;
    for (const uint8_t *part : parts) b |= part[i];
    out[i] = b;
  }
}

size_t wrapText(const char *text, size_t width, char out[][kLineChars], size_t maxLines) {
  if (text == nullptr || width == 0 || maxLines == 0) return 0;
  if (width >= kLineChars) width = kLineChars - 1;
  size_t used = 0;
  const char *p = text;
  while (used < maxLines) {
    while (*p == ' ') ++p;
    if (*p == '\0') break;
    char *row = out[used];
    size_t len = 0;
    while (*p != '\0') {
      const char *end = p;
      while (*end != '\0' && *end != ' ') ++end;
      size_t word = static_cast<size_t>(end - p);
      const size_t need = len == 0 ? word : len + 1 + word;
      if (need <= width) {
        if (len > 0) row[len++] = ' ';
        memcpy(row + len, p, word);
        len += word;
        p = end;
        while (*p == ' ') ++p;
        continue;
      }
      if (len == 0) {  // a word longer than a row: cut it
        memcpy(row, p, width);
        len = width;
        p += width;
      }
      break;
    }
    row[len] = '\0';
    ++used;
  }
  return used;
}

namespace {

// Characters that fit right of the QR code (x 65 and on, 5 px per character).
constexpr size_t kQrColumnChars = 12;
// How long each of the fault and secured setup screens shows in turn.
constexpr uint32_t kFaultSetupAlternateMs = 5000;

const char *orEmpty(const char *s) { return s == nullptr ? "" : s; }

void setRow(DisplayView &v, size_t row, const char *text) {
  snprintf(v.lines[row], kLineChars, "%s", orEmpty(text));
}

// Whole degrees from tenths, half away from zero.
int roundT10(int16_t t10) {
  const int t = t10;
  return t >= 0 ? (t + 5) / 10 : -((-t + 5) / 10);
}

const char *faultHint(const DisplayInput &in) {
  if (in.clear == ClearPhase::AwaitRestart) return "Waiting for the iHeater to restart";
  if (in.clear == ClearPhase::Blocked) return "Could not erase it: power-cycle the iHeater";
  if (!in.clearAllowed) return "Needs MODE at power-on";
  if (in.clearsLeft == 0) return "No remote clears left: power-cycle the iHeater";
  return "Clearing when safe";
}

void buildFault(const DisplayInput &in, DisplayView &v) {
  v.screen = Screen::Fault;
  setRow(v, 0, "FAULT");
  char rows[2][kLineChars] = {};
  wrapText(orEmpty(in.faultName), kRowWidth, rows, 2);
  setRow(v, 1, rows[0]);
  setRow(v, 2, rows[1]);
  setRow(v, 3, faultHint(in));
}

void buildSetup(const DisplayInput &in, DisplayView &v) {
  v.screen = Screen::Setup;
  const size_t n = wifiQrPayload(in.apSsid, in.apPassword, v.qrPayload, sizeof v.qrPayload);
  v.showQr = !in.qrFailed && wifiQrFits(n);
  if (!v.showQr) v.qrPayload[0] = '\0';
  setRow(v, 1, in.apSsid);
  if (v.showQr) {
    setRow(v, 0, "Scan to join");
    const char *qrPw = orEmpty(in.apPassword);
    const size_t pwLen = strlen(qrPw);
    if (pwLen >= 8 && pwLen <= kQrColumnChars) setRow(v, 2, qrPw);  // for devices that can't scan
    setRow(v, 3, in.apIp);
    return;
  }
  setRow(v, 0, "Join the Wi-Fi");
  const char *pw = orEmpty(in.apPassword);
  if (strlen(pw) >= 8) {  // under 8 characters the network is open
    setRow(v, 2, "Password:");
    setRow(v, 3, pw);
  } else {
    setRow(v, 3, in.apIp);
  }
}

void buildPairing(const DisplayInput &in, DisplayView &v) {
  v.screen = Screen::Pairing;
  setRow(v, 0, "NOT PAIRED");
  setRow(v, 1, "Klipper needs");
  setRow(v, 2, "remote_token:");
  setRow(v, 3, in.pairToken);
}

void updateRow(DisplayView &v, const char *what, int pct) {
  if (pct >= 0)
    snprintf(v.lines[3], kLineChars, "Updating %s %d%%", what, pct);
  else
    snprintf(v.lines[3], kLineChars, "Updating %s", what);
}

void buildLastLine(const DisplayInput &in, DisplayView &v) {
  char *row = v.lines[3];
  if (in.update == UpdateKind::Remote) {
    v.lastLine = LastLine::Update;
    updateRow(v, "Remote", in.updatePct);
  } else if (in.update == UpdateKind::Iheater) {
    v.lastLine = LastLine::Update;
    updateRow(v, "iHeater", in.updatePct);
  } else if (in.iheaterLost) {
    v.lastLine = LastLine::Iheater;
    setRow(v, 3, "iHeater: no reply");
  } else if (in.klipperSource && in.klipper != KlipperLink::Ready) {
    v.lastLine = LastLine::Klipper;
    setRow(v, 3,
           in.klipper == KlipperLink::NotReady ? "Klipper: not ready" : "Klipper: connecting");
  } else if (in.timerActive) {
    v.lastLine = LastLine::Timer;
    const unsigned long s = in.timerRemainingS;
    if (s >= 3600)
      snprintf(row, kLineChars, "%luh %lum left", s / 3600, (s % 3600) / 60);
    else if (s >= 60)
      snprintf(row, kLineChars, "%lum left", s / 60);
    else
      snprintf(row, kLineChars, "%lus left", s);
  } else {
    v.lastLine = LastLine::Ip;
    setRow(v, 3, in.ip);
  }
}

void buildStatus(const DisplayInput &in, DisplayView &v) {
  v.screen = Screen::Status;
  setRow(v, 0, !in.klipperSource ? "MANUAL" : in.overrideActive ? "OVERRIDE" : "KLIPPER");
  if (in.heating)
    snprintf(v.lines[1], kLineChars, "Heating to %d\xC2\xB0" "C", in.targetC);
  else
    setRow(v, 1, "Off");
  if (in.airT10 != kNoReading && !in.iheaterLost)
    snprintf(v.lines[2], kLineChars, "Air %d\xC2\xB0" "C", roundT10(in.airT10));
  if (in.ethernet) {
    v.link = LinkIcon::Ethernet;
  } else if (in.ethNoLink) {
    v.link = LinkIcon::EthernetDown;
  } else if (in.wifiUp) {
    v.link = LinkIcon::Wifi;
    v.bars = rssiBars(in.rssiDbm, true);
  } else {
    v.link = LinkIcon::WifiDown;
  }
  buildLastLine(in, v);
}

}  // namespace

DisplayView buildDisplayView(const DisplayInput &in) {
  DisplayView v;
  const bool liveFault = in.hasFault && !in.iheaterLost;  // a lost link's fault is stale
  const bool securedSetup = in.apMode && strlen(orEmpty(in.apPassword)) >= 8;
  if (liveFault && securedSetup && (in.nowMs / kFaultSetupAlternateMs) % 2 == 1)
    buildSetup(in, v);  // the owner must be able to read the password during a fault
  else if (liveFault)
    buildFault(in, v);
  else if (in.apMode)
    buildSetup(in, v);
  else if (in.klipperSource && in.unpaired)
    buildPairing(in, v);
  else
    buildStatus(in, v);
  return v;
}

bool meaningfulChange(const DisplayView &before, const DisplayView &after) {
  if (before.screen != after.screen) return true;
  const size_t rows = before.screen == Screen::Status ? 2 : 4;
  for (size_t i = 0; i < rows; ++i)
    if (strcmp(before.lines[i], after.lines[i]) != 0) return true;
  if (before.screen == Screen::Status)
    return before.link != after.link || before.lastLine != after.lastLine;
  return before.showQr != after.showQr;
}

void BurnInGuard::start(uint32_t nowMs) {
  startMs_ = nowMs;
  changeMs_ = nowMs;
}

void BurnInGuard::noteMeaningfulChange(uint32_t nowMs) { changeMs_ = nowMs; }

bool BurnInGuard::dimmed(uint32_t nowMs) const { return nowMs - changeMs_ >= kDimAfterMs; }

ShiftOffset BurnInGuard::offset(uint32_t nowMs) const {
  // Right along the top, back along the row below, so each step moves 1 px.
  static const ShiftOffset kCycle[] = {{0, 0}, {1, 0}, {2, 0}, {3, 0},
                                       {3, 1}, {2, 1}, {1, 1}, {0, 1}};
  const uint32_t step = (nowMs - startMs_) / kShiftPeriodMs;
  return kCycle[step % (sizeof kCycle / sizeof kCycle[0])];
}

}  // namespace iheaterlink::policy
