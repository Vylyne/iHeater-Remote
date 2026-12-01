#include "AppImage.h"

#include <stdio.h>
#include <string.h>

namespace iheaterlink::policy {

AppImageCheck checkAppImage(const uint8_t *data, size_t len, uint16_t expectedChip,
                            uint16_t &foundChip) {
  foundChip = 0;
  if (data == nullptr || len < kAppHeaderLen) return AppImageCheck::TooShort;
  if (data[0] != 0xE9) return AppImageCheck::NotEspImage;
  foundChip = (uint16_t)(data[12] | (data[13] << 8));
  return foundChip == expectedChip ? AppImageCheck::Ok : AppImageCheck::WrongChip;
}

const char *espChipName(uint16_t chipId) {
  switch (chipId) {
    case 0: return "ESP32";
    case 2: return "ESP32-S2";
    case 5: return "ESP32-C3";
    case 9: return "ESP32-S3";
    case 12: return "ESP32-C2";
    case 13: return "ESP32-C6";
    case 16: return "ESP32-H2";
    default: return "another chip";
  }
}

size_t appImageMessage(AppImageCheck r, uint16_t foundChip, char *out, size_t cap) {
  if (out == nullptr || cap == 0) return 0;
  switch (r) {
    case AppImageCheck::Ok:
      out[0] = '\0';
      break;
    case AppImageCheck::WrongChip:
      snprintf(out, cap, "This firmware is for a different board (%s).",
               espChipName(foundChip));
      break;
    case AppImageCheck::TooShort:
    case AppImageCheck::NotEspImage:
      snprintf(out, cap, "This file is not Remote firmware.");
      break;
  }
  out[cap - 1] = '\0';
  return strlen(out);
}

size_t appImageEventText(AppImageCheck r, uint16_t foundChip, char *out, size_t cap) {
  if (out == nullptr || cap == 0) return 0;
  switch (r) {
    case AppImageCheck::Ok:
      out[0] = '\0';
      break;
    case AppImageCheck::WrongChip:
      snprintf(out, cap, "Update refused: firmware for %s", espChipName(foundChip));
      break;
    case AppImageCheck::TooShort:
    case AppImageCheck::NotEspImage:
      snprintf(out, cap, "Update refused: not Remote firmware");
      break;
  }
  out[cap - 1] = '\0';
  return strlen(out);
}

}  // namespace iheaterlink::policy
