#include "SetupPassword.h"

#include <string.h>

namespace iheaterlink::policy {

namespace {
constexpr size_t kAlphabetLen = sizeof kSetupPasswordAlphabet - 1;
constexpr uint8_t kRejectFrom = 4 * kAlphabetLen;  // 224: keeps b % 56 unbiased
constexpr size_t kBuildMinLen = 8;
}  // namespace

ApSecurity chooseApSecurity(const char *buildPassword, bool displayPresent) {
  if (buildPassword && strlen(buildPassword) >= kBuildMinLen) return ApSecurity::BuildTime;
  return displayPresent ? ApSecurity::Generated : ApSecurity::Open;
}

bool setupPasswordFromBytes(const uint8_t *bytes, size_t n,
                            char out[kSetupPasswordLen + 1]) {
  size_t got = 0;
  for (size_t i = 0; i < n && got < kSetupPasswordLen; ++i) {
    if (bytes[i] >= kRejectFrom) continue;
    out[got++] = kSetupPasswordAlphabet[bytes[i] % kAlphabetLen];
  }
  if (got < kSetupPasswordLen) return false;
  out[got] = '\0';
  return true;
}

bool validSetupPassword(const char *s) {
  if (!s || strlen(s) != kSetupPasswordLen) return false;
  for (size_t i = 0; i < kSetupPasswordLen; ++i)
    if (!memchr(kSetupPasswordAlphabet, s[i], kAlphabetLen)) return false;
  return true;
}

}  // namespace iheaterlink::policy
