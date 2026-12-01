#pragma once

#include <stdint.h>

namespace iheaterlink::standalone {

// Sets the one-entry table behind the Moonraker connect-to address: a lookup
// of exactly `host` (see policy::hostOverrideAnswer) is answered with `ip`
// (policy byte order, a<<24|b<<16|c<<8|d) instead of going to DNS. The host
// is copied, up to 63 characters. An empty host or an ip of 0 clears it.
void setHostOverride(const char *host, uint32_t ip);

}  // namespace iheaterlink::standalone
