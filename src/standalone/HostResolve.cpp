#include "standalone/HostResolve.h"

#include <string.h>

#include <Arduino.h>
#include <HostOverride.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lwip/api.h>
#include <lwip/def.h>
#include <lwip/err.h>
#include <lwip/ip_addr.h>

namespace iheaterlink::standalone {

namespace {

constexpr size_t kHostMax = policy::kHostOverrideMaxLen;

portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
char s_host[kHostMax + 1] = {};
uint32_t s_ip = 0;

}  // namespace

void setHostOverride(const char *host, uint32_t ip) {
  char copy[kHostMax + 1] = {};
  if (host != nullptr) strncpy(copy, host, kHostMax);
  if (copy[0] == '\0') ip = 0;
  if (ip == 0) copy[0] = '\0';

  portENTER_CRITICAL(&s_mux);
  memcpy(s_host, copy, sizeof(s_host));
  s_ip = ip;
  portEXIT_CRITICAL(&s_mux);
}

}  // namespace iheaterlink::standalone

// lwIP calls this before DNS for every netconn lookup. The framework's
// library defines a weak version; this strong one replaces it. It can run on
// any task, so it takes only the spinlock, copies the entry out and decides
// outside it. No logging here.
extern "C" int lwip_hook_netconn_external_resolve(const char *name, ip_addr_t *addr,
                                                  u8_t addrtype, err_t *err) {
  using namespace iheaterlink;

  char host[64];
  uint32_t ip;
  portENTER_CRITICAL(&standalone::s_mux);
  memcpy(host, standalone::s_host, sizeof(host));
  ip = standalone::s_ip;
  portEXIT_CRITICAL(&standalone::s_mux);

  policy::LookupFamily family = policy::LookupFamily::Any;
  if (addrtype == NETCONN_DNS_IPV4) {
    family = policy::LookupFamily::V4;
  } else if (addrtype == NETCONN_DNS_IPV6) {
    family = policy::LookupFamily::V6;
  }

  switch (policy::hostOverrideAnswer(host, ip, name, family)) {
    case policy::OverrideAnswer::Answer:
      ip_addr_set_ip4_u32(addr, lwip_htonl(ip));
      *err = ERR_OK;
      return 1;
    case policy::OverrideAnswer::Refuse:
      *err = ERR_VAL;
      return 1;
    case policy::OverrideAnswer::NotMine:
    default:
      return 0;
  }
}
