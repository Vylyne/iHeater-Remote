#pragma once

#include <stddef.h>
#include <stdint.h>

// Pure checks of the Wi-Fi fields of a Setup save, so the handler can refuse a
// bad form before it saves anything. No Arduino dependency.
namespace iheaterlink::policy {

constexpr size_t kWifiSsidMaxLen = 32;
constexpr size_t kWifiPasswordMaxLen = 64;
constexpr size_t kWifiPasswordMinLen = 8;

enum class WifiFormError : uint8_t { None, Invalid, NeedsPassword };

// `ssid` is the trimmed network name from the form; an empty one means the form
// leaves Wi-Fi alone, and nothing else is checked. `password` may be empty: that
// keeps the stored password, but only when `ssid` equals `configuredSsid` (the
// network saved now); a new network needs its own password.
WifiFormError checkWifiForm(const char *ssid, const char *password, const char *configuredSsid);

// The text the Setup page shows for an error; "" for None.
const char *wifiFormErrorMessage(WifiFormError e);

}  // namespace iheaterlink::policy
