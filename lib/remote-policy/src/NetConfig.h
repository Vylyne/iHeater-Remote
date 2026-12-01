#pragma once

#include <stdint.h>

// Pure IPv4 parsing and static Ethernet settings checks. No Arduino dependency.
namespace iheaterlink::policy {

bool parseIpv4(const char *text, uint32_t &out);  // "a.b.c.d" -> a<<24|b<<16|c<<8|d
void formatIpv4(uint32_t ip, char out[16]);

enum class EthConfigError : uint8_t { None, Address, Mask, Gateway, Dns };

struct EthStatic {
  uint32_t ip = 0, mask = 0, gateway = 0, dns = 0;  // 0 = none
};

// Checks Address, Mask, Gateway, then Dns, and returns the first error.
// A blank gateway or DNS means none. `out` is written only on success.
EthConfigError parseEthStatic(const char *ip, const char *mask, const char *gateway,
                              const char *dns, EthStatic &out);

const char *ethConfigErrorMessage(EthConfigError e);

// What the Ethernet card's state line says.
enum class EthCardState : uint8_t {
  NoCable,            // no link
  WaitingForAddress,  // link, no address yet
  ConnectedDhcp,
  ConnectedStatic,
  ConnectedStaticNotApplied,  // static wanted, but ETH.config failed: running on DHCP
};

// `staticWanted`: the saved mode is static. `staticApplied`: the static address
// reached the network stack at boot.
EthCardState ethCardState(bool link, bool up, bool staticWanted, bool staticApplied);

// The state line without the address: "No cable", "Waiting for an address", or
// the text that follows "Connected, <ip> ".
const char *ethCardStateSuffix(EthCardState s);

}  // namespace iheaterlink::policy
