#include "NetPolicy.h"

namespace iheaterlink::policy {

namespace {
uint32_t since(uint32_t nowMs, uint32_t thenMs) {
  return static_cast<uint32_t>(nowMs - thenMs);
}
}  // namespace

NetStep NetPolicy::start(bool hasEthernet, bool hasCredentials, uint32_t nowMs) {
  hasEthernet_ = hasEthernet;
  ethEverUp_ = false;
  everJoined_ = false;
  linkSeen_ = false;
  ethUp_ = false;
  upTracking_ = false;
  startMs_ = nowMs;
  attemptMs_ = nowMs;
  downSinceMs_ = nowMs;
  upSinceMs_ = nowMs;
  if (hasEthernet) {
    mode_ = NetMode::WaitEthernet;
    return {mode_, false};
  }
  if (hasCredentials) {
    mode_ = NetMode::Station;
    return {mode_, true};
  }
  mode_ = NetMode::SetupAp;
  return {mode_, false};
}

// Leaves WaitEthernet or Ethernet for the saved network, or the setup AP when
// Ethernet never came up and there is nothing to join.
NetStep NetPolicy::fallback(bool hasCredentials, uint32_t nowMs) {
  attemptMs_ = nowMs;
  if (hasCredentials) {
    mode_ = NetMode::Station;
    return {mode_, true};
  }
  mode_ = ethEverUp_ ? NetMode::WaitEthernet : NetMode::SetupAp;
  return {mode_, false};
}

NetStep NetPolicy::update(const NetInputs &in, uint32_t nowMs) {
  if (!hasEthernet_) {
    ethUp_ = false;
  } else {
    ethUp_ = in.ethUp;
    if (in.ethLink) {
      linkSeen_ = true;
    }
  }

  if (mode_ == NetMode::Ethernet) {
    if (ethUp_) {
      upTracking_ = false;
      return {mode_, false};
    }
    if (!upTracking_) {
      upTracking_ = true;
      downSinceMs_ = nowMs;
    }
    if (since(nowMs, downSinceMs_) >= kEthLossMs) {
      upTracking_ = false;
      return fallback(in.hasCredentials, nowMs);
    }
    return {mode_, false};
  }

  if (hasEthernet_) {
    if (ethUp_) {
      if (!ethEverUp_ && mode_ == NetMode::WaitEthernet) {
        ethEverUp_ = true;
        mode_ = NetMode::Ethernet;
        upTracking_ = false;
        return {mode_, false};
      }
      if (!upTracking_) {
        upTracking_ = true;
        upSinceMs_ = nowMs;
      }
      if (since(nowMs, upSinceMs_) >= kEthReturnMs) {
        ethEverUp_ = true;
        mode_ = NetMode::Ethernet;
        upTracking_ = false;
        return {mode_, false};
      }
    } else {
      upTracking_ = false;
    }
  }

  switch (mode_) {
  case NetMode::WaitEthernet:
    if (!ethEverUp_) {
      const uint32_t elapsed = since(nowMs, startMs_);
      if ((!linkSeen_ && elapsed >= kEthLinkWaitMs) || elapsed >= kEthBootAddressMs) {
        return fallback(in.hasCredentials, nowMs);
      }
    }
    return {mode_, false};

  case NetMode::Station:
    if (in.staJoined) {
      everJoined_ = true;
      attemptMs_ = nowMs;
      return {mode_, false};
    }
    if (!everJoined_ && !ethEverUp_ && since(nowMs, attemptMs_) >= kStaJoinTimeoutMs) {
      mode_ = NetMode::SetupAp;
      attemptMs_ = nowMs;
      return {mode_, false};
    }
    if (since(nowMs, attemptMs_) >= kStaReconnectMs) {
      attemptMs_ = nowMs;
      return {mode_, true};
    }
    return {mode_, false};

  case NetMode::SetupAp:
    if (in.staJoined) {
      everJoined_ = true;
      mode_ = NetMode::Station;
      attemptMs_ = nowMs;
      return {mode_, false};
    }
    if (in.hasCredentials && since(nowMs, attemptMs_) >= kApRetryMs) {
      attemptMs_ = nowMs;
      return {mode_, true};
    }
    return {mode_, false};

  case NetMode::Ethernet:
    break;
  }
  return {mode_, false};
}

}  // namespace iheaterlink::policy
