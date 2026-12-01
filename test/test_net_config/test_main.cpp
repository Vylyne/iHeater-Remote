#include <string.h>

#include <unity.h>

#include "NetConfig.h"

using namespace iheaterlink::policy;

void setUp() {}
void tearDown() {}

void test_parse_ipv4_accepts() {
  uint32_t v = 1;
  TEST_ASSERT_TRUE(parseIpv4("10.0.0.5", v));
  TEST_ASSERT_EQUAL_UINT32(0x0A000005u, v);
  TEST_ASSERT_TRUE(parseIpv4("0.0.0.0", v));
  TEST_ASSERT_EQUAL_UINT32(0u, v);
  TEST_ASSERT_TRUE(parseIpv4("255.255.255.255", v));
  TEST_ASSERT_EQUAL_UINT32(0xFFFFFFFFu, v);
}

void test_parse_ipv4_rejects() {
  const char *bad[] = {"",          "192.168.1",  "192.168.1.256",
                       " 192.168.1.5", "192.168.1.5 ", "1.2.3.4.5", "a.b.c.d",
                       "1..2.3",    "-1.2.3.4"};
  for (const char *s : bad) {
    uint32_t v = 0;
    TEST_ASSERT_FALSE_MESSAGE(parseIpv4(s, v), s);
  }
  uint32_t v = 0;
  TEST_ASSERT_FALSE(parseIpv4(nullptr, v));
}

void test_format_ipv4() {
  char buf[16];
  formatIpv4(0x0A000005u, buf);
  TEST_ASSERT_EQUAL_STRING("10.0.0.5", buf);
  formatIpv4(0, buf);
  TEST_ASSERT_EQUAL_STRING("0.0.0.0", buf);
  formatIpv4(0xFFFFFFFFu, buf);
  TEST_ASSERT_EQUAL_STRING("255.255.255.255", buf);
}

void test_static_minimal() {
  EthStatic s;
  TEST_ASSERT_EQUAL(EthConfigError::None,
                    parseEthStatic("192.168.50.10", "255.255.255.0", "", "", s));
  TEST_ASSERT_EQUAL_UINT32(0xC0A8320Au, s.ip);
  TEST_ASSERT_EQUAL_UINT32(0xFFFFFF00u, s.mask);
  TEST_ASSERT_EQUAL_UINT32(0u, s.gateway);
  TEST_ASSERT_EQUAL_UINT32(0u, s.dns);
  TEST_ASSERT_EQUAL(EthConfigError::None,
                    parseEthStatic("192.168.50.10", "255.255.255.0", nullptr, nullptr, s));
}

void test_static_full() {
  EthStatic s;
  TEST_ASSERT_EQUAL(EthConfigError::None,
                    parseEthStatic("192.168.50.10", "255.255.255.0", "192.168.50.1", "1.1.1.1", s));
  TEST_ASSERT_EQUAL_UINT32(0xC0A83201u, s.gateway);
  TEST_ASSERT_EQUAL_UINT32(0x01010101u, s.dns);
}

void test_static_bad_mask() {
  EthStatic s;
  const char *bad[] = {"255.0.255.0", "0.0.0.0", "255.255.255.254", "255.255.255.255"};
  for (const char *m : bad) {
    TEST_ASSERT_EQUAL_MESSAGE(static_cast<int>(EthConfigError::Mask),
                              static_cast<int>(parseEthStatic("192.168.50.10", m, "", "", s)), m);
  }
}

void test_static_network_or_broadcast_address() {
  EthStatic s;
  TEST_ASSERT_EQUAL(EthConfigError::Address,
                    parseEthStatic("192.168.50.0", "255.255.255.0", "", "", s));
  TEST_ASSERT_EQUAL(EthConfigError::Address,
                    parseEthStatic("192.168.50.255", "255.255.255.0", "", "", s));
  TEST_ASSERT_EQUAL(EthConfigError::Address, parseEthStatic("0.0.0.0", "255.255.255.0", "", "", s));
  TEST_ASSERT_EQUAL(EthConfigError::Address, parseEthStatic("", "255.255.255.0", "", "", s));
}

void test_static_gateway_outside_subnet() {
  EthStatic s;
  TEST_ASSERT_EQUAL(EthConfigError::Gateway,
                    parseEthStatic("192.168.50.10", "255.255.255.0", "192.168.51.1", "", s));
  TEST_ASSERT_EQUAL(EthConfigError::Gateway,
                    parseEthStatic("192.168.50.10", "255.255.255.0", "192.168.50.10", "", s));
  TEST_ASSERT_EQUAL(EthConfigError::Gateway,
                    parseEthStatic("192.168.50.10", "255.255.255.0", "192.168.50.255", "", s));
}

void test_static_bad_dns() {
  EthStatic s;
  TEST_ASSERT_EQUAL(EthConfigError::Dns,
                    parseEthStatic("192.168.50.10", "255.255.255.0", "", "8.8.8", s));
  TEST_ASSERT_EQUAL(EthConfigError::Dns,
                    parseEthStatic("192.168.50.10", "255.255.255.0", "", "0.0.0.0", s));
}

void test_error_messages() {
  TEST_ASSERT_EQUAL_STRING("", ethConfigErrorMessage(EthConfigError::None));
  TEST_ASSERT_EQUAL_STRING("Enter a valid IP address, for example 192.168.10.20.",
                           ethConfigErrorMessage(EthConfigError::Address));
  TEST_ASSERT_EQUAL_STRING("Enter a valid subnet mask, for example 255.255.255.0.",
                           ethConfigErrorMessage(EthConfigError::Mask));
  TEST_ASSERT_EQUAL_STRING("The gateway must be blank or an address in the same subnet.",
                           ethConfigErrorMessage(EthConfigError::Gateway));
  TEST_ASSERT_EQUAL_STRING("The DNS server must be blank or a valid IP address.",
                           ethConfigErrorMessage(EthConfigError::Dns));
}

void test_eth_card_state() {
  TEST_ASSERT_EQUAL(EthCardState::NoCable, ethCardState(false, false, false, false));
  TEST_ASSERT_EQUAL(EthCardState::NoCable, ethCardState(false, true, true, true));
  TEST_ASSERT_EQUAL(EthCardState::WaitingForAddress, ethCardState(true, false, true, true));
  TEST_ASSERT_EQUAL(EthCardState::ConnectedDhcp, ethCardState(true, true, false, false));
  TEST_ASSERT_EQUAL(EthCardState::ConnectedStatic, ethCardState(true, true, true, true));
  TEST_ASSERT_EQUAL(EthCardState::ConnectedStaticNotApplied, ethCardState(true, true, true, false));
}

void test_eth_card_suffix() {
  TEST_ASSERT_EQUAL_STRING("No cable", ethCardStateSuffix(EthCardState::NoCable));
  TEST_ASSERT_EQUAL_STRING("Waiting for an address",
                           ethCardStateSuffix(EthCardState::WaitingForAddress));
  TEST_ASSERT_EQUAL_STRING("(DHCP)", ethCardStateSuffix(EthCardState::ConnectedDhcp));
  TEST_ASSERT_EQUAL_STRING("(static)", ethCardStateSuffix(EthCardState::ConnectedStatic));
  TEST_ASSERT_NOT_NULL(strstr(ethCardStateSuffix(EthCardState::ConnectedStaticNotApplied), "DHCP"));
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_parse_ipv4_accepts);
  RUN_TEST(test_parse_ipv4_rejects);
  RUN_TEST(test_format_ipv4);
  RUN_TEST(test_static_minimal);
  RUN_TEST(test_static_full);
  RUN_TEST(test_static_bad_mask);
  RUN_TEST(test_static_network_or_broadcast_address);
  RUN_TEST(test_static_gateway_outside_subnet);
  RUN_TEST(test_static_bad_dns);
  RUN_TEST(test_error_messages);
  RUN_TEST(test_eth_card_state);
  RUN_TEST(test_eth_card_suffix);
  return UNITY_END();
}
