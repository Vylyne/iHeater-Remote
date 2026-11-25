#pragma once

#include <stddef.h>
#include <stdint.h>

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

// Room for one row of text, NUL included.
constexpr size_t kLineChars = 32;

// Word-wraps `text` on spaces into rows of at most `width` characters
// (width < kLineChars); a word longer than `width` is cut. Returns the rows
// used, at most `maxLines`; text past the last row is dropped.
size_t wrapText(const char *text, size_t width, char out[][kLineChars], size_t maxLines);

}  // namespace iheaterlink::policy
