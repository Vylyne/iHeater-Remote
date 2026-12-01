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

}  // namespace iheaterlink::policy
