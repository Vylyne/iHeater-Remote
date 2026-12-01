#pragma once

#include <stddef.h>
#include <stdint.h>

#include "EventLog.h"
#include "NetPolicy.h"
#include "UartPollPolicy.h"

namespace iheaterlink::policy {

enum class WifiState : uint8_t { Connecting, Joined, Lost, Ap, Off };  // Off: Ethernet is the link
enum class MoonState : uint8_t { Off, Disconnected, Connecting, NotReady, Ready };

struct TrackedState {
  bool ethBuild = false;  // this build has Ethernet
  // The policy's link decision, not the raw cable: a cable that flaps inside
  // the 30 s hold never changes `net`, so it logs nothing. Read only when
  // ethBuild is set.
  NetMode net = NetMode::WaitEthernet;
  bool ethEverUp = false;  // NetPolicy::ethernetEverUp(): Ethernet has worked since power-up
  char ethIp[16] = {};     // the Ethernet address; read when `net` becomes Ethernet
  WifiState wifi = WifiState::Connecting;
  MoonState moon = MoonState::Off;  // Off while the source is Manual
  bool paired = false;              // MoonrakerLink::heaterObject() non-empty
  bool uart = false;                // the fields below apply only with UART output
  LinkStatus link = LinkStatus::Waiting;
  bool hasSnapshot = false;
  bool protocolSupported = true;
  uint16_t proto = 0;
  uint8_t fault = 0;  // snap.activeFault
  uint32_t ihUptimeS = 0;
  uint16_t resetCause = 0;
  ClearPhase clear = ClearPhase::Idle;
  bool lastClearOk = false;
};

struct TrackedEvent {
  EventKind kind;
  char text[kEventTextMax + 1];
};

class EventTracker {
 public:
  // Compares `now` with the previous call (the first call compares with a
  // default TrackedState) and writes up to `max` events, in the order of the
  // rules in the design. Returns how many were written.
  size_t update(const TrackedState &now, TrackedEvent *out, size_t max);

 private:
  TrackedState prev_;
  bool afterEthLoss_ = false;  // Ethernet was lost and Wi-Fi has not joined since
};

// The tracked Wi-Fi state after one more look. Off only while Ethernet or the
// wait for it is the link (Wi-Fi is stopped on purpose); on the Wi-Fi fallback
// a lost station reads as Lost, as it does on the C3. The setup network wins
// over a joined station, as the C3 always did.
WifiState nextWifiState(WifiState prev, NetMode mode, bool setupApUp, bool staJoined);

// Text for a target change applied with the given source string (the `source`
// argument of applyMode / applyIntegrationTarget). False when the change is
// not worth an event ("boot").
bool targetEventText(const char *source, float targetC, char out[kEventTextMax + 1]);

// A fixed text for MoonrakerLink::lastError() at unpair time. Never copies the
// input, so no reason can carry the pairing token into the event log.
const char *unpairReasonText(const char *error);

}  // namespace iheaterlink::policy
