#include "HostOverride.h"

#include <stddef.h>
#include <string.h>

#include "NetConfig.h"

namespace iheaterlink::policy {

namespace {
char lower(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

// Length without one trailing '.'.
size_t trimmedLen(const char *s) {
  size_t n = strlen(s);
  if (n > 0 && s[n - 1] == '.') --n;
  return n;
}

// A host name never contains ':'; one that does is an IPv6 literal.
bool isIpv6Literal(const char *s) { return strchr(s, ':') != nullptr; }

bool sameName(const char *a, const char *b) {
  const size_t na = trimmedLen(a);
  if (na != trimmedLen(b)) return false;
  for (size_t i = 0; i < na; ++i)
    if (lower(a[i]) != lower(b[i])) return false;
  return true;
}
}  // namespace

OverrideAnswer hostOverrideAnswer(const char *overrideHost, uint32_t overrideIp, const char *name,
                                  LookupFamily family) {
  if (!overrideHost) overrideHost = "";
  if (!name) name = "";
  uint32_t literal = 0;
  if (overrideIp == 0 || overrideHost[0] == '\0' || parseIpv4(overrideHost, literal) ||
      isIpv6Literal(overrideHost))
    return OverrideAnswer::NotMine;
  if (!sameName(overrideHost, name)) return OverrideAnswer::NotMine;
  return family == LookupFamily::V6 ? OverrideAnswer::Refuse : OverrideAnswer::Answer;
}

bool validConnectAddress(uint32_t ip) {
  const uint32_t top = ip >> 24;
  return top != 0 && top != 127 && top < 224;
}

ConnectAddrCheck checkConnectAddress(const char *host, const char *addrText, uint32_t &out) {
  if (!host) host = "";
  if (!addrText) addrText = "";
  if (addrText[0] == '\0') {
    out = 0;
    return ConnectAddrCheck::None;
  }
  uint32_t ip = 0;
  if (!parseIpv4(addrText, ip) || !validConnectAddress(ip)) return ConnectAddrCheck::BadAddress;
  uint32_t literal = 0;
  if (parseIpv4(host, literal) || isIpv6Literal(host)) return ConnectAddrCheck::HostIsAddress;
  if (strlen(host) > kHostOverrideMaxLen) return ConnectAddrCheck::HostTooLong;
  out = ip;
  return ConnectAddrCheck::Ok;
}

}  // namespace iheaterlink::policy
