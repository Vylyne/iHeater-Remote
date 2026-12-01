#include "standalone/NetLink.h"

#include <Preferences.h>
#include <WiFi.h>
#include <esp_system.h>
#include <stdio.h>
#include <string.h>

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

  applyStep(policy_.start(false, configuredSsid_.length() > 0, millis()));
  // What begin() started is not a change: the app reports it itself.
  lastActive_ = active();
  lastAddress_ = activeAddress();
}

void NetLink::update(uint32_t nowMs) {
  policy::NetInputs in;
  in.hasCredentials = configuredSsid_.length() > 0;
  in.staJoined = staJoined();
  applyStep(policy_.update(in, nowMs));

  if (mode_ == policy::NetMode::Station && !joinLogged_ && staJoined()) {
    joinLogged_ = true;
    Serial.printf("[REMOTE] WiFi connected IP=%s\n",
                  WiFi.localIP().toString().c_str());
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

bool NetLink::staJoined() const { return WiFi.status() == WL_CONNECTED; }

ActiveLink NetLink::active() const {
  if (staJoined())
    return ActiveLink::Wifi;
  if (setupApUp_)
    return ActiveLink::SetupAp;
  return ActiveLink::None;
}

uint32_t NetLink::activeAddress() const {
  switch (active()) {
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
      if (!first && prev == NetMode::SetupAp)
        wifiStopSetupAp();  // the saved network joined while the AP was up
      else if (step.join)
        wifiStartStation();
      break;
    case NetMode::SetupAp:
      if (!first) {
        // The saved network did not join in time.
        Serial.println("[REMOTE] WiFi connect timeout, starting AP");
        WiFi.disconnect(true);
      }
      startAccessPoint();
      break;
    case NetMode::WaitEthernet:
    case NetMode::Ethernet:
      break;  // no Ethernet on this build yet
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

void NetLink::startAccessPoint() {
  uint64_t mac = ESP.getEfuseMac();
  char ssid[32];
  snprintf(ssid, sizeof(ssid), "iHeater Remote %04X",
           static_cast<unsigned>((mac >> 32) & 0xFFFF));
  setupSsid_ = ssid;

  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(kApIp, kApGateway, kApSubnet);
  const char *password = IHEATER_AP_PASSWORD;
  if (strlen(password) >= 8) {
    WiFi.softAP(ssid, password);
  } else {
    WiFi.softAP(ssid);
  }
  applyTxPower("remote-ap");
  setupApUp_ = true;
  dns_.start(kDnsPort, "*", kApIp);

  Serial.printf("[REMOTE] AP SSID=%s IP=%s\n", ssid,
                WiFi.softAPIP().toString().c_str());
  Serial.println("[REMOTE] Captive portal DNS started");
}

}  // namespace standalone
}  // namespace iheaterlink
