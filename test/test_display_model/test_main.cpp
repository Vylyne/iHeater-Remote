#include <string.h>
#include <unity.h>

#include "DisplayModel.h"

using namespace iheaterlink::policy;

void setUp() {}
void tearDown() {}

// --- Wi-Fi QR payload ---

void test_payload_open_network() {
  char out[80];
  const size_t n = wifiQrPayload("iHeater Remote 1A2B", "", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("WIFI:T:nopass;S:iHeater Remote 1A2B;;", out);
  TEST_ASSERT_EQUAL_UINT32(strlen(out), n);
}

void test_payload_short_password_is_open() {
  // Matches startAccessPoint: a password under 8 characters means open.
  char out[80];
  wifiQrPayload("Net", "1234567", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("WIFI:T:nopass;S:Net;;", out);
}

void test_payload_null_password_is_open() {
  char out[80];
  wifiQrPayload("Net", nullptr, out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("WIFI:T:nopass;S:Net;;", out);
}

void test_payload_with_password() {
  char out[80];
  wifiQrPayload("iHeater Remote 1A2B", "abcd2345", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:iHeater Remote 1A2B;P:abcd2345;;", out);
}

void test_payload_escapes_specials() {
  char out[80];
  wifiQrPayload("a;b:c", "p\\w,\"x\"yz", out, sizeof out);
  TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:a\\;b\\:c;P:p\\\\w\\,\\\"x\\\"yz;;", out);
}

void test_payload_too_small_buffer() {
  char out[10];
  TEST_ASSERT_EQUAL_UINT32(0, wifiQrPayload("iHeater Remote 1A2B", "", out, sizeof out));
}

void test_payload_exact_buffer() {
  // "WIFI:T:nopass;S:Net;;" is 21 characters: 22 bytes with the NUL fit.
  char out[22];
  TEST_ASSERT_EQUAL_UINT32(21, wifiQrPayload("Net", "", out, sizeof out));
  char small[21];
  TEST_ASSERT_EQUAL_UINT32(0, wifiQrPayload("Net", "", small, sizeof small));
}

void test_qr_fit_limit() {
  TEST_ASSERT_TRUE(wifiQrFits(53));
  TEST_ASSERT_FALSE(wifiQrFits(54));
  TEST_ASSERT_FALSE(wifiQrFits(0));
}

// --- signal bars ---

void test_rssi_bars() {
  TEST_ASSERT_EQUAL_UINT8(0, rssiBars(-40, false));
  TEST_ASSERT_EQUAL_UINT8(4, rssiBars(-55, true));
  TEST_ASSERT_EQUAL_UINT8(3, rssiBars(-56, true));
  TEST_ASSERT_EQUAL_UINT8(2, rssiBars(-75, true));
  TEST_ASSERT_EQUAL_UINT8(1, rssiBars(-90, true));
}

// --- wrapping ---

void test_wrap_words() {
  char lines[3][kLineChars];
  TEST_ASSERT_EQUAL_UINT32(2, wrapText("heater over-temperature", 21, lines, 3));
  TEST_ASSERT_EQUAL_STRING("heater", lines[0]);
  TEST_ASSERT_EQUAL_STRING("over-temperature", lines[1]);
}

void test_wrap_truncates_to_max_lines() {
  char lines[2][kLineChars];
  TEST_ASSERT_EQUAL_UINT32(
      2, wrapText("No remote clears left: power-cycle the iHeater now please", 21, lines, 2));
  TEST_ASSERT_EQUAL_STRING("No remote clears", lines[0]);
  TEST_ASSERT_EQUAL_STRING("left: power-cycle the", lines[1]);
}

void test_wrap_cuts_long_word() {
  char lines[2][kLineChars];
  TEST_ASSERT_EQUAL_UINT32(2, wrapText("abcdefghij", 4, lines, 2));
  TEST_ASSERT_EQUAL_STRING("abcd", lines[0]);
  TEST_ASSERT_EQUAL_STRING("efgh", lines[1]);
}

void test_wrap_empty() {
  char lines[2][kLineChars];
  TEST_ASSERT_EQUAL_UINT32(0, wrapText("", 21, lines, 2));
  TEST_ASSERT_EQUAL_UINT32(0, wrapText(nullptr, 21, lines, 2));
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_payload_open_network);
  RUN_TEST(test_payload_short_password_is_open);
  RUN_TEST(test_payload_null_password_is_open);
  RUN_TEST(test_payload_with_password);
  RUN_TEST(test_payload_escapes_specials);
  RUN_TEST(test_payload_too_small_buffer);
  RUN_TEST(test_payload_exact_buffer);
  RUN_TEST(test_qr_fit_limit);
  RUN_TEST(test_rssi_bars);
  RUN_TEST(test_wrap_words);
  RUN_TEST(test_wrap_truncates_to_max_lines);
  RUN_TEST(test_wrap_cuts_long_word);
  RUN_TEST(test_wrap_empty);
  return UNITY_END();
}
