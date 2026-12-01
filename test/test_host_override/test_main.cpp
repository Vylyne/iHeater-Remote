#include <string.h>

#include <unity.h>

#include "HostOverride.h"
#include "NetConfig.h"

using namespace iheaterlink::policy;

void setUp() {}
void tearDown() {}

namespace {
uint32_t ipOf(const char *text) {
  uint32_t v = 0;
  parseIpv4(text, v);
  return v;
}

void expectAnswer(OverrideAnswer want, const char *host, uint32_t ip, const char *name,
                  LookupFamily family) {
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(want),
                          static_cast<uint8_t>(hostOverrideAnswer(host, ip, name, family)));
}

void expectCheck(ConnectAddrCheck want, const char *host, const char *addr) {
  uint32_t out = 123;
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(want),
                          static_cast<uint8_t>(checkConnectAddress(host, addr, out)));
}
}  // namespace

void test_match_exact() {
  const uint32_t kIp = ipOf("192.168.81.20");
  expectAnswer(OverrideAnswer::Answer, "printer.example.com", kIp, "printer.example.com",
               LookupFamily::V4);
  expectAnswer(OverrideAnswer::Answer, "printer.example.com", kIp, "printer.example.com",
               LookupFamily::Any);
}

void test_match_case_and_trailing_dot() {
  const uint32_t kIp = ipOf("192.168.81.20");
  expectAnswer(OverrideAnswer::Answer, "printer.example.com", kIp, "Printer.Example.COM.",
               LookupFamily::V4);
  expectAnswer(OverrideAnswer::Answer, "printer.example.com.", kIp, "printer.example.com",
               LookupFamily::V4);
}

void test_other_name_not_mine() {
  const uint32_t kIp = ipOf("192.168.81.20");
  const char *names[] = {"printer.example.co", "xprinter.example.com", "printer.example.com.evil"};
  for (const char *n : names)
    expectAnswer(OverrideAnswer::NotMine, "printer.example.com", kIp, n, LookupFamily::V4);
}

void test_other_name_not_mine_other_families() {
  const uint32_t kIp = ipOf("192.168.81.20");
  expectAnswer(OverrideAnswer::NotMine, "printer.example.com", kIp, "other.example.com",
               LookupFamily::V6);
  expectAnswer(OverrideAnswer::NotMine, "printer.example.com", kIp, "other.example.com",
               LookupFamily::Any);
}

void test_ipv6_literal_host_not_mine() {
  expectAnswer(OverrideAnswer::NotMine, "fd00::5", ipOf("192.168.81.20"), "fd00::5",
               LookupFamily::V4);
}

void test_ipv6_only_refused() {
  expectAnswer(OverrideAnswer::Refuse, "printer.example.com", ipOf("192.168.81.20"),
               "printer.example.com", LookupFamily::V6);
}

void test_inactive_not_mine() {
  const uint32_t kIp = ipOf("192.168.81.20");
  expectAnswer(OverrideAnswer::NotMine, "printer.example.com", 0, "printer.example.com",
               LookupFamily::V4);
  expectAnswer(OverrideAnswer::NotMine, "", kIp, "printer.example.com", LookupFamily::V4);
  expectAnswer(OverrideAnswer::NotMine, nullptr, kIp, "printer.example.com", LookupFamily::V4);
  expectAnswer(OverrideAnswer::NotMine, "192.168.81.5", kIp, "192.168.81.5", LookupFamily::V4);
}

void test_valid_connect_address() {
  TEST_ASSERT_TRUE(validConnectAddress(ipOf("10.0.0.1")));
  TEST_ASSERT_TRUE(validConnectAddress(ipOf("192.168.81.20")));
  TEST_ASSERT_TRUE(validConnectAddress(ipOf("223.255.255.254")));
  TEST_ASSERT_FALSE(validConnectAddress(ipOf("0.0.0.0")));
  TEST_ASSERT_FALSE(validConnectAddress(ipOf("0.1.2.3")));
  TEST_ASSERT_FALSE(validConnectAddress(ipOf("127.0.0.1")));
  TEST_ASSERT_FALSE(validConnectAddress(ipOf("224.0.0.1")));
  TEST_ASSERT_FALSE(validConnectAddress(ipOf("255.255.255.255")));
}

void test_check_empty() {
  uint32_t out = 123;
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ConnectAddrCheck::None),
                          static_cast<uint8_t>(checkConnectAddress("printer.example.com", "", out)));
  TEST_ASSERT_EQUAL_UINT32(0, out);
}

void test_check_ok() {
  uint32_t out = 0;
  TEST_ASSERT_EQUAL_UINT8(
      static_cast<uint8_t>(ConnectAddrCheck::Ok),
      static_cast<uint8_t>(checkConnectAddress("printer.example.com", "192.168.81.20", out)));
  TEST_ASSERT_EQUAL_UINT32(ipOf("192.168.81.20"), out);
}

void test_check_bad() {
  const char *bad[] = {"192.168.81", "abc", "127.0.0.1", "256.1.1.1"};
  for (const char *b : bad) expectCheck(ConnectAddrCheck::BadAddress, "printer.example.com", b);
}

void test_check_host_is_address() {
  expectCheck(ConnectAddrCheck::HostIsAddress, "192.168.81.5", "192.168.81.20");
}

void test_check_ipv6_literal_host() {
  expectCheck(ConnectAddrCheck::HostIsAddress, "fd00::5", "192.168.1.20");
  expectCheck(ConnectAddrCheck::BadAddress, "fd00::5", "abc");
  expectCheck(ConnectAddrCheck::None, "fd00::5", "");
}

void test_check_host_length() {
  char name[80];
  memset(name, 'a', sizeof(name));
  name[sizeof(name) - 1] = '\0';
  name[63] = '\0';  // 63 characters
  expectCheck(ConnectAddrCheck::Ok, name, "192.168.1.20");
  name[63] = 'a';
  name[64] = '\0';  // 64 characters
  expectCheck(ConnectAddrCheck::HostTooLong, name, "192.168.1.20");
  expectCheck(ConnectAddrCheck::None, name, "");
  expectCheck(ConnectAddrCheck::BadAddress, name, "abc");
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_match_exact);
  RUN_TEST(test_match_case_and_trailing_dot);
  RUN_TEST(test_other_name_not_mine);
  RUN_TEST(test_other_name_not_mine_other_families);
  RUN_TEST(test_ipv6_literal_host_not_mine);
  RUN_TEST(test_ipv6_only_refused);
  RUN_TEST(test_inactive_not_mine);
  RUN_TEST(test_valid_connect_address);
  RUN_TEST(test_check_empty);
  RUN_TEST(test_check_ok);
  RUN_TEST(test_check_bad);
  RUN_TEST(test_check_host_is_address);
  RUN_TEST(test_check_ipv6_literal_host);
  RUN_TEST(test_check_host_length);
  return UNITY_END();
}
