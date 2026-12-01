#include "standalone/NetLink.h"

#include <Preferences.h>
#include <WiFi.h>
#include <esp_random.h>
#include <esp_system.h>
#include <stdio.h>
#include <string.h>

#if IHEATER_ETH_W5500
#include <ETH.h>
#include <bootloader_random.h>
#endif

#if __has_include("secrets.h")
#include "secrets.h"
#endif

namespace iheaterlink {
namespace standalone {

#ifndef IHEATER_AP_PASSWORD
#define IHEATER_AP_PASSWORD ""
#endif

namespace {

constexpr uint16_t kDnsPort = 53;
constexpr uint32_t kRssiSampleMs = 5000;

const char *kPrefsNamespace = "iheater-remote";
const char *kWifiSsidKey = "ssid";
const char *kWifiPasswordKey = "pass";
const char *kApPasswordKey = "ap-pass";

#if IHEATER_ETH_W5500
// Waveshare ESP32-S3-ETH wiring of the W5500 (SPI2).
#ifndef IHEATER_ETH_PHY_ADDR
#define IHEATER_ETH_PHY_ADDR 1
#endif
#ifndef IHEATER_ETH_CS_PIN
#define IHEATER_ETH_CS_PIN 14
#endif
#ifndef IHEATER_ETH_IRQ_PIN
#define IHEATER_ETH_IRQ_PIN 10
#endif
#ifndef IHEATER_ETH_RST_PIN
#define IHEATER_ETH_RST_PIN 9
#endif
#ifndef IHEATER_ETH_SCK_PIN
#define IHEATER_ETH_SCK_PIN 13
#endif
#ifndef IHEATER_ETH_MISO_PIN
#define IHEATER_ETH_MISO_PIN 12
#endif
#ifndef IHEATER_ETH_MOSI_PIN
#define IHEATER_ETH_MOSI_PIN 11
#endif

const char *kEthModeKey = "eth-mode";
const char *kEthIpKey = "eth-ip";
const char *kEthMaskKey = "eth-mask";
const char *kEthGatewayKey = "eth-gw";
const char *kEthDnsKey = "eth-dns";

// The policy's addresses are host order (a<<24|b<<16|c<<8|d).
IPAddress toIpAddress(uint32_t v) {
  return IPAddress((v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
}
#endif

const IPAddress kApIp(192, 168, 4, 1);
const IPAddress kApGateway(192, 168, 4, 1);
const IPAddress kApSubnet(255, 255, 255, 0);

#ifdef IHEATER_WIFI_TX_POWER
constexpr int kDefaultTxPower = IHEATER_WIFI_TX_POWER;
#else
constexpr int kDefaultTxPower = WIFI_POWER_8_5dBm;
#endif

bool loadStoredCredentials(String &ssid, String &password) {
  Preferences prefs;
  if (!prefs.begin(kPrefsNamespace, true))
    return false;

  ssid = prefs.getString(kWifiSsidKey, "");
  password = prefs.getString(kWifiPasswordKey, "");
  prefs.end();

  ssid.trim();
  return ssid.length() > 0;
}

// The saved network first, then the one built into the firmware.
bool loadCredentials(String &ssid, String &password, String &source) {
  if (loadStoredCredentials(ssid, password)) {
    source = "stored";
    return true;
  }

#if defined(WIFI_SSID) && defined(WIFI_PASSWORD)
  ssid = WIFI_SSID;
  password = WIFI_PASSWORD;
  ssid.trim();
  if (ssid.length() > 0) {
    source = "build";
    return true;
  }
#endif

  source = "none";
  return false;
}

}  // namespace

#if IHEATER_ETH_W5500
bool loadEthSettings(EthSettings &out, bool *storedInvalid) {
  out = EthSettings();
  if (storedInvalid)
    *storedInvalid = false;
  Preferences prefs;
  if (!prefs.begin(kPrefsNamespace, true))
    return false;
  const bool has = prefs.isKey(kEthModeKey);
  const bool wantStatic = has && prefs.getUChar(kEthModeKey, 0) == 1;
  const uint32_t ip = prefs.getUInt(kEthIpKey, 0);
  const uint32_t mask = prefs.getUInt(kEthMaskKey, 0);
  const uint32_t gateway = prefs.getUInt(kEthGatewayKey, 0);
  const uint32_t dns = prefs.getUInt(kEthDnsKey, 0);
  prefs.end();
  if (!wantStatic)
    return has;

  // The Setup page already checks these; a damaged store gets the same rules.
  char a[16], m[16], g[16], d[16];
  policy::formatIpv4(ip, a);
  policy::formatIpv4(mask, m);
  g[0] = d[0] = '\0';
  if (gateway != 0)
    policy::formatIpv4(gateway, g);
  if (dns != 0)
    policy::formatIpv4(dns, d);
  policy::EthStatic parsed;
  if (policy::parseEthStatic(a, m, g, d, parsed) != policy::EthConfigError::None) {
    if (storedInvalid)
      *storedInvalid = true;
    return true;
  }
  out.staticIp = true;
  out.addr = parsed;
  return true;
}

bool saveEthSettings(const EthSettings &s) {
  Preferences prefs;
  if (!prefs.begin(kPrefsNamespace, false))
    return false;
  bool ok = prefs.putUInt(kEthIpKey, s.addr.ip) > 0;
  ok = ok && prefs.putUInt(kEthMaskKey, s.addr.mask) > 0;
  ok = ok && prefs.putUInt(kEthGatewayKey, s.addr.gateway) > 0;
  ok = ok && prefs.putUInt(kEthDnsKey, s.addr.dns) > 0;
  ok = ok && prefs.putUChar(kEthModeKey, s.staticIp ? 1 : 0) > 0;
  prefs.end();
  return ok;
}
#endif

int NetLink::defaultTxPower() { return kDefaultTxPower; }

IPAddress NetLink::setupApAddress() { return kApIp; }

void NetLink::begin(int txPowerQuarterDbm) {
  txPower_ = txPowerQuarterDbm;
  WiFi.persistent(false);
  WiFi.setSleep(false);

  String ssid;
  String password;
  String source;
  if (loadCredentials(ssid, password, source)) {
    configuredSsid_ = ssid;
    credentialSource_ = source;
  } else {
    configuredSsid_ = "";
    credentialSource_ = "none";
  }

#if IHEATER_ETH_W5500
  ethStart();
#endif
  // The step may enable the entropy source (Ethernet build), which the app's
  // first-boot pairing token relies on, so it runs before begin() returns.
  applyStep(policy_.start(ethernetBuild(), configuredSsid_.length() > 0, millis()));
  // What begin() started is not a change: the app reports it itself.
  lastActive_ = active();
  lastAddress_ = activeAddress();
}

void NetLink::update(uint32_t nowMs) {
  policy::NetInputs in;
  in.hasCredentials = configuredSsid_.length() > 0;
  in.staJoined = staJoined();
#if IHEATER_ETH_W5500
  in.ethLink = ethLink();
  in.ethUp = ethUp();
#endif
  applyStep(policy_.update(in, nowMs));
#if IHEATER_ETH_W5500
  ethTrack();
#endif

  if (mode_ == policy::NetMode::Station && !joinLogged_ && staJoined()) {
    joinLogged_ = true;
    Serial.printf("[REMOTE] WiFi connected IP=%s\n",
                  WiFi.localIP().toString().c_str());
#if IHEATER_ETH_W5500
    if (ethPinned_) {  // Ethernet was pinned as the default route; hand it back
      WiFi.STA.setDefault();
      ethPinned_ = false;
    }
#endif
  }
  if (setupApUp_)
    dns_.processNextRequest();

  const ActiveLink now = active();
  const uint32_t address = activeAddress();
  if (now != lastActive_ || address != lastAddress_) {
    lastActive_ = now;
    lastAddress_ = address;
    if (callback_)
      callback_(now);
  }
}

bool NetLink::staJoined() const {
  // The Wi-Fi status is cached and is not cleared when the radio is switched off.
  if (mode_ == policy::NetMode::Ethernet || mode_ == policy::NetMode::WaitEthernet)
    return false;
  return WiFi.status() == WL_CONNECTED;
}

ActiveLink NetLink::active() const {
  if (mode_ == policy::NetMode::Ethernet)
    return ActiveLink::Ethernet;
  if (mode_ == policy::NetMode::WaitEthernet)
    return ActiveLink::None;
  if (staJoined())
    return ActiveLink::Wifi;
  if (setupApUp_)
    return ActiveLink::SetupAp;
  return ActiveLink::None;
}

uint32_t NetLink::activeAddress() const {
  switch (active()) {
#if IHEATER_ETH_W5500
    case ActiveLink::Ethernet:
      return ethAddr_;  // kept through a short drop, so that is not a change
#endif
    case ActiveLink::Wifi:
      return static_cast<uint32_t>(WiFi.localIP());
    case ActiveLink::SetupAp:
      return static_cast<uint32_t>(WiFi.softAPIP());
    default:
      return 0;
  }
}

String NetLink::ip() const {
  switch (active()) {
#if IHEATER_ETH_W5500
    case ActiveLink::Ethernet:
      return ethIp();
#endif
    case ActiveLink::Wifi:
      return WiFi.localIP().toString();
    case ActiveLink::SetupAp:
      return WiFi.softAPIP().toString();
    default:
      return String("0.0.0.0");
  }
}

String NetLink::ssid() const {
  switch (active()) {
    case ActiveLink::Wifi:
      return WiFi.SSID();
    case ActiveLink::SetupAp:
      return setupSsid_;
    default:
      return String();
  }
}

// Sampled every few seconds so signal jitter does not trigger a status push on
// every 250 ms check.
int NetLink::rssi() {
  if (active() != ActiveLink::Wifi)
    return 0;
  const uint32_t now = millis();
  if (rssi_ == 0 || now - rssiAtMs_ >= kRssiSampleMs) {
    rssi_ = WiFi.RSSI();
    rssiAtMs_ = now;
  }
  return rssi_;
}

bool NetLink::loadStoredPassword(String &password) const {
  String ssid;
  return loadStoredCredentials(ssid, password);
}

bool NetLink::saveCredentials(const String &ssid, const String &password) {
  Preferences prefs;
  if (!prefs.begin(kPrefsNamespace, false))
    return false;

  const bool ok = prefs.putString(kWifiSsidKey, ssid) > 0 &&
                  prefs.putString(kWifiPasswordKey, password) >= 0;
  prefs.end();
  if (ok) {
    configuredSsid_ = ssid;
    credentialSource_ = "stored";
  }
  return ok;
}

bool NetLink::clearCredentials() {
  Preferences prefs;
  if (!prefs.begin(kPrefsNamespace, false))
    return false;

  prefs.remove(kWifiSsidKey);
  prefs.remove(kWifiPasswordKey);
  prefs.end();
  configuredSsid_ = "";
  credentialSource_ = "none";
  return true;
}

void NetLink::applyTxPower(const char *context) {
  const bool ok = WiFi.setTxPower(static_cast<wifi_power_t>(txPower_));
  Serial.printf("[WIFI] TX power %s power=%d context=%s\n",
                ok ? "set" : "not-set", txPower_, context);
}

// Carries out what the policy asked for: a new mode (including the first one
// from begin()), or a join in the mode it is already in.
void NetLink::applyStep(const policy::NetStep &step) {
  using policy::NetMode;
  const bool first = !started_;
  const NetMode prev = mode_;
  started_ = true;
  mode_ = step.mode;

  if (!first && prev == step.mode) {
    if (!step.join)
      return;
    if (step.mode == NetMode::Station)
      wifiReconnect();
    else if (step.mode == NetMode::SetupAp)
      wifiRetryFromSetupAp();
    return;
  }

  switch (step.mode) {
    case NetMode::Station:
      if (!first && prev == NetMode::SetupAp) {
        wifiStopSetupAp();  // the saved network joined while the AP was up
      } else if (step.join) {
#if IHEATER_ETH_W5500
        entropyDisable();  // before the radio starts
#endif
        joinLogged_ = false;
        wifiStartStation();
      }
      break;
    case NetMode::SetupAp:
      if (!first && prev == NetMode::Station) {
        // The saved network did not join in time.
        Serial.println("[REMOTE] WiFi connect timeout, starting AP");
        WiFi.disconnect(true);
      }
#if IHEATER_ETH_W5500
      entropyDisable();
#endif
      startAccessPoint();
      break;
    case NetMode::WaitEthernet:
    case NetMode::Ethernet:
#if IHEATER_ETH_W5500
      // Wi-Fi off first, then the entropy source that stands in for the radio.
      if (!first && (prev == NetMode::Station || prev == NetMode::SetupAp)) {
        wifiStopAll();
        if (step.mode == NetMode::Ethernet) {
          ethPreferDefault();
          ethRestoreDns();
        }
      }
      entropyEnable();
#endif
      break;
  }
}

void NetLink::wifiStartStation() {
  String ssid;
  String password;
  String source;
  if (!loadCredentials(ssid, password, source))
    return;
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid.c_str(), password.c_str());
  applyTxPower("remote-sta");
  Serial.printf("[REMOTE] Connecting to WiFi SSID=%s source=%s\n", ssid.c_str(),
                source.c_str());
}

void NetLink::wifiReconnect() {
  Serial.println("[REMOTE] WiFi down, reconnecting");
  WiFi.reconnect();
}

// The setup network is up with a saved network on file: try that network again
// beside it (AP+STA).
void NetLink::wifiRetryFromSetupAp() {
  String ssid;
  String password;
  String source;
  if (!loadCredentials(ssid, password, source))
    return;
  if (WiFi.getMode() != WIFI_AP_STA)
    WiFi.mode(WIFI_AP_STA);
  else
    WiFi.disconnect(false);
  WiFi.begin(ssid.c_str(), password.c_str());
  applyTxPower("remote-ap-sta");
  Serial.printf("[REMOTE] AP mode, retrying WiFi SSID=%s\n", ssid.c_str());
}

void NetLink::wifiStopSetupAp() {
  joinLogged_ = true;
  Serial.printf("[REMOTE] WiFi joined from AP mode IP=%s, stopping AP\n",
                WiFi.localIP().toString().c_str());
  dns_.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  applyTxPower("remote-sta");
  setupApUp_ = false;
}

// Makes setupPassword_ ready: keeps the cached one, else reads the saved one,
// else makes a new one and saves it. A corrupt saved value is replaced. A
// failed save still leaves a usable password for this boot.
void NetLink::ensureSetupPassword() {
  if (policy::validSetupPassword(setupPassword_))
    return;
  setupPassword_[0] = '\0';

  Preferences prefs;
  if (prefs.begin(kPrefsNamespace, true)) {
    const String saved = prefs.getString(kApPasswordKey, "");
    prefs.end();
    if (policy::validSetupPassword(saved.c_str())) {
      strlcpy(setupPassword_, saved.c_str(), sizeof(setupPassword_));
      return;
    }
  }

  uint8_t bytes[32];
  do {
    esp_fill_random(bytes, sizeof(bytes));
  } while (!policy::setupPasswordFromBytes(bytes, sizeof(bytes), setupPassword_));
  setupPassword_[policy::kSetupPasswordLen] = '\0';

  bool saved = false;
  if (prefs.begin(kPrefsNamespace, false)) {
    saved = prefs.putString(kApPasswordKey, setupPassword_) > 0;
    prefs.end();
  }
  if (!saved)
    Serial.println("[REMOTE] Setup password not saved; it will change at the next restart");
}

bool NetLink::renewSetupPassword() {
  setupPassword_[0] = '\0';  // the running network keeps activeApPassword_
  Preferences prefs;
  if (!prefs.begin(kPrefsNamespace, false))
    return false;
  prefs.remove(kApPasswordKey);
  const bool gone = !prefs.isKey(kApPasswordKey);
  prefs.end();
  return gone;
}

void NetLink::startAccessPoint() {
  uint64_t mac = ESP.getEfuseMac();
  char ssid[32];
  snprintf(ssid, sizeof(ssid), "iHeater Remote %04X",
           static_cast<unsigned>((mac >> 32) & 0xFFFF));
  setupSsid_ = ssid;

  WiFi.mode(WIFI_AP);  // the radio is on from here, so esp_random() is truly random
  WiFi.softAPConfig(kApIp, kApGateway, kApSubnet);
  const char *password = "";
  switch (policy::chooseApSecurity(IHEATER_AP_PASSWORD, displayPresent_)) {
    case policy::ApSecurity::BuildTime:
      password = IHEATER_AP_PASSWORD;
      break;
    case policy::ApSecurity::Generated:
      ensureSetupPassword();
      password = setupPassword_;
      break;
    case policy::ApSecurity::Open:
      break;
  }
  const bool secured = password[0] != '\0';
  if (secured) {
    WiFi.softAP(ssid, password);
  } else {
    WiFi.softAP(ssid);
  }
  activeApPassword_ = password;
  applyTxPower("remote-ap");
  setupApUp_ = true;
  dns_.start(kDnsPort, "*", kApIp);

  Serial.printf("[REMOTE] AP SSID=%s IP=%s secured=%s\n", ssid,
                WiFi.softAPIP().toString().c_str(), secured ? "yes" : "no");
  Serial.println("[REMOTE] Captive portal DNS started");
}

#if IHEATER_ETH_W5500

bool NetLink::ethLink() const { return ETH.linkUp() && ETH.connected(); }

bool NetLink::ethUp() const { return ethLink() && ETH.hasIP(); }

String NetLink::ethIp() const { return ETH.localIP().toString(); }

String NetLink::ethMac() const { return ETH.macAddress(); }

String NetLink::ethLastIp() const { return IPAddress(ethAddr_).toString(); }

// Starts the W5500 and applies the static address, if one is set. Never blocks:
// the link and the lease arrive later and are polled by update().
void NetLink::ethStart() {
  loadEthSettings(ethSettings_, &ethStoredInvalid_);
  if (ethStoredInvalid_)
    Serial.println("[NET] Stored static address is not valid, using DHCP");
  ethStaticApplied_ = false;
  const bool ok = ETH.begin(ETH_PHY_W5500, IHEATER_ETH_PHY_ADDR, IHEATER_ETH_CS_PIN,
                            IHEATER_ETH_IRQ_PIN, IHEATER_ETH_RST_PIN, SPI2_HOST,
                            IHEATER_ETH_SCK_PIN, IHEATER_ETH_MISO_PIN, IHEATER_ETH_MOSI_PIN);
  if (!ok) {
    // The policy still waits its 5 s and then falls back to Wi-Fi.
    Serial.println("[NET] Ethernet start failed");
    return;
  }
  // ETH.config() needs the netif that ETH.begin() creates, so it goes after.
  if (ethSettings_.staticIp) {
    const policy::EthStatic &a = ethSettings_.addr;
    const bool set = ETH.config(toIpAddress(a.ip), a.gateway ? toIpAddress(a.gateway) : IPAddress(),
                                toIpAddress(a.mask), a.dns ? toIpAddress(a.dns) : IPAddress());
    char text[16];
    policy::formatIpv4(a.ip, text);
    ethStaticApplied_ = set;
    Serial.printf("[NET] Ethernet static address %s %s\n", text, set ? "set" : "not set");
  }
}

// Log lines for the cable and the address, and the address the callback sees.
void NetLink::ethTrack() {
  const bool link = ethLink();
  if (link != ethLinkSeen_) {
    ethLinkSeen_ = link;
    Serial.println(link ? "[NET] Ethernet link up" : "[NET] Ethernet link down");
  }
  const uint32_t address = ethUp() ? static_cast<uint32_t>(ETH.localIP()) : 0;
  if (address != 0 && address != ethAddr_) {
    ethAddr_ = address;
    Serial.printf("[NET] Ethernet IP=%s\n", ETH.localIP().toString().c_str());
  }
}

// Leaves no Wi-Fi running: the station, the setup network and its captive DNS.
void NetLink::wifiStopAll() {
  if (setupApUp_) {
    dns_.stop();
    WiFi.softAPdisconnect(true);
    setupApUp_ = false;
  }
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  Serial.println("[NET] WiFi off, Ethernet is the link");
}

// The station may have been the default route; make sure Ethernet is now. The
// framework normally re-picks the highest-priority interface that is up when
// the Wi-Fi interface goes away; pin Ethernet only if that did not happen.
void NetLink::ethPreferDefault() {
  if (ETH.isDefault())
    return;
  if (ETH.setDefault()) {
    ethPinned_ = true;
    Serial.println("[NET] Ethernet set as the default route");
  }
}

// lwIP keeps one set of DNS servers for every interface here
// (CONFIG_ESP_NETIF_SET_DNS_PER_DEFAULT_NETIF is not set). ETH.config() sets the
// static DNS server once at boot, and the Wi-Fi station's DHCP lease overwrites
// it, so it is set again when Ethernet takes the link back.
void NetLink::ethRestoreDns() {
  if (!ethSettings_.staticIp || !ethStaticApplied_ || ethSettings_.addr.dns == 0)
    return;
  const bool ok = ETH.dnsIP(0, toIpAddress(ethSettings_.addr.dns));
  Serial.printf("[NET] Ethernet DNS server %s after Wi-Fi\n", ok ? "restored" : "not restored");
}

// The SAR-ADC entropy source stands in for the radio while it is off, and must
// be off before the radio starts. The flag keeps the calls from doubling.
void NetLink::entropyEnable() {
  if (entropyOn_)
    return;
  bootloader_random_enable();
  entropyOn_ = true;
}

void NetLink::entropyDisable() {
  if (!entropyOn_)
    return;
  bootloader_random_disable();
  entropyOn_ = false;
}

#endif

}  // namespace standalone
}  // namespace iheaterlink
