#pragma once

#include <stddef.h>
#include <stdint.h>

// Pure check of an ESP app image header, used to refuse firmware built for
// another chip before anything is written to flash. No Arduino dependency.
namespace iheaterlink::policy {

// Byte 0 is the magic 0xE9; the chip ID is little-endian at bytes 12-13.
constexpr size_t kAppHeaderLen = 24;

enum class AppImageCheck : uint8_t { Ok, TooShort, NotEspImage, WrongChip };

AppImageCheck checkAppImage(const uint8_t *data, size_t len, uint16_t expectedChip,
                            uint16_t &foundChip);

// 0 ESP32, 2 ESP32-S2, 5 ESP32-C3, 9 ESP32-S3, 12 ESP32-C2, 13 ESP32-C6,
// 16 ESP32-H2, anything else "another chip".
const char *espChipName(uint16_t chipId);

// Writes the browser message for a check result. Always terminates when
// cap > 0. Returns the length written, excluding the terminator.
size_t appImageMessage(AppImageCheck r, uint16_t foundChip, char *out, size_t cap);

// Short text for the event log (fits kEventTextMax), so the chip name is not
// cut off. Empty for Ok. Same termination rules as appImageMessage.
size_t appImageEventText(AppImageCheck r, uint16_t foundChip, char *out, size_t cap);

}  // namespace iheaterlink::policy
