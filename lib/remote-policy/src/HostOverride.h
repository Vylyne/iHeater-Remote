#pragma once

#include <stddef.h>
#include <stdint.h>

// Pure rules for the Moonraker "connect to" address override: the Remote keeps
// the Moonraker host name for TLS and Host headers but connects to a chosen
// IPv4 address. No Arduino dependency.
namespace iheaterlink::policy {

enum class LookupFamily : uint8_t { V4, V6, Any };
enum class OverrideAnswer : uint8_t { NotMine, Answer, Refuse };

// NotMine when overrideHost is empty, an IPv4 literal or holds a ':', overrideIp is 0, or
// name differs from overrideHost (ASCII case-insensitive; one trailing '.' on
// either side is ignored). Otherwise Answer for V4 and Any, Refuse for V6.
OverrideAnswer hostOverrideAnswer(const char *overrideHost, uint32_t overrideIp, const char *name,
                                  LookupFamily family);

// False for 0.0.0.0/8, 127.0.0.0/8, 224.0.0.0 and above (multicast, reserved,
// broadcast); true otherwise.
bool validConnectAddress(uint32_t ip);

// The longest host the override table holds (HostResolve.cpp's buffer is one more).
constexpr size_t kHostOverrideMaxLen = 63;

enum class ConnectAddrCheck : uint8_t { None, Ok, BadAddress, HostIsAddress, HostTooLong };

// addrText is trimmed by the caller. "" gives None (out = 0). Not parseable or
// !validConnectAddress gives BadAddress. A host that parses as IPv4 or holds a
// ':' (an IPv6 literal) gives HostIsAddress. A host longer than
// kHostOverrideMaxLen gives HostTooLong. Otherwise Ok with out set. Null pointers count as "".
ConnectAddrCheck checkConnectAddress(const char *host, const char *addrText, uint32_t &out);

}  // namespace iheaterlink::policy
