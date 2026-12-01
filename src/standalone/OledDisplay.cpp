#include "standalone/OledDisplay.h"

#include <Arduino.h>
#include <U8g2lib.h>
#include <Wire.h>
#include <qrcode.h>  // the framework's esp_qrcode component
#include <string.h>

#ifndef IHEATER_OLED_SDA_PIN
#define IHEATER_OLED_SDA_PIN 5
#endif

#ifndef IHEATER_OLED_SCL_PIN
#define IHEATER_OLED_SCL_PIN 6
#endif

namespace iheaterlink {
namespace standalone {

using policy::DisplayInput;
using policy::DisplayView;
using policy::LinkIcon;
using policy::Screen;
using policy::ShiftOffset;

namespace {

constexpr uint8_t kAddress = 0x3C;
constexpr uint32_t kFrameMs = 500;
constexpr uint8_t kBright = 255;
constexpr uint8_t kDim = 8;

// Rows are placed by their top edge (setFontPosTop). The largest shift is
// 3 px right and 1 px down, so nothing sits closer than that to an edge.
const uint8_t *const kHeadFont = u8g2_font_7x13B_tf;
const uint8_t *const kRowFont = u8g2_font_6x10_tf;
const uint8_t *const kSmallFont = u8g2_font_5x7_tf;
const uint8_t *const kTokenFont = u8g2_font_10x20_tf;
constexpr int kRowY[] = {0, 16, 29, 44};
constexpr int kTokenY = 42;
constexpr int kSmallY = 40;      // a long last row, in the small font
constexpr int kSmallPitch = 8;
constexpr size_t kSmallWidth = 25;  // 5 px characters on 128 px
constexpr int kRowMaxPx = 125;      // 128 less the largest shift

#ifdef IHEATER_OLED_SH1106
U8G2_SH1106_128X64_NONAME_F_HW_I2C s_u8g2(U8G2_R0);
#else
U8G2_SSD1306_128X64_NONAME_F_HW_I2C s_u8g2(U8G2_R0);
#endif

// --- QR code ---------------------------------------------------------------

// Version 3 is 29 modules a side; the policy keeps the payload small enough.
constexpr int kQrMaxSide = 29;
constexpr int kQrModulePx = 2;
constexpr int kQrBoxPx = 64;  // the lit square the code sits in

uint8_t s_qrSide = 0;
uint8_t s_qrBits[(kQrMaxSide * kQrMaxSide + 7) / 8];
char s_qrText[sizeof(DisplayView::qrPayload)] = {};
bool s_qrOk = false;

// esp_qrcode_generate's display callback: runs inside it, on this task.
void copyQr(esp_qrcode_handle_t qr) {
  const int side = esp_qrcode_get_size(qr);
  s_qrSide = 0;
  if (side <= 0 || side > kQrMaxSide)
    return;
  memset(s_qrBits, 0, sizeof s_qrBits);
  for (int y = 0; y < side; ++y)
    for (int x = 0; x < side; ++x)
      if (esp_qrcode_get_module(qr, x, y)) {
        const int i = y * side + x;
        s_qrBits[i >> 3] |= static_cast<uint8_t>(1u << (i & 7));
      }
  s_qrSide = static_cast<uint8_t>(side);
}

bool qrDark(int x, int y) {
  const int i = y * s_qrSide + x;
  return (s_qrBits[i >> 3] >> (i & 7)) & 1u;
}

// Encodes only when the text changes. The text may hold the setup password:
// never log it.
bool encodeQr(const char *text) {
  if (s_qrText[0] != '\0' && strcmp(text, s_qrText) == 0)
    return s_qrOk;
  snprintf(s_qrText, sizeof s_qrText, "%s", text);
  esp_qrcode_config_t cfg{};
  cfg.display_func = copyQr;
  cfg.max_qrcode_version = 3;
  cfg.qrcode_ecc_level = ESP_QRCODE_ECC_LOW;
  s_qrSide = 0;
  s_qrOk = esp_qrcode_generate(&cfg, text) == ESP_OK && s_qrSide > 0;
  if (!s_qrOk)
    Serial.println("[OLED] QR code failed; showing the setup network as text");
  return s_qrOk;
}

// --- drawing -----------------------------------------------------------------

// Link icons, 16 x 12 px, our own artwork as XBM (least significant bit
// first, two bytes a row). The Wi-Fi fan is a dot and three arcs, each in a
// lit and a dotted (every other pixel) variant; the Down icons carry a 2 px
// slash from bottom left to top right.
constexpr int kIconX = 108;
constexpr int kIconW = 16;
constexpr int kIconH = 12;

const unsigned char kWifiDot[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x01, 0x80, 0x01};
const unsigned char kWifiArc1[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xE0, 0x07, 0x30, 0x0C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
const unsigned char kWifiArc2[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF0, 0x0F, 0x18, 0x18, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
const unsigned char kWifiArc3[] = {
    0xF8, 0x1F, 0x0C, 0x30, 0x06, 0x60, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
const unsigned char kWifiArc1Dim[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xA0, 0x02, 0x10, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
const unsigned char kWifiArc2Dim[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x50, 0x05, 0x08, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
const unsigned char kWifiArc3Dim[] = {
    0x50, 0x15, 0x08, 0x20, 0x04, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
const unsigned char kEthernet[] = {
    0xE0, 0x07, 0xE0, 0x07, 0xE0, 0x07, 0xE0, 0x07, 0x80, 0x01, 0x80, 0x01, 0xFC, 0x3F, 0x84, 0x21, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
const unsigned char kWifiDown[] = {
    0x50, 0xE5, 0x08, 0x70, 0x04, 0x18, 0x00, 0x0E, 0x10, 0x07, 0x88, 0x09, 0xE0, 0x00, 0x70, 0x02, 0x18, 0x04, 0x0E, 0x00, 0x87, 0x01, 0x81, 0x01};
const unsigned char kEthernetDown[] = {
    0xE0, 0xE7, 0xE0, 0x71, 0xE0, 0x18, 0x60, 0x0E, 0x00, 0x07, 0x80, 0x01, 0xE4, 0x3E, 0x70, 0x21, 0x98, 0xFF, 0xEE, 0xFF, 0xF7, 0xFF, 0xF9, 0xFF};

void drawLinkIcon(LinkIcon link, uint8_t bars, int dx, int dy) {
  const int x = kIconX + dx;
  const int y = dy;
  switch (link) {
    case LinkIcon::Wifi:
      s_u8g2.drawXBM(x, y, kIconW, kIconH, kWifiDot);
      s_u8g2.drawXBM(x, y, kIconW, kIconH, bars >= 1 ? kWifiArc1 : kWifiArc1Dim);
      s_u8g2.drawXBM(x, y, kIconW, kIconH, bars >= 2 ? kWifiArc2 : kWifiArc2Dim);
      s_u8g2.drawXBM(x, y, kIconW, kIconH, bars >= 3 ? kWifiArc3 : kWifiArc3Dim);
      break;
    case LinkIcon::WifiDown:
      s_u8g2.drawXBM(x, y, kIconW, kIconH, kWifiDown);
      break;
    case LinkIcon::Ethernet:
      s_u8g2.drawXBM(x, y, kIconW, kIconH, kEthernet);
      break;
    case LinkIcon::EthernetDown:
      s_u8g2.drawXBM(x, y, kIconW, kIconH, kEthernetDown);
      break;
    case LinkIcon::None:
      break;
  }
}

// Draws `text` word-wrapped in the small font, `width` characters a row.
void drawWrapped(const char *text, int x, int y, size_t width, size_t maxRows) {
  char rows[3][policy::kLineChars] = {};
  if (maxRows > 3)
    maxRows = 3;
  const size_t n = policy::wrapText(text, width, rows, maxRows);
  s_u8g2.setFont(kSmallFont);
  for (size_t i = 0; i < n; ++i)
    s_u8g2.drawUTF8(x, y + static_cast<int>(i) * kSmallPitch, rows[i]);
}

// Setup with a QR code: the code on the left in a lit square, the network on
// the right in the small font.
void drawQrScreen(const DisplayView &v, int dx, int dy) {
  s_u8g2.drawBox(0, 0, kQrBoxPx, kQrBoxPx);
  s_u8g2.setDrawColor(0);
  // Centred, then moved with the shift (x by 0..2 only) so both sides keep a
  // light margin.
  const int margin = (kQrBoxPx - s_qrSide * kQrModulePx) / 2;
  const int ox = margin - 1 + dx % 3;
  const int oy = margin - 1 + dy;
  for (int y = 0; y < s_qrSide; ++y)
    for (int x = 0; x < s_qrSide; ++x)
      if (qrDark(x, y))
        s_u8g2.drawBox(ox + x * kQrModulePx, oy + y * kQrModulePx, kQrModulePx, kQrModulePx);
  s_u8g2.setDrawColor(1);

  const int tx = kQrBoxPx + 1 + dx;
  constexpr size_t kSideWidth = 12;  // 5 px characters right of the square
  s_u8g2.setFont(kSmallFont);
  s_u8g2.drawUTF8(tx, 2 + dy, v.lines[0]);
  drawWrapped(v.lines[1], tx, 14 + dy, kSideWidth, 3);
  s_u8g2.setFont(kSmallFont);
  s_u8g2.drawUTF8(tx, 50 + dy, v.lines[3]);
}

void drawFrame(const DisplayView &v, ShiftOffset o) {
  const int dx = o.dx;
  const int dy = o.dy;
  s_u8g2.clearBuffer();
  if (v.screen == Screen::Setup && v.showQr) {
    drawQrScreen(v, dx, dy);
    s_u8g2.sendBuffer();
    return;
  }
  s_u8g2.setFont(kHeadFont);
  s_u8g2.drawUTF8(dx, kRowY[0] + dy, v.lines[0]);
  if (v.screen == Screen::Status)
    drawLinkIcon(v.link, v.bars, dx, dy);
  s_u8g2.setFont(kRowFont);
  s_u8g2.drawUTF8(dx, kRowY[1] + dy, v.lines[1]);
  s_u8g2.drawUTF8(dx, kRowY[2] + dy, v.lines[2]);
  if (v.screen == Screen::Pairing) {
    s_u8g2.setFont(kTokenFont);
    s_u8g2.drawUTF8(dx, kTokenY + dy, v.lines[3]);
  } else if (s_u8g2.getUTF8Width(v.lines[3]) <= kRowMaxPx) {
    s_u8g2.drawUTF8(dx, kRowY[3] + dy, v.lines[3]);
  } else {  // a fault hint or a long setup password
    drawWrapped(v.lines[3], dx, kSmallY + dy, kSmallWidth, 3);
  }
  s_u8g2.sendBuffer();
}

bool sameFrame(const DisplayView &a, const DisplayView &b) {
  return a.screen == b.screen && memcmp(a.lines, b.lines, sizeof a.lines) == 0 &&
         a.bars == b.bars && a.link == b.link && a.showQr == b.showQr &&
         strcmp(a.qrPayload, b.qrPayload) == 0;
}

}  // namespace

bool OledDisplay::begin() {
  if (!Wire.begin(IHEATER_OLED_SDA_PIN, IHEATER_OLED_SCL_PIN, 400000)) {
    Serial.println("[OLED] I2C did not start");
    return false;
  }
  Wire.setTimeOut(20);
  Wire.beginTransmission(kAddress);
  if (Wire.endTransmission() != 0) {
    Serial.println("[OLED] no display at 0x3C");
    Wire.end();
    return false;
  }
  // u8g2 calls Wire.begin() again; the bus is already up on these pins.
  s_u8g2.begin();
  s_u8g2.setBusClock(400000);
  s_u8g2.setFontPosTop();
  s_u8g2.setContrast(kBright);
  present_ = true;
  Serial.println("[OLED] display found");
  return true;
}

bool OledDisplay::due(uint32_t nowMs) const {
  return present_ && (!drawn_ || nowMs - lastUpdateMs_ >= kFrameMs);
}

void OledDisplay::update(const DisplayInput &in, uint32_t nowMs) {
  if (!present_)
    return;
  lastUpdateMs_ = nowMs;
  DisplayView v = policy::buildDisplayView(in);
  if (v.showQr && !encodeQr(v.qrPayload)) {
    DisplayInput text = in;
    text.qrFailed = true;
    v = policy::buildDisplayView(text);
  }

  if (!drawn_)
    guard_.start(nowMs);
  else if (policy::meaningfulChange(last_, v))
    guard_.noteMeaningfulChange(nowMs);
  const ShiftOffset o = guard_.offset(nowMs);
  const bool dimmed = guard_.dimmed(nowMs);

  if (drawn_ && dimmed != lastDimmed_)
    s_u8g2.setContrast(dimmed ? kDim : kBright);
  const bool moved = o.dx != lastOffset_.dx || o.dy != lastOffset_.dy;
  if (drawn_ && !moved && sameFrame(last_, v)) {
    lastDimmed_ = dimmed;
    return;
  }
  drawFrame(v, o);
  drawn_ = true;
  last_ = v;
  lastOffset_ = o;
  lastDimmed_ = dimmed;
}

}  // namespace standalone
}  // namespace iheaterlink
