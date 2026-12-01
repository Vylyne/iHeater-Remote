#pragma once

#include <Arduino.h>
#include <DNSServer.h>
#include <IPAddress.h>
#include <stdint.h>

#include <NetConfig.h>
#include <NetPolicy.h>
#include <SetupPassword.h>

namespace iheaterlink {
namespace standalone {

enum class ActiveLink : uint8_t { None, Ethernet, Wifi, SetupAp };

#if IHEATER_ETH_W5500
// Ethernet addressing, stored in NVS beside the Wi-Fi settings. DHCP unless
// staticIp; gateway and dns of 0 mean none.
struct EthSettings {
  bool staticIp = false;
  policy::EthStatic addr;
};

// Missing keys mean DHCP. A stored static set that fails the policy checks is
// also read as DHCP, and sets `*storedInvalid` when given. Returns false only
// when the NVS namespace has no Ethernet settings to read; `out` is DHCP then.
// Silent: the caller logs.
bool loadEthSettings(EthSettings &out, bool *storedInvalid = nullptr);
// Writes the mode last, so a write cut short never leaves "static" with a
// half-written address.
bool saveEthSettings(const EthSettings &s);
#endif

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
  // Tells the setup network whether a screen can show its password. Call
  // before begin(); without a screen the network is open (unless the build
  // sets IHEATER_AP_PASSWORD).
  void setDisplayPresent(bool present) { displayPresent_ = present; }
  // The password the running setup network uses; "" when it is open or down.
  const char *setupPassword() const {
    return setupApUp_ ? activeApPassword_.c_str() : "";
  }
  // Deletes the saved generated password (NVS key "ap-pass") and forgets the
  // cached one. The running network keeps its password; the next time the
  // setup network opens, a new one is made. True when the key is gone.
  bool renewSetupPassword();
  bool staJoined() const;
  // True on the board with a W5500 (the S3); false on the C3.
  bool ethernetBuild() const {
#if IHEATER_ETH_W5500
    return true;
#else
    return false;
#endif
  }
  // The policy's current link decision (not the raw cable).
  policy::NetMode netMode() const { return mode_; }
  // Ethernet mode, address gone, still inside the policy's 30 s hold.
  bool ethernetHolding() const { return policy_.ethernetHolding(); }
  // Ethernet has had an address since power-up.
  bool ethernetEverUp() const { return policy_.ethernetEverUp(); }
#if IHEATER_ETH_W5500
  bool ethLink() const;  // cable link up
  bool ethUp() const;    // link up and an address (DHCP lease, or static)
  String ethIp() const;  // "0.0.0.0" without an address
  String ethMac() const;
  // The last address Ethernet had, kept through a drop; "0.0.0.0" before any.
  String ethLastIp() const;
  // The settings read at boot: what is in force until the next restart.
  const EthSettings &ethSettings() const { return ethSettings_; }
  // The stored static set failed the checks at boot, so DHCP is in use.
  bool ethStoredInvalid() const { return ethStoredInvalid_; }
  // The static address reached the network stack at boot. False for DHCP, and
  // when ETH.begin or ETH.config failed with static wanted.
  bool ethStaticApplied() const { return ethStaticApplied_; }
#endif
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
  // Carries out a policy step: Wi-Fi and Ethernet start and stop here, so
  // each mode leaves exactly one link running.
  void applyStep(const policy::NetStep &step);
  void wifiStartStation();
  void wifiReconnect();
  void wifiRetryFromSetupAp();
  void wifiStopSetupAp();
  void ensureSetupPassword();
  void startAccessPoint();
#if IHEATER_ETH_W5500
  void ethStart();
  void ethTrack();
  void wifiStopAll();
  void ethPreferDefault();
  void ethRestoreDns();
  void entropyEnable();
  void entropyDisable();
#endif
  void applyTxPower(const char *context);
  uint32_t activeAddress() const;

  policy::NetPolicy policy_;
  policy::NetMode mode_ = policy::NetMode::SetupAp;
  bool started_ = false;
  bool setupApUp_ = false;
  bool displayPresent_ = false;
  // The generated setup password, made or read once and kept until renewed.
  char setupPassword_[policy::kSetupPasswordLen + 1] = "";
  // The password the running setup network was started with; "" when open.
  String activeApPassword_;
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
#if IHEATER_ETH_W5500
  EthSettings ethSettings_;
  bool entropyOn_ = false;    // the SAR-ADC entropy source is enabled
  bool ethPinned_ = false;    // ETH.setDefault() was needed and is still in force
  bool ethStoredInvalid_ = false;
  bool ethStaticApplied_ = false;
  bool ethLinkSeen_ = false;  // for the link up/down log lines
  uint32_t ethAddr_ = 0;      // last address Ethernet had (network order)
#endif
};

}  // namespace standalone
}  // namespace iheaterlink
