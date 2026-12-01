#include "WifiForm.h"

#include <string.h>

namespace iheaterlink::policy {

WifiFormError checkWifiForm(const char *ssid, const char *password, const char *configuredSsid) {
  if (ssid == nullptr || ssid[0] == '\0') return WifiFormError::None;
  if (password == nullptr) password = "";
  if (configuredSsid == nullptr) configuredSsid = "";
  const size_t ssidLen = strlen(ssid);
  const size_t passwordLen = strlen(password);
  if (ssidLen > kWifiSsidMaxLen || passwordLen > kWifiPasswordMaxLen ||
      (passwordLen != 0 && passwordLen < kWifiPasswordMinLen)) {
    return WifiFormError::Invalid;
  }
  if (passwordLen == 0 && strcmp(ssid, configuredSsid) != 0) return WifiFormError::NeedsPassword;
  return WifiFormError::None;
}

const char *wifiFormErrorMessage(WifiFormError e) {
  switch (e) {
    case WifiFormError::Invalid:
      return "Invalid Wi-Fi credentials.";
    case WifiFormError::NeedsPassword:
      return "Enter the password for a new Wi-Fi network.";
    case WifiFormError::None:
      break;
  }
  return "";
}

}  // namespace iheaterlink::policy
