#pragma once

#include <Arduino.h>
#include <DNSServer.h>
#include <IPAddress.h>
#include <stdint.h>

#include <NetPolicy.h>

namespace iheaterlink {
namespace standalone {

enum class ActiveLink : uint8_t { None, Ethernet, Wifi, SetupAp };

// The Remote's network: it owns every Wi-Fi call. policy::NetPolicy decides
// which link is wanted and when to join; this class carries it out.
class NetLink {
 public:
  using ChangeCallback = void (*)(ActiveLink now);

  // The build's default Wi-Fi transmit power, in quarter dBm (wifi_power_t).
  static int defaultTxPower();
  // The setup network's own address; the captive portal redirects to it.
  static IPAddress setupApAddress();

  // Loads the credentials and starts the first step the policy asks for. Never
  // blocks: a join that is still pending is judged in update().
  void begin(int txPowerQuarterDbm);
  // One policy step, the setup network's captive DNS, and the change callback.
  void update(uint32_t nowMs);
  // Fires when active() changes kind, or the active link's address changes. It
  // does not fire for the state begin() leaves behind.
  void onChange(ChangeCallback cb) { callback_ = cb; }

  ActiveLink active() const;
  bool setupApUp() const { return setupApUp_; }
  bool staJoined() const;
  String ip() const;    // the active link's address; "0.0.0.0" for None
  String ssid() const;  // station SSID on Wifi, setup SSID on SetupAp, else ""
  const String &setupSsid() const { return setupSsid_; }
  int rssi();  // Wifi only, sampled every 5 s; 0 otherwise
  const String &configuredSsid() const { return configuredSsid_; }
  const char *credentialSource() const { return credentialSource_.c_str(); }
  bool loadStoredPassword(String &password) const;
  bool saveCredentials(const String &ssid, const String &password);
  bool clearCredentials();
  int txPower() const { return txPower_; }

 private:
  // Wi-Fi start and stop, one pair per policy transition. Ethernet joins them
  // in applyStep() later.
  void applyStep(const policy::NetStep &step);
  void wifiStartStation();
  void wifiReconnect();
  void wifiRetryFromSetupAp();
  void wifiStopSetupAp();
  void startAccessPoint();
  void applyTxPower(const char *context);
  uint32_t activeAddress() const;

  policy::NetPolicy policy_;
  policy::NetMode mode_ = policy::NetMode::SetupAp;
  bool started_ = false;
  bool setupApUp_ = false;
  bool joinLogged_ = false;  // the "joined" line has been printed for this boot
  int txPower_ = 0;
  String configuredSsid_;
  String credentialSource_ = "none";
  String setupSsid_;
  DNSServer dns_;
  int rssi_ = 0;
  uint32_t rssiAtMs_ = 0;
  ChangeCallback callback_ = nullptr;
  ActiveLink lastActive_ = ActiveLink::None;
  uint32_t lastAddress_ = 0;
};

}  // namespace standalone
}  // namespace iheaterlink
