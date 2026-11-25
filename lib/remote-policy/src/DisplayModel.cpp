#include "DisplayModel.h"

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

}  // namespace iheaterlink::policy
