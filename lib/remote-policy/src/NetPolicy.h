#pragma once

#include <stdint.h>

// Pure link-choice policy: Ethernet first, then the saved Wi-Fi network, then
// the setup access point. No Arduino dependency.
namespace iheaterlink::policy {

constexpr uint32_t kEthLinkWaitMs = 5000;
constexpr uint32_t kEthBootAddressMs = 20000;  // from start(), when a link came up in time
constexpr uint32_t kEthLossMs = 30000;
constexpr uint32_t kEthReturnMs = 5000;
constexpr uint32_t kStaJoinTimeoutMs = 15000;
constexpr uint32_t kStaReconnectMs = 30000;
constexpr uint32_t kApRetryMs = 120000;

enum class NetMode : uint8_t { WaitEthernet, Ethernet, Station, SetupAp };

struct NetInputs {
  bool ethLink = false;  // cable link up
  bool ethUp = false;    // link up and an address (DHCP lease, or static)
  bool hasCredentials = false;
  bool staJoined = false;
};

struct NetStep {
  NetMode mode;
  bool join;  // start a join of the saved network now (begin, reconnect, or AP+STA retry)
};

class NetPolicy {
 public:
  NetStep start(bool hasEthernet, bool hasCredentials, uint32_t nowMs);
  NetStep update(const NetInputs &in, uint32_t nowMs);
  NetMode mode() const { return mode_; }
  bool ethernetEverUp() const { return ethEverUp_; }
  // Ethernet mode, down, inside kEthLossMs.
  bool ethernetHolding() const { return mode_ == NetMode::Ethernet && !ethUp_; }

 private:
  NetStep fallback(bool hasCredentials, uint32_t nowMs);

  NetMode mode_ = NetMode::SetupAp;
  bool hasEthernet_ = false;
  bool ethEverUp_ = false;
  bool everJoined_ = false;
  bool linkSeen_ = false;
  bool ethUp_ = false;
  bool upTracking_ = false;
  uint32_t startMs_ = 0;
  uint32_t attemptMs_ = 0;  // last join attempt, or last time joined
  uint32_t downSinceMs_ = 0;
  uint32_t upSinceMs_ = 0;
};

}  // namespace iheaterlink::policy
