#include "NetConfig.h"

#include <stdio.h>

namespace iheaterlink::policy {

namespace {

const char *orEmpty(const char *s) { return s ? s : ""; }

bool isBlank(const char *s) { return s == nullptr || s[0] == '\0'; }

bool validMask(uint32_t m) {
  if (m == 0) return false;
  const uint32_t inv = ~m;
  if ((inv & (inv + 1)) != 0) return false;  // not contiguous
  return inv >= 3;                           // prefix at most /30
}

}  // namespace

bool parseIpv4(const char *text, uint32_t &out) {
  text = orEmpty(text);
  uint32_t ip = 0;
  for (int part = 0; part < 4; part++) {
    size_t digits = 0;
    uint32_t v = 0;
    while (text[digits] >= '0' && text[digits] <= '9') {
      if (digits >= 3) return false;
      v = v * 10 + (uint32_t)(text[digits] - '0');
      digits++;
    }
    if (digits == 0 || v > 255) return false;
    ip = (ip << 8) | v;
    text += digits;
    if (part < 3) {
      if (*text != '.') return false;
      text++;
    }
  }
  if (*text) return false;
  out = ip;
  return true;
}

void formatIpv4(uint32_t ip, char out[16]) {
  char *p = out;
  for (int shift = 24; shift >= 0; shift -= 8) {
    uint32_t v = (ip >> shift) & 0xFF;
    if (v >= 100) *p++ = (char)('0' + v / 100);
    if (v >= 10) *p++ = (char)('0' + (v / 10) % 10);
    *p++ = (char)('0' + v % 10);
    if (shift) *p++ = '.';
  }
  *p = '\0';
}

EthConfigError parseEthStatic(const char *ip, const char *mask, const char *gateway,
                              const char *dns, EthStatic &out) {
  uint32_t a = 0, m = 0, g = 0, d = 0;
  if (!parseIpv4(ip, a) || a == 0) return EthConfigError::Address;
  if (!parseIpv4(mask, m) || !validMask(m)) return EthConfigError::Mask;
  const uint32_t network = a & m;
  const uint32_t broadcast = network | ~m;
  if (a == network || a == broadcast) return EthConfigError::Address;
  if (!isBlank(gateway)) {
    if (!parseIpv4(gateway, g) || (g & m) != network || g == network || g == broadcast || g == a) {
      return EthConfigError::Gateway;
    }
  }
  if (!isBlank(dns)) {
    if (!parseIpv4(dns, d) || d == 0) return EthConfigError::Dns;
  }
  out.ip = a;
  out.mask = m;
  out.gateway = g;
  out.dns = d;
  return EthConfigError::None;
}

const char *ethConfigErrorMessage(EthConfigError e) {
  switch (e) {
    case EthConfigError::Address:
      return "Enter a valid IP address, for example 192.168.10.20.";
    case EthConfigError::Mask:
      return "Enter a valid subnet mask, for example 255.255.255.0.";
    case EthConfigError::Gateway:
      return "The gateway must be blank or an address in the same subnet.";
    case EthConfigError::Dns:
      return "The DNS server must be blank or a valid IP address.";
    case EthConfigError::None:
      break;
  }
  return "";
}

EthCardState ethCardState(bool link, bool up, bool staticWanted, bool staticApplied) {
  if (!link) return EthCardState::NoCable;
  if (!up) return EthCardState::WaitingForAddress;
  if (!staticWanted) return EthCardState::ConnectedDhcp;
  return staticApplied ? EthCardState::ConnectedStatic : EthCardState::ConnectedStaticNotApplied;
}

const char *ethCardStateSuffix(EthCardState s) {
  switch (s) {
    case EthCardState::NoCable:
      return "No cable";
    case EthCardState::WaitingForAddress:
      return "Waiting for an address";
    case EthCardState::ConnectedDhcp:
      return "(DHCP)";
    case EthCardState::ConnectedStatic:
      return "(static)";
    case EthCardState::ConnectedStaticNotApplied:
      return "(DHCP: the static address could not be set)";
  }
  return "";
}

}  // namespace iheaterlink::policy
